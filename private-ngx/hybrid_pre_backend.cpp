// Private experimental Pre-SR backend. Compiled only by explicit local
// target; never selected by createBackend() or the live menu. Reuses T24
// Reserved18 recipe, not an official NR ABI or temporal-quality guarantee.
#include "../direct-dlaa/hybrid_transport.hpp"
#include "../src/streamline_loader.hpp"
#include <nvsdk_ngx_helpers.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <cstdio>
#include <cwchar>
#include <new>

namespace fc4direct {
namespace {
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
constexpr char nrHash[]="2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f";
static_assert(NVSDK_NGX_Feature_Reserved18==18,"Pinned SDK Reserved18 changed");
bool ok(NVSDK_NGX_Result r) noexcept {return r==NVSDK_NGX_Result_Success;}
bool ordinaryDirectory(const fs::path& p) {
    if(!p.is_absolute()||p.root_name().native().size()!=2||p.root_name().native()[1]!=L':'||
       p!=p.lexically_normal())return false;
    for(fs::path cur=p;;cur=cur.parent_path()) {
        auto flags=GetFileAttributesW(cur.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES||!(flags&FILE_ATTRIBUTE_DIRECTORY)||
           (flags&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        if(cur==cur.root_path())break;
        if(cur.parent_path()==cur||cur.parent_path().empty())return false;
    }
    return true;
}
bool guid(std::wstring_view v,std::string& out) {
    if(v.size()!=36)return false;
    for(size_t i=0;i<v.size();++i) {
        wchar_t c=v[i];
        if(i==8||i==13||i==18||i==23){if(c!=L'-')return false;}
        else if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F')))return false;
        out.push_back(static_cast<char>(c));
    }
    return out!="00000000-0000-0000-0000-000000000000";
}

std::wstring env(const wchar_t* name) {
    wchar_t buf[1024]{};const DWORD n=GetEnvironmentVariableW(name,buf,1024);
    return n&&n<1024?std::wstring(buf,n):std::wstring{};
}
bool pinnedModule(const wchar_t* name,const fs::path& expected,bool required) {
    HMODULE h=GetModuleHandleW(name);if(!h)return !required;
    std::vector<wchar_t> path(32768);
    const auto n=GetModuleFileNameW(h,path.data(),static_cast<DWORD>(path.size()));
    std::error_code ec;return n&&n<path.size()&&fs::equivalent(expected,path.data(),ec)&&!ec;
}
bool featureSupport(IDXGIAdapter* a,NVSDK_NGX_FeatureDiscoveryInfo& info,NVSDK_NGX_Feature feature) {
    info.FeatureID=feature;NVSDK_NGX_FeatureRequirement req{};
    req.FeatureSupported=NVSDK_NGX_FeatureSupportResult_NotImplemented;
    return ok(NVSDK_NGX_D3D12_GetFeatureRequirements(a,&info,&req))&&
        req.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported;
}
void transition(ID3D12GraphicsCommandList* l,ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) noexcept {
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource=r;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore=before;b.Transition.StateAfter=after;l->ResourceBarrier(1,&b);
}
bool privateTexture(ID3D12Device* d,DXGI_FORMAT f,UINT w,UINT h,ComPtr<ID3D12Resource>& out) {
    D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};support.Format=f;
    if(FAILED(d->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)))||
       !(support.Support1&D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW)||
       !(support.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))return false;
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=w;desc.Height=h;
    desc.DepthOrArraySize=1;desc.MipLevels=1;desc.Format=f;desc.SampleDesc.Count=1;
    desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(out.GetAddressOf())));
}
void probeRegions(NVSDK_NGX_Parameter* p,UINT width=nrWidth,UINT height=nrHeight) {
    // All four independently declared regions are full-size in this fixture.
    // Literal keys observed in pinned community ModelParameters.h.
    for(const char* k:{"DLSSNR.ColorSubrectBaseX","DLSSNR.ColorSubrectBaseY",
        "DLSSNR.OutputSubrectBaseX","DLSSNR.OutputSubrectBaseY",
        "DLSSNR.DepthSubrectBaseX","DLSSNR.DepthSubrectBaseY",
        "DLSSNR.MVecSubrectBaseX","DLSSNR.MVecSubrectBaseY"})
        NVSDK_NGX_Parameter_SetUI(p,k,0u);
    for(const char* k:{"DLSSNR.ColorSubrectWidth","DLSSNR.OutputSubrectWidth",
        "DLSSNR.DepthSubrectWidth","DLSSNR.MVecSubrectWidth"})NVSDK_NGX_Parameter_SetUI(p,k,width);
    for(const char* k:{"DLSSNR.ColorSubrectHeight","DLSSNR.OutputSubrectHeight",
        "DLSSNR.DepthSubrectHeight","DLSSNR.MVecSubrectHeight"})NVSDK_NGX_Parameter_SetUI(p,k,height);
}

