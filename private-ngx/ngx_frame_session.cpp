#include "ngx_frame_session.hpp"
#include "ngx_call_gate.hpp"
#ifdef _WIN32
#include "../src/d3d11_bridge.hpp"
#include "../src/render_geometry.hpp"
#include "../src/streamline_loader.hpp"
#include "../native-runtime/startup_trace.hpp"
#include <d3d12.h>
#include <dxgi.h>
#include <nvsdk_ngx_helpers.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <string>
#include <new>
namespace fc4 {
using Microsoft::WRL::ComPtr;
namespace {
std::atomic<bool> occupied{false};
fc4native::StartupTrace evalTrace,contractTrace;
bool ok(NVSDK_NGX_Result r) noexcept{return r==NVSDK_NGX_Result_Success;}
bool guid(const char* p) noexcept {
    if(!p||std::strlen(p)!=36||std::strcmp(p,"00000000-0000-0000-0000-000000000000")==0)return false;
    for(unsigned i=0;i<36;++i){
        const char c=p[i];
        if(i==8||i==13||i==18||i==23){if(c!='-')return false;}
        else if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F')))return false;
    }
    return true;
}
bool ordinaryDirectory(const wchar_t* p) noexcept {
    if(!p||std::wcslen(p)<3||p[1]!=L':'||p[2]!=L'\\')return false;
    const auto a=GetFileAttributesW(p);
    return a!=INVALID_FILE_ATTRIBUTES&&(a&FILE_ATTRIBUTE_DIRECTORY)&&!(a&FILE_ATTRIBUTE_REPARSE_POINT);
}
HMODULE exactModule(const std::wstring& path) noexcept {
    auto h=GetModuleHandleW(L"nvngx_dlss.dll");
    if(!h)return nullptr;
    constexpr DWORD capacity=32768;
    std::unique_ptr<wchar_t[]> actual(new(std::nothrow) wchar_t[capacity]),expected(new(std::nothrow) wchar_t[capacity]);
    if(!actual||!expected)return nullptr;
    const auto n=GetModuleFileNameW(h,actual.get(),capacity);
    const auto m=GetFullPathNameW(path.c_str(),capacity,expected.get(),nullptr);
    return n&&n<capacity&&m&&m<capacity&&_wcsicmp(actual.get(),expected.get())==0?h:nullptr;
}
bool streamlineLoaded() noexcept {
    return GetModuleHandleW(L"sl.interposer.dll")||GetModuleHandleW(L"sl.common.dll")||
        GetModuleHandleW(L"sl.dlss.dll");
}
bool same(IUnknown* a,IUnknown* b) noexcept {
    ComPtr<IUnknown> x,y;
    return a&&b&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(x.GetAddressOf())))&&
        SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(y.GetAddressOf())))&&x.Get()==y.Get();
}
bool flag(sl::Boolean b,bool expected) noexcept {
    return b==(expected?sl::Boolean::eTrue:sl::Boolean::eFalse);
}
Reply failure(const char* stage) noexcept{return {Outcome::api_failure,sl::Result::eErrorInvalidState,stage};}
}
struct NgxFrameSession::Private {
    VerifiedFile pinned;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    std::wstring directory,data,runtime;
    std::string project;
    const wchar_t* paths[1]{};
    NVSDK_NGX_FeatureCommonInfo common{};
    NVSDK_NGX_Parameter* capabilities{},*params{};
    NVSDK_NGX_Handle* feature{};
    HMODULE module{};
    NgxNativeOptions options{};
    sl::DLSSOptimalSettings optimal{};
    DWORD owner{};
    NgxCallGate call;
    bool leased{},initialized{},prepared{},failed{},reset{true},submitted{},deltaReady{},contractEvalNoted{};
    uint32_t last{},deltaFrame{};
    float delta{};
    bool owns() const noexcept{return owner&&owner==GetCurrentThreadId();}
};
NgxFrameSession::NgxFrameSession():impl_(std::make_unique<Private>()){}
NgxFrameSession::~NgxFrameSession(){
    // Incorrect host destruction must not unload still-live SDK state.
    // Quarantine instead of attempting unproven GPU teardown or terminating
    // the game. The process-wide lease remains blocked until process exit.
    if(impl_->leased){OutputDebugStringA("FC4 NGX: missing successful stop; session quarantined");(void)impl_.release();}
}
HRESULT NgxFrameSession::start(ID3D11DeviceContext* c,const wchar_t* dir,const wchar_t* data,
    const char* project,const NgxNativeOptions& opts,bool exclusive,bool quiet) noexcept {
    auto& p=*impl_;
    if(p.leased)return E_INVALIDARG;
    NgxCallGate::Scope operation(p.call);if(!operation)return E_UNEXPECTED;
    if(p.leased||!c||!exclusive||!quiet||!ordinaryDirectory(dir)||!ordinaryDirectory(data)||!guid(project)||
       opts.width<64||opts.height<36||opts.width>16384||opts.height>16384||
       (opts.mode!=QualityMode::dlaa&&opts.mode!=QualityMode::quality)||
       (bool(opts.expectedRenderWidth)!=bool(opts.expectedRenderHeight))||
       (opts.expectedRenderWidth&&!compatibleModeGeometry(opts.expectedRenderWidth,opts.expectedRenderHeight,
           opts.width,opts.height,opts.mode==QualityMode::dlaa))||
       // This controlled SR path uses render-size undilated motion only.
       (opts.mode==QualityMode::quality&&opts.motionDilated)||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||streamlineLoaded()||GetModuleHandleW(L"nvngx_dlss.dll"))return E_INVALIDARG;
    bool no=false;if(!occupied.compare_exchange_strong(no,true))return HRESULT_FROM_WIN32(ERROR_BUSY);
    p.leased=true;p.owner=GetCurrentThreadId();
    auto note=[&](unsigned id,const char* label,HRESULT value=S_OK) noexcept {if(opts.privateTrialStatus)evalTrace.event(L".ngx-eval.log",id,label,value);};
    auto reject=[&](HRESULT hr){note(8,"ngx_start_rejected",hr);p.failed=true;return hr;};
    note(9,"ngx_start_enter");
    try{
        p.directory=dir;p.data=data;p.project=project;p.options=opts;p.contractEvalNoted=false;
        if(p.directory.back()!=L'\\')p.directory+=L'\\';
        p.runtime=p.directory+L"nvngx_dlss.dll";
        auto hr=p.pinned.open(p.runtime.c_str(),FC4_NGX_PINNED_DLL_SHA256);
        if(hr!=S_OK)return reject(hr);
        p.context=c;c->GetDevice(p.device.GetAddressOf());
        ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC desc{};
        if(!p.device||FAILED(p.device.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||
           FAILED(adapter->GetDesc(&desc))||desc.VendorId!=0x10de)return reject(E_INVALIDARG);
        p.paths[0]=p.directory.c_str();p.common.PathListInfo.Path=p.paths;p.common.PathListInfo.Length=1;
        note(10,"ngx_init_enter");
        if(!ok(NVSDK_NGX_D3D11_Init_with_ProjectID(p.project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
           "FC4Enhanced-NGX",p.data.c_str(),p.device.Get(),&p.common)))return reject(E_FAIL);
        p.initialized=true;note(11,"ngx_init_succeeded");
        if(!ok(NVSDK_NGX_D3D11_GetCapabilityParameters(&p.capabilities))||!p.capabilities)return reject(E_FAIL);
        int available=0;
        if(!ok(NVSDK_NGX_Parameter_GetI(p.capabilities,NVSDK_NGX_Parameter_SuperSampling_Available,&available))||available!=1)return reject(E_FAIL);
        UINT w=0,h=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
        const bool dlaa=opts.mode==QualityMode::dlaa;
        const auto quality=dlaa?NVSDK_NGX_PerfQuality_Value_DLAA:NVSDK_NGX_PerfQuality_Value_MaxQuality;
        if(!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(p.capabilities,opts.width,opts.height,quality,
           &w,&h,&maxw,&maxh,&minw,&minh,&sharp))||
           !compatibleOptimalGeometry(w,h,opts.width,opts.height,minw,minh,maxw,maxh,dlaa))
            return reject(E_FAIL);
        if(opts.expectedRenderWidth&&(opts.expectedRenderWidth!=w||opts.expectedRenderHeight!=h)){
            note(15,"ngx_optimal_render_extent_mismatch",E_INVALIDARG);
            return reject(E_INVALIDARG);
        }
        p.optimal.optimalRenderWidth=w;p.optimal.optimalRenderHeight=h;
        p.optimal.renderWidthMin=minw;p.optimal.renderHeightMin=minh;
        p.optimal.renderWidthMax=maxw;p.optimal.renderHeightMax=maxh;
        if(!ok(NVSDK_NGX_D3D11_AllocateParameters(&p.params))||!p.params)return reject(E_FAIL);
        // Owner-selected DLSS 4.5 second-generation Transformer. Request
        // M explicitly rather than the SDK recommended K for native DLAA.
        // Quality uses the same policy with SDK-selected internal dimensions.
        // These are requests, not proof of the model selected by the driver.
        NVSDK_NGX_Parameter_SetUI(p.params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA,NVSDK_NGX_DLSS_Hint_Render_Preset_M);
        NVSDK_NGX_Parameter_SetUI(p.params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,NVSDK_NGX_DLSS_Hint_Render_Preset_M);
        // The diagnostic readback below is only container evidence, never
        // proof of the runtime model or an additional admission gate.
        NVSDK_NGX_DLSS_Create_Params create{};
        create.Feature.InWidth=w;create.Feature.InHeight=h;
        create.Feature.InTargetWidth=opts.width;create.Feature.InTargetHeight=opts.height;
        create.Feature.InPerfQualityValue=quality;
        create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
        // Quality accepts only undilated render-resolution vectors. DLAA
        // also supports verified dilated full-size vectors; extents coincide.
        if(!opts.motionDilated)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
        if(opts.motionJittered)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_MVJittered;
        if(opts.depthInverted)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
        if(opts.privateTrialStatus){
            char label[192]{};
            std::snprintf(label,sizeof(label),"ngx_create_config mode=%s preset=%u rw=%u rh=%u ow=%u oh=%u flags=%u",
                dlaa?"dlaa":"quality",unsigned(NVSDK_NGX_DLSS_Hint_Render_Preset_M),create.Feature.InWidth,create.Feature.InHeight,
                create.Feature.InTargetWidth,create.Feature.InTargetHeight,unsigned(create.InFeatureCreateFlags));
            contractTrace.event(L".ngx-contract.log",0,label);
            unsigned int observed=0;
            const auto readback=NVSDK_NGX_Parameter_GetUI(p.params,dlaa?NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA:
                NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,&observed);
            // Unsupported reads or differences are advisory, not model
            // identity. Do not rewrite the parameters or change fallback.
            std::snprintf(label,sizeof(label),"ngx_preset_parameter_readback preset=%u",ok(readback)?observed:0u);
            contractTrace.event(L".ngx-contract.log",1,label,static_cast<HRESULT>(readback));
        }
        StateScope isolated;
        if(isolated.enter(c)!=S_OK)return reject(E_FAIL);
        note(12,"ngx_create_feature_enter");
        const auto made=NGX_D3D11_CREATE_DLSS_EXT(c,&p.feature,p.params,&create);
        note(13,"ngx_create_feature_return",static_cast<HRESULT>(made));
        isolated.restore();
        if(!ok(made)||!p.feature||!(p.module=exactModule(p.runtime)))return reject(E_FAIL);
        p.prepared=true;note(14,"ngx_start_succeeded");return S_OK;
    }catch(...){return reject(E_FAIL);}
}
HRESULT NgxFrameSession::frameDelta(uint32_t frame,float ms) noexcept {
    auto& p=*impl_;
    if(!p.owns()||p.call.busy()||!p.prepared||p.failed||!std::isfinite(ms)||ms<=0||ms>10000||
       (p.submitted&&frame<=p.last))return E_INVALIDARG;
    p.deltaFrame=frame;p.delta=ms;p.deltaReady=true;return S_OK;
}
bool NgxFrameSession::preparedSettings(sl::DLSSOptimalSettings& s) const noexcept {
    const auto& p=*impl_;if(!p.owns()||p.call.busy()||!p.prepared||p.failed)return false;s=p.optimal;return true;
}
bool NgxFrameSession::nativeResolutionMode() const noexcept {return impl_->options.mode==QualityMode::dlaa;}
bool NgxFrameSession::historyResetRequired() const noexcept {return impl_->reset;}
void NgxFrameSession::invalidateHistory() noexcept {
    auto& p=*impl_;if(p.owns()){p.call.invalidate();p.reset=true;p.deltaReady=false;}
}
bool NgxFrameSession::currentEvaluatedFrame(uint32_t index) const noexcept {
    const auto& p=*impl_;return p.owns()&&!p.call.busy()&&p.prepared&&!p.failed&&!p.reset&&p.submitted&&p.last==index;
}
Reply NgxFrameSession::render(const Frame& f,const FrameHooks& h) {
    auto& p=*impl_;
    if(!p.owns())return failure("NGX owner/fallback");
    NgxCallGate::Scope operation(p.call);
    if(!operation)return failure("NGX reentrant evaluation"); // no nested fallback callback
    if(!h.native){invalidateHistory();return failure("NGX owner/fallback");}
    auto note=[&](unsigned id,const char* label,HRESULT value=S_OK) noexcept {if(p.options.privateTrialStatus)evalTrace.event(L".ngx-eval.log",id,label,value);};
    auto reject=[&](Reply r){note(0,"ngx_frame_rejected",static_cast<HRESULT>(r.outcome));invalidateHistory();h.native(h.user);return r;};
    if(!p.prepared||p.failed)return reject({Outcome::disabled});
    Config cfg{p.options.width,p.options.height,false,true,p.options.mode,false};
    const UINT rw=p.optimal.optimalRenderWidth,rh=p.optimal.optimalRenderHeight;
    const auto valid=validate(cfg,f,p.optimal);
    if(valid.outcome!=Outcome::ready){note(1,"ngx_common_contract_rejected",static_cast<HRESULT>(valid.outcome));return reject(valid);}
    const auto& k=f.constants;
    if(!h.save||!h.restore||!h.publish||!same(static_cast<ID3D11DeviceContext*>(f.context),p.context.Get())||
       !p.deltaReady||p.deltaFrame!=f.index||(p.submitted&&f.index<=p.last)||
       !f.colorHDR||!f.autoExposure||f.exposure.native||
       !flag(k.depthInverted,p.options.depthInverted)||!flag(k.motionVectorsJittered,p.options.motionJittered)||
       !flag(k.motionVectorsDilated,p.options.motionDilated)||!flag(k.cameraMotionIncluded,true)||
       !flag(k.motionVectors3D,false)||!flag(k.orthographicProjection,false)||
       (p.reset&&!flag(k.reset,true))||std::abs(k.jitterOffset.x)>.5f||std::abs(k.jitterOffset.y)>.5f)
        return reject({Outcome::missing_evidence});
    // Explicit trusted FrameSession host supplies valid COM pointers; confirm
    // descriptors and canonical resource/device identity before evaluation.
    ID3D11Texture2D* textures[]{static_cast<ID3D11Texture2D*>(f.color.native),static_cast<ID3D11Texture2D*>(f.output.native),
        static_cast<ID3D11Texture2D*>(f.depth.native),static_cast<ID3D11Texture2D*>(f.motion.native)};
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT,
        DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
    for(unsigned i=0;i<4;++i){
        ComPtr<ID3D11Device> owner;textures[i]->GetDevice(owner.GetAddressOf());
        D3D11_TEXTURE2D_DESC d{};textures[i]->GetDesc(&d);
        const UINT w=i==1?cfg.width:rw,height=i==1?cfg.height:rh;
        if(!same(owner.Get(),p.device.Get())||d.Format!=formats[i]||d.Width!=w||d.Height!=height||
           d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||
           d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags||
           !(d.BindFlags&D3D11_BIND_SHADER_RESOURCE)||(i==1&&!(d.BindFlags&D3D11_BIND_UNORDERED_ACCESS)))
            return reject({Outcome::invalid_resources});
        for(unsigned j=0;j<i;++j)if(same(textures[i],textures[j]))return reject({Outcome::invalid_resources});
    }
    // Common constants normalize UV displacement, NGX uses render pixels.
    const float sx=k.mvecScale.x*rw,sy=k.mvecScale.y*rh;
    if(!std::isfinite(sx)||!std::isfinite(sy)||sx==0||sy==0)return reject({Outcome::invalid_constants});
    // Apply the same SDK exclusion at evaluation as at startup. A late
    // common or DLSS plugin load is also a conflict; no SDK work on refusal.
    if(GetModuleHandleW(L"nvngx_dlss.dll")!=p.module||streamlineLoaded()){
        p.failed=true;return reject(failure("NGX module identity or SDK conflict"));
    }
    NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
    eval.Feature.pInColor=textures[0];eval.Feature.pInOutput=textures[1];
    eval.pInDepth=textures[2];eval.pInMotionVectors=textures[3];
    eval.InRenderSubrectDimensions.Width=rw;eval.InRenderSubrectDimensions.Height=rh;
    eval.InJitterOffsetX=k.jitterOffset.x;eval.InJitterOffsetY=k.jitterOffset.y;
    // Independently protect the SDK history against a skipped frame even
    // when an external controlled host forgot to request reset.
    const bool discontinuity=p.submitted&&f.index-p.last>1;
    eval.InMVScaleX=sx;eval.InMVScaleY=sy;eval.InReset=(flag(k.reset,true)||discontinuity)?1:0;
    // validate() already requires a finite positive non-sentinel scalar.
    // Auto-exposure does not make an engine pre-exposure factor optional.
    eval.InPreExposure=f.preExposure;eval.InExposureScale=1.f;eval.InFrameTimeDeltaInMsec=p.delta;
    p.deltaReady=false;
    if(p.call.cancelled())return reject(failure("NGX cancelled before save"));
    if(!h.save(h.user))return reject(failure("NGX save"));
    // A successful save always has its matching restore, even if the
    // owner invalidated the history from inside that callback.
    if(p.call.cancelled()){h.restore(h.user);return reject(failure("NGX cancelled before evaluation"));}
    p.submitted=true;p.last=f.index;
    if(p.options.privateTrialStatus&&!p.contractEvalNoted){
        p.contractEvalNoted=true;
        char label[192]{};
        std::snprintf(label,sizeof(label),"ngx_eval_request rw=%u rh=%u exposure_texture=%u pre_exposure_unit=%u exposure_scale_unit=%u reset=%u",
            eval.InRenderSubrectDimensions.Width,eval.InRenderSubrectDimensions.Height,unsigned(eval.pInExposureTexture!=nullptr),
            unsigned(eval.InPreExposure==1.f),unsigned(eval.InExposureScale==1.f),unsigned(eval.InReset!=0));
        contractTrace.event(L".ngx-contract.log",2,label);
    }
    note(2,"ngx_evaluate_enter");
    const auto result=NGX_D3D11_EVALUATE_DLSS_EXT(p.context.Get(),p.feature,p.params,&eval);
    h.restore(h.user);
    if(!ok(result)){
        note(3,"ngx_evaluate_failed",static_cast<HRESULT>(result));p.failed=true;return reject(failure("NGX evaluation or publication"));
    }
    note(4,"ngx_evaluate_succeeded",static_cast<HRESULT>(result));
    const auto deviceStatus=p.device->GetDeviceRemovedReason();
    if(FAILED(deviceStatus)){
        note(5,"ngx_device_lost",deviceStatus);p.failed=true;return reject(failure("NGX evaluation or publication"));
    }
    if(p.call.cancelled())return reject(failure("NGX cancelled after evaluation"));
    if(!h.publish(h.user)){
        note(6,"ngx_output_handoff_failed",E_FAIL);p.failed=true;return reject(failure("NGX evaluation or publication"));
    }
    note(7,"ngx_output_handoff_succeeded");
    // A successful publication callback may already have submitted a copy.
    // Never replay it; withhold temporal history if invalidated in that call.
    p.reset=p.call.cancelled();return {Outcome::rendered};
}
HRESULT NgxFrameSession::stop(bool quiet) noexcept {
    auto& p=*impl_;
    if(!p.leased)return S_FALSE;
    if(!p.owns()||!quiet)return E_INVALIDARG;
    NgxCallGate::Scope operation(p.call);if(!operation)return E_UNEXPECTED;
    p.prepared=false;p.failed=true;
    if(p.feature){if(!ok(NVSDK_NGX_D3D11_ReleaseFeature(p.feature)))return E_FAIL;p.feature=nullptr;}
    if(p.params){if(!ok(NVSDK_NGX_D3D11_DestroyParameters(p.params)))return E_FAIL;p.params=nullptr;}
    if(p.capabilities){if(!ok(NVSDK_NGX_D3D11_DestroyParameters(p.capabilities)))return E_FAIL;p.capabilities=nullptr;}
    if(p.initialized){if(!ok(NVSDK_NGX_D3D11_Shutdown1(p.device.Get())))return E_FAIL;p.initialized=false;}
    p.context.Reset();p.device.Reset();p.pinned.close();p.leased=false;p.owner=0;p.module=nullptr;
    p.reset=true;p.submitted=false;p.deltaReady=false;p.failed=false;p.last=0;
    occupied=false;return S_OK;
}
}
#endif
