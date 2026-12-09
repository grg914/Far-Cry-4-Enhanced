#pragma once
#ifdef _WIN32
#include "d3d11_frame.hpp"
#include "../native-runtime/native_hooks.hpp"
#include <memory>
namespace fc4 {
struct NativeDlaaEvidence {
    DuniaConvention convention{};
    DuniaFrameEvidence frame{};
    bool linearNonPreExposedScene{},safeBoundary{},hudSeparate{},resolutionSeparated{};
    bool routeVerified{},geometryVerified{},sameColorEncoding{},auxiliaryInputsVerified{};
    float frameDeltaMs{};
    DuniaIncomingMotionEvidence incomingMotion{};
    // Optional explicit linear pre-exposed input contract. The legacy
    // linearNonPreExposedScene flag must be false when this is supplied.
    NativeSceneExposure exposure{};
    // Nonzero only for the explicitly opted-in private archived-route trial.
    // The corresponding evidence flags then represent assumptions, not proof.
    uint32_t experimentalAssumptions{};
    bool isolatedEvaluationOnly{}; // private zero-jitter input, never publish
    bool permissiveDiagnostic{}; // separate partial-raster experiment, never strict evidence
    // Private copied-input evaluation only: exact compose t0 was found, but
    // its same-interval producer provenance did not qualify. Never arm.
    bool privateSceneWriterUnverified{};
    // Trusted SR only: output-sized post-FX UV/auxiliary constant contract,
    // no active queries, verified private publication before native HUD.
    bool privateSrPublicationVerified{};
};
// SR hypotheses are admitted ONLY by the separately opted-in, zero-jitter
// isolated binding. Functional SR still requires independent verified evidence.
constexpr bool nativeSrEvidenceAllowed(bool privateComposition,bool isolatedBinding,bool isolatedEvidence,uint32_t assumptions) noexcept {
    return isolatedBinding?(privateComposition&&isolatedEvidence&&assumptions!=0):
        (!isolatedEvidence&&!assumptions);
}
static_assert(nativeSrEvidenceAllowed(true,true,true,1));
static_assert(!nativeSrEvidenceAllowed(true,true,false,1));
static_assert(!nativeSrEvidenceAllowed(true,false,true,1));
static_assert(!nativeSrEvidenceAllowed(true,false,false,1));
static_assert(!nativeSrEvidenceAllowed(false,true,true,1));
static_assert(nativeSrEvidenceAllowed(true,false,false,0));
// A missing writer witness is permissible only for the explicit private
// zero-shift evaluation. Never promote that exception to publication.
constexpr bool nativeDlaaSceneWriterAllowed(bool isolated,bool privateTrial,bool writerReady) noexcept {
    return writerReady||(isolated&&privateTrial);
}
// Only a zero-shift private evaluation may proceed without publication proof.
// A discarded output with failed publication preflight is never a warmup witness.
constexpr bool nativeDlaaEvaluationAllowed(bool isolated,bool publicationReady) noexcept {
    return isolated||publicationReady;
}
// Functional viewport trials require every publication prerequisite
// before even an isolated evaluation. Other routes retain their policy.
constexpr bool nativeDlaaFunctionalEvaluationAllowed(bool viewport,bool isolated,bool publicationReady) noexcept {
    return publicationReady||(!viewport&&nativeDlaaEvaluationAllowed(isolated,publicationReady));
}
static_assert(!nativeDlaaFunctionalEvaluationAllowed(true,true,false));
static_assert(!nativeDlaaFunctionalEvaluationAllowed(true,false,false));
static_assert(nativeDlaaFunctionalEvaluationAllowed(true,true,true));
static_assert(nativeDlaaFunctionalEvaluationAllowed(true,false,true));
static_assert(nativeDlaaFunctionalEvaluationAllowed(false,true,false));
static_assert(!nativeDlaaFunctionalEvaluationAllowed(false,false,false));
// S_FALSE is a usable zero-shift snapshot only for isolated private
// viewport or SR input-only bring-up. Never a publication/warmup witness.
constexpr bool nativeDlaaRasterInputAllowed(HRESULT status,bool zeroShiftInputOnlyAllowed,bool isolated,float x,float y) noexcept {
    return status==S_OK||(status==S_FALSE&&zeroShiftInputOnlyAllowed&&isolated&&x==0.f&&y==0.f);
}
constexpr bool nativeDlaaPublicationReady(bool rasterCovered,bool postFxReady,bool sceneWriterReady) noexcept {
    return rasterCovered&&postFxReady&&sceneWriterReady;
}
static_assert(nativeDlaaRasterInputAllowed(S_OK,false,false,0.25f,0.f));
static_assert(nativeDlaaRasterInputAllowed(S_FALSE,true,true,0.f,0.f));
static_assert(!nativeDlaaRasterInputAllowed(S_FALSE,true,false,0.f,0.f));
static_assert(!nativeDlaaRasterInputAllowed(S_FALSE,false,true,0.f,0.f));
static_assert(!nativeDlaaRasterInputAllowed(S_FALSE,true,true,.25f,0.f));
static_assert(!nativeDlaaRasterInputAllowed(E_FAIL,true,true,0.f,0.f));
static_assert(!nativeDlaaPublicationReady(false,true,true));
static_assert(!nativeDlaaPublicationReady(true,true,false));
static_assert(nativeDlaaPublicationReady(true,true,true));
// A private SR post-FX color may be handed to final publication only
// while it is the current evaluated output, with no new pending capture.
// A compose success is provisional until Present; cancellation invalidates it.
constexpr bool nativePrivateColorCurrent(uint64_t requested,uint64_t published,uint64_t pending,
    uint32_t base,uint32_t lastIndex,bool evaluated) noexcept {
    return requested&&requested==published&&!pending&&
        requested<=uint64_t(UINT(-1))-base&&
        lastIndex==base+static_cast<uint32_t>(requested)&&evaluated;
}
static_assert(nativePrivateColorCurrent(8,8,0,100,108,true));
static_assert(!nativePrivateColorCurrent(8,0,0,100,108,true));
static_assert(!nativePrivateColorCurrent(8,8,9,100,108,true));
static_assert(!nativePrivateColorCurrent(8,8,0,100,109,true));
static_assert(!nativePrivateColorCurrent(8,8,0,100,108,false));
static_assert(!nativePrivateColorCurrent(0,0,0,100,100,true));
static_assert(!nativePrivateColorCurrent(2,2,0,UINT(-1)-1,0,true));
// One bring-up attempt without publication proof per binding. Do not
// evaluate and reset history indefinitely while prerequisites are absent.
// A later positively verified publication candidate remains eligible.
struct NativeDlaaIsolatedBudget {
    bool blockedAttempted{};
    constexpr bool canCaptureIsolatedSr() const noexcept {return !blockedAttempted;}
    constexpr bool allow(bool isolated,bool publicationReady,bool explicitEvaluationOnly=false) noexcept {
        // Explicit isolated modes never publish, even if post-FX happens
        // to be ready. Consume the same single-attempt budget in all cases.
        if(publicationReady&&!explicitEvaluationOnly)return true;
        if(!isolated||blockedAttempted)return false;
        blockedAttempted=true;return true;
    }
};
constexpr bool nativeDlaaIsolatedBudgetRegression() noexcept {
    NativeDlaaIsolatedBudget b{};
    return b.canCaptureIsolatedSr()&&!b.allow(false,false)&&b.allow(true,false)&&!b.canCaptureIsolatedSr()&&
        !b.allow(true,false)&&b.allow(true,true)&&b.allow(false,true)&&!b.allow(true,false);
}
static_assert(nativeDlaaIsolatedBudgetRegression(),"bounded isolated evaluation policy");
constexpr HRESULT nativeDlaaIsolatedResult(bool publicationReady,bool explicitEvaluationOnly=false) noexcept {
    return (explicitEvaluationOnly||publicationReady)?FC4_NATIVE_EVALUATED:S_FALSE;
}
constexpr bool nativeExplicitIsolatedRegression() noexcept {
    NativeDlaaIsolatedBudget b{};
    return !b.allow(false,true,true)&&b.canCaptureIsolatedSr()&&
        b.allow(true,true,true)&&!b.canCaptureIsolatedSr()&&!b.allow(true,false,true)&&
        !b.allow(true,true,true)&&nativeDlaaIsolatedResult(false,true)==FC4_NATIVE_EVALUATED&&
        nativeDlaaIsolatedResult(false)==S_FALSE;
}
static_assert(nativeExplicitIsolatedRegression(),"explicit isolated result is not a publication witness");
using NativeDlaaProvider=HRESULT (WINAPI*)(void*,ID3D11DeviceContext*,UINT,NativeDlaaEvidence*) noexcept;
using NativeDlaaInstaller=HRESULT (WINAPI*)(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4NativeDlaaMatrixSink,FC4NativeDlaaCameraSink) noexcept;
using NativeDlaaCombinedInstaller=HRESULT (WINAPI*)(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4NativeDlaaMatrixSink,FC4NativeDlaaCameraSink,const FC4NativeCombinedGeometry*) noexcept;
using NativeDlaaGeometryFrame=HRESULT (WINAPI*)(ID3D11DeviceContext*,UINT64,float*) noexcept;
using NativeDlaaVertex=HRESULT (WINAPI*)(ID3D11DeviceContext*,ID3D11VertexShader**) noexcept;
// Explicit host owns the already selected original chain, prepared backend
// and native module, and must detach before releasing any of them.
class NativeDlaaSession {
    struct Binding;
    std::unique_ptr<Binding> binding_;
    UINT highWater_{};
    HRESULT attachImpl(FrameSession&,ID3D11DeviceContext*,IDXGISwapChain*,NativeDlaaInstaller,
        NativeDlaaVertex,void*,NativeDlaaProvider,UINT,bool,bool,
        NativeDlaaCombinedInstaller=nullptr,NativeDlaaGeometryFrame=nullptr,const FC4NativeCombinedGeometry* = nullptr,const DuniaProjectionWitness* = nullptr,bool permissiveDiagnostic=false) noexcept;
public:
    NativeDlaaSession();
    ~NativeDlaaSession();
    NativeDlaaSession(const NativeDlaaSession&)=delete;
    NativeDlaaSession& operator=(const NativeDlaaSession&)=delete;
    HRESULT attach(FrameSession&,ID3D11DeviceContext*,IDXGISwapChain*,NativeDlaaInstaller,
        NativeDlaaVertex,void*,NativeDlaaProvider,UINT frameBase,bool graphicsQuiescent) noexcept;
    // Installer must be FC4SetNativeDlaaRouteWithIncoming, not the corrected-motion ABI.
    HRESULT attachIncoming(FrameSession&,ID3D11DeviceContext*,IDXGISwapChain*,NativeDlaaInstaller,
        NativeDlaaVertex,void*,NativeDlaaProvider,UINT frameBase,bool graphicsQuiescent) noexcept;
    HRESULT attachCombined(FrameSession&,ID3D11DeviceContext*,IDXGISwapChain*,NativeDlaaCombinedInstaller,
        NativeDlaaGeometryFrame,const FC4NativeCombinedGeometry&,NativeDlaaVertex,void*,NativeDlaaProvider,
        UINT frameBase,bool graphicsQuiescent,const DuniaProjectionWitness* projectionWitness=nullptr,bool permissiveDiagnostic=false) noexcept;
    HRESULT detach(bool graphicsQuiescent) noexcept;
    bool attached() const noexcept{return bool(binding_);}
};
}
#endif
