#include "native_dlaa_session.hpp"
#include "render_geometry.hpp"
#ifdef _WIN32
#include <cmath>
#include <cstring>
#include "../native-runtime/startup_trace.hpp"
#include "../native-runtime/fc4_camera_fields.hpp"
#include "../native-runtime/private_permissive_policy.hpp"
namespace fc4 {
namespace {
fc4native::StartupTrace composeTrace,memoryTrace,cameraSelectionTrace;
void noteNativeMemory(ID3D11Device* device,const NativeTexturePlan& plan,bool allocated) noexcept {
    LocalMemoryBudget budget{};
    const auto hr=queryLocalMemoryBudget(device,budget);
    char label[192]{};
    std::snprintf(label,sizeof(label),
        "textures phase=%s logical=%llu budget=%llu usage=%llu headroom=%llu",
        allocated?"allocated":"planned",static_cast<unsigned long long>(plan.total()),
        static_cast<unsigned long long>(budget.budget),static_cast<unsigned long long>(budget.usage),
        static_cast<unsigned long long>(localMemoryHeadroom(budget)));
    memoryTrace.event(L".ngx-memory.log",allocated?1u:0u,label,hr);
}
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
    D3DPostFxTargets privatePostFx;
    bool privateSrComposition{};
    bool callbackBusy{},cancelRequested{},cancelFault{}; // render owner only
    static HRESULT WINAPI privateColor(void* u,UINT64 interval,ID3D11ShaderResourceView** out) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!out||*out||!b||!b->owns()||!b->session||b->callbackBusy||b->cancelFault||!b->privateSrComposition||b->unjitteredEvaluationOnly||
           !b->privatePostFx.colorSrv||
           !nativePrivateColorCurrent(interval,b->published,b->pending,b->frameBase,b->lastIndex,
               b->session->currentEvaluatedFrame(b->lastIndex)))return E_INVALIDARG;
        *out=b->privatePostFx.colorSrv.Get();(*out)->AddRef();return S_OK;
    }
    NativeDlaaInstaller install{};
    NativeDlaaCombinedInstaller combinedInstall{};
    NativeDlaaGeometryFrame geometryFrame{};
    const DuniaProjectionWitness* projectionWitness{}; // borrowed from quiescent host
    NativeDlaaVertex vertex{};
    NativeDlaaProvider provider{};
    void* user{};
    DWORD owner{};
    UINT frameBase{},width{},height{},outputWidth{},outputHeight{},lastIndex{};
    bool nativeResolution{};
    UINT64 last{},pending{},matrixInterval{},cameraInterval{},published{};
    std::array<float,16> matrixWords{};
    std::array<float,232> cameraWords{};
    CameraTransforms lastPublishedCamera{};
    FC4NativeDlaaCallbacks callbacks{};
    bool incomingMotion{},unjitteredEvaluationOnly{},viewportTrial{},permissiveDiagnostic{};
    NativeDlaaIsolatedBudget isolatedBudget{};
    bool owns() const noexcept{return owner==GetCurrentThreadId();}
    void cancelPending() noexcept {
        if(!owns()||!session)return;
        if(callbackBusy){cancelRequested=true;return;}
        // Guard cleanup itself against a nested host callback.
        callbackBusy=true;
        pending=matrixInterval=cameraInterval=published=0;
        // Cancel both the pending input handoff and any provisional
        // publication. Never expose an old private SR image after reset.
        if(!executor.cancelHandoff(*session))cancelFault=true;
        session->invalidateHistory();
        cancelRequested=false;callbackBusy=false;
    }
    struct CallbackScope {
        Binding& binding;
        explicit CallbackScope(Binding& b) noexcept:binding(b){binding.callbackBusy=true;}
        ~CallbackScope() noexcept {
            binding.callbackBusy=false;
            if(binding.cancelRequested)binding.cancelPending();
        }
        CallbackScope(const CallbackScope&)=delete;
        CallbackScope& operator=(const CallbackScope&)=delete;
    };
    static void WINAPI cancel(void* u) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!b->session)return;
        // Also handles a failed Present after successful compose.
        b->cancelPending();
    }
    static HRESULT WINAPI capture(void* u,ID3D11DeviceContext* ctx,UINT64 interval,
        ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!b->session||b->callbackBusy||b->cancelFault)return E_INVALIDARG;
        CallbackScope callbackScope(*b);
        if(!motion&&b->permissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()){
            if(!b->executor.matches(ctx)||!interval||b->pending!=interval||b->last!=interval||
               b->matrixInterval||b->cameraInterval){b->cancelPending();return E_INVALIDARG;}
            const auto hr=b->executor.refreshDuniaSplitDepth(*b->session,b->lastIndex,depth);
            if(hr!=S_OK)b->cancelPending();
            return b->cancelRequested? (hr==S_OK?E_ABORT:hr):hr;
        }
        if(!b->executor.matches(ctx)||!interval||interval<=b->last||
           interval>UINT64(UINT(-1))-b->frameBase||b->pending){
            // A refused same-owner capture cannot leave a stale pending
            // snapshot eligible for a later compose.
            b->cancelPending();return E_INVALIDARG;
        }
        // Explicit isolated DLAA/SR has no publication path. Do not keep
        // copying native inputs after its bounded attempt was consumed.
        if(b->unjitteredEvaluationOnly&&!b->isolatedBudget.canCaptureIsolatedSr())return S_FALSE;
        if(!b->published||interval!=b->published+1)b->session->invalidateHistory();
        b->last=interval;b->matrixInterval=b->cameraInterval=0;
        const UINT index=b->frameBase+static_cast<UINT>(interval);
        if(b->cancelRequested)return E_ABORT;
        const auto hr=b->executor.captureDuniaDepthMotion(*b->session,index,depth,motion,true,true,b->incomingMotion,true);
        if(hr==S_OK){b->lastIndex=index;if(!b->cancelRequested)b->pending=interval;}
        else b->cancelPending();
        return hr==S_OK&&b->cancelRequested?E_ABORT:hr;
    }
    static HRESULT WINAPI matrix(void* u,UINT64 interval,const float* words) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||b->callbackBusy||b->cancelFault||!words||!interval||b->pending!=interval||b->matrixInterval)return E_INVALIDARG;
        for(unsigned i=0;i<16;++i)if(!std::isfinite(words[i]))return E_INVALIDARG;
        std::memcpy(b->matrixWords.data(),words,16*sizeof(float));b->matrixInterval=interval;return S_OK;
    }
    static HRESULT WINAPI camera(void* u,UINT64 interval,const float* words) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||b->callbackBusy||b->cancelFault||!words||!interval||b->pending!=interval)return E_INVALIDARG;
        if(b->viewportTrial||b->unjitteredEvaluationOnly||b->permissiveDiagnostic){
            if(b->matrixInterval!=interval)return E_INVALIDARG;
            std::array<float,232> candidate{};std::memcpy(candidate.data(),words,sizeof(candidate));
            if(b->permissiveDiagnostic){
                if(!b->projectionWitness)return E_INVALIDARG;
                unsigned mask{};
                const bool prototype=fc4native::privatePrototypeLiveBuilt();
                bool matched=b->projectionWitness->matchesDiagnosticTemporalCandidate(interval,candidate,
                    b->matrixWords,b->width,b->height,prototype?&mask:nullptr);
                // The raster observer and accepted temporal draw can retain
                // different previous poses. Try the latter only against the
                // same current raster, shifts and independent native matrix.
                // Never replace or hide a distinct valid temporal match.
                std::array<float,232> retained{};
                if(prototype&&!(mask&1u)&&b->projectionWitness->readDiagnosticTemporalWitness(
                    interval,candidate,b->matrixWords,b->width,b->height,retained)){
                    if(matched&&!fc4native::nativeCameraDecoderWordsAgree(candidate.data(),retained.data())&&
                       !equivalentDiagnosticTemporalCamera(candidate,retained,b->matrixWords,b->width,b->height)){
                        cameraSelectionTrace.event(L".ngx-camera-selection.log",5,"diagnostic_camera_distinct_matches",E_INVALIDARG);
                        return E_INVALIDARG;
                    }
                    if(!matched){
                        candidate=retained;matched=true;
                        cameraSelectionTrace.event(L".ngx-camera-selection.log",6,"diagnostic_camera_retained_temporal_witness");
                    }
                }
                if(!matched){
                    if(prototype){
                        char label[112]{};
                        std::snprintf(label,sizeof(label),"diagnostic_camera_candidate_refused interval=%llu mask=%u",
                            static_cast<unsigned long long>(interval),mask);
                        cameraSelectionTrace.event(L".ngx-camera-selection.log",mask,label,S_FALSE);
                    }
                    return S_FALSE;
                }
            }else if(!matchesDuniaCenteredCamera(candidate,b->matrixWords,b->width,b->height))return S_FALSE;
            if(b->cameraInterval){
                // Reprojection alone can be identical for different absolute
                // poses. Never choose arbitrarily among distinct matches.
                if(b->cameraInterval!=interval)return E_INVALIDARG;
                if(fc4native::nativeCameraDecoderWordsAgree(b->cameraWords.data(),candidate.data()))return S_OK;
                if(b->permissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()){
                    if(equivalentDiagnosticTemporalCamera(b->cameraWords,candidate,b->matrixWords,b->width,b->height)){
                        cameraSelectionTrace.event(L".ngx-camera-selection.log",4,"diagnostic_camera_redundant_inverse_equivalent");
                        return S_OK;
                    }
                    cameraSelectionTrace.event(L".ngx-camera-selection.log",5,"diagnostic_camera_distinct_matches",E_INVALIDARG);
                }
                return E_INVALIDARG;
            }
            b->cameraWords=candidate;b->cameraInterval=interval;return S_OK;
        }else if(b->cameraInterval)return E_INVALIDARG;
        std::memcpy(b->cameraWords.data(),words,232*sizeof(float));b->cameraInterval=interval;return S_OK;
    }
    static HRESULT WINAPI compose(void* u,ID3D11DeviceContext* ctx,UINT64 interval,
        ID3D11ShaderResourceView* scene,ID3D11RenderTargetView* color,ID3D11RenderTargetView* luma) noexcept {
        auto* b=static_cast<Binding*>(u);
        if(!b||!b->owns()||!b->session||b->callbackBusy||b->cancelFault)return E_INVALIDARG;
        CallbackScope callbackScope(*b);
        auto note=[&](unsigned id,const char* label,HRESULT value=S_OK) noexcept {
            if(b->viewportTrial||b->unjitteredEvaluationOnly||b->permissiveDiagnostic)composeTrace.event(L".ngx-compose.log",id,label,value);
        };
        auto reject=[&](HRESULT hr){b->cancelPending();return hr;};
        auto refuse=[&](unsigned id,const char* label,HRESULT hr=E_INVALIDARG){note(id,label,hr);return reject(hr);};
        note(0,"compose_callback_enter");
        if(!b->executor.matches(ctx)||!interval||b->pending!=interval||b->last!=interval||
           b->matrixInterval!=interval||b->cameraInterval!=interval||!scene||!color||!luma)return refuse(1,"compose_callback_ownership");
        try{
            const UINT index=b->frameBase+static_cast<UINT>(interval);
            NativeDlaaEvidence e{};
            float preExposure{};
            if(b->provider(b->user,ctx,index,&e)!=S_OK||
               e.permissiveDiagnostic!=b->permissiveDiagnostic||e.incomingMotion.cameraOnly!=b->permissiveDiagnostic||
               (b->permissiveDiagnostic&&(!acceptsArchivedNativeTrial(e.experimentalAssumptions)||e.isolatedEvaluationOnly||e.incomingMotion.objectMotionVerified))||
               (e.experimentalAssumptions&&(!b->geometryFrame||!acceptsArchivedNativeTrial(e.experimentalAssumptions)))||
               ((b->unjitteredEvaluationOnly||b->viewportTrial)&&!acceptsArchivedNativeTrial(e.experimentalAssumptions))||
               (e.isolatedEvaluationOnly&&!(b->unjitteredEvaluationOnly||b->viewportTrial))||
               (b->unjitteredEvaluationOnly&&!e.isolatedEvaluationOnly)||
               !nativeDlaaSceneWriterAllowed(e.isolatedEvaluationOnly,
                   b->geometryFrame&&(b->viewportTrial||b->unjitteredEvaluationOnly)&&acceptsArchivedNativeTrial(e.experimentalAssumptions),
                   !e.privateSceneWriterUnverified)||
               !resolveNativeSceneExposure(e.linearNonPreExposedScene,e.exposure,index,preExposure)||!e.safeBoundary||!e.hudSeparate||!e.resolutionSeparated||
               !e.routeVerified||!e.geometryVerified||!e.sameColorEncoding||!e.auxiliaryInputsVerified||
               e.frame.nativeResolution!=b->nativeResolution||e.frame.frame!=index||
               e.frame.renderWidth!=b->width||e.frame.renderHeight!=b->height||
               e.frame.outputWidth!=b->outputWidth||e.frame.outputHeight!=b->outputHeight||
               (!b->nativeResolution&&!nativeSrEvidenceAllowed(b->privateSrComposition,b->unjitteredEvaluationOnly,
                   e.isolatedEvaluationOnly,e.experimentalAssumptions))||
               (!b->geometryFrame&&(e.convention.storage!=MatrixStorage::columnMajor||
                   e.convention.jitterUnits!=JitterUnits::verifiedRaster||
                   !e.frame.rasterProjectionVerified||!e.frame.jitterAppliedVerified)))return refuse(2,"compose_provider_contract");
            DuniaTemporalRaw temporal{};temporal.currentToPrev=b->matrixWords;
            CameraTransforms camera{};
            const auto verifiedRaster=e.frame.rasterProjection;
            const auto verifiedRasterFrame=e.frame.rasterProjectionFrame;
            if(b->geometryFrame&&((e.frame.cameraFrame&&e.frame.cameraFrame!=index)||
               (e.frame.depthInverted!=sl::Boolean::eInvalid&&e.frame.depthInverted!=sl::Boolean::eTrue)))
                return refuse(3,"compose_camera_frame");
            if(!deriveDuniaNativeCamera(b->cameraWords,camera,e.frame,temporal))return refuse(4,"compose_camera_decode");
            if(b->viewportTrial||b->unjitteredEvaluationOnly){
                // Require the original camera and previous projection to
                // be centered, with native pixel offsets zero. Reuse the
                // existing numeric contract only; no buffer is uploaded.
                std::array<float,232> centered{};
                if(!prepareDuniaRasterJitter(b->cameraWords,b->width,b->height,{0,0},centered))return refuse(5,"compose_native_center");
                if((b->viewportTrial&&!e.isolatedEvaluationOnly)!=(e.incomingMotion.objectConvention==DuniaObjectMotionConvention::currentViewportShifted))return refuse(6,"compose_object_convention");
            }
            bool rasterCovered=true,diagnosticRaster=false;
            if(b->incomingMotion){
                // The original geometry CB is not mutated by the scoped
                // scratch path. Use independently attested actual raster.
                sl::float2 offset{};
                if((!e.incomingMotion.objectMotionVerified&&!b->permissiveDiagnostic)||!e.incomingMotion.denseValid)return refuse(7,"compose_motion_evidence");
                if(b->geometryFrame){
                    // The combined route seals exact main-depth identity and
                    // the per-draw policy attests actual application. Use that
                    // offset with the decoded original projection, not a
                    // second uncorrelated provider-supplied raster matrix.
                    float applied[2]{};
                    const auto rasterStatus=b->geometryFrame(ctx,interval,applied);
                    diagnosticRaster=b->permissiveDiagnostic&&rasterStatus==FC4_NATIVE_DIAGNOSTIC_RASTER;
                    if((b->permissiveDiagnostic?!diagnosticRaster:!nativeDlaaRasterInputAllowed(rasterStatus,b->viewportTrial||b->unjitteredEvaluationOnly,
                           e.isolatedEvaluationOnly,applied[0],applied[1]))||
                       !std::isfinite(applied[0])||!std::isfinite(applied[1])||
                       (e.isolatedEvaluationOnly&&(applied[0]!=0.f||applied[1]!=0.f)))
                        return refuse(8,"compose_raster_projection");
                    if(b->viewportTrial||b->unjitteredEvaluationOnly){
                        // These routes never modify the camera CB.
                        if(!applyProjectionJitter(camera.viewToClip,b->width,b->height,{applied[0],applied[1]},e.frame.rasterProjection))
                            return refuse(8,"compose_raster_projection");
                    }else{
                        // Projection substitution corrects the object PS
                        // pixel offset itself; do not subtract viewport
                        // jitter a second time in motion reconstruction.
                        if(e.incomingMotion.objectConvention!=DuniaObjectMotionConvention::unjittered)
                            return refuse(6,"compose_object_convention");
                        // Replay the same deterministic patch on the
                        // captured original camera bytes. This is a
                        // numerical join, not proof of per-draw coverage.
                        if((b->permissiveDiagnostic&&!b->projectionWitness)||
                           (b->projectionWitness&&!(b->permissiveDiagnostic?
                               b->projectionWitness->matchesDiagnosticCamera(interval,b->cameraWords,b->width,b->height):
                               b->projectionWitness->matchesPublicationCamera(interval,b->cameraWords,b->width,b->height))))
                            return refuse(4,"compose_projection_camera_mismatch");
                        std::array<float,232> patched{};
                        if(!prepareDuniaRasterJitter(b->cameraWords,b->width,b->height,{applied[0],applied[1]},patched,&e.frame.rasterProjection))
                            return refuse(8,"compose_raster_projection");
                    }
                    rasterCovered=rasterStatus==S_OK&&!b->permissiveDiagnostic;
                    e.frame.rasterProjectionFrame=index;
                    e.frame.rasterProjectionVerified=e.frame.jitterAppliedVerified=true;
                    if(!confirmDuniaNativeConvention(temporal,camera,e.frame,e.convention))
                        return refuse(9,"compose_temporal_matrix_convention");
                    const bool motionContract=b->permissiveDiagnostic?
                        completeDuniaCameraOnlyDiagnosticMotionContract(e.frame,e.convention,b->permissiveDiagnostic,e.incomingMotion.denseValid):
                        completeDuniaReconstructedMotionContract(e.frame,e.convention,e.incomingMotion.objectMotionVerified,e.incomingMotion.denseValid);
                    if(!motionContract)return refuse(21,"compose_temporal_motion_contract");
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
            if(!producer)return refuse(10,"compose_producer_missing");
            const bool vertexReady=b->vertex(ctx,vs.GetAddressOf())==S_OK&&vs;
            if(!vertexReady)note(11,"compose_publication_vertex",E_INVALIDARG);
            D3DPostFxTargets targets;targets.colorRtv=color;targets.luminanceRtv=luma;
            ComPtr<ID3D11Resource> cr,lr;color->GetResource(cr.GetAddressOf());luma->GetResource(lr.GetAddressOf());
            const bool targetsReady=cr&&lr&&SUCCEEDED(cr.As(&targets.color))&&SUCCEEDED(lr.As(&targets.luminance));
            if(!targetsReady)note(12,"compose_publication_targets",E_INVALIDARG);
            D3DPostFxRoute route{producer.Get(),b->reconstructed.Get(),&targets,4,0,true,true,true,true,vs.Get(),true,false};
            const bool isolatedSr=!b->nativeResolution&&b->unjitteredEvaluationOnly;
            if(b->privateSrComposition&&!isolatedSr){
                if(!e.privateSrPublicationVerified)return refuse(12,"compose_private_sr_contract");
                route.privateOutput=&b->privatePostFx;route.privateOutputVerified=true;
            }
            bool publicationReady=false;
            if(!isolatedSr&&vertexReady&&targetsReady){
                const auto check=b->executor.preflightSplitPostFx(*b->session,index,scene,b->output.Get(),route);
                publicationReady=b->permissiveDiagnostic?
                    (diagnosticRaster&&check.outcome==Outcome::ready&&!e.privateSceneWriterUnverified):
                    nativeDlaaPublicationReady(rasterCovered,check.outcome==Outcome::ready,!e.privateSceneWriterUnverified);
                if(check.outcome!=Outcome::ready)note(13,check.stage?check.stage:"compose_publication_preflight",static_cast<HRESULT>(check.outcome));
            }
            // The functional viewport trial no longer evaluates without
            // complete publication prerequisites. Explicit evaluation-only
            // mode retains the bounded nonpublishing bring-up exception.
            if(e.privateSceneWriterUnverified)note(20,"compose_isolated_copied_scene_unverified",S_FALSE);
            if(!rasterCovered)note(23,b->permissiveDiagnostic?"compose_diagnostic_partial_raster":"compose_isolated_raster_uncovered",S_FALSE);
            if(!nativeDlaaFunctionalEvaluationAllowed(b->viewportTrial,e.isolatedEvaluationOnly,publicationReady))
                return refuse(14,"compose_publication_required",S_FALSE);
            if(!b->session->setFrameDelta(index,e.frameDeltaMs))return refuse(15,"compose_delta_rejected");
            // Consume the bounded blocked attempt before any GPU submission.
            // A failed stage is not a reason to retry without new proof.
            if(!b->isolatedBudget.allow(e.isolatedEvaluationOnly,publicationReady,b->unjitteredEvaluationOnly))
                return refuse(22,"compose_isolated_budget_exhausted",S_FALSE);
            D3DFrame frame{};frame.output=b->output.Get();frame.index=index;frame.cameraOnlyDiagnostic=b->permissiveDiagnostic;
            frame.semanticsVerified=frame.safeBoundary=frame.resolutionSeparated=frame.hudSeparate=true;
            frame.hdr=frame.autoExposure=true;frame.preExposure=preExposure;
            // FC5-style private input ownership: color, depth and motion
            // are isolated from native resources before SDK evaluation.
            // Keep the exact native scene solely as the publication join.
            if(b->cancelRequested)return reject(E_ABORT);
            const auto stage=b->executor.stageDuniaSplitPostFx(*b->session,frame,scene,temporal,e.convention,camera,e.frame,producer.Get(),true,b->incomingMotion?&e.incomingMotion:nullptr,false);
            if(stage.outcome!=Outcome::ready)return refuse(16,stage.stage?stage.stage:"compose_evaluation_stage",E_FAIL);
            // A cancellation during SDK evaluation cannot be overwritten by
            // a successful evaluation return or grant a new native draw.
            if(b->cancelRequested||!b->session->currentEvaluatedFrame(index))return reject(E_ABORT);
            // Bring-up is an isolated NGX evaluation, never an image
            // replacement. The original native compose runs once; discard
            // the private output/history. The explicit result acknowledges
            // evaluation without suppressing native composition.
            if(e.isolatedEvaluationOnly){
                OutputDebugStringA("FC4 native unjittered evaluation succeeded; original composition retained");
                note(17,publicationReady?"compose_isolated_and_publication_ready":"compose_isolated_publication_blocked",publicationReady?S_OK:S_FALSE);
                return reject(nativeDlaaIsolatedResult(publicationReady,b->unjitteredEvaluationOnly));
            }
            const auto result=b->executor.publishPostFx(*b->session,index,route,true,true);
            if(result.outcome!=Outcome::rendered)return refuse(18,result.stage?result.stage:"compose_publish_failed",E_FAIL);
            // The native replacement draw has already been submitted.
            // Preserve its return status (no duplicate native draw), but
            // never renew publication/history after a nested cancellation.
            if(b->cancelRequested||!b->session->currentEvaluatedFrame(index)){
                b->cancelPending();
                return b->privateSrComposition?E_ABORT:FC4_NATIVE_SUBMITTED_CANCELLED;
            }
            b->lastPublishedCamera=camera;
            b->pending=b->matrixInterval=b->cameraInterval=0;b->published=interval;
            return b->privateSrComposition?FC4_NATIVE_PRIVATE_COMPOSED:S_OK;
        }catch(...){return refuse(19,"compose_exception",E_FAIL);}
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
    NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,UINT base,bool quiet,const DuniaProjectionWitness* projectionWitness,bool permissiveDiagnostic) noexcept {
    if(!install||!read||!geometry.draw.apply||!geometry.begin||!geometry.seal)return E_INVALIDARG;
    return attachImpl(session,c,chain,nullptr,vertex,user,provider,base,quiet,true,install,read,&geometry,projectionWitness,permissiveDiagnostic);
}
HRESULT NativeDlaaSession::attachImpl(FrameSession& session,ID3D11DeviceContext* c,IDXGISwapChain* chain,
    NativeDlaaInstaller install,NativeDlaaVertex vertex,void* user,NativeDlaaProvider provider,
    UINT base,bool quiet,bool incomingMotion,NativeDlaaCombinedInstaller combinedInstall,
    NativeDlaaGeometryFrame geometryFrame,const FC4NativeCombinedGeometry* geometry,const DuniaProjectionWitness* projectionWitness,bool permissiveDiagnostic) noexcept {
    if(binding_||!quiet||!c||!chain||(!install&&!combinedInstall)||!vertex||!provider||base==UINT(-1)||base<highWater_||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    const bool native=session.nativeResolutionMode();
    const bool explicitSr=geometry&&(geometry->renderWidth||geometry->renderHeight);
    if(permissiveDiagnostic&&(!fc4native::privatePermissiveBuilt()||!fc4native::privatePermissiveRequested()||!native||!geometry||
        !combinedInstall||!geometryFrame||!incomingMotion||!projectionWitness||geometry->viewportTrial||geometry->unjitteredEvaluationOnly||geometry->privateSrComposition))return E_INVALIDARG;
    if(native==explicitSr||(!native&&(!combinedInstall||!geometryFrame||!incomingMotion||
        geometry->viewportTrial||(geometry->unjitteredEvaluationOnly&&!geometry->privateSrComposition))))return E_INVALIDARG;
    try{
        sl::DLSSOptimalSettings settings{};
        ComPtr<ID3D11Device> d,chainDevice;c->GetDevice(d.GetAddressOf());
        ComPtr<ID3D11Texture2D> back;
        if(!d||FAILED(chain->GetDevice(IID_PPV_ARGS(chainDevice.GetAddressOf())))||!same(d.Get(),chainDevice.Get())||
           !session.preparedSettings(settings)||FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()))))return E_INVALIDARG;
        D3D11_TEXTURE2D_DESC desc{};back->GetDesc(&desc);back.Reset();
        if(!compatibleModeGeometry(settings.optimalRenderWidth,settings.optimalRenderHeight,desc.Width,desc.Height,native)||
           (!native&&(geometry->renderWidth!=settings.optimalRenderWidth||geometry->renderHeight!=settings.optimalRenderHeight))||
           desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||desc.SampleDesc.Count!=1||desc.SampleDesc.Quality)return E_INVALIDARG;
        auto next=std::make_unique<Binding>();next->session=&session;next->owner=GetCurrentThreadId();
        next->width=settings.optimalRenderWidth;next->height=settings.optimalRenderHeight;
        next->outputWidth=desc.Width;next->outputHeight=desc.Height;next->nativeResolution=native;
        next->frameBase=base;next->chain=chain;
        next->provider=provider;next->user=user;next->install=install;next->vertex=vertex;next->incomingMotion=incomingMotion;
        next->combinedInstall=combinedInstall;next->geometryFrame=geometryFrame;next->projectionWitness=projectionWitness;
        next->unjitteredEvaluationOnly=geometry&&geometry->unjitteredEvaluationOnly==TRUE;
        next->viewportTrial=geometry&&geometry->viewportTrial==TRUE;
        next->permissiveDiagnostic=permissiveDiagnostic;
        next->privateSrComposition=geometry&&geometry->privateSrComposition==TRUE;
        if(next->privateSrComposition&&native)return E_INVALIDARG;
        const bool privatePostFx=next->privateSrComposition&&!next->unjitteredEvaluationOnly;
        const auto plan=nativeTexturePlan(next->width,next->height,next->outputWidth,next->outputHeight,incomingMotion,privatePostFx);
        if(!plan.total())return E_INVALIDARG;
        // Two owner-thread budget snapshots at attachment only. SDK
        // initialization may already have allocated memory; do not
        // attribute the whole process usage or its delta to these textures.
        if(combinedInstall)noteNativeMemory(d.Get(),plan,false);
        auto hr=next->executor.initialize(c,d.Get());if(hr!=S_OK)return hr;
        // Allocate all reconstruction inputs and compile the camera-motion
        // program before installing callbacks or admitting geometry.
        hr=next->executor.prepareNativeInputStorage(next->width,next->height,incomingMotion);if(hr!=S_OK)return hr;
        if(next->executor.inputStorageBytes()!=plan.inputs)return E_UNEXPECTED;
        hr=createDlssOutput(d.Get(),desc.Width,desc.Height,next->output.GetAddressOf());if(hr!=S_OK)return hr;
        hr=d->CreateShaderResourceView(next->output.Get(),nullptr,next->reconstructed.GetAddressOf());if(FAILED(hr))return hr;
        if(privatePostFx){
            hr=createSingleSamplePostFxTargets(d.Get(),desc.Width,desc.Height,next->privatePostFx);if(hr!=S_OK)return hr;
        }
        if(combinedInstall)noteNativeMemory(d.Get(),plan,true);
        next->callbacks={next.get(),Binding::capture,Binding::compose,Binding::cancel,
            next->privateSrComposition&&!next->unjitteredEvaluationOnly?Binding::privateColor:nullptr};
        hr=combinedInstall?combinedInstall(chain,&next->callbacks,Binding::matrix,Binding::camera,geometry):
            install(chain,&next->callbacks,Binding::matrix,Binding::camera);
        if(hr!=S_OK)return hr;
        session.invalidateHistory();binding_=std::move(next);return S_OK;
    }catch(...){return E_FAIL;}
}
HRESULT NativeDlaaSession::detach(bool quiet) noexcept {
    if(!binding_)return S_FALSE;
    if(!quiet||!binding_->owns()||binding_->callbackBusy)return E_INVALIDARG;
    if(binding_->cancelFault)return E_UNEXPECTED; // retain storage on unresolved cancellation
    const auto hr=binding_->combinedInstall?binding_->combinedInstall(nullptr,nullptr,nullptr,nullptr,nullptr):
        binding_->install(nullptr,nullptr,nullptr,nullptr);
    if(hr!=S_OK)return hr;
    binding_->cancelPending();
    if(binding_->cancelFault)return E_UNEXPECTED;
    if(binding_->lastIndex>highWater_)highWater_=binding_->lastIndex;
    binding_.reset();return S_OK;
}
}
#endif
