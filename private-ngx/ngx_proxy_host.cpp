#include "ngx_proxy_host.hpp"
#include "../native-runtime/private_permissive_policy.hpp"
#include "ngx_frame_session.hpp"
#include "ngx_call_gate.hpp"
#include "../src/render_geometry.hpp"
#include "../native-runtime/game_build_guard.hpp"
#include "../native-runtime/native_geometry_frame.hpp"
#include "../native-runtime/scoped_viewport_jitter.hpp"
#include "../native-runtime/startup_trace.hpp"
#include <memory>
#include <atomic>
namespace {
using namespace fc4;
fc4native::StartupTrace hostTrace,adapterTrace,cameraPairTrace,patchAuditTrace;
// Private trace: one bounded pair per process; no additional GPU access.
void traceCameraPair(const DuniaCameraPair& pair,const FC4NativeGeometryDraw& info,
    UINT64 referenceOrdinal,const char* referenceVs,const char* referencePs) noexcept {
    char label[208]{};
    std::snprintf(label,sizeof(label),"pair interval=%llu reference_ordinal=%llu candidate_ordinal=%llu upload=%llu width=%u height=%u",
        static_cast<unsigned long long>(pair.interval),static_cast<unsigned long long>(referenceOrdinal),
        static_cast<unsigned long long>(info.ordinal),static_cast<unsigned long long>(pair.candidateUpload),info.width,info.height);
    cameraPairTrace.event(L".ngx-camera-pair.log",0,label);
    std::snprintf(label,sizeof(label),"reference_vs_%.64s_ps_%.64s",referenceVs,referencePs);
    cameraPairTrace.event(L".ngx-camera-pair.log",1,label);
    std::snprintf(label,sizeof(label),"candidate_vs_%.64s_ps_%.64s",info.vertexSha256,info.pixelSha256);
    cameraPairTrace.event(L".ngx-camera-pair.log",2,label);
    unsigned id=3;
    for(unsigned side=0;side<2;++side){
        const auto& words=side?pair.candidate:pair.reference;
        unsigned k=0;
        for(const auto& group:duniaCameraWordGroups){
            int n=std::snprintf(label,sizeof(label),"%s_%u",side?"candidate":"reference",group.offset);
            for(unsigned j=0;j<group.count;++j,++k){
                if(n<0||static_cast<size_t>(n)>=sizeof(label))return;
                const int added=std::snprintf(label+n,sizeof(label)-static_cast<size_t>(n),"_%08x",unsigned(words[k]));
                if(added!=9)return;
                n+=added;
            }
            cameraPairTrace.event(L".ngx-camera-pair.log",id++,label);
        }
    }
}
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
    UINT frameBase{},width{},height{},outputWidth{},outputHeight{};
    bool nativeResolution{true};
    bool qualificationOnly{},qualificationAttached{};
    // No copy, evaluation or publication is possible through these sinks.
    static HRESULT WINAPI qualificationCapture(void*,ID3D11DeviceContext*,UINT64,ID3D11UnorderedAccessView*,ID3D11ShaderResourceView*) noexcept {
        hostTrace.event(L".ngx-host.log",16,"qualification_unexpected_capture",E_UNEXPECTED);return E_UNEXPECTED;
    }
    static HRESULT WINAPI qualificationCompose(void*,ID3D11DeviceContext*,UINT64,ID3D11ShaderResourceView*,ID3D11RenderTargetView*,ID3D11RenderTargetView*) noexcept {
        hostTrace.event(L".ngx-host.log",17,"qualification_unexpected_compose",E_UNEXPECTED);return E_UNEXPECTED;
    }
    static HRESULT WINAPI qualificationWords(void*,UINT64,const float*) noexcept {
        hostTrace.event(L".ngx-host.log",18,"qualification_unexpected_words",E_UNEXPECTED);return E_UNEXPECTED;
    }
    static void WINAPI qualificationCancel(void*) noexcept {}
    UINT64 motionInterval{},trialSealedInterval{};
    UINT trialAssumptions{};
    bool unjitteredEvaluationOnly{},viewportTrial{},viewportPhaseKnown{},viewportPreflight{},permissiveDiagnostic{};
    ComPtr<IUnknown> motionTarget,pendingMotionTarget;
    fc4native::ProjectionDrawPhase projectionPhase;
    UINT64 referenceInterval{},referenceOrdinal{};
    std::array<char,65> referenceVs{},referencePs{};
    bool cameraPairWritten{};
    static bool exactWaterPair(const FC4NativeGeometryDraw& info) noexcept {
        return info.vertexClass==2&&info.depthOnlyVerified==TRUE&&info.preflightOnly==TRUE&&
            !info.vertexSha256[64]&&!info.pixelSha256[64]&&
            std::string_view(info.vertexSha256,64)=="131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c"&&
            std::string_view(info.pixelSha256,64)=="89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0";
    }
    static HRESULT WINAPI policy(void* p,const FC4NativeGeometryDraw* info,sl::float2* offset) noexcept {
        auto& h=*static_cast<Host*>(p);
        auto refuse=[&](unsigned id,const char* reason) noexcept {if(h.trialAssumptions)hostTrace.event(L".ngx-host.log",id,reason,S_FALSE);return S_FALSE;};
        if(h.unjitteredEvaluationOnly||!info||!offset||!info->fixedJitter||h.owner!=GetCurrentThreadId()||
           (info->preflightOnly&&(!h.trialAssumptions||h.admit))||
           (info->vertexClass!=1&&info->vertexClass!=2&&info->vertexClass!=3&&info->vertexClass!=4&&info->vertexClass!=5&&info->vertexClass!=7&&info->vertexClass!=8&&info->vertexClass!=9&&info->vertexClass!=10&&info->vertexClass!=11&&info->vertexClass!=12&&info->vertexClass!=13&&info->vertexClass!=14))return refuse(0,"policy_geometry_identity_or_owner");
        if(h.trialAssumptions&&(!h.projectionPhase.matches(*info)||h.motionInterval!=info->interval))
            return refuse(0,"policy_projection_frame_contract");
        if((info->vertexClass==4||info->vertexClass==5||info->vertexClass==11)&&(!h.trialAssumptions||h.admit||!info->geometry||
            info->viewportZeroVerified!=TRUE||(info->vertexClass==4?info->depthOnlyVerified!=TRUE:info->depthOnlyVerified!=FALSE)))return refuse(0,"policy_geometry_identity_or_owner");
        if(info->vertexClass==12&&(!h.trialAssumptions||h.admit||!info->geometry||
           !info->projectionHull||!info->projectionDomain||info->depthOnlyVerified!=TRUE||
           info->viewportZeroVerified!=TRUE||h.trialSealedInterval==info->interval))
            return refuse(0,"policy_tessellated_geometry_depth");
        if(info->vertexClass==8&&(!h.trialAssumptions||h.admit||info->geometry||
           !info->projectionHull||!info->projectionDomain||info->depthOnlyVerified!=TRUE||
           info->viewportZeroVerified!=TRUE||h.trialSealedInterval==info->interval))
            return refuse(0,"policy_domain_depth_identity_or_owner");
        if((info->vertexClass==8||info->vertexClass==12)&&
           ((info->projectionCoveragePixel!=FALSE&&info->projectionCoveragePixel!=TRUE)||
            bool(info->pixel)!=(info->projectionCoveragePixel==TRUE)||
            (info->pixel&&(!info->pixelSha256[0]||info->pixelSha256[64]))))
            return refuse(7,"policy_tessellation_coverage_pixel");
        if((info->vertexClass==10||info->vertexClass==14)&&(!h.trialAssumptions||h.admit||
            !fc4native::archivedMotionPair(*info)))
            return refuse(0,"policy_domain_motion_identity_or_owner");
        if(info->vertexClass==7||info->vertexClass==9||info->vertexClass==11||info->vertexClass==13){
            const bool beforeSeal=!h.projectionPhase.sealed&&!h.trialSealedInterval;
            if(!h.trialAssumptions||h.admit||h.motionInterval!=info->interval||
               !fc4native::projectionMaterialPair(*info,beforeSeal))return refuse(5,"policy_projection_material");
            // Only the host's independently checked phase may authorize
            // writable depth. The transport rechecks mutable raster state.
            h.binding.materialBeforeSeal=beforeSeal;
            // Never reserve a motion target. A reflected camera b0 is
            // rechecked above; only exact compensated XY can substitute it.
        }else if(h.admit){
            if(h.admit(h.user,info)!=S_OK)return S_FALSE;
        }else if(h.trialSealedInterval==info->interval&&info->interval){
            // Late color-only geometry uses the same shader/camera patch
            // but must neither replace the sealed motion target nor add
            // a new depth witness. Recheck current OM state here.
            if(!h.trialAssumptions||h.motionInterval!=info->interval||
               !fc4native::projectionLateColorAllowed(*info,bool(h.motionTarget),h.permissiveDiagnostic))
                return refuse(6,"policy_late_projection_color");
            h.binding.readOnlyMotionColor=true;
        }else if(info->depthOnlyVerified){
            if(!h.trialAssumptions||!info->viewportZeroVerified||
               h.motionInterval!=info->interval||
               (info->projectionCoveragePixel!=FALSE&&info->projectionCoveragePixel!=TRUE)||
               (info->projectionCoveragePixel&&(!info->pixel||!info->pixelSha256[0]||info->pixelSha256[64]))||
               !fc4native::depthOnlyRasterState(info->context,info->depth,info->pixel,info->projectionCoveragePixel==TRUE))return refuse(1,"policy_depth_only");
            // Depth-only geometry never reserves or proves a motion target.
        }else{
            const auto pairRefusal=fc4native::archivedMotionPairRefusal(*info);
            if(pairRefusal!=fc4native::MotionPairRefusal::none){
                if(h.trialAssumptions){
                    char label[176]{};
                    const auto reason=static_cast<unsigned>(pairRefusal);
                    std::snprintf(label,sizeof(label),"motion_pair_reason_%u_class_%u_vs_%.64s_ps_%.64s",
                        reason,info->vertexClass,info->vertexSha256,info->pixelSha256);
                    hostTrace.event(L".ngx-host.log",9+reason,label,S_FALSE);
                }
                return refuse(2,"policy_motion_shader_pair");
            }
            const auto admission=fc4native::projectionMotionAdmission(*info,h.trialAssumptions!=0);
            if(admission.target){
                if(h.motionInterval!=info->interval){h.motionInterval=info->interval;h.motionTarget.Reset();}
                if(h.motionTarget&&h.motionTarget.Get()!=admission.target.Get())return refuse(4,"policy_motion_target_changed");
                h.pendingMotionTarget=admission.target;
            }else if(!admission.readOnlyColor)return refuse(3,"policy_motion_mrt_or_raster");
            else h.binding.readOnlyMotionColor=true;
            // A color-only submission can count for geometry, not for
            // motion provenance. The seal still requires a real target.
        }
        *offset={info->jitter[0],info->jitter[1]};return S_OK;
    }
    static HRESULT WINAPI apply(void* p,const FC4NativeGeometryDraw* info,FC4NativeGeometrySubmit submit,void* u) noexcept {
        auto& h=*static_cast<Host*>(p);
        if(h.viewportTrial){
            sl::float2 expected{};
            if(!info||info->vertexClass!=6||h.owner!=GetCurrentThreadId()||!h.trialAssumptions||h.admit||
               info->interval!=h.motionInterval||!info->ordinal||info->fixedJitter!=TRUE||
               info->width!=h.width||info->height!=h.height||
               !nativeDlaaJitter(info->interval,h.width,h.height,expected)||
               info->jitter[0]!=expected.x||info->jitter[1]!=expected.y||
               (info->viewportLateColorOnly!=FALSE&&info->viewportLateColorOnly!=TRUE)||
               (info->preflightOnly!=FALSE&&info->preflightOnly!=TRUE)||
               (info->viewportLateColorOnly==TRUE)!=(h.trialSealedInterval==info->interval)||
               (info->viewportLateColorOnly&&info->viewportMotionTarget))return E_INVALIDARG;
            const bool preflight=info->preflightOnly==TRUE;
            if(h.viewportPhaseKnown&&h.viewportPreflight!=preflight)return E_INVALIDARG;
            if(info->viewportMotionTarget&&h.motionTarget&&h.motionTarget.Get()!=info->viewportMotionTarget)return preflight?E_INVALIDARG:S_FALSE;
            if((info->viewportZeroVerified!=FALSE&&info->viewportZeroVerified!=TRUE)||
               unsigned(bool(info->vertex))+unsigned(bool(info->geometry))+unsigned(bool(info->viewportDomain))>1||
               (info->viewportZeroVerified==TRUE)!=bool(info->vertex||info->geometry||info->viewportDomain))return E_INVALIDARG;
            const auto hr=fc4native::scopedViewportJitter(info->context,info->depth,h.width,h.height,expected.x,expected.y,true,submit,u,info->preflightOnly==TRUE,
                info->viewportZeroVerified==TRUE?info->vertex:nullptr,true,
                info->viewportZeroVerified==TRUE?info->geometry:nullptr,
                info->viewportZeroVerified==TRUE?info->viewportDomain:nullptr);
            // A private layout-only refusal still forwards the original
            // native draw. Its typed MRT4 witness is independent of
            // viewport coverage; a successful preflight draw remains
            // mandatory for the phase/seal, and the actual incoming SRV
            // identity is still matched during composition.
            if(hr==S_OK){h.viewportPhaseKnown=true;h.viewportPreflight=preflight;}
            fc4native::retainViewportMotionCandidate(h.motionTarget,info->viewportMotionTarget,hr,
                preflight,info->viewportLateColorOnly==TRUE);
            return hr;
        }
        // A failed candidate must not reserve MRT4 for this entire interval.
        // Commit the exact identity only after the synchronous draw succeeds.
        h.pendingMotionTarget.Reset();
        const bool privatePreflight=h.trialAssumptions&&!h.admit&&info&&
            h.owner==GetCurrentThreadId()&&info->preflightOnly==TRUE;
        h.binding.captureCameraPair=privatePreflight&&!h.cameraPairWritten&&
            h.referenceInterval==info->interval&&h.referenceOrdinal&&h.referenceOrdinal<info->ordinal&&exactWaterPair(*info);
        const auto hr=DuniaNativeJitterBinding::apply(&h.binding,info,submit,u);
        const bool capture=h.binding.captureCameraPair;
        h.binding.captureCameraPair=false;
        if(privatePreflight&&hr==S_OK&&h.referenceInterval!=info->interval){
            h.referenceInterval=info->interval;h.referenceOrdinal=info->ordinal;
            std::memcpy(h.referenceVs.data(),info->vertexSha256,65);
            std::memcpy(h.referencePs.data(),info->pixelSha256,65);
        }
        if(capture&&FAILED(hr)&&!h.binding.refusal){
            const auto& pair=h.jitter.lastCameraPair();
            if(pair.interval==info->interval&&pair.candidateUpload){
                h.cameraPairWritten=true;
                traceCameraPair(pair,*info,h.referenceOrdinal,h.referenceVs.data(),h.referencePs.data());
            }
        }
        // One fresh successful upload per mode. This records the actual
        // CPU mirror versus the exact scratch payload, not GPU readback.
        // No addresses or camera values leave the owner process.
        if(hr==S_OK&&h.trialAssumptions&&!h.admit&&info&&h.owner==GetCurrentThreadId()){
            const auto& patch=h.jitter.lastPatchAudit();
            if(patch.epoch&&patch.allowed){
                char label[208]{};
                std::snprintf(label,sizeof(label),
                    "patch mode=%s interval=%llu ordinal=%llu epoch=%llu mask=%08x,%08x,%08x,%08x,%08x,%08x,%08x,%08x",
                    privatePreflight?"preflight":"submitted",static_cast<unsigned long long>(info->interval),
                    static_cast<unsigned long long>(info->ordinal),static_cast<unsigned long long>(patch.epoch),
                    unsigned(patch.changed[0]),unsigned(patch.changed[1]),unsigned(patch.changed[2]),unsigned(patch.changed[3]),
                    unsigned(patch.changed[4]),unsigned(patch.changed[5]),unsigned(patch.changed[6]),unsigned(patch.changed[7]));
                patchAuditTrace.event(L".ngx-patch-audit.log",privatePreflight?0u:1u,label);
            }
        }
        if(hr==S_OK&&h.pendingMotionTarget)h.motionTarget=h.pendingMotionTarget;
        if(h.trialAssumptions&&info)h.projectionPhase.submitted(*info,hr);
        if(h.trialAssumptions&&FAILED(hr))hostTrace.event(L".ngx-host.log",8,"jitter_adapter_failed",hr);
        // Two bounded examples: first hard adapter failure and first
        // policy refusal. Preserve the exact identity/class and subguard;
        // neither changes native fallback or projection coverage.
        if(h.trialAssumptions&&info&&hr!=S_OK){
            const char* reason=h.binding.refusal?h.binding.refusal:h.jitter.lastRefusal();
            char label[208]{};
            std::snprintf(label,sizeof(label),"j_%s_c%u_p%u_vs_%.64s_ps_%.64s",
                reason?reason:"other_hresult",info->vertexClass,unsigned(info->preflightOnly==TRUE),
                info->vertexSha256,info->pixelSha256);
            adapterTrace.event(L".ngx-jitter.log",FAILED(hr)?0u:1u,label,hr);
            // Only transport-owned camera refusal: a binding failure did
            // not enter drawFromUpload and may leave its prior diagnostics.
            const auto& m=h.jitter.lastMismatch();
            if(!h.binding.refusal&&m.available){
                std::snprintf(label,sizeof(label),
                    "cw_p%04x_i%04x_c%04x_t%04x_v%02x_o%x_r%x_w%04x_n%04x_f%u_vs_%.64s_ps_%.64s",
                    unsigned(m.projection),unsigned(m.inverseProjection),unsigned(m.combined),
                    unsigned(m.previousCombined),unsigned(m.viewport),unsigned(m.origin),unsigned(m.priorOrigin),
                    unsigned(m.view),unsigned(m.inverseView),unsigned(m.temporalConsumer),
                    info->vertexSha256,info->pixelSha256);
                adapterTrace.event(L".ngx-jitter.log",2,label,hr);
            }
        }
        h.pendingMotionTarget.Reset();return hr;
    }
    static HRESULT WINAPI beginFrame(void* p,UINT64 i,UINT w,UINT h,float* j) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!j||host.owner!=GetCurrentThreadId()||w!=host.width||h!=host.height||
           !i||i>UINT64(UINT(-1))-host.frameBase)return E_INVALIDARG;
        const bool privateProjection=host.trialAssumptions&&!host.viewportTrial&&!host.unjitteredEvaluationOnly;
        sl::float2 offset{};
        // Validate the next private projection interval before resetting
        // any target or seal. Do not reopen a frame that already began.
        if(privateProjection&&
           (!nativeDlaaJitter(i,w,h,offset)||!host.projectionPhase.begin(i,w,h,offset.x,offset.y)))return E_INVALIDARG;
        host.motionInterval=i;host.motionTarget.Reset();host.pendingMotionTarget.Reset();host.trialSealedInterval=0;
        host.viewportPhaseKnown=host.viewportPreflight=false;
        if(!privateProjection)host.projectionPhase.reset();
        if(host.unjitteredEvaluationOnly){j[0]=j[1]=0.f;return S_OK;}
        if(host.begin)return host.begin(host.user,i,w,h,j);
        if(!privateProjection&&!nativeDlaaJitter(i,w,h,offset))return E_INVALIDARG;
        j[0]=offset.x;j[1]=offset.y;return S_OK;
    }
    static HRESULT WINAPI sealFrame(void* p,UINT64 i,ID3D11Resource* depth,UINT64 draws,const float* j) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!j||!depth||!draws||host.owner!=GetCurrentThreadId())return E_INVALIDARG;
        if(host.unjitteredEvaluationOnly){if(j[0]!=0.f||j[1]!=0.f)return E_INVALIDARG;}
        else if(!host.begin){
            sl::float2 expected{};
            if(!nativeDlaaJitter(i,host.width,host.height,expected)||j[0]!=expected.x||j[1]!=expected.y)return E_INVALIDARG;
        }
        if(host.trialAssumptions){
            // NativeGeometryFrame already matched the actual main depth,
            // refused uncovered draws, and checked submitted jitter.
            // Complete geometry/field semantics remain trial hypotheses.
            if(!acceptsArchivedNativeTrial(host.trialAssumptions)||host.motionInterval!=i||
               (!host.unjitteredEvaluationOnly&&!host.permissiveDiagnostic&&!host.motionTarget)||(host.viewportTrial&&!host.viewportPhaseKnown)||
               host.trialSealedInterval)return S_FALSE;
            if(!host.viewportTrial&&!host.unjitteredEvaluationOnly&&
               !host.projectionPhase.seal(i,j,draws))return S_FALSE;
            host.trialSealedInterval=i;return S_OK;
        }
        return host.seal(host.user,i,depth,draws,j);
    }
    static HRESULT WINAPI provide(void* p,ID3D11DeviceContext* c,UINT index,NativeDlaaEvidence* e) noexcept {
        auto& host=*static_cast<Host*>(p);
        if(!e||index<=host.frameBase||host.owner!=GetCurrentThreadId())return E_INVALIDARG;
        const UINT64 interval=UINT64(index)-host.frameBase;
        float delta{};
        auto refuse=[&](unsigned id,const char* reason) noexcept {if(host.trialAssumptions)hostTrace.event(L".ngx-host.log",id,reason,S_FALSE);return S_FALSE;};
        // Reject before querying temporal resources if the independently
        // counted private projection submissions were not sealed.
        if(host.trialAssumptions&&!host.viewportTrial&&!host.unjitteredEvaluationOnly&&
           (!host.projectionPhase.canCompose(interval)||host.trialSealedInterval!=interval))
            return refuse(23,"compose_projection_phase");
        if(FC4ReadNativeFrameDelta(c,interval,&delta)!=S_OK)return refuse(20,"compose_frame_delta");
        // Unjittered bring-up relies on the existing exact typed depth /
        // incoming / corrected motion resource joins, not a per-draw MRT
        // producer allowlist. Object semantics remain explicit hypotheses.
        if(!host.admit&&!host.unjitteredEvaluationOnly&&!host.permissiveDiagnostic&&(host.motionInterval!=interval||!host.motionTarget||
           FC4MatchNativeIncomingMotion(c,interval,host.motionTarget.Get())!=S_OK))return refuse(21,"compose_motion_identity");
        // The default candidate policy also joins the actual compose t0
        // scene to its observed last writer. This is only structural
        // provenance; the external provider still attests linear encoding,
        // pre-exposure, full overwrite and semantic correctness.
        const bool isolated=host.trialAssumptions&&(host.unjitteredEvaluationOnly||
            (host.viewportTrial&&host.viewportPhaseKnown&&host.viewportPreflight));
        const bool privateViewport=host.viewportTrial&&!host.admit&&acceptsArchivedNativeTrial(host.trialAssumptions);
        const bool prototypeWriter=fc4native::prototypeStructuralSceneWriterAllowed(
            fc4native::privatePrototypeLiveBuilt(),host.permissiveDiagnostic,host.admit!=nullptr,
            acceptsArchivedNativeTrial(host.trialAssumptions));
        auto writerCandidate=[&](const FC4NativeSceneWriter& w) noexcept {
            return w.interval==interval&&((privateViewport||prototypeWriter)?fc4native::structuralSceneWriterCandidate(w):
                fc4native::archivedSceneWriterCandidate(w));
        };
        FC4NativeSceneWriter writer{};
        const HRESULT writerRead=host.admit?S_OK:FC4ReadNativeSceneWriter(c,&writer);
        const bool writerReady=host.admit||(writerRead==S_OK&&writerCandidate(writer));
        if(!writerReady){
            if(!nativeDlaaSceneWriterAllowed(isolated,acceptsArchivedNativeTrial(host.trialAssumptions),false)){
                if(prototypeWriter){
                    if(writerRead!=S_OK)return refuse(22,"compose_scene_writer_unavailable");
                    // The exact retained row was found but did not qualify.
                    // Bound the existing one-shot event; no extra GPU query.
                    char label[224]{};
                    std::snprintf(label,sizeof(label),
                        "compose_scene_writer_structural_rejected interval=%llu ordinal=%llu vertices=%u instances=%u depth=%u full=%u ps=%.64s",
                        static_cast<unsigned long long>(writer.interval),static_cast<unsigned long long>(writer.ordinal),
                        writer.vertices,writer.instances,unsigned(writer.depthBound!=FALSE),
                        unsigned(writer.fullscreenStateCandidate!=FALSE),writer.pixelSha256);
                    return refuse(22,label);
                }
                return refuse(22,"compose_scene_writer");
            }
            hostTrace.event(L".ngx-host.log",22,"compose_scene_writer_isolated_only",S_FALSE);
        }else if(prototypeWriter){
            char label[112]{};
            std::snprintf(label,sizeof(label),"compose_scene_writer_structural_%.64s",writer.pixelSha256);
            hostTrace.event(L".ngx-host.log",22,label,S_OK);
        }
        if(host.trialAssumptions){
            if(!acceptsArchivedNativeTrial(host.trialAssumptions)||host.trialSealedInterval!=interval)return refuse(23,"compose_sealed_interval");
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
            e->permissiveDiagnostic=host.permissiveDiagnostic;
            e->incomingMotion.cameraOnly=host.permissiveDiagnostic;
            e->incomingMotion.objectMotionVerified=!host.permissiveDiagnostic;
            e->incomingMotion.denseValid=true; // private hypothesis, not a measured dense-validity result
            e->isolatedEvaluationOnly=isolated;
            e->privateSceneWriterUnverified=!writerReady;
            if(host.viewportTrial&&!e->isolatedEvaluationOnly){
                // Explicit private hypotheses about the entire raw motion
                // surface, not per-shader or measured semantic proof.
                e->incomingMotion.objectConvention=DuniaObjectMotionConvention::currentViewportShifted;
                e->incomingMotion.zeroSentinelPreserved=true;
            }
            e->frame.reset=e->isolatedEvaluationOnly?sl::Boolean::eTrue:sl::Boolean::eFalse;
        }else{
            const auto hr=host.evidence(host.user,c,index,e);
            if(hr!=S_OK||e->experimentalAssumptions)return hr==S_OK?E_INVALIDARG:hr;
        }
        if(!host.admit&&writerReady){
            FC4NativeSceneWriter after{};
            if(FC4ReadNativeSceneWriter(c,&after)!=S_OK||after.ordinal!=writer.ordinal||
               !writerCandidate(after)||std::memcmp(after.pixelSha256,writer.pixelSha256,65)!=0){
                if(!nativeDlaaSceneWriterAllowed(isolated,acceptsArchivedNativeTrial(host.trialAssumptions),false))
                    return refuse(24,"compose_scene_writer_changed");
                e->privateSceneWriterUnverified=true;
                hostTrace.event(L".ngx-host.log",24,"compose_scene_writer_changed_isolated_only",S_FALSE);
            }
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
           !match(f.outputWidth,host.outputWidth)||!match(f.outputHeight,host.outputHeight)||
           (!host.nativeResolution&&f.nativeResolution))return E_INVALIDARG;
        f.nativeResolution=host.nativeResolution;
        // Do not set semantic verification or history flags: the external
        // admission/evidence callbacks still own those decisions.
        e->frameDeltaMs=delta;return S_OK;
    }
};
// Intentionally retained on failed shutdown. No loader-lock SDK calls or
// static destructor that destroys live GPU resources during DLL unload.
Host* host{};
// Same-thread reentry only; the explicit graphics owner contract is still mandatory.
thread_local fc4::NgxCallGate hostLifecycle;
std::atomic<bool> hostRetained{false};
struct AutoTrialConfig {
    wchar_t runtime[1024]{},data[1024]{};
    char guid[37]{};
    bool ready{},qualityPrepareOnly{},qualityEvaluationOnly{};
};
AutoTrialConfig autoTrial{};
bool flag(const wchar_t* name) noexcept {wchar_t v[2]{};return GetEnvironmentVariableW(name,v,2)==1&&v[0]==L'1';}
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxAttach(const fc4::PrivateNgxHostConfig* cfg) noexcept {
    using namespace fc4;
    NgxCallGate::Scope lifecycle(hostLifecycle);if(!lifecycle)return E_UNEXPECTED;
    if(host||!cfg||cfg->size!=sizeof(*cfg)||!cfg->exclusiveSdk||!cfg->graphicsQuiescent||
       !cfg->runtimeDirectory||!cfg->dataDirectory||!cfg->projectGuid||cfg->frameBase==UINT(-1)||
       flag(L"FC4_ENHANCED_DIAGNOSTICS")||!flag(L"FC4_ENHANCED_NATIVE_UPLOAD_MIRROR")||
       fc4native::checkGameBuild()!=fc4native::BuildCheck::verified)return E_INVALIDARG;
    const bool trial=cfg->archivedTrialAssumptions!=0;
    const bool sr=cfg->renderWidth||cfg->renderHeight;
    const bool coverageOnly=flag(L"FC4_ENHANCED_NGX_COVERAGE_ONLY");
    const bool jitterOnly=flag(L"FC4_ENHANCED_NGX_JITTER_ONLY");
    const bool qualificationOnly=coverageOnly||jitterOnly;
    const bool diagnostic=fc4native::privatePermissiveRequested();
    if(diagnostic&&(!fc4native::privatePermissiveBuilt()||!trial||sr||qualificationOnly||cfg->viewportTrial||cfg->unjitteredEvaluationOnly||
        !flag(L"FC4_ENHANCED_NGX_AUTO_ATTACH")||!flag(L"FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL")))return E_INVALIDARG;
    if((coverageOnly&&jitterOnly)||(qualificationOnly&&(!trial||sr||cfg->viewportTrial||cfg->unjitteredEvaluationOnly||
        !flag(L"FC4_ENHANCED_NGX_AUTO_ATTACH")||!flag(L"FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL"))))return E_INVALIDARG;
    if(sr&&(!cfg->renderWidth||!cfg->renderHeight||trial||cfg->viewportTrial||cfg->unjitteredEvaluationOnly||
       !cfg->evidence||!cfg->admit||!cfg->begin||!cfg->seal))return E_INVALIDARG;
    if((cfg->unjitteredEvaluationOnly!=FALSE&&cfg->unjitteredEvaluationOnly!=TRUE)||
       (cfg->viewportTrial!=FALSE&&cfg->viewportTrial!=TRUE)||
       (cfg->viewportTrial&&cfg->unjitteredEvaluationOnly)||
       (cfg->unjitteredEvaluationOnly&&(!trial||!flag(L"FC4_ENHANCED_NGX_EVALUATION_ONLY")))||
       (cfg->viewportTrial&&(!trial||!flag(L"FC4_ENHANCED_NGX_VIEWPORT_TRIAL"))))return E_INVALIDARG;
    if(trial){
        if(!acceptsArchivedNativeTrial(cfg->archivedTrialAssumptions)||!flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL")||
           cfg->evidence||cfg->seal||cfg->admit||cfg->begin||cfg->user)return E_INVALIDARG;
    }else if(!cfg->evidence||!cfg->seal)return E_INVALIDARG;
    auto note=[&](unsigned id,const char* label,HRESULT value=S_OK) noexcept {if(trial)hostTrace.event(L".ngx-host.log",id,label,value);};
    note(25,"host_attach_enter");
    try {
        ComPtr<IDXGISwapChain> chain;
        auto hr=FC4ReadSelectedPublicationChain(chain.GetAddressOf());if(hr!=S_OK)return hr;
        FC4TargetInfo extent{};
        if(!FC4ReadBackBuffer(&extent)||extent.samples!=1||extent.format!=DXGI_FORMAT_B8G8R8A8_UNORM||
           (sr&&!compatibleRenderGeometry(cfg->renderWidth,cfg->renderHeight,extent.width,extent.height)))return E_INVALIDARG;
        ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
        if(FAILED(chain->GetDevice(IID_PPV_ARGS(d.GetAddressOf()))))return E_INVALIDARG;
        d->GetImmediateContext(c.GetAddressOf());if(!c)return E_INVALIDARG;
        {
            auto next=std::make_unique<Host>();next->owner=GetCurrentThreadId();next->frameBase=cfg->frameBase;
            next->width=sr?cfg->renderWidth:extent.width;next->height=sr?cfg->renderHeight:extent.height;
            next->outputWidth=extent.width;next->outputHeight=extent.height;next->nativeResolution=!sr;
            next->trialAssumptions=cfg->archivedTrialAssumptions;
            next->qualificationOnly=qualificationOnly;next->permissiveDiagnostic=diagnostic;
            next->unjitteredEvaluationOnly=cfg->unjitteredEvaluationOnly==TRUE;
            next->viewportTrial=cfg->viewportTrial==TRUE;
            next->user=cfg->user;next->admit=cfg->admit;next->begin=cfg->begin;next->seal=cfg->seal;next->evidence=cfg->evidence;
            if(!next->viewportTrial&&!next->unjitteredEvaluationOnly){hr=next->jitter.initialize(c.Get(),960);if(hr!=S_OK)return hr;}
            next->binding={&next->jitter,FC4ReadNativeUploadCandidate,next.get(),Host::policy,trial};
            next->geometry={{next.get(),Host::apply},Host::beginFrame,Host::sealFrame,cfg->unjitteredEvaluationOnly,cfg->viewportTrial,
                cfg->renderWidth,cfg->renderHeight,sr?TRUE:FALSE};
            // Retain the owner before start: even partial SDK initialization
            // may require an explicit stop on this same graphics owner.
            host=next.release();hostRetained.store(true);
        } // next cannot be referenced after transferring ownership.
        note(26,"host_ownership_transferred");
        if(trial)OutputDebugStringA("FC4 NGX PRIVATE TRIAL: unverified archived-route semantic hypotheses enabled; not release evidence");
        if(diagnostic)OutputDebugStringA("FC4 PRIVATE PERMISSIVE DIAGNOSTIC: mixed raster/camera-only motion, never qualification or release evidence");
        if(host->qualificationOnly){
            // Preserve native geometry/discovery; no SDK start or private
            // reconstruction textures when evaluation is forbidden.
            const FC4NativeDlaaCallbacks callbacks{host,Host::qualificationCapture,
                Host::qualificationCompose,Host::qualificationCancel,nullptr};
            hr=FC4SetNativeDlaaCombinedRoute(chain.Get(),&callbacks,Host::qualificationWords,
                Host::qualificationWords,&host->geometry);
            if(hr==S_OK){
                host->qualificationAttached=true;
                note(27,"host_qualification_no_sdk");
            }
            return hr;
        }
        NgxNativeOptions opts{};opts.width=extent.width;opts.height=extent.height;opts.depthInverted=true;
        opts.privateTrialStatus=trial; // validated value; temporary owner is out of scope.
        opts.motionJittered=false;opts.motionDilated=false;opts.mode=sr?QualityMode::quality:QualityMode::dlaa;
        if(sr){opts.expectedRenderWidth=cfg->renderWidth;opts.expectedRenderHeight=cfg->renderHeight;}
        note(27,"host_ngx_start_enter");
        hr=host->ngx.start(c.Get(),cfg->runtimeDirectory,cfg->dataDirectory,cfg->projectGuid,opts,true,true);
        note(28,"host_ngx_start_return",hr);
        if(hr!=S_OK)return hr;
        hr=host->session.attachCombined(host->ngx,c.Get(),chain.Get(),FC4SetNativeDlaaCombinedRoute,
            FC4ReadNativeGeometryFrame,host->geometry,FC4ReadNativeDlaaComposeVertex,host,Host::provide,cfg->frameBase,true,
            host->viewportTrial||host->unjitteredEvaluationOnly?nullptr:&host->jitter.witness(),host->permissiveDiagnostic);
        note(29,"host_combined_attach_return",hr);
        return hr;
    }catch(...){return E_FAIL;}
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxDetach(BOOL quiet) noexcept {
    fc4::NgxCallGate::Scope lifecycle(hostLifecycle);if(!lifecycle)return E_UNEXPECTED;
    if(!host)return S_FALSE;
    if(!quiet||host->owner!=GetCurrentThreadId())return E_INVALIDARG;
    if(host->qualificationOnly){
        if(host->qualificationAttached){
            const auto hr=FC4SetNativeDlaaCombinedRoute(nullptr,nullptr,nullptr,nullptr,nullptr);
            if(hr!=S_OK&&hr!=S_FALSE)return hr;
            host->qualificationAttached=false;
        }
    }else{
        auto hr=host->session.detach(true);if(hr!=S_OK&&hr!=S_FALSE)return hr;
        hr=host->ngx.stop(true);if(hr!=S_OK&&hr!=S_FALSE)return hr;
    }
    delete host;host=nullptr;hostRetained.store(false);return S_OK;
}
bool FC4PrivateNgxHostRetained() noexcept {return hostRetained.load();}
bool FC4PrivateNgxConfigureAutoTrial() noexcept {
    // Called exactly once at first forwarded creation, outside loader lock.
    // Explicit acknowledgement of the experimental serialized render-owner
    // assumption; not inferred from multithreaded device creation flags.
    const bool quality=flag(L"FC4_ENHANCED_NGX_QUALITY_PREPARE_ONLY");
    const bool evaluate=flag(L"FC4_ENHANCED_NGX_QUALITY_EVALUATION_ONLY");
    if((fc4native::privatePermissiveRequested()&&(quality||!fc4native::privatePermissiveBuilt()))||(evaluate&&!quality)||!flag(L"FC4_ENHANCED_NGX_AUTO_ATTACH")||!flag(L"FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL")||
       (quality!=flag(L"FC4_ENHANCED_NGX_QUALITY_DISCOVERY"))||
       (quality? (flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL")||flag(L"FC4_ENHANCED_NGX_EVALUATION_ONLY")||
           flag(L"FC4_ENHANCED_NGX_VIEWPORT_TRIAL")):!flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL")))return false;
    AutoTrialConfig next{};next.qualityPrepareOnly=quality;next.qualityEvaluationOnly=evaluate;
    const auto nr=GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_RUNTIME",next.runtime,1024);
    const auto nd=GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_DATA",next.data,1024);
    wchar_t guid[37]{};
    const auto ng=GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_PROJECT_GUID",guid,37);
    if(nr<3||nr>=1024||nd<3||nd>=1024||ng!=36||
       next.runtime[1]!=L':'||next.runtime[2]!=L'\\'||
       next.data[1]!=L':'||next.data[2]!=L'\\')return false;
    for(unsigned i=0;i<36;++i){
        const auto ch=guid[i];
        const bool hyphen=i==8||i==13||i==18||i==23;
        if(hyphen?ch!=L'-':!((ch>=L'0'&&ch<=L'9')||(ch>=L'a'&&ch<=L'f')||(ch>=L'A'&&ch<=L'F')))return false;
        next.guid[i]=static_cast<char>(ch);
    }
    next.ready=true;autoTrial=next;return true;
}
HRESULT WINAPI FC4PrivateNgxAutoActivate(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain) noexcept {
    const bool quality=autoTrial.qualityPrepareOnly;
    if(!autoTrial.ready||!d||!c||!chain||hostRetained.load()||
       (fc4native::privatePermissiveRequested()&&(quality||!fc4native::privatePermissiveBuilt()))||
       !flag(L"FC4_ENHANCED_NGX_AUTO_ATTACH")||!flag(L"FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL")||
       (quality!=flag(L"FC4_ENHANCED_NGX_QUALITY_PREPARE_ONLY"))||
       (autoTrial.qualityEvaluationOnly!=flag(L"FC4_ENHANCED_NGX_QUALITY_EVALUATION_ONLY"))||
       (quality!=flag(L"FC4_ENHANCED_NGX_QUALITY_DISCOVERY"))||
       (quality? (flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL")||flag(L"FC4_ENHANCED_NGX_EVALUATION_ONLY")||
           flag(L"FC4_ENHANCED_NGX_VIEWPORT_TRIAL")):!flag(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL"))||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    autoTrial.ready=false; // one attempt even if initialization fails
    hostTrace.event(L".ngx-host.log",30,"auto_activation_enter");
    ComPtr<IDXGISwapChain> selected;
    if(FC4ReadSelectedPublicationChain(selected.GetAddressOf())!=S_OK||selected.Get()!=chain)return E_INVALIDARG;
    // A bounded completion check for already submitted commands on the
    // assumed serialized owner. Not proof that another thread cannot submit.
    D3D11_QUERY_DESC desc{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> fence;
    if(FAILED(d->CreateQuery(&desc,fence.GetAddressOf())))return E_FAIL;
    c->End(fence.Get());c->Flush();
    const auto start=GetTickCount64();
    bool complete=false;
    while(GetTickCount64()-start<250){
        BOOL done=FALSE;
        const auto hr=c->GetData(fence.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK&&done){complete=true;break;}
        if(FAILED(hr))return hr;
        Sleep(1);
    }
    if(!complete||d->GetDeviceRemovedReason()!=S_OK)return E_FAIL;
    if(quality){
        fc4::NgxCallGate::Scope lifecycle(hostLifecycle);if(!lifecycle)return E_UNEXPECTED;
        // Prepare only. No geometry callbacks, capture, evaluation, jitter
        // or publication; selection does not establish those semantics.
        FC4QualityGeometry observed{};
        if(FC4ReadSelectedQualityGeometry(&observed)!=S_OK)return E_INVALIDARG;
        try{
            auto next=std::make_unique<Host>();next->owner=GetCurrentThreadId();
            next->width=observed.renderWidth;next->height=observed.renderHeight;
            next->outputWidth=observed.outputWidth;next->outputHeight=observed.outputHeight;
            next->nativeResolution=false;
            NgxNativeOptions opts{};opts.width=observed.outputWidth;opts.height=observed.outputHeight;
            opts.expectedRenderWidth=observed.renderWidth;opts.expectedRenderHeight=observed.renderHeight;
            opts.depthInverted=true;opts.mode=QualityMode::quality;opts.privateTrialStatus=true;
            host=next.release();hostRetained.store(true);
            // Retain partial or successful SDK state for explicit owner stop.
            const auto hr=host->ngx.start(c,autoTrial.runtime,autoTrial.data,autoTrial.guid,opts,true,true);
            if(hr!=S_OK||!autoTrial.qualityEvaluationOnly)return hr;
            // Separate private zero-jitter experiment. All native draws
            // remain untouched; the archived semantics are hypotheses.
            // No private publication targets or functional warmup.
            host->trialAssumptions=fc4::archivedNativeTrialMask;
            host->unjitteredEvaluationOnly=true;
            host->geometry={{host,Host::apply},Host::beginFrame,Host::sealFrame,TRUE,FALSE,
                observed.renderWidth,observed.renderHeight,TRUE};
            return host->session.attachCombined(host->ngx,c,chain,FC4SetNativeDlaaCombinedRoute,
                FC4ReadNativeGeometryFrame,host->geometry,FC4ReadNativeDlaaComposeVertex,host,Host::provide,0,true,nullptr);
        }catch(...){return E_FAIL;}
    }
    fc4::PrivateNgxHostConfig cfg{};cfg.size=sizeof(cfg);
    cfg.runtimeDirectory=autoTrial.runtime;cfg.dataDirectory=autoTrial.data;cfg.projectGuid=autoTrial.guid;
    cfg.exclusiveSdk=cfg.graphicsQuiescent=TRUE;cfg.archivedTrialAssumptions=fc4::archivedNativeTrialMask;
    cfg.unjitteredEvaluationOnly=flag(L"FC4_ENHANCED_NGX_EVALUATION_ONLY")?TRUE:FALSE;
    cfg.viewportTrial=flag(L"FC4_ENHANCED_NGX_VIEWPORT_TRIAL")?TRUE:FALSE;
    hostTrace.event(L".ngx-host.log",31,"auto_activation_fence_ready");
    const auto hr=FC4PrivateNgxAttach(&cfg);
    // On partial failure retain SDK state for explicit owner-thread stop;
    // do not retry, unload, or destroy possibly live resources.
    return hr;
}