struct NrMotionExpand12 {
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    bool open(ID3D12Device* d,ID3D12Resource* packed,ID3D12Resource* target) {
        if(!d||!packed||!target)return false;
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        for(UINT i=0;i<2;++i) {
            ranges[i].NumDescriptors=1;ranges[i].OffsetInDescriptorsFromTableStart=i;
        }
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable.NumDescriptorRanges=2;param.DescriptorTable.pDescriptorRanges=ranges;
        param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=1;desc.pParameters=&param;
        ComPtr<ID3DBlob> signature,errors,shader;
        auto hr=D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,
            signature.GetAddressOf(),errors.GetAddressOf());
        if(FAILED(hr)||!signature){std::printf("nr_motion_root_serialize hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        hr=d->CreateRootSignature(1,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(root.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_root_create hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        static constexpr char source[]=R"hlsl(
Texture2D<float2> packedMotion : register(t0);
RWTexture2D<float2> nativeMotion : register(u0);
[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w,h; nativeMotion.GetDimensions(w,h);
    if(tid.x<w && tid.y<h)nativeMotion[tid.xy]=packedMotion.Load(int3(tid.xy,0));
}
)hlsl";
        hr=D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,shader.GetAddressOf(),nullptr);
        if(FAILED(hr)||!shader){std::printf("nr_motion_shader_compile hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};pso.pRootSignature=root.Get();
        pso.CS={shader->GetBufferPointer(),shader->GetBufferSize()};pso.NodeMask=1;
        hr=d->CreateComputePipelineState(&pso,IID_PPV_ARGS(pipeline.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_pso hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors=2;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;hd.NodeMask=1;
        hr=d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(heap.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_heap hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=DXGI_FORMAT_R16G16_FLOAT;
        sv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;sv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sv.Texture2D.MipLevels=1;
        d->CreateShaderResourceView(packed,&sv,cpu);
        cpu.ptr+=d->GetDescriptorHandleIncrementSize(hd.Type);
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=DXGI_FORMAT_R32G32_FLOAT;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        d->CreateUnorderedAccessView(target,nullptr,&uv,cpu);
        return true;
    }
    bool record(ID3D12GraphicsCommandList* list,ID3D12Resource* target,UINT w,UINT h) noexcept {
        if(!list||!target||!heap||!root||!pipeline)return false;
        transition(list,target,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};
        list->SetDescriptorHeaps(1,heaps);list->SetComputeRootSignature(root.Get());
        list->SetPipelineState(pipeline.Get());
        list->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        list->Dispatch((w+7)/8,(h+7)/8,1);
        transition(list,target,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        return true;
    }
};

class HybridPreBackend final:public Backend {
public:
    explicit HybridPreBackend(bool ldr) noexcept:ldr_(ldr){}
    // Process-lifetime owner. Never switch to the native backend or re-init
    // another NGX session after uncertain create/evaluate/retirement.
    HRESULT prepare(ID3D11DeviceContext* c,UINT w,UINT h,UINT ow,UINT oh) noexcept override {
        if(broken_||!c||w<64||h<36||ow<=w||oh<=h)return E_INVALIDARG;
        if(ready_)return w==w_&&h==h_&&ow==ow_&&oh==oh_&&fc4nr::sameObject(c,context_.Get())?S_OK:stop(E_FAIL);
        try {
            if(attempted_)return stop(E_FAIL);
            attempted_=true;context_=c;w_=w;h_=h;ow_=ow;oh_=oh;
            transport_=HybridTransport::create();if(!transport_)return stop(E_OUTOFMEMORY);
            auto hr=transport_->open(c,w,h,ow,oh);if(FAILED(hr))return stop(hr);
            if(!init(c))return stop(E_FAIL);
            hr=transport_->setup(&createNR,this);if(FAILED(hr))return stop(hr);
            hr=transport_->setup(&createSR,this);if(FAILED(hr))return stop(hr);
            if(!modules(true))return stop(E_FAIL);
            ready_=true;return S_OK;
        }catch(...){return stop(E_FAIL);}
    }
    HRESULT evaluate(ID3D11DeviceContext* c,const BackendInputs& in) noexcept override {
        if(!ready_||broken_||!transport_||!fc4nr::sameObject(c,context_.Get()))return E_FAIL;
        try {
            if(!modules(true))return stop(E_FAIL);
            // Input metadata has a synchronous lifetime through run().
            current_=&in;
            const auto hr=transport_->run(c,in,&recordFrame,this);
            current_=nullptr;
            if(FAILED(hr)||!modules(true))return stop(FAILED(hr)?hr:E_FAIL);
            first_=false;return S_OK;
        }catch(...){current_=nullptr;return stop(E_FAIL);}
    }
    void release(ID3D11DeviceContext* c) noexcept override {
        // No teardown while GPU retirement is unproven or vendor state
        // has failed. Process lifetime quarantine, not a retry mechanism.
        if(broken_||!ready_||!transport_||!transport_->retired()||!fc4nr::sameObject(c,context_.Get())){stop(E_FAIL);return;}
        ready_=false;broken_=true;
        if(!ok(NVSDK_NGX_D3D12_ReleaseFeature(sr_)))return;
        sr_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_ReleaseFeature(nr_)))return;
        nr_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_DestroyParameters(srMap_)))return;
        srMap_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_DestroyParameters(nrMap_)))return;
        nrMap_=nullptr;
        // No session shutdown/recreate in this first fixed-extent candidate.
    }
private:
    HRESULT stop(HRESULT hr) noexcept {ready_=false;broken_=true;return hr;}
    bool modules(bool required) {
        return !GetModuleHandleW(L"sl.interposer.dll")&&pinnedModule(L"nvngx_dlss.dll",srPath_,required)&&
            pinnedModule(L"nvngx_dlssnr.dll",nrPath_,required);
    }
    bool init(ID3D11DeviceContext* c) {
        // Dedicated exact runtime pair, independent of SDK's ordinary lib dir.
        const fs::path runtime=env(L"FC4_ENHANCED_NGX_HYBRID_RUNTIME"),data=env(L"FC4_ENHANCED_NGX_DATA");
        if(!ordinaryDirectory(runtime)||!ordinaryDirectory(data)||fs::equivalent(runtime,data)||
           !guid(env(L"FC4_ENHANCED_NGX_PROJECT_GUID"),project_))return false;
        unsigned entries=0;for(const auto& entry:fs::directory_iterator(runtime)){
            const auto name=entry.path().filename().native();
            if(++entries>2||(name!=L"nvngx_dlss.dll"&&name!=L"nvngx_dlssnr.dll")||
               (GetFileAttributesW(entry.path().c_str())&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        }
        srPath_=runtime/L"nvngx_dlss.dll";nrPath_=runtime/L"nvngx_dlssnr.dll";
        if(entries!=2||srPin_.open(srPath_.c_str(),srHash)!=S_OK||nrPin_.open(nrPath_.c_str(),nrHash)!=S_OK||
           GetModuleHandleW(L"nvngx_dlss.dll")||GetModuleHandleW(L"nvngx_dlssnr.dll")||GetModuleHandleW(L"sl.interposer.dll"))return false;
        ComPtr<ID3D11Device> d11;ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC ad{};
        c->GetDevice(d11.GetAddressOf());
        if(!d11||FAILED(d11.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||
           FAILED(adapter->GetDesc(&ad))||ad.VendorId!=0x10de)return false;
        directory_=runtime.wstring();data_=data.wstring();paths_[0]=directory_.c_str();
        common_.PathListInfo.Path=paths_;common_.PathListInfo.Length=1;
        common_.LoggingInfo.MinimumLoggingLevel=NVSDK_NGX_LOGGING_LEVEL_ON;
        NVSDK_NGX_FeatureDiscoveryInfo info{};
        info.SDKVersion=NVSDK_NGX_Version_API;info.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
        info.Identifier.v.ProjectDesc.ProjectId=project_.c_str();info.Identifier.v.ProjectDesc.EngineType=NVSDK_NGX_ENGINE_TYPE_CUSTOM;
        info.Identifier.v.ProjectDesc.EngineVersion="FC4Enhanced-HybridPre";info.ApplicationDataPath=data_.c_str();info.FeatureInfo=&common_;
        if(!featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_SuperSampling)||!modules(false)||
           !featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_Reserved18)||!modules(false))return false;
        auto* d12=transport_->device12();if(!d12)return false;
        if(!ok(NVSDK_NGX_D3D12_Init_with_ProjectID(project_.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-HybridPre",data_.c_str(),d12,&common_))||!modules(true))return false;
        if(!ok(NVSDK_NGX_D3D12_GetCapabilityParameters(&nrMap_))||!nrMap_)return false;
        int srAvailable=0;
        if(!ok(NVSDK_NGX_Parameter_GetI(nrMap_,NVSDK_NGX_Parameter_SuperSampling_Available,&srAvailable))||srAvailable!=1)return false;
        // First candidate deliberately limited to exact optimal Quality
        // geometry; no DLAA/Balanced/Performance change to existing backend.
        UINT rw=0,rh=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
        if(!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(nrMap_,ow_,oh_,NVSDK_NGX_PerfQuality_Value_MaxQuality,
            &rw,&rh,&maxw,&maxh,&minw,&minh,&sharp))||rw!=w_||rh!=h_||w_<minw||h_<minh||w_>maxw||h_>maxh)return false;
        return privateTexture(d12,DXGI_FORMAT_R32G32_FLOAT,w_,h_,motion_)&&
            privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,w_,h_,nrOutput_);
    }
    static HRESULT createNR(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.modules(true)||!b.expansion_.open(b.transport_->device12(),r.motion,b.motion_.Get()))return E_FAIL;
            auto* p=b.nrMap_;
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",b.w_);NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",b.h_);
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_CreationNodeMask,1u);
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_VisibilityNodeMask,1u);
            return ok(NVSDK_NGX_D3D12_CreateFeature(list,NVSDK_NGX_Feature_Reserved18,p,&b.nr_))&&b.nr_&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    static HRESULT createSR(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources&) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.modules(true)||!ok(NVSDK_NGX_D3D12_AllocateParameters(&b.srMap_))||!b.srMap_||b.srMap_==b.nrMap_)return E_FAIL;
            NVSDK_NGX_DLSS_Create_Params create{};
            create.Feature.InWidth=b.w_;create.Feature.InHeight=b.h_;
            create.Feature.InTargetWidth=b.ow_;create.Feature.InTargetHeight=b.oh_;
            create.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_MaxQuality;
            create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
            if(!b.ldr_)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            NVSDK_NGX_Parameter_SetUI(b.srMap_,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,NVSDK_NGX_DLSS_Hint_Render_Preset_M);
            return ok(NGX_D3D12_CREATE_DLSS_EXT(list,1,1,&b.sr_,b.srMap_,&create))&&b.sr_&&b.sr_!=b.nr_&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    static HRESULT recordFrame(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.current_||!b.nr_||!b.sr_||!b.modules(true))return E_FAIL;
            const auto& in=*b.current_;
            if(!b.expansion_.record(list,b.motion_.Get(),b.w_,b.h_))return E_FAIL;
            transition(list,b.nrOutput_.Get(),D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            auto* p=b.nrMap_;
            NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Color",r.color);
            NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Depth",r.depth);
            NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.MVec",b.motion_.Get());
            NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Output",b.nrOutput_.Get());
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.DepthInverted",1u);
            // NR jitter/history ABI not established. Keep reset-only NR;
            // the SR stage below receives the real temporal metadata.
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Reset",1u);
            NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleX",in.mvScaleX);
            NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleY",in.mvScaleY);
            probeRegions(p,b.w_,b.h_);
            if(!ok(NVSDK_NGX_D3D12_EvaluateFeature(list,b.nr_,p,nullptr))||!b.modules(true))return E_FAIL;
            transition(list,b.nrOutput_.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            NVSDK_NGX_D3D12_DLSS_Eval_Params eval{};
            eval.Feature.pInColor=b.nrOutput_.Get();eval.Feature.pInOutput=r.output;
            eval.pInDepth=r.depth;eval.pInMotionVectors=r.motion;
            eval.InRenderSubrectDimensions.Width=in.width;eval.InRenderSubrectDimensions.Height=in.height;
            eval.InJitterOffsetX=in.jitterX;eval.InJitterOffsetY=in.jitterY;
            eval.InMVScaleX=in.mvScaleX;eval.InMVScaleY=in.mvScaleY;
            eval.InReset=b.first_||in.reset?1:0;eval.InPreExposure=eval.InExposureScale=1.f;
            eval.InFrameTimeDeltaInMsec=in.frameTimeMs;
            return ok(NGX_D3D12_EVALUATE_DLSS_EXT(list,b.sr_,b.srMap_,&eval))&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    HybridTransport* transport_{};ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID3D12Resource> motion_,nrOutput_;NrMotionExpand12 expansion_;
    fc4::VerifiedFile srPin_,nrPin_;fs::path srPath_,nrPath_;std::wstring directory_,data_;
    std::string project_;const wchar_t* paths_[1]{};NVSDK_NGX_FeatureCommonInfo common_{};
    NVSDK_NGX_Parameter* nrMap_{},*srMap_{};NVSDK_NGX_Handle* nr_{},*sr_{};
    const BackendInputs* current_{};UINT w_{},h_{},ow_{},oh_{};
    bool ldr_{},attempted_{},ready_{},broken_{},first_{true};
};
}
// Not used by the active proxy or menu. Ownership is process lifetime,
// same convention as createBackend in the established direct route.
Backend* createHybridPreBackend(bool ldr) noexcept {return new(std::nothrow) HybridPreBackend(ldr);}
}
