#include "native_dlaa_session.hpp"
#ifdef _WIN32
#include <cmath>
#include <cstring>
namespace fc4 {
namespace {
bool same(IUnknown* a,IUnknown* b) noexcept {
    ComPtr<IUnknown> x,y;
    return a&&b&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(x.GetAddressOf())))&&
        SUCCEEDED(b->QueryInterface(IID_PPV_ARGS(y.GetAddressOf())))&&x.Get()==y.Get();
}
}
struct NativeDlaaSession::Binding {
    FrameSession* session{};
    D3DFrameExecutor executor;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Texture2D> output;
    ComPtr<ID3D11ShaderResourceView> reconstructed;
    NativeDlaaInstaller install{};
    NativeDlaaCombinedInstaller combinedInstall{};
    NativeDlaaGeometryFrame geometryFrame{};
    NativeDlaaVertex vertex{};
    NativeDlaaProvider provider{};
    void* user{};
    DWORD owner{};
    UINT frameBase{},width{},height{},lastIndex{};
    UINT64 last{},pending{},matrixInterval{},cameraInterval{},published{};
    std::array<float,16> matrixWords{};
    std::array<float,232> cameraWords{};
    CameraTransforms lastPublishedCamera{};
    FC4NativeDlaaCallbacks callbacks{};
    bool incomingMotion{},unjitteredEvaluationOnly{},viewportTrial{};
    bool owns() const noexcept{return owner==GetCurrentThreadId();}
    void cancelPending() noexcept {
        if(!owns()||!session)return;
        pending=matrixInterval=cameraInterval=0;
        executor.cancelHandoff(*session);session->invalidateHistory();
    }
    static void WINAPI cancel(void* u) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!b->session)return;
        if(b->pending)b->cancelPending();
        else {
            // Private combined publication failed after successful compose.
            // The SDK output is not a valid predecessor of the next frame.
            b->published=0;b->session->invalidateHistory();
        }
    }
    static HRESULT WINAPI capture(void* u,ID3D11DeviceContext* ctx,UINT64 interval,
        ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!b->executor.matches(ctx)||!interval||interval<=b->last||
           interval>UINT64(UINT(-1))-b->frameBase||b->pending)return E_INVALIDARG;
        if(!b->published||interval!=b->published+1)b->session->invalidateHistory();
        b->last=interval;b->matrixInterval=b->cameraInterval=0;
        const UINT index=b->frameBase+static_cast<UINT>(interval);
        const auto hr=b->executor.captureDuniaDepthMotion(*b->session,index,depth,motion,true,true,b->incomingMotion,true);
        if(hr==S_OK){b->pending=interval;b->lastIndex=index;}
        return hr;
    }
    static HRESULT WINAPI matrix(void* u,UINT64 interval,const float* words) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!words||!interval||b->pending!=interval||b->matrixInterval)return E_INVALIDARG;
        for(unsigned i=0;i<16;++i)if(!std::isfinite(words[i]))return E_INVALIDARG;
        std::memcpy(b->matrixWords.data(),words,16*sizeof(float));b->matrixInterval=interval;return S_OK;
    }
    static HRESULT WINAPI camera(void* u,UINT64 interval,const float* words) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!words||!interval||b->pending!=interval||b->cameraInterval)return E_INVALIDARG;
        std::memcpy(b->cameraWords.data(),words,232*sizeof(float));b->cameraInterval=interval;return S_OK;
    }
    static HRESULT WINAPI compose(void* u,ID3D11DeviceContext* ctx,UINT64 interval,
        ID3D11ShaderResourceView* scene,ID3D11RenderTargetView* color,ID3D11RenderTargetView* luma) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns())return E_INVALIDARG;
        auto reject=[&](HRESULT hr){b->cancelPending();return hr;};
        if(!b->executor.matches(ctx)||!interval||b->pending!=interval||b->last!=interval||
           b->matrixInterval!=interval||b->cameraInterval!=interval||!scene||!color||!luma)return reject(E_INVALIDARG);
        try{
            const UINT index=b->frameBase+static_cast<UINT>(interval);
            NativeDlaaEvidence e{};
            float preExposure{};
            if(b->provider(b->user,ctx,index,&e)!=S_OK||
               (e.experimentalAssumptions&&(!b->geometryFrame||!acceptsArchivedNativeTrial(e.experimentalAssumptions)))||
               ((b->unjitteredEvaluationOnly||b->viewportTrial)&&!acceptsArchivedNativeTrial(e.experimentalAssumptions))||
               (e.isolatedEvaluationOnly&&!(b->unjitteredEvaluationOnly||b->viewportTrial))||
               (b->unjitteredEvaluationOnly&&!e.isolatedEvaluationOnly)||
               !resolveNativeSceneExposure(e.linearNonPreExposedScene,e.exposure,index,preExposure)||!e.safeBoundary||!e.hudSeparate||!e.resolutionSeparated||
               !e.routeVerified||!e.geometryVerified||!e.sameColorEncoding||!e.auxiliaryInputsVerified||
               !e.frame.nativeResolution||e.frame.frame!=index||
               e.frame.renderWidth!=b->width||e.frame.renderHeight!=b->height||
               e.frame.outputWidth!=b->width||e.frame.outputHeight!=b->height||
               (!b->geometryFrame&&(e.convention.storage!=MatrixStorage::columnMajor||
                   e.convention.jitterUnits!=JitterUnits::verifiedRaster||
                   !e.frame.rasterProjectionVerified||!e.frame.jitterAppliedVerified)))return reject(E_INVALIDARG);
            DuniaTemporalRaw temporal{};temporal.currentToPrev=b->matrixWords;
            CameraTransforms camera{};
            const auto verifiedRaster=e.frame.rasterProjection;
            const auto verifiedRasterFrame=e.frame.rasterProjectionFrame;
            if(b->geometryFrame&&((e.frame.cameraFrame&&e.frame.cameraFrame!=index)||
               (e.frame.depthInverted!=sl::Boolean::eInvalid&&e.frame.depthInverted!=sl::Boolean::eTrue)))
                return reject(E_INVALIDARG);
            if(!deriveDuniaNativeCamera(b->cameraWords,camera,e.frame,temporal))return reject(E_INVALIDARG);
            if(b->viewportTrial||b->unjitteredEvaluationOnly){
                // Require the original camera and previous projection to
                // be centered, with native pixel offsets zero. Reuse the
                // existing numeric contract only; no buffer is uploaded.
                std::array<float,232> centered{};
                if(!prepareDuniaRasterJitter(b->cameraWords,b->width,b->height,{0,0},centered))return reject(E_INVALIDARG);
                if((b->viewportTrial&&!e.isolatedEvaluationOnly)!=(e.incomingMotion.objectConvention==DuniaObjectMotionConvention::currentViewportShifted))return reject(E_INVALIDARG);
            }
            if(b->incomingMotion){
                // The original geometry CB is not mutated by the scoped
                // scratch path. Use independently attested actual raster.
                sl::float2 offset{};
                if(!e.incomingMotion.objectMotionVerified||!e.incomingMotion.denseValid)return reject(E_INVALIDARG);
                if(b->geometryFrame){
                    // The combined route seals exact main-depth identity and
                    // the per-draw policy attests actual application. Use that
                    // offset with the decoded original projection, not a
                    // second uncorrelated provider-supplied raster matrix.
                    float applied[2]{};
                    if(b->geometryFrame(ctx,interval,applied)!=S_OK||!std::isfinite(applied[0])||!std::isfinite(applied[1])||
                       (e.isolatedEvaluationOnly&&(applied[0]!=0.f||applied[1]!=0.f))||
                       !applyProjectionJitter(camera.viewToClip,b->width,b->height,{applied[0],applied[1]},e.frame.rasterProjection))
                        return reject(E_INVALIDARG);
                    e.frame.rasterProjectionFrame=index;
                    e.frame.rasterProjectionVerified=e.frame.jitterAppliedVerified=true;
                    if(!confirmDuniaNativeConvention(temporal,camera,e.frame,e.convention)||
                       !completeDuniaReconstructedMotionContract(e.frame,e.convention,
                           e.incomingMotion.objectMotionVerified,e.incomingMotion.denseValid))return reject(E_INVALIDARG);
                }else{
                    if(verifiedRasterFrame!=index||
                       !measureProjectionJitter(camera.viewToClip,verifiedRaster,b->width,b->height,offset))return reject(E_INVALIDARG);
                    e.frame.rasterProjection=verifiedRaster;e.frame.rasterProjectionFrame=verifiedRasterFrame;
                }
            }
            if(e.isolatedEvaluationOnly)e.frame.reset=sl::Boolean::eTrue;
            else if(b->geometryFrame){
                const bool consecutive=b->published&&interval==b->published+1;
                e.frame.reset=nativeDlaaHistoryReset(e.frame.reset,b->session->historyResetRequired(),
                    consecutive,consecutive&&nativeCameraHistoryMatches(b->lastPublishedCamera,camera));
            }else if(b->session->historyResetRequired())e.frame.reset=sl::Boolean::eTrue;
            ComPtr<ID3D11PixelShader> producer;ctx->PSGetShader(producer.GetAddressOf(),nullptr,nullptr);
            ComPtr<ID3D11VertexShader> vs;
            if(!producer||b->vertex(ctx,vs.GetAddressOf())!=S_OK||!vs)return reject(E_INVALIDARG);
            D3DPostFxTargets targets;targets.colorRtv=color;targets.luminanceRtv=luma;
            ComPtr<ID3D11Resource> cr,lr;color->GetResource(cr.GetAddressOf());luma->GetResource(lr.GetAddressOf());
            if(!cr||!lr||FAILED(cr.As(&targets.color))||FAILED(lr.As(&targets.luminance)))return reject(E_INVALIDARG);
            D3DPostFxRoute route{producer.Get(),b->reconstructed.Get(),&targets,4,0,true,true,true,true,vs.Get(),true,false};
            const auto check=b->executor.preflightSplitPostFx(*b->session,index,scene,b->output.Get(),route);
            if(check.outcome!=Outcome::ready||!b->session->setFrameDelta(index,e.frameDeltaMs))return reject(E_INVALIDARG);
            D3DFrame frame{};frame.output=b->output.Get();frame.index=index;
            frame.semanticsVerified=frame.safeBoundary=frame.resolutionSeparated=frame.hudSeparate=true;
            frame.hdr=frame.autoExposure=true;frame.preExposure=preExposure;
            // Only the opted-in archived NGX trial borrows native scene color.
            // Evaluation and native post-FX publication remain synchronous
            // on the same owner/context; earlier depth/motion stay isolated.
            const auto stage=b->executor.stageDuniaSplitPostFx(*b->session,frame,scene,temporal,e.convention,camera,e.frame,producer.Get(),true,b->incomingMotion?&e.incomingMotion:nullptr,
                b->geometryFrame&&acceptsArchivedNativeTrial(e.experimentalAssumptions));
            if(stage.outcome!=Outcome::ready)return reject(E_FAIL);
            // Bring-up is an isolated NGX evaluation, never an image
            // replacement. The original native compose runs once; discard
            // the private output/history. The explicit result acknowledges
            // evaluation without suppressing native composition.
            if(e.isolatedEvaluationOnly){
                OutputDebugStringA("FC4 native unjittered evaluation succeeded; original composition retained");
                return reject(FC4_NATIVE_EVALUATED);
            }
            const auto result=b->executor.publishPostFx(*b->session,index,route,true,true);
            if(result.outcome!=Outcome::rendered)return reject(E_FAIL);
            b->lastPublishedCamera=camera;
            b->pending=b->matrixInterval=b->cameraInterval=0;b->published=interval;
            return S_OK;
        }catch(...){return reject(E_FAIL);}
    }
};
NativeDlaaSession::NativeDlaaSession()=default;
NativeDlaaSession::~NativeDlaaSession(){
    // Explicit detach is mandatory. On incorrect destruction disable all
    // callback access to the borrowed backend and retain callback storage.
    // Destruction, like attach/detach, must occur on the quiescent owner.
    if(binding_){binding_->session=nullptr;binding_->owner=0;
        OutputDebugStringA("FC4 native DLAA: missing detach; callback storage retained");(void)binding_.release();}
}
HRESULT NativeDlaaSession::attach(FrameSession& session,ID3D11DeviceContext* c,IDXGISwapChain* chain,
    NativeDlaaInstaller install,NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,
    UINT base,bool quiet) noexcept {
    return attachImpl(session,c,chain,install,vertex,user,provider,base,quiet,false);
}
HRESULT NativeDlaaSession::attachIncoming(FrameSession& session,ID3D11DeviceContext* c,IDXGISwapChain* chain,
    NativeDlaaInstaller install,NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,
    UINT base,bool quiet) noexcept {
    return attachImpl(session,c,chain,install,vertex,user,provider,base,quiet,true);
}
HRESULT NativeDlaaSession::attachCombined(FrameSession& session,ID3D11DeviceContext* c,IDXGISwapChain* chain,
    NativeDlaaCombinedInstaller install,NativeDlaaGeometryFrame read,const FC4NativeCombinedGeometry& geometry,
    NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,UINT base,bool quiet) noexcept {
    if(!install||!read||!geometry.draw.apply||!geometry.begin||!geometry.seal)return E_INVALIDARG;
    return attachImpl(session,c,chain,nullptr,vertex,user,provider,base,quiet,true,install,read,&geometry);
}
HRESULT NativeDlaaSession::attachImpl(FrameSession& session,ID3D11DeviceContext* c,IDXGISwapChain* chain,
    NativeDlaaInstaller install,NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,
    UINT base,bool quiet,bool incomingMotion,NativeDlaaCombinedInstaller combinedInstall,
    NativeDlaaGeometryFrame geometryFrame,const FC4NativeCombinedGeometry* geometry) noexcept {
    if(binding_||!quiet||!c||!chain||(!install&&!combinedInstall)||!vertex||!provider||base==UINT(-1)||base<highWater_||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||!session.nativeResolutionMode())return E_INVALIDARG;
    try{
        sl::DLSSOptimalSettings settings{};
        ComPtr<ID3D11Device> d,chainDevice;c->GetDevice(d.GetAddressOf());
        ComPtr<ID3D11Texture2D> back;
        if(!d||FAILED(chain->GetDevice(IID_PPV_ARGS(chainDevice.GetAddressOf())))||!same(d.Get(),chainDevice.Get())||
           !session.preparedSettings(settings)||FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()))))return E_INVALIDARG;
        D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);back.Reset();
        if(desc.Width!=settings.optimalRenderWidth||desc.Height!=settings.optimalRenderHeight||
           desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||desc.SampleDesc.Count!=1||desc.SampleDesc.Quality)return E_INVALIDARG;
        auto next=std::make_unique<Binding>();next->session=&session;next->owner=GetCurrentThreadId();
        next->width=desc.Width;next->height=desc.Height;next->frameBase=base;next->chain=chain;
        next->provider=provider;next->user=user;next->install=install;next->vertex=vertex;next->incomingMotion=incomingMotion;
        next->combinedInstall=combinedInstall;next->geometryFrame=geometryFrame;
        next->unjitteredEvaluationOnly=geometry&&geometry->unjitteredEvaluationOnly==TRUE;
        next->viewportTrial=geometry&&geometry->viewportTrial==TRUE;
        auto hr=next->executor.initialize(c,d.Get());if(hr!=S_OK)return hr;
        hr=createDlssOutput(d.Get(),desc.Width,desc.Height,next->output.GetAddressOf());if(hr!=S_OK)return hr;
        hr=d->CreateShaderResourceView(next->output.Get(),nullptr,next->reconstructed.GetAddressOf());if(FAILED(hr))return hr;
        next->callbacks={next.get(),Binding::capture,Binding::compose,Binding::cancel};
        hr=combinedInstall?combinedInstall(chain,&next->callbacks,Binding::matrix,Binding::camera,geometry):
            install(chain,&next->callbacks,Binding::matrix,Binding::camera);
        if(hr!=S_OK)return hr;
        session.invalidateHistory();binding_=std::move(next);return S_OK;
    }catch(...){return E_FAIL;}
}
HRESULT NativeDlaaSession::detach(bool quiet) noexcept {
    if(!binding_)return S_FALSE;
    if(!quiet||!binding_->owns())return E_INVALIDARG;
    const auto hr=binding_->combinedInstall?binding_->combinedInstall(nullptr,nullptr,nullptr,nullptr,nullptr):
        binding_->install(nullptr,nullptr,nullptr,nullptr);
    if(hr!=S_OK)return hr;
    binding_->cancelPending();
    if(binding_->lastIndex>highWater_)highWater_=binding_->lastIndex;
    binding_.reset();return S_OK;
}
}
#endif
