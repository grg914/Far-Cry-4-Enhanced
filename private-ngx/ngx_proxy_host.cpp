#include "ngx_proxy_host.hpp"
#include "ngx_frame_session.hpp"
#include "../native-runtime/game_build_guard.hpp"
#include "../native-runtime/native_geometry_frame.hpp"
#include <memory>
namespace {
using namespace fc4;
struct Host {
    NgxFrameSession ngx;
    NativeDlaaSession session;
    DuniaJitterDraw jitter;
    DuniaNativeJitterBinding binding{};
    FC4NativeCombinedGeometry geometry{};
    void* user{};
    NativeDlaaProvider evidence{};
    HRESULT (WINAPI* admit)(void*,const FC4NativeGeometryDraw*) noexcept{};
    FC4NativeGeometryBegin begin{};
    FC4NativeGeometrySeal seal{};
    DWORD owner{};
    UINT frameBase{},width{},height{};
    UINT64 motionInterval{},trialSealedInterval{};
    UINT trialAssumptions{};
    ComPtr<IUnknown> motionTarget;
    static HRESULT WINAPI policy(void* p,const FC4NativeGeometryDraw* info,sl::float2* offset) noexcept {
        auto& h=*static_cast<Host*>(p);
        if(!info||!offset||!info->fixedJitter||h.owner!=GetCurrentThreadId()||
           (info->vertexClass!=1&&info->vertexClass!=2&&info->vertexClass!=3))return S_FALSE;
        if(h.admit){
            if(h.admit(h.user,info)!=S_OK)return S_FALSE;
        }else{
            auto target=fc4native::archivedMotionTarget(*info);
            if(!target)return S_FALSE;
            if(h.motionInterval!=info->interval){h.motionInterval=info->interval;h.motionTarget.Reset();}
            if(h.motionTarget&&h.motionTarget.Get()!=target.Get())return S_FALSE;
            h.motionTarget=target;
        }
        *offset={info->jitter[0],info->jitter[1]};return S_OK;
    }
    static HRESULT WINAPI apply(void* p,const FC4NativeGeometryDraw* info,FC4NativeGeometrySubmit submit,void* u) noexcept {
        return DuniaNativeJitterBinding::apply(&static_cast<Host*>(p)->binding,info,submit,u);
    }
    static HRESULT WINAPI beginFrame(void* p,UINT64 i,UINT w,UINT h,float* j) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!j||host.owner!=GetCurrentThreadId()||w!=host.width||h!=host.height||
           !i||i>UINT64(UINT(-1))-host.frameBase)return E_INVALIDARG;
        host.motionInterval=i;host.motionTarget.Reset();host.trialSealedInterval=0;
        if(host.begin)return host.begin(host.user,i,w,h,j);
        sl::float2 offset{};
        if(!nativeDlaaJitter(i,w,h,offset))return E_INVALIDARG;
        j[0]=offset.x;j[1]=offset.y;return S_OK;
    }
    static HRESULT WINAPI sealFrame(void* p,UINT64 i,ID3D11Resource* depth,UINT64 draws,const float* j) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!j||!depth||!draws||host.owner!=GetCurrentThreadId())return E_INVALIDARG;
        if(!host.begin){
            sl::float2 expected{};
            if(!nativeDlaaJitter(i,host.width,host.height,expected)||j[0]!=expected.x||j[1]!=expected.y)return E_INVALIDARG;
        }
        if(host.trialAssumptions){
            // NativeGeometryFrame already matched the actual main depth,
            // refused uncovered draws, and checked submitted jitter.
            // Complete geometry/field semantics remain trial hypotheses.
            if(!acceptsArchivedNativeTrial(host.trialAssumptions)||host.motionInterval!=i||
               !host.motionTarget||host.trialSealedInterval)return S_FALSE;
            host.trialSealedInterval=i;return S_OK;
        }
        return host.seal(host.user,i,depth,draws,j);
    }
    static HRESULT WINAPI provide(void* p,ID3D11DeviceContext* c,UINT index,NativeDlaaEvidence* e) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!e||index<=host.frameBase||host.owner!=GetCurrentThreadId())return E_INVALIDARG;
        const UINT64 interval=UINT64(index)-host.frameBase;
        float delta{};
        if(FC4ReadNativeFrameDelta(c,interval,&delta)!=S_OK)return S_FALSE;
        if(!host.admit&&(host.motionInterval!=interval||!host.motionTarget||
           FC4MatchNativeIncomingMotion(c,interval,host.motionTarget.Get())!=S_OK))return S_FALSE;
        // The default candidate policy also joins the actual compose t0
        // scene to its observed last writer. This is only structural
        // provenance; the external provider still attests linear encoding,
        // pre-exposure, full overwrite and semantic correctness.
        FC4NativeSceneWriter writer{};
        if(!host.admit&&(FC4ReadNativeSceneWriter(c,&writer)!=S_OK||
           writer.interval!=interval||!fc4native::archivedSceneWriterCandidate(writer)))return S_FALSE;
        if(host.trialAssumptions){
            if(!acceptsArchivedNativeTrial(host.trialAssumptions)||host.trialSealedInterval!=interval)return S_FALSE;
            // Explicit hypotheses, NOT observed semantic evidence. This
            // branch is unreachable for the ordinary private host or release.
            // All downstream resource, matrix, raster, publication and SDK
            // gates still run. In particular no raw motion texture is tagged.
            *e={};
            e->experimentalAssumptions=host.trialAssumptions;
            e->linearNonPreExposedScene=true;
            e->safeBoundary=e->hudSeparate=e->resolutionSeparated=true;
            e->routeVerified=e->geometryVerified=e->sameColorEncoding=e->auxiliaryInputsVerified=true;
            e->frame.sceneVerified=e->frame.cameraVerified=e->frame.depthVerified=e->frame.sameFrameVerified=true;
            e->incomingMotion.objectMotionVerified=e->incomingMotion.denseValid=true;
            e->frame.reset=sl::Boolean::eFalse; // explicit scene-continuity hypothesis; session can force reset
        }else{
            const auto hr=host.evidence(host.user,c,index,e);
            if(hr!=S_OK||e->experimentalAssumptions)return hr==S_OK?E_INVALIDARG:hr;
        }
        if(!host.admit){
            FC4NativeSceneWriter after{};
            if(FC4ReadNativeSceneWriter(c,&after)!=S_OK||after.interval!=interval||
               after.ordinal!=writer.ordinal||!fc4native::archivedSceneWriterCandidate(after))return S_FALSE;
        }
        // Use only the actual native compose cadence, never a fixed value
        // or FPS overlay estimate supplied by the host.
        // The session owns these structural facts. Missing numeric fields
        // can be filled; conflicting supplied values are never overwritten.
        auto& f=e->frame;
        auto match=[](UINT& field,UINT value) noexcept {
            if(field&&field!=value)return false;
            field=value;return true;
        };
        if(!match(f.frame,index)||!match(f.temporalFrame,index)||!match(f.cameraFrame,index)||
           !match(f.colorFrame,index)||!match(f.depthFrame,index)||!match(f.motionFrame,index)||
           !match(f.renderWidth,host.width)||!match(f.renderHeight,host.height)||
           !match(f.outputWidth,host.width)||!match(f.outputHeight,host.height))return E_INVALIDARG;
        f.nativeResolution=true;
        // Do not set semantic verification or history flags: the external
        // admission/evidence callbacks still own those decisions.
        e->frameDeltaMs=delta;return S_OK;
    }
};
// Intentionally retained on failed shutdown. No loader-lock SDK calls or
// static destructor that destroys live GPU resources during DLL unload.
Host* host{};
bool flag(const wchar_t* name) noexcept {wchar_t v[2]{};return GetEnvironmentVariableW(name,v,2)==1&&v[0]==L'1';}
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxAttach(const fc4::PrivateNgxHostConfig* cfg) noexcept {
    using namespace fc4;
    if(host||!cfg||cfg->size!=sizeof(*cfg)||!cfg->exclusiveSdk||!cfg->graphicsQuiescent||
       !cfg->runtimeDirectory||!cfg->dataDirectory||!cfg->projectGuid||cfg->frameBase==UINT(-1)||
       flag(L"FC4_ENHANCED_DIAGNOSTICS")||!flag(L"FC4_ENHANCED_NATIVE_UPLOAD_MIRROR")||
       fc4native::checkGameBuild()!=fc4native::BuildCheck::verified)return E_INVALIDARG;
    const bool trial=cfg->archivedTrialAssumptions!=0;
    if(trial){
        if(!acceptsArchivedNativeTrial(cfg->archivedTrialAssumptions)||!flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL")||
           cfg->evidence||cfg->seal||cfg->admit||cfg->begin||cfg->user)return E_INVALIDARG;
    }else if(!cfg->evidence||!cfg->seal)return E_INVALIDARG;
    try {
        ComPtr<IDXGISwapChain> chain;
        auto hr=FC4ReadSelectedPublicationChain(chain.GetAddressOf());if(hr!=S_OK)return hr;
        FC4TargetInfo extent{};
        if(!FC4ReadBackBuffer(&extent)||extent.samples!=1||extent.format!=DXGI_FORMAT_B8G8R8A8_UNORM)return E_INVALIDARG;
        ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
        if(FAILED(chain->GetDevice(IID_PPV_ARGS(d.GetAddressOf()))))return E_INVALIDARG;
        d->GetImmediateContext(c.GetAddressOf());if(!c)return E_INVALIDARG;
        auto next=std::make_unique<Host>();next->owner=GetCurrentThreadId();next->frameBase=cfg->frameBase;
        next->width=extent.width;next->height=extent.height;
        next->trialAssumptions=cfg->archivedTrialAssumptions;
        next->user=cfg->user;next->admit=cfg->admit;next->begin=cfg->begin;next->seal=cfg->seal;next->evidence=cfg->evidence;
        hr=next->jitter.initialize(c.Get(),960);if(hr!=S_OK)return hr;
        next->binding={&next->jitter,FC4ReadNativeUploadCandidate,next.get(),Host::policy};
        next->geometry={{next.get(),Host::apply},Host::beginFrame,Host::sealFrame};
        // Retain the owner before start: even partial SDK initialization
        // may require an explicit stop on this same graphics owner.
        host=next.release();
        if(trial)OutputDebugStringA("FC4 NGX PRIVATE TRIAL: unverified archived-route semantic hypotheses enabled; not release evidence");
        NgxNativeOptions opts{};opts.width=extent.width;opts.height=extent.height;opts.depthInverted=true;
        opts.motionJittered=false;opts.motionDilated=false;opts.mode=QualityMode::dlaa;
        hr=host->ngx.start(c.Get(),cfg->runtimeDirectory,cfg->dataDirectory,cfg->projectGuid,opts,true,true);
        if(hr!=S_OK)return hr;
        hr=host->session.attachCombined(host->ngx,c.Get(),chain.Get(),FC4SetNativeDlaaCombinedRoute,
            FC4ReadNativeGeometryFrame,host->geometry,FC4ReadNativeDlaaComposeVertex,host,Host::provide,cfg->frameBase,true);
        return hr;
    }catch(...){return E_FAIL;}
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxDetach(BOOL quiet) noexcept {
    if(!host)return S_FALSE;
    if(!quiet||host->owner!=GetCurrentThreadId())return E_INVALIDARG;
    auto hr=host->session.detach(true);if(hr!=S_OK&&hr!=S_FALSE)return hr;
    hr=host->ngx.stop(true);if(hr!=S_OK&&hr!=S_FALSE)return hr;
    delete host;host=nullptr;return S_OK;
}
