#pragma once
#ifdef _WIN32
#include "../src/native_dlaa_session.hpp"
#include "../src/dunia_jitter_draw.hpp"
// Match the definitions in the private DLL; external clients import them.
#ifdef FC4_PRIVATE_NGX_PROXY
#define FC4_PRIVATE_NGX_API __declspec(dllexport)
#else
#define FC4_PRIVATE_NGX_API __declspec(dllimport)
#endif
namespace fc4 {
// Source-only private proxy ABI. All pointers/callbacks are supplied by the
// trusted engine host, not loaded from an arbitrary config or user script.
struct PrivateNgxHostConfig {
    UINT size;
    const wchar_t* runtimeDirectory;
    const wchar_t* dataDirectory;
    const char* projectGuid;
    void* user;
    NativeDlaaProvider evidence;
    // Optional: null uses the archived PS and exact/previous-varying VS
    // candidate policy with a same-frame incoming-motion identity join
    // and archived scene-writer candidate at the actual compose t0.
    // Seal/evidence still attest
    // field-use and whole-scene coverage; no automatic semantic promotion.
    // Custom S_OK only after exact shader field-use and whole-scene admission.
    HRESULT (WINAPI* admit)(void*,const FC4NativeGeometryDraw*) noexcept;
    // Optional: null selects the native 8-phase Halton policy. This only
    // chooses offsets; admit/seal and evidence remain mandatory.
    FC4NativeGeometryBegin begin;
    FC4NativeGeometrySeal seal;
    UINT frameBase;
    BOOL exclusiveSdk,graphicsQuiescent;
    // Zero: trusted callbacks mandatory as before. Exact archivedNativeTrialMask
    // and FC4_ENHANCED_NGX_ARCHIVED_TRIAL=1: internal hypothesis provider;
    // all custom callbacks and user must be null. Private test only.
    UINT archivedTrialAssumptions;
    BOOL unjitteredEvaluationOnly{}; // private bring-up, never publish output
    BOOL viewportTrial{}; // explicit private common raster experiment
    // Nonzero pair requests Quality only for a trusted explicit engine
    // host with actual fixed internal dimensions and all custom callbacks.
    // Not a game setting, resize operation or archived trial opt-in.
    UINT renderWidth{},renderHeight{};
};
}
// Attach only on the actual selected render owner, after native publication
// discovery, while quiescent. Detach after GPU completion on same owner.
// Does not start/stop native hooks or choose a device on behalf of the host.
extern "C" FC4_PRIVATE_NGX_API HRESULT WINAPI FC4PrivateNgxAttach(const fc4::PrivateNgxHostConfig*) noexcept;
extern "C" FC4_PRIVATE_NGX_API HRESULT WINAPI FC4PrivateNgxDetach(BOOL graphicsQuiescent) noexcept;
// Private proxy internal startup and one-shot selected-Present callbacks.
bool FC4PrivateNgxConfigureAutoTrial() noexcept;
bool FC4PrivateNgxHostRetained() noexcept;
HRESULT WINAPI FC4PrivateNgxAutoActivate(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*) noexcept;
#endif
#ifdef _WIN32
extern "C" FC4_PRIVATE_NGX_API HRESULT WINAPI FC4PrivateNgxArmDiscovery(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*,FC4PresentSink,BOOL) noexcept;
// Reports installed candidate discovery only, never selected chain or SDK state.
extern "C" FC4_PRIVATE_NGX_API BOOL WINAPI FC4PrivateNgxDiscoveryArmed() noexcept;
extern "C" FC4_PRIVATE_NGX_API HRESULT WINAPI FC4PrivateNgxStopDiscovery(BOOL graphicsQuiescent) noexcept;
#undef FC4_PRIVATE_NGX_API
#endif
