#include "streamline_runtime_api.hpp"
#include "streamline_loader.hpp"
#include "d3d11_frame.hpp"
#include "startup_thread_owner.hpp"
#include "../native-runtime/native_hooks.hpp"
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <cstring>
#include <atomic>
#include <memory>
#include <new>
#include <string>
using Microsoft::WRL::ComPtr;
struct FC4SlHandle {
    std::array<fc4::VerifiedFile,5> plugins;
    bool reflexRequested{};
    fc4::RuntimeLibrary lib;
    std::wstring directory;
    std::string project,engineVersion;
    const wchar_t* paths[1]{};
    std::unique_ptr<fc4::Session> session;
    ComPtr<ID3D11Device> device;
    std::unique_ptr<fc4::D3DFrameExecutor> executor;
    UINT width{},height{};
    bool preparedNativeAutoExposure{};
    UINT managedFrameHighWater{};
    LUID luid{};
    fc4::StartupThreadOwner threadOwner;
    bool presentationAttempted{};
    ComPtr<IDXGISwapChain> presentationIdentity; // keep exact upgraded interface alive through shutdown
    // Kept at a stable address until the native hook has detached.
    struct ManagedDlaa {
        FC4SlNativeDlaaBinding binding{};
        FC4NativeDlaaCallbacks callbacks{};
        FC4SlNativeDlaaInstaller installer{};
        ComPtr<ID3D11Texture2D> output;
        ComPtr<ID3D11ShaderResourceView> reconstructed;
    };
    std::unique_ptr<ManagedDlaa> managedDlaa;
    sl::Result last{sl::Result::eOk};
};
namespace {
std::atomic<bool> occupied{false};
bool owner(FC4SlHandle* h) noexcept {return h&&h->threadOwner.owns(GetCurrentThreadId());}
void copySize(FC4SlRenderSize& out,const sl::DLSSOptimalSettings& s) noexcept {
    out={s.optimalRenderWidth,s.optimalRenderHeight,s.renderWidthMin,s.renderHeightMin,s.renderWidthMax,s.renderHeightMax};
}
// Inspect the actual backbuffer without retaining a COM reference.
HRESULT presentationExtent(IDXGISwapChain* chain,ID3D11Device* device,UINT& w,UINT& h) noexcept {
    w=0;h=0;
    if(!chain||!device)return E_INVALIDARG;
    ComPtr<ID3D11Device> d;ComPtr<IUnknown> actual,expected;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(d.GetAddressOf())))||FAILED(d.As(&actual))||
       FAILED(device->QueryInterface(IID_PPV_ARGS(expected.GetAddressOf())))||actual.Get()!=expected.Get())return E_INVALIDARG;
    ComPtr<ID3D11Texture2D> buffer;
    auto hr=chain->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()));if(FAILED(hr))return hr;
    D3D11_TEXTURE2D_DESC desc{};buffer->GetDesc(&desc);
    if(!desc.Width||!desc.Height||desc.SampleDesc.Count!=1)return E_INVALIDARG;
    w=desc.Width;h=desc.Height;return S_OK;
}
HRESULT result(FC4SlHandle* h,fc4::Reply r) noexcept {
    h->last=r.result;return r.outcome==fc4::Outcome::ready?S_OK:E_FAIL;
}
}
static HRESULT openRuntime(const wchar_t* directory,FC4SlHandle** out,bool reflex) noexcept {
    if(!directory||!out||*out)return E_INVALIDARG;
    bool no=false;if(!occupied.compare_exchange_strong(no,true))return HRESULT_FROM_WIN32(ERROR_BUSY);
    try{
        auto h=std::make_unique<FC4SlHandle>();
        h->directory=directory;h->reflexRequested=reflex;
        const auto& d=h->directory;
        if(d.size()<3||d[1]!=L':'||d[2]!=L'\\'){occupied=false;return E_INVALIDARG;}
        if(h->directory.back()!=L'\\')h->directory+=L'\\';
        constexpr const wchar_t* names[]{L"sl.common.dll",L"sl.dlss.dll",L"nvngx_dlss.dll"};
        constexpr const char* hashes[]{
          "38eea3b4209afc455636ea372b5933d65fcc13becec6c84d101dcfc4d8648f75",
          "18871eea87c90345da97d8109faa81ea7d5840e8d99b51b55b0e46cfa177f84e",
          "d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e"};
        for(unsigned i=0;i<3;++i){
            const auto path=h->directory+names[i];
            auto hr=h->plugins[i].open(path.c_str(),hashes[i]);
            if(FAILED(hr)){h.reset();occupied=false;return hr;}
        }
        if(reflex){
            auto hr=h->plugins[3].open((h->directory+L"sl.reflex.dll").c_str(),"443577e869352436ff7ec8f4d9c90418d3e95368436ce219261e0f4f07a38122");
            if(FAILED(hr)){h.reset();occupied=false;return hr;}
            hr=h->plugins[4].open((h->directory+L"sl.pcl.dll").c_str(),"5698c38e722318681f215c9fe68e45b9bedd51378acc699d8eee26e961e57770");
            if(FAILED(hr)){h.reset();occupied=false;return hr;}
        }
        const auto path=h->directory+L"sl.interposer.dll";
        auto hr=h->lib.load(path.c_str(),"b1d7395aebd7b9722841d64dcf7433680020b6a8e421f851c16d5ba0c2182edf");
        if(FAILED(hr)){h.reset();occupied=false;return hr;}
        if(!h->threadOwner.initialize(GetCurrentThreadId())){h.reset();occupied=false;return E_FAIL;}
        *out=h.release();return S_OK;
    }catch(...){occupied=false;return E_OUTOFMEMORY;}
}
extern "C" HRESULT WINAPI FC4SlOpen(const wchar_t* directory,FC4SlHandle** out) noexcept {return openRuntime(directory,out,false);}
extern "C" HRESULT WINAPI FC4SlOpenWithReflex(const wchar_t* directory,FC4SlHandle** out) noexcept {return openRuntime(directory,out,true);}
extern "C" HRESULT WINAPI FC4SlStart(FC4SlHandle* h,UINT w,UINT height,BOOL m,UINT appId,const char* projectId,BOOL beforeGraphics) noexcept {
    return FC4SlStartMode(h,w,height,0,m,appId,projectId,beforeGraphics);
}
static HRESULT startIdentity(FC4SlHandle* h,UINT w,UINT height,UINT mode,BOOL m,UINT appId,const char* projectId,const char* version,BOOL beforeGraphics,bool deferred=false) noexcept {
    if(!owner(h)||h->session||(!deferred&&(!w||!height))||(deferred&&(w||height))||!beforeGraphics||
       !fc4::validMode(static_cast<fc4::QualityMode>(mode)))return E_INVALIDARG;
    try{
        h->width=w;h->height=height;
        h->project=projectId?projectId:"";h->engineVersion=version?version:"";h->paths[0]=h->directory.c_str();
        h->session=std::make_unique<fc4::Session>(h->lib.api(),fc4::Config{w,height,m!=FALSE,true,static_cast<fc4::QualityMode>(mode),h->reflexRequested});
        return result(h,h->session->start(h->paths,1,appId,h->project.empty()?nullptr:h->project.c_str(),true,
            h->engineVersion.empty()?nullptr:h->engineVersion.c_str()));
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlStartMode(FC4SlHandle* h,UINT w,UINT height,UINT mode,BOOL m,UINT appId,const char* projectId,BOOL beforeGraphics) noexcept {
    if(!appId||projectId)return E_INVALIDARG;
    return startIdentity(h,w,height,mode,m,appId,nullptr,nullptr,beforeGraphics);
}
extern "C" HRESULT WINAPI FC4SlStartProject(FC4SlHandle* h,UINT w,UINT height,UINT mode,BOOL m,const char* projectId,const char* version,BOOL beforeGraphics) noexcept {
    if(!projectId||!*projectId||!version||!*version)return E_INVALIDARG;
    return startIdentity(h,w,height,mode,m,0,projectId,version,beforeGraphics);
}
extern "C" HRESULT WINAPI FC4SlStartProjectDeferred(FC4SlHandle* h,UINT mode,BOOL m,const char* projectId,const char* version,BOOL beforeGraphics) noexcept {
    if(!projectId||!*projectId||!version||!*version)return E_INVALIDARG;
    return startIdentity(h,0,0,mode,m,0,projectId,version,beforeGraphics,true);
}
extern "C" HRESULT WINAPI FC4SlBindDevice(FC4SlHandle* h,ID3D11Device* device) noexcept {
    if(!owner(h)||!h->session||!device||h->session->phase()!=fc4::Phase::initialized)return E_INVALIDARG;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;
    HRESULT hr=device->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()));if(FAILED(hr))return hr;
    hr=dx->GetAdapter(adapter.GetAddressOf());if(FAILED(hr))return hr;
    DXGI_ADAPTER_DESC desc{};hr=adapter->GetDesc(&desc);if(FAILED(hr))return hr;
    h->device=device;h->luid=desc.AdapterLuid;
    sl::AdapterInfo info{};info.deviceLUID=reinterpret_cast<uint8_t*>(&h->luid);info.deviceLUIDSizeInBytes=sizeof(LUID);
    try{return result(h,h->session->bindDevice(device,info));}catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlQueryOptimal(FC4SlHandle* h,BOOL hdr,BOOL automatic,float exposure,FC4SlRenderSize* out) noexcept {
    if(!out)return E_POINTER;*out={};
    if(!owner(h)||!h->session)return E_INVALIDARG;
    try{sl::DLSSOptimalSettings s{};auto hr=result(h,h->session->queryOptimal(hdr!=FALSE,automatic!=FALSE,exposure,s));if(SUCCEEDED(hr))copySize(*out,s);return hr;}catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlBindPresentation(FC4SlHandle* h,IDXGISwapChain** chain,BOOL beforeFirstUse) noexcept {
    if(!owner(h)||!h->session||h->session->phase()!=fc4::Phase::device_bound||!chain||!*chain||!beforeFirstUse)return E_INVALIDARG;
    ComPtr<ID3D11Device> d;ComPtr<IUnknown> expected,actual;
    if(FAILED((*chain)->GetDevice(IID_PPV_ARGS(d.GetAddressOf())))||FAILED(d.As(&actual))||FAILED(h->device.As(&expected))||actual.Get()!=expected.Get())return E_INVALIDARG;
    // Read actual extent before changing the owning interface. A wrong size
    // is rejected without upgrade. A deferred session locks the first extent.
    UINT w=0,height=0;auto extent=presentationExtent(*chain,h->device.Get(),w,height);
    if(FAILED(extent))return extent;
    if(!h->width&&!h->height){
        const auto configured=h->session->setInitialOutput(w,height);
        if(configured.outcome!=fc4::Outcome::ready)return result(h,configured);
        h->width=w;h->height=height;
    }else if(w!=h->width||height!=h->height)return E_INVALIDARG;
    fc4::Presentation p{*chain,false};
    h->presentationAttempted=true;
    try{
        auto r=h->session->bindPresentation(p,true);
        *chain=static_cast<IDXGISwapChain*>(p.nativeInterface);
        if(r.outcome==fc4::Outcome::ready)h->presentationIdentity=*chain;
        return result(h,r);
    }catch(...){*chain=static_cast<IDXGISwapChain*>(p.nativeInterface);return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlTransferStartupOwner(FC4SlHandle* h,DWORD target,BOOL quiescent) noexcept {
    if(!owner(h)||!h->session||!target||!quiescent||h->executor||h->session->reflex().active())return E_INVALIDARG;
    const auto phase=h->session->phase();
    const bool prePresentation=phase==fc4::Phase::initialized||phase==fc4::Phase::device_bound;
    const bool postPresentation=phase==fc4::Phase::presentation_bound||phase==fc4::Phase::prepared;
    if((!prePresentation&&!postPresentation)||(postPresentation&&!h->presentationIdentity)||
       (prePresentation&&h->presentationAttempted))return E_INVALIDARG;
    // Only a live thread in this process. No arbitrary thread creation or
    // suspension; host must coordinate the handoff and lifetime itself.
    HANDLE thread=OpenThread(THREAD_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,target);
    if(!thread)return HRESULT_FROM_WIN32(GetLastError());
    const bool valid=GetProcessIdOfThread(thread)==GetCurrentProcessId()&&WaitForSingleObject(thread,0)==WAIT_TIMEOUT;
    CloseHandle(thread);
    if(!valid)return E_INVALIDARG;
    return h->threadOwner.transfer(GetCurrentThreadId(),target,true,true)?S_OK:E_INVALIDARG;
}
extern "C" HRESULT WINAPI FC4SlPrepare(FC4SlHandle* h,BOOL hdr,BOOL automatic,float exposure,FC4SlRenderSize* out) noexcept {
    if(!out)return E_POINTER;*out={};
    if(!owner(h)||!h->session||h->session->phase()!=fc4::Phase::presentation_bound)return E_INVALIDARG;
    UINT w=0,height=0;
    auto extent= presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(extent))return extent;
    if(w!=h->width||height!=h->height)return E_INVALIDARG;
    try{
        auto hr=result(h,h->session->prepare(hdr!=FALSE,automatic!=FALSE,exposure));if(FAILED(hr))return hr;
        sl::DLSSOptimalSettings s{};if(!h->session->preparedSettings(s))return E_FAIL;
        h->preparedNativeAutoExposure=hdr!=FALSE&&automatic!=FALSE&&exposure==1.f;
        copySize(*out,s);return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlBeginResize(FC4SlHandle* h,BOOL quiescent) noexcept {
    if(!owner(h)||!h->session||!h->presentationIdentity||!quiescent)return E_INVALIDARG;
    if(h->managedDlaa)return HRESULT_FROM_WIN32(ERROR_BUSY);
    try{
        if(h->executor&&!h->executor->cancelHandoff(*h->session))return E_FAIL;
        const auto hr=result(h,h->session->beginResize(true));
        if(hr!=S_OK)return hr;
        // SDK feature resources have been released, and the host attests
        // graphics quiescence. Do not keep the old 16 bytes/pixel input set
        // resident while the next resolution allocates another one.
        if(h->executor){
            const auto released=h->executor->releaseInputStorage(true);
            if(released!=S_OK)return released;
        }
        return S_OK;
    }catch(...){return E_FAIL;}
}
static HRESULT finishResize(FC4SlHandle* h,IDXGISwapChain* chain,const fc4::QualityMode* mode,BOOL hdr,BOOL automatic,float exposure,FC4SlRenderSize* out) noexcept {
    if(!out)return E_POINTER;*out={};
    if(!owner(h)||!h->session||h->session->phase()!=fc4::Phase::resize_pending||
       !chain||chain!=h->presentationIdentity.Get())return E_INVALIDARG;
    UINT w=0,height=0;
    auto extent=presentationExtent(chain,h->device.Get(),w,height);
    if(FAILED(extent))return extent;
    try{
        auto hr=result(h,mode?h->session->finishResizeMode(w,height,*mode,hdr!=FALSE,automatic!=FALSE,exposure):
            h->session->finishResize(w,height,hdr!=FALSE,automatic!=FALSE,exposure));
        if(FAILED(hr))return hr;
        sl::DLSSOptimalSettings settings{};
        if(!h->session->preparedSettings(settings))return E_FAIL;
        h->width=w;h->height=height;
        h->preparedNativeAutoExposure=hdr!=FALSE&&automatic!=FALSE&&exposure==1.f;
        copySize(*out,settings);return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlFinishResize(FC4SlHandle* h,IDXGISwapChain* chain,BOOL hdr,BOOL automatic,float exposure,FC4SlRenderSize* out) noexcept {
    return finishResize(h,chain,nullptr,hdr,automatic,exposure,out);
}
extern "C" HRESULT WINAPI FC4SlFinishResizeMode(FC4SlHandle* h,IDXGISwapChain* chain,UINT mode,BOOL hdr,BOOL automatic,float exposure,FC4SlRenderSize* out) noexcept {
    if(!out)return E_POINTER;*out={};
    auto m=static_cast<fc4::QualityMode>(mode);
    if(!fc4::validMode(m))return E_INVALIDARG;
    return finishResize(h,chain,&m,hdr,automatic,exposure,out);
}
extern "C" HRESULT WINAPI FC4SlCreateOutput(FC4SlHandle* h,ID3D11Texture2D** out) noexcept {
    if(!owner(h)||!h->session||h->session->phase()!=fc4::Phase::prepared)return E_INVALIDARG;
    return fc4::createDlssOutput(h->device.Get(),h->width,h->height,out);
}
extern "C" HRESULT WINAPI FC4SlCreateNormalizedMotion(FC4SlHandle* h,ID3D11Texture2D** out) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    sl::DLSSOptimalSettings size{};if(!h->session->preparedSettings(size))return E_INVALIDARG;
    return fc4::createNormalizedMotion(h->device.Get(),size.optimalRenderWidth,size.optimalRenderHeight,out);
}
extern "C" HRESULT WINAPI FC4SlNormalizeMotion(FC4SlHandle* h,ID3D11DeviceContext* ctx,ID3D11ShaderResourceView* source,
    ID3D11Texture2D* output,const FC4SlMotionDecode* decode) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(h->executor&&h->executor->handoffPending())return HRESULT_FROM_WIN32(ERROR_BUSY);
    auto reject=[&](HRESULT hr){h->session->invalidateHistory();return hr;};
    sl::DLSSOptimalSettings size{};
    if(!ctx||!source||!output||!decode||!h->session->preparedSettings(size))return reject(E_INVALIDARG);
    D3D11_TEXTURE2D_DESC d{};output->GetDesc(&d);
    if(d.Width!=size.optimalRenderWidth||d.Height!=size.optimalRenderHeight)return reject(E_INVALIDARG);
    try{
        if(!h->executor){
            auto e=std::make_unique<fc4::D3DFrameExecutor>();
            auto hr=e->initialize(ctx,h->device.Get());if(FAILED(hr))return reject(hr);h->executor=std::move(e);
        }
        if(!h->executor->matches(ctx))return reject(E_INVALIDARG);
        const fc4::MotionDecode c{decode->scaleX,decode->scaleY,decode->biasX,decode->biasY,
            decode->frame,decode->sourceFrame,decode->encodingVerified!=FALSE,decode->sameFrameVerified!=FALSE,
            decode->denseValid!=FALSE,decode->safeBoundary!=FALSE};
        auto hr=h->executor->normalizeMotion(source,output,c);
        return FAILED(hr)?reject(hr):hr;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlCreateProjectiveDepth(FC4SlHandle* h,ID3D11Texture2D** out) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    sl::DLSSOptimalSettings size{};if(!h->session->preparedSettings(size))return E_INVALIDARG;
    return fc4::createProjectiveDepth(h->device.Get(),size.optimalRenderWidth,size.optimalRenderHeight,out);
}
extern "C" HRESULT WINAPI FC4SlProjectDepth(FC4SlHandle* h,ID3D11DeviceContext* ctx,ID3D11ShaderResourceView* source,
    ID3D11Texture2D* output,const FC4SlDepthDecode* decode) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(h->executor&&h->executor->handoffPending())return HRESULT_FROM_WIN32(ERROR_BUSY);
    auto reject=[&](HRESULT hr){h->session->invalidateHistory();return hr;};
    sl::DLSSOptimalSettings size{};
    if(!ctx||!source||!output||!decode||!decode->projection||!h->session->preparedSettings(size))return reject(E_INVALIDARG);
    D3D11_TEXTURE2D_DESC d{};output->GetDesc(&d);
    if(d.Width!=size.optimalRenderWidth||d.Height!=size.optimalRenderHeight)return reject(E_INVALIDARG);
    try{
        if(!h->executor){
            auto e=std::make_unique<fc4::D3DFrameExecutor>();
            auto hr=e->initialize(ctx,h->device.Get());if(FAILED(hr))return reject(hr);h->executor=std::move(e);
        }
        if(!h->executor->matches(ctx))return reject(E_INVALIDARG);
        const fc4::DepthDecode c{decode->scale,decode->bias,decode->nearPlane,decode->farPlane,*decode->projection,
            decode->frame,decode->sourceFrame,decode->reversedZ!=FALSE,decode->encodingVerified!=FALSE,decode->projectionVerified!=FALSE,
            decode->sameFrameVerified!=FALSE,decode->denseValid!=FALSE,decode->safeBoundary!=FALSE};
        auto hr=h->executor->projectDepth(source,output,c);
        return FAILED(hr)?reject(hr):hr;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlCreateRenderTargets(FC4SlHandle* h,FC4SlRenderTargets* out) noexcept {
    if(!out)return E_POINTER;
    if(!owner(h)||!h->session||out->color||out->depth||out->motion||out->output||
       out->colorRtv||out->motionRtv||out->depthDsv||out->colorSrv||out->depthSrv||out->motionSrv||out->outputSrv)return E_INVALIDARG;
    sl::DLSSOptimalSettings size{};
    if(!h->session->preparedSettings(size))return E_INVALIDARG;
    fc4::D3DRenderTargets bundle;
    auto hr=fc4::createRenderTargets(h->device.Get(),size.optimalRenderWidth,size.optimalRenderHeight,h->width,h->height,bundle,h->session->nativeResolutionMode());
    if(FAILED(hr))return hr;
    *out={bundle.color.Detach(),bundle.depth.Detach(),bundle.motion.Detach(),bundle.output.Detach(),
          bundle.colorRtv.Detach(),bundle.motionRtv.Detach(),bundle.depthDsv.Detach(),
          bundle.colorSrv.Detach(),bundle.depthSrv.Detach(),bundle.motionSrv.Detach(),bundle.outputSrv.Detach()};
    return S_OK;
}
static HRESULT evaluateFrame(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,ID3D11Texture2D* destination,bool publish,const FC4SlDuniaEvidence* evidence=nullptr,const FC4SlHandoffRoute* route=nullptr) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    auto reject=[&](HRESULT hr){h->session->invalidateHistory();return hr;};
    if(h->executor&&h->executor->handoffPending())return HRESULT_FROM_WIN32(ERROR_BUSY);
    if(!ctx||!in||(publish&&!destination)||(publish&&route)||h->session->phase()!=fc4::Phase::prepared)return reject(E_INVALIDARG);
    if(evidence){
        if(in->constants||(!publish&&!route)||!evidence->temporal||!evidence->convention||!evidence->camera||!evidence->frame)return reject(E_INVALIDARG);
    }else if(!in->constants)return reject(E_INVALIDARG);
    if(!in->safeBoundary||!in->semanticsVerified||!in->resolutionSeparated||!in->hudSeparate)return reject(E_INVALIDARG);
    // Apply the same extent validation as actual-view evaluation.
    UINT w=0,height=0;auto extent=presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(extent)||w!=h->width||height!=h->height)return reject(FAILED(extent)?extent:E_INVALIDARG);
    try{
        if(!h->executor){
            auto e=std::make_unique<fc4::D3DFrameExecutor>();
            auto hr=e->initialize(ctx,h->device.Get());if(FAILED(hr))return reject(hr);h->executor=std::move(e);
        }
        if(!h->executor->matches(ctx))return reject(E_INVALIDARG);
        fc4::D3DFrame f{};f.color=in->color;f.output=in->output;f.depth=in->depth;f.motion=in->motion;f.exposure=in->exposure;
        if(in->constants)f.constants=*in->constants;f.index=in->index;f.semanticsVerified=in->semanticsVerified!=FALSE;
        f.resolutionSeparated=in->resolutionSeparated!=FALSE;f.hudSeparate=in->hudSeparate!=FALSE;f.safeBoundary=in->safeBoundary!=FALSE;
        f.hdr=in->hdr!=FALSE;f.autoExposure=in->autoExposure!=FALSE;f.preExposure=in->preExposure;
        fc4::Reply r{fc4::Outcome::api_failure};
        if(route){
            fc4::D3DHandoffRoute verified{route->nativeTemporalOutput,route->destination,route->consumerShader,
                route->inputSlot,route->routeVerified!=FALSE,route->sameColorEncoding!=FALSE};
            r=evidence?h->executor->stageDuniaHandoff(*h->session,f,*evidence->temporal,*evidence->convention,*evidence->camera,*evidence->frame,verified):
                h->executor->stageHandoff(*h->session,f,verified);
        }else{
            r=evidence?h->executor->renderDuniaTo(*h->session,f,*evidence->temporal,*evidence->convention,*evidence->camera,*evidence->frame,destination):
                publish?h->executor->renderTo(*h->session,f,destination):h->executor->render(*h->session,f);
        }
        h->last=r.result;
        return r.outcome==(route?fc4::Outcome::ready:fc4::Outcome::rendered)?S_OK:E_FAIL;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlEvaluate(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in) noexcept {
    return evaluateFrame(h,ctx,in,nullptr,false);
}
extern "C" HRESULT WINAPI FC4SlEvaluateTo(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,ID3D11Texture2D* destination) noexcept {
    return evaluateFrame(h,ctx,in,destination,true);
}
static HRESULT evaluateDuniaViews(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,
    const FC4SlDuniaViews* views,const FC4SlDuniaEvidence* evidence,ID3D11PixelShader* producer=nullptr,
    bool stagePostFx=false,bool routeVerified=false,bool split=false) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    auto reject=[&](HRESULT hr){
        if(split&&h->executor&&h->executor->splitInputsPending())h->executor->cancelHandoff(*h->session);
        h->session->invalidateHistory();return hr;};
    if(split){if(!h->executor||!h->executor->splitInputsPending())return E_INVALIDARG;}
    else if(h->executor&&h->executor->handoffPending())return HRESULT_FROM_WIN32(ERROR_BUSY);
    if((stagePostFx&&(!producer||!routeVerified))||
       !ctx||!in||!views||!evidence||!evidence->temporal||!evidence->convention||!evidence->camera||!evidence->frame||
       in->constants||in->color||in->depth||in->motion||!in->safeBoundary||!in->semanticsVerified||
       !in->resolutionSeparated||!in->hudSeparate||h->session->phase()!=fc4::Phase::prepared)return reject(E_INVALIDARG);
    UINT w=0,height=0;auto hr=presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(hr)||w!=h->width||height!=h->height)return reject(FAILED(hr)?hr:E_INVALIDARG);
    try{
        if(!h->executor){
            auto e=std::make_unique<fc4::D3DFrameExecutor>();
            hr=e->initialize(ctx,h->device.Get());if(FAILED(hr))return reject(hr);h->executor=std::move(e);
        }
        if(!h->executor->matches(ctx))return reject(E_INVALIDARG);
        fc4::D3DFrame f{};f.output=in->output;f.exposure=in->exposure;f.index=in->index;
        f.semanticsVerified=f.resolutionSeparated=f.hudSeparate=f.safeBoundary=true;
        f.hdr=in->hdr!=FALSE;f.autoExposure=in->autoExposure!=FALSE;f.preExposure=in->preExposure;
        fc4::D3DFrameViews source{views->color,views->depth,views->motion};
        auto r=split?h->executor->stageDuniaSplitPostFx(*h->session,f,source.color,*evidence->temporal,*evidence->convention,*evidence->camera,*evidence->frame,producer,routeVerified):
            stagePostFx?h->executor->stageDuniaPostFx(*h->session,f,source,*evidence->temporal,*evidence->convention,*evidence->camera,*evidence->frame,producer,routeVerified):
            h->executor->renderDuniaSnapshot(*h->session,f,source,*evidence->temporal,*evidence->convention,*evidence->camera,*evidence->frame);
        h->last=r.result;return r.outcome==(stagePostFx?fc4::Outcome::ready:fc4::Outcome::rendered)?S_OK:E_FAIL;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlEvaluateDuniaSnapshot(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,
    const FC4SlDuniaViews* views,const FC4SlDuniaEvidence* evidence) noexcept {
    return evaluateDuniaViews(h,ctx,in,views,evidence);
}
extern "C" HRESULT WINAPI FC4SlStageDuniaPostFx(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,
    const FC4SlDuniaViews* views,const FC4SlDuniaEvidence* evidence,ID3D11PixelShader* producer,BOOL routeVerified) noexcept {
    return evaluateDuniaViews(h,ctx,in,views,evidence,producer,true,routeVerified!=FALSE);
}
extern "C" HRESULT WINAPI FC4SlCaptureDuniaDepthMotion(FC4SlHandle* h,ID3D11DeviceContext* ctx,UINT frame,
    ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion,BOOL routeVerified,BOOL safeBoundary) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(h->executor&&h->executor->handoffPending())return HRESULT_FROM_WIN32(ERROR_BUSY);
    auto reject=[&](HRESULT hr){h->session->invalidateHistory();return hr;};
    if(!ctx||!depth||!motion||!routeVerified||!safeBoundary||h->session->phase()!=fc4::Phase::prepared)return reject(E_INVALIDARG);
    UINT w=0,height=0;auto hr=presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(hr)||w!=h->width||height!=h->height)return reject(FAILED(hr)?hr:E_INVALIDARG);
    try{
        if(!h->executor){
            auto e=std::make_unique<fc4::D3DFrameExecutor>();
            hr=e->initialize(ctx,h->device.Get());if(FAILED(hr))return reject(hr);h->executor=std::move(e);
        }
        if(!h->executor->matches(ctx))return reject(E_INVALIDARG);
        return h->executor->captureDuniaDepthMotion(*h->session,frame,depth,motion,true,true);
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlStageDuniaSplitPostFx(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,
    ID3D11ShaderResourceView* color,const FC4SlDuniaEvidence* evidence,ID3D11PixelShader* producer,BOOL routeVerified) noexcept {
    FC4SlDuniaViews views{color,nullptr,nullptr};
    return evaluateDuniaViews(h,ctx,in,&views,evidence,producer,true,routeVerified!=FALSE,true);
}
extern "C" HRESULT WINAPI FC4SlEvaluateDuniaTo(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,const FC4SlDuniaEvidence* evidence,ID3D11Texture2D* destination) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(!evidence){h->session->invalidateHistory();return E_INVALIDARG;}
    return evaluateFrame(h,ctx,in,destination,true,evidence);
}
extern "C" HRESULT WINAPI FC4SlStageHandoff(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,const FC4SlHandoffRoute* route) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(!route){h->session->invalidateHistory();return E_INVALIDARG;}
    return evaluateFrame(h,ctx,in,nullptr,false,nullptr,route);
}
extern "C" HRESULT WINAPI FC4SlStageDuniaHandoff(FC4SlHandle* h,ID3D11DeviceContext* ctx,const FC4SlFrameInput* in,const FC4SlDuniaEvidence* evidence,const FC4SlHandoffRoute* route) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(!evidence||!route){h->session->invalidateHistory();return E_INVALIDARG;}
    return evaluateFrame(h,ctx,in,nullptr,false,evidence,route);
}
extern "C" HRESULT WINAPI FC4SlPublishHandoff(FC4SlHandle* h,ID3D11DeviceContext* ctx,UINT index,BOOL nativeSubmitted,BOOL beforeHud) noexcept {
    if(!owner(h)||!h->session||!h->executor||!h->executor->handoffPending()||h->executor->postFxPending()||h->executor->splitInputsPending())return E_INVALIDARG;
    auto reject=[&](HRESULT hr){
        h->executor->cancelHandoff(*h->session);
        h->session->invalidateHistory();
        h->last=sl::Result::eErrorInvalidParameter;return hr;
    };
    if(!ctx||!h->executor->matches(ctx)||h->session->phase()!=fc4::Phase::prepared)return reject(E_INVALIDARG);
    // Recheck the real backbuffer: even a correctly bound old consumer must
    // not publish after an unannounced resize.
    UINT w=0,height=0;
    auto hr=presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(hr)||w!=h->width||height!=h->height)return reject(FAILED(hr)?hr:E_INVALIDARG);
    try{
        auto r=h->executor->publishHandoff(*h->session,index,nativeSubmitted!=FALSE,beforeHud!=FALSE);
        h->last=r.result;return r.outcome==fc4::Outcome::rendered?S_OK:E_FAIL;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlPublishPostFx(FC4SlHandle* h,ID3D11DeviceContext* ctx,UINT index,
    const FC4SlPostFxRoute* route,BOOL nativeSceneUnchanged,BOOL beforeHud) noexcept {
    if(!owner(h)||!h->session||!h->executor||!h->executor->postFxPending())return E_INVALIDARG;
    auto reject=[&](HRESULT hr){
        h->executor->cancelHandoff(*h->session);
        h->session->invalidateHistory();
        h->last=sl::Result::eErrorInvalidParameter;return hr;
    };
    if(!ctx||!route||!route->colorRtv||!route->luminanceRtv||!h->executor->matches(ctx)||
       h->session->phase()!=fc4::Phase::prepared)return reject(E_INVALIDARG);
    UINT w=0,height=0;
    auto hr=presentationExtent(h->presentationIdentity.Get(),h->device.Get(),w,height);
    if(FAILED(hr)||w!=h->width||height!=h->height)return reject(FAILED(hr)?hr:E_INVALIDARG);
    try{
        // Recover attachment identities from exact supplied RTVs. No allocation,
        // substitute texture or inference of roles from matching descriptors.
        fc4::D3DPostFxTargets targets;
        targets.colorRtv=route->colorRtv;targets.luminanceRtv=route->luminanceRtv;
        ComPtr<ID3D11Resource> color,luminance;
        route->colorRtv->GetResource(color.GetAddressOf());route->luminanceRtv->GetResource(luminance.GetAddressOf());
        if(!color||!luminance||FAILED(color.As(&targets.color))||FAILED(luminance.As(&targets.luminance)))
            return reject(E_INVALIDARG);
        fc4::D3DPostFxRoute verified{route->producer,route->reconstructed,&targets,route->vertexCount,route->startVertex,
            route->routeVerified!=FALSE,route->geometryVerified!=FALSE,route->sameColorEncoding!=FALSE,route->auxiliaryInputsVerified!=FALSE,
            route->viewport0Vertex,route->viewport0OnlyVerified!=FALSE,route->preserveNativeMsaaVerified!=FALSE};
        auto r=h->executor->publishPostFx(*h->session,index,verified,nativeSceneUnchanged!=FALSE,beforeHud!=FALSE);
        h->last=r.result;return r.outcome==fc4::Outcome::rendered?S_OK:E_FAIL;
    }catch(...){return reject(E_FAIL);}
}
extern "C" HRESULT WINAPI FC4SlCheckPresentation(FC4SlHandle* h,IDXGISwapChain* primary,BOOL frameEnding) noexcept {
    if(!owner(h)||!h->session||!h->presentationIdentity)return E_INVALIDARG;
    const auto phase=h->session->phase();
    if(phase!=fc4::Phase::presentation_bound&&phase!=fc4::Phase::prepared&&phase!=fc4::Phase::resize_pending)
        return E_FAIL;
    // Exact upgraded interface, not merely same adapter, extent, or window.
    // Do not dereference a replacement chain, or upgrade it after first use.
    if(primary!=h->presentationIdentity.Get()){
        if(h->executor&&!h->executor->cancelHandoff(*h->session))return E_FAIL;
        h->session->invalidatePresentation();
        h->last=sl::Result::eErrorInvalidState;
        return E_FAIL;
    }
    if(phase==fc4::Phase::resize_pending)return HRESULT_FROM_WIN32(ERROR_BUSY);
    if(frameEnding&&h->executor&&!h->executor->cancelHandoff(*h->session))return E_FAIL;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4SlCancelHandoff(FC4SlHandle* h) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(!h->executor)return S_OK;
    return h->executor->cancelHandoff(*h->session)?S_OK:E_FAIL;
}
namespace {
bool validNativeDlaaBinding(const FC4SlNativeDlaaBinding* b) noexcept {
    return b&&owner(b->handle)&&b->handle->session&&
        b->handle->session->phase()==fc4::Phase::prepared&&
        b->handle->session->nativeResolutionMode()&&b->primary&&
        b->primary==b->handle->presentationIdentity.Get()&&
        b->output&&b->reconstructed&&b->frameEvidence&&(!b->useLiveCamera||b->useLiveMatrix);
}
}
extern "C" void WINAPI FC4SlNativeDlaaCancel(void* user) noexcept {
    auto* b=static_cast<FC4SlNativeDlaaBinding*>(user);
    if(!b||!owner(b->handle)||!b->pendingInterval)return;
    b->pendingInterval=0;b->matrixInterval=0;b->cameraInterval=0;
    FC4SlCancelHandoff(b->handle);
}
extern "C" HRESULT WINAPI FC4SlNativeDlaaCapture(void* user,ID3D11DeviceContext* ctx,UINT64 interval,
    ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion) noexcept {
    auto* b=static_cast<FC4SlNativeDlaaBinding*>(user);
    if(!validNativeDlaaBinding(b)||!ctx||!depth||!motion||!interval||
       interval<=b->lastInterval||interval>UINT64(UINT(-1))-b->frameBase||b->pendingInterval)
        return E_INVALIDARG;
    if(!b->publishedInterval||interval!=b->publishedInterval+1)
        b->handle->session->invalidateHistory();
    b->lastInterval=interval;b->matrixInterval=0;b->cameraInterval=0;
    // Avoid evaluating an output that cannot be published.
    ComPtr<ID3D11Resource> resource;ComPtr<IUnknown> actual,expected;
    b->reconstructed->GetResource(resource.GetAddressOf());
    if(!resource||FAILED(resource.As(&actual))||
       FAILED(b->output->QueryInterface(IID_PPV_ARGS(expected.GetAddressOf())))||actual.Get()!=expected.Get())
        return E_INVALIDARG;
    const auto hr=FC4SlCaptureDuniaDepthMotion(b->handle,ctx,b->frameBase+static_cast<UINT>(interval),depth,motion,TRUE,TRUE);
    if(hr==S_OK){
        b->pendingInterval=interval;
        if(b->handle->managedDlaa&&b==&b->handle->managedDlaa->binding)
            b->handle->managedFrameHighWater=b->frameBase+static_cast<UINT>(interval);
    }
    return hr;
}
extern "C" HRESULT WINAPI FC4SlNativeDlaaMatrix(void* user,UINT64 interval,const float* words) noexcept {
    auto* b=static_cast<FC4SlNativeDlaaBinding*>(user);
    if(!validNativeDlaaBinding(b)||!b->useLiveMatrix||!words||!interval||
       b->pendingInterval!=interval||b->lastInterval!=interval||b->matrixInterval)
        return E_INVALIDARG;
    for(unsigned i=0;i<16;++i)if(!std::isfinite(words[i]))return E_INVALIDARG;
    std::memcpy(b->liveMatrix.data(),words,16*sizeof(float));
    b->matrixInterval=interval;return S_OK;
}
extern "C" HRESULT WINAPI FC4SlNativeDlaaCamera(void* user,UINT64 interval,const float* words) noexcept {
    auto* b=static_cast<FC4SlNativeDlaaBinding*>(user);
    if(!validNativeDlaaBinding(b)||!b->useLiveCamera||!words||!interval||
       b->pendingInterval!=interval||b->lastInterval!=interval||b->cameraInterval)return E_INVALIDARG;
    // Only audited fields are interpreted by the numeric decoder. Other
    // declared words may be unused or uninitialized in this shader.
    std::memcpy(b->liveCamera.data(),words,232*sizeof(float));
    b->cameraInterval=interval;return S_OK;
}
extern "C" HRESULT WINAPI FC4SlNativeDlaaCompose(void* user,ID3D11DeviceContext* ctx,UINT64 interval,
    ID3D11ShaderResourceView* scene,ID3D11RenderTargetView* color,ID3D11RenderTargetView* luma) noexcept {
    auto* b=static_cast<FC4SlNativeDlaaBinding*>(user);
    if(!b||!owner(b->handle))return E_INVALIDARG;
    auto reject=[&](HRESULT hr){FC4SlNativeDlaaCancel(b);return hr;};
    if(!validNativeDlaaBinding(b)||!ctx||!scene||!color||!luma||!interval||
       b->pendingInterval!=interval||interval!=b->lastInterval||
       interval>UINT64(UINT(-1))-b->frameBase)return reject(E_INVALIDARG);
    const UINT index=b->frameBase+static_cast<UINT>(interval);
    FC4SlNativeDlaaFrame f{};
    if((b->useLiveMatrix&&b->matrixInterval!=interval)||(b->useLiveCamera&&b->cameraInterval!=interval))return reject(E_INVALIDARG);
    if(b->frameEvidence(b->user,ctx,index,&f)!=S_OK)return reject(E_FAIL);
    // Preserve provider conventions and other fields. Independent camera
    // comparison must still succeed using the actual motion shader matrix.
    fc4::DuniaTemporalRaw temporal{};
    fc4::CameraTransforms camera{};fc4::DuniaFrameEvidence frame{};
    if(b->useLiveMatrix){
        if(f.evidence.temporal)temporal=*f.evidence.temporal;
        else if(!b->useLiveCamera)return reject(E_INVALIDARG);
        temporal.currentToPrev=b->liveMatrix;f.evidence.temporal=&temporal;
    }
    if(b->useLiveCamera){
        if(!f.evidence.frame||!f.evidence.convention||
           f.evidence.convention->storage!=fc4::MatrixStorage::columnMajor||
           f.evidence.convention->jitterUnits!=fc4::JitterUnits::verifiedRaster)return reject(E_INVALIDARG);
        frame=*f.evidence.frame;
        if(!fc4::deriveDuniaNativeCamera(b->liveCamera,camera,frame,temporal))return reject(E_INVALIDARG);
        f.evidence.camera=&camera;f.evidence.frame=&frame;
    }
    if(b->nativeAutoExposure){
        // Auto exposure tags only color/output/depth/motion. Do not mistake
        // Dunia's log-luminance history or bloom zoom for SDK exposure.
        if(f.input.exposure)return reject(E_INVALIDARG);
        f.input.hdr=TRUE;f.input.autoExposure=TRUE;f.input.preExposure=1.f;
    }
    // Reset at the first submitted frame and after a skipped interval or
    // rejected publication. Keep explicit engine camera-cut reset as well.
    if(f.evidence.frame&&b->handle->session->historyResetRequired()){
        if(f.evidence.frame!=&frame)frame=*f.evidence.frame;
        frame.reset=sl::Boolean::eTrue;f.evidence.frame=&frame;
    }
    if(f.input.index!=index||!f.evidence.frame||f.evidence.frame->frame!=index||
       !f.evidence.frame->nativeResolution||!f.input.semanticsVerified||
       !f.input.resolutionSeparated||!f.input.hudSeparate||!f.input.safeBoundary||
       !f.route.routeVerified||!f.route.geometryVerified||!f.route.sameColorEncoding||
       !f.route.auxiliaryInputsVerified||f.route.preserveNativeMsaaVerified)
        return reject(E_INVALIDARG);
    ComPtr<ID3D11PixelShader> producer;
    ctx->PSGetShader(producer.GetAddressOf(),nullptr,nullptr);
    if(!producer)return reject(E_INVALIDARG);
    // Resolve the real viewport routing BEFORE spending an SDK evaluation.
    // Managed native path needs no caller-supplied VS pointer or viewport
    // replacement. The publisher checks this same bound identity again.
    ComPtr<ID3D11VertexShader> viewport0;
    if(b->composeVertex){
        if(b->composeVertex(ctx,viewport0.GetAddressOf())!=S_OK||!viewport0)return reject(E_INVALIDARG);
        f.route.viewport0OnlyVerified=TRUE;f.route.viewport0Vertex=viewport0.Get();
    }
    f.input.output=b->output;
    f.route.producer=producer.Get();f.route.reconstructed=b->reconstructed;
    f.route.colorRtv=color;f.route.luminanceRtv=luma;
    f.route.vertexCount=4;f.route.startVertex=0;
    // Verify all publication guards before copying scene color or invoking
    // the SDK. The same validator is used again at publication.
    auto* exec=b->handle->executor.get();
    if(!exec||!exec->matches(ctx))return reject(E_INVALIDARG);
    fc4::D3DPostFxTargets targets;
    targets.colorRtv=color;targets.luminanceRtv=luma;
    ComPtr<ID3D11Resource> colorResource,lumaResource;
    color->GetResource(colorResource.GetAddressOf());luma->GetResource(lumaResource.GetAddressOf());
    if(!colorResource||!lumaResource||FAILED(colorResource.As(&targets.color))||
       FAILED(lumaResource.As(&targets.luminance)))return reject(E_INVALIDARG);
    fc4::D3DPostFxRoute verified{producer.Get(),b->reconstructed,&targets,4,0,
        true,true,true,true,f.route.viewport0Vertex,f.route.viewport0OnlyVerified!=FALSE,false};
    const auto preflight=exec->preflightSplitPostFx(*b->handle->session,index,scene,b->output,verified);
    if(preflight.outcome!=fc4::Outcome::ready)return reject(E_INVALIDARG);
    auto hr=FC4SlStageDuniaSplitPostFx(b->handle,ctx,&f.input,scene,&f.evidence,producer.Get(),TRUE);
    if(hr!=S_OK)return reject(hr);
    // Same synchronous callback, no intervening game draw. Publisher rechecks
    // actual source, viewport, output state, shader and attachments.
    hr=FC4SlPublishPostFx(b->handle,ctx,index,&f.route,TRUE,TRUE);
    if(hr!=S_OK)return reject(hr);
    b->pendingInterval=0;b->matrixInterval=0;b->cameraInterval=0;b->publishedInterval=interval;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4SlAttachNativeDlaa(FC4SlHandle* h,IDXGISwapChain* primary,
    FC4SlNativeDlaaInstaller install,void* user,FC4SlNativeDlaaProvider provider,
    BOOL linearNonPreExposedScene,UINT frameBase) noexcept {
    if(!owner(h)||!h->session||!primary||primary!=h->presentationIdentity.Get()||
       !install||!provider||!linearNonPreExposedScene||frameBase==UINT(-1)||
       !h->session->nativeResolutionMode()||frameBase<h->managedFrameHighWater)return E_INVALIDARG;
    if(h->managedDlaa)return HRESULT_FROM_WIN32(ERROR_BUSY);
    const auto phase=h->session->phase();
    if(phase!=fc4::Phase::presentation_bound&&(phase!=fc4::Phase::prepared||!h->preparedNativeAutoExposure))return E_INVALIDARG;
    try{
        auto next=std::make_unique<FC4SlHandle::ManagedDlaa>();
        // Resolve from the already loaded installer module, never search
        // PATH, load an additional DLL or borrow a diagnostic callback.
        HMODULE native=nullptr;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(install),&native)||!native)return E_INVALIDARG;
        const auto proof=reinterpret_cast<decltype(next->binding.composeVertex)>(
            GetProcAddress(native,"FC4ReadNativeDlaaComposeVertex"));
        if(!proof)return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
        next->binding.composeVertex=proof;
        // Prepare and allocate once, on the already identified device and
        // owning swapchain. Do not allocate unused native color/depth/MV.
        if(phase==fc4::Phase::presentation_bound){
            FC4SlRenderSize size{};const auto hr=FC4SlPrepare(h,TRUE,TRUE,1.f,&size);
            if(hr!=S_OK)return hr;
        }
        sl::DLSSOptimalSettings size{};
        if(!h->session->preparedSettings(size)||size.optimalRenderWidth!=h->width||size.optimalRenderHeight!=h->height)return E_INVALIDARG;
        auto hr=FC4SlCreateOutput(h,next->output.GetAddressOf());if(hr!=S_OK)return hr;
        hr=h->device->CreateShaderResourceView(next->output.Get(),nullptr,next->reconstructed.GetAddressOf());
        if(FAILED(hr))return hr;
        auto& b=next->binding;b.handle=h;b.primary=primary;b.output=next->output.Get();
        b.reconstructed=next->reconstructed.Get();b.user=user;b.frameEvidence=provider;b.frameBase=frameBase;
        b.useLiveMatrix=TRUE;b.useLiveCamera=TRUE;b.nativeAutoExposure=TRUE;
        next->callbacks={&b,FC4SlNativeDlaaCapture,FC4SlNativeDlaaCompose,FC4SlNativeDlaaCancel};
        next->installer=install;
        hr=install(primary,&next->callbacks,FC4SlNativeDlaaMatrix,FC4SlNativeDlaaCamera);
        // Exact native installer is transactional: no retained callbacks on failure.
        if(hr!=S_OK)return hr;
        h->managedDlaa=std::move(next);return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlDetachNativeDlaa(FC4SlHandle* h,BOOL graphicsQuiescent) noexcept {
    if(!owner(h)||!h->session||!graphicsQuiescent)return E_INVALIDARG;
    if(!h->managedDlaa)return S_FALSE;
    const auto hr=h->managedDlaa->installer(nullptr,nullptr,nullptr,nullptr);
    if(hr!=S_OK)return hr;
    FC4SlNativeDlaaCancel(&h->managedDlaa->binding);
    if(FC4SlCancelHandoff(h)!=S_OK)return E_FAIL;
    h->session->invalidateHistory();h->managedDlaa.reset();return S_OK;
}
namespace {
bool reflexOwner(FC4SlHandle* h) noexcept {
    return owner(h)&&h->session&&(h->session->phase()==fc4::Phase::presentation_bound||h->session->phase()==fc4::Phase::prepared);
}
}
extern "C" HRESULT WINAPI FC4SlReflexCapabilities(FC4SlHandle* h,BOOL* available,UINT* pingMessage) noexcept {
    if(!available||!pingMessage)return E_POINTER;*available=FALSE;*pingMessage=0;
    if(!reflexOwner(h))return E_INVALIDARG;
    *available=h->session->reflex().available()?TRUE:FALSE;*pingMessage=h->session->reflex().pingMessage();return S_OK;
}
extern "C" HRESULT WINAPI FC4SlReflexMode(FC4SlHandle* h,UINT mode) noexcept {
    if(!reflexOwner(h)||mode>2)return E_INVALIDARG;
    try{return h->session->reflex().configure(static_cast<sl::ReflexMode>(mode))?S_OK:S_FALSE;}catch(...){h->session->reflex().invalidate();return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlReflexBegin(FC4SlHandle* h,UINT frame,BOOL boundaryVerified) noexcept {
    if(!reflexOwner(h))return E_INVALIDARG;
    try{return h->session->reflex().begin(frame,boundaryVerified!=FALSE)?S_OK:S_FALSE;}catch(...){h->session->reflex().invalidate();return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlReflexMarker(FC4SlHandle* h,UINT frame,UINT marker,BOOL boundaryVerified) noexcept {
    if(!reflexOwner(h)||(marker>5&&marker!=8))return E_INVALIDARG;
    try{return h->session->reflex().marker(frame,static_cast<sl::PCLMarker>(marker),boundaryVerified!=FALSE)?S_OK:S_FALSE;}catch(...){h->session->reflex().invalidate();return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlReflexTiming(FC4SlHandle* h,FC4SlReflexTimingSample* out) noexcept {
    if(!out)return E_POINTER;*out={};
    if(!reflexOwner(h))return E_INVALIDARG;
    try{fc4::ReflexTiming sample{};if(!h->session->reflex().readTiming(sample))return S_FALSE;
        out->frame=sample.frame;out->simulationToGpuEndMs=sample.simulationToGpuEndMs;return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlShutdown(FC4SlHandle* h) noexcept {
    if(!owner(h)||!h->session)return E_INVALIDARG;
    if(h->managedDlaa)return HRESULT_FROM_WIN32(ERROR_BUSY);
    try{
        if(h->executor&&!h->executor->cancelHandoff(*h->session))return E_FAIL;
        auto r=h->session->shutdown();h->last=r.result;
        if(r.outcome==fc4::Outcome::api_failure)return E_FAIL;
        // Release our proxy reference only after SDK shutdown succeeds.
        // Host still owns its references and must release before Close.
        h->executor.reset();h->presentationIdentity.Reset();
        return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SlLastResult(FC4SlHandle* h,std::int32_t* out) noexcept {
    if(!owner(h)||!out)return E_INVALIDARG;*out=static_cast<std::int32_t>(h->last);return S_OK;
}
extern "C" HRESULT WINAPI FC4SlClose(FC4SlHandle* h) noexcept {
    if(!owner(h))return E_INVALIDARG;
    if(h->managedDlaa)return HRESULT_FROM_WIN32(ERROR_BUSY);
    // An upgrade may have returned a proxy. Require separate SDK shutdown
    // before the host releases that reference and calls Close.
    if(h->presentationAttempted&&h->session&&h->session->phase()!=fc4::Phase::stopped)return HRESULT_FROM_WIN32(ERROR_BUSY);
    try{
        if(h->session){
            if(h->executor&&!h->executor->cancelHandoff(*h->session))return E_FAIL;
            auto r=h->session->shutdown();h->last=r.result;
            if(r.outcome==fc4::Outcome::api_failure)return E_FAIL;
        }
        delete h;occupied=false;return S_OK;
    }catch(...){return E_FAIL;}
}
