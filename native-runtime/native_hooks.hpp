#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>
#ifdef FC4Enhanced_EXPORTS
#define FC4_API __declspec(dllexport)
#else
#define FC4_API __declspec(dllimport)
#endif
enum FC4MatchKind : UINT { FC4MatchUnknown=0, FC4MatchSignature=1, FC4MatchReflection=2 };
struct FC4TargetInfo { UINT width, height, samples, format; };
enum FC4DrawKind : UINT {FC4DrawUnknown=0,FC4DrawDirect=1,FC4DrawIndexed=2,FC4DrawInstanced=3,FC4DrawIndexedInstanced=4};
struct FC4Observation {
    UINT width[5], height[5], samples[5], format[5];
    UINT constantBytes;
    UINT matchKind;
    FC4TargetInfo output, depth;
    char shaderSha256[65];
    // Appended diagnostic fields: rebuild bridge and hooks together.
    BOOL passGeometryKnown,viewportValid;
    INT sampledDepthSlot; // -1 missing/unknown, -2 ambiguous/unsupported
    FC4TargetInfo sampledDepth;
    UINT viewportCount,renderTargetCount;
    float viewport[6]; // x,y,width,height,minDepth,maxDepth; valid only for one viewport
    FC4DrawKind drawKind;
    UINT elementCount,instanceCount; // per instance; submitted, not completed
    UINT64 drawOrdinal; // selected-context direct submissions, 1-based
    BOOL constantCaptureTracked,constantCaptureSubmitted;
    UINT64 commandOrdinal,computeProducerOrdinal;
    char computeProducerSha256[65];
    BOOL computeDepthIdentityMatch; // identity only; no write provenance
    UINT64 pixelProducerOrdinal;
    UINT pixelProducerRole; // 1 later motion SRV, 2 later depth SRV
    char pixelProducerSha256[65];
    // Descriptors captured at the producer, not reconstructed from later views.
    FC4TargetInfo computeProducerDepth,computeProducerOutput;
    FC4TargetInfo pixelProducerDepth,pixelProducerMotion,pixelProducerOutput;
};
struct FC4SwapInfo {
    UINT width,height,format,samples,bufferCount,swapEffect;
    BOOL windowed;
    BOOL hdrDisplay,float16Flip,scRgbPresent;
    float maxLuminance;
    HRESULT hdrQueryResult;
};
enum FC4ConstantState:UINT {FC4ConstantsIdle,FC4ConstantsArmed,FC4ConstantsPending,FC4ConstantsReady,FC4ConstantsFailed};
struct FC4ConstantSample {unsigned char bytes[112];char sha256[65];};
using FC4Sink = void (WINAPI*)(const FC4Observation*) noexcept;
// Diagnostic bridge calls after a successful forwarded creation, before
// attachment or returning owning outputs. No effect without explicit opt-in.
extern "C" FC4_API void WINAPI FC4RecordStartupCreation(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*,BOOL combined) noexcept;
// Explicit host only: call on the render thread, before creating shaders, while
// all D3D calls are quiescent. No automatic injection or loader-lock work.
extern "C" FC4_API BOOL WINAPI FC4Start(ID3D11Device*, ID3D11DeviceContext*, FC4Sink) noexcept;
// Same serialized start contract. A TRUE retained output means this call
// acquired ownership and the caller must successfully FC4Stop before unload,
// even if start returned FALSE. A refused start never owns an older session.
extern "C" FC4_API BOOL WINAPI FC4StartTracked(ID3D11Device*,ID3D11DeviceContext*,FC4Sink,BOOL* retained) noexcept;
// Minimal explicit-host path: install only legacy Present for the supplied
// primary swapchain, already created, before use. FPS starts Off. The host
// guarantees all context work and Present on this same owner thread and
// quiescent start/stop. No automatic game attachment, discovery, migration,
// shader/draw hooks, diagnostic evidence, or Streamline integration.
// Stop before replacing the chain; same-chain resize remains supported.
extern "C" FC4_API BOOL WINAPI FC4StartPresentationOnly(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*) noexcept;
// Same retained-ownership result and serialized contract as FC4StartTracked.
extern "C" FC4_API BOOL WINAPI FC4StartPresentationOnlyTracked(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*,BOOL* retained) noexcept;
// Same quiescent render thread; on failure retain module and retry. Do not unload.
extern "C" FC4_API BOOL WINAPI FC4Stop() noexcept;
// Host-synchronized one-time pre-presentation transfer, retaining shader
// registries. The callback transfers SDK ownership; failure changes neither
// native owner nor the bridge owner. No graphics calls during this operation.
using FC4NativeOwnerTransfer=HRESULT (WINAPI*)(void*,DWORD,BOOL) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4TransferPrePresentationOwner(
    DWORD target,BOOL quiescent,FC4NativeOwnerTransfer,void* user) noexcept;
// Live preference on an already attached, Present-observed host. Either UI
// or render thread may request; only the selected render thread applies it.
// No game menu injection, persistence, HDR support or latency measurement.
// Keep diagnostic frame time separate from actual PC latency.
enum FC4FpsOverlayMode : UINT {FC4FpsOff=0,FC4FpsOnly=1,FC4FpsDiagnosticFrameTime=2};
struct FC4FpsOverlayState {
    UINT requestedMode,lastProcessedMode;
    HRESULT lastDrawAndPresent; // E_PENDING before first eligible Present; S_FALSE off/unsupported.
};
// Requests outside an attached Present-observed session are rejected.
extern "C" FC4_API HRESULT WINAPI FC4RequestFpsOverlayMode(UINT mode) noexcept;
// Conditional update of the requested mode, atomic with respect to other writers.
// ERROR_REVISION_MISMATCH means no write. Does not establish session identity or
// detect ABA; host must close menu before stopping/replacing its runtime.
extern "C" FC4_API HRESULT WINAPI FC4CompareRequestFpsOverlayMode(UINT expected,UINT desired) noexcept;
// Versioned snapshot: changes and successful Present-hook attachments each
// advance revision. No ABA across a loaded DLL lifetime, including reattach.
// No-op compare succeeds without advancing revision. Output only on success.
struct FC4FpsPreference {UINT64 revision;UINT mode;};
extern "C" FC4_API HRESULT WINAPI FC4ReadFpsPreference(FC4FpsPreference*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4CompareFpsPreference(UINT64 expectedRevision,UINT desired,FC4FpsPreference*) noexcept;
// Last eligible Present only; may be stale if the chain/thread becomes ineligible.
// Does not guarantee display visibility. No D3D calls on the querying thread.
extern "C" FC4_API HRESULT WINAPI FC4ReadFpsOverlayState(FC4FpsOverlayState*) noexcept;
extern "C" FC4_API UINT WINAPI FC4CreatedShaders() noexcept;
// Bounded diagnostic counters: distinguish identification, binding and draw paths.
struct FC4ShaderStats {
    UINT signatureCreated,reflectionCreated,registryFull,hashed;
    UINT bindsImmediate,bindsOther,bindsSelected,bindsMatched;
    UINT drawsImmediate,drawsOther,drawsSelected,drawsCandidate,shaderChanged,observations;
    UINT inventoryCount,inventoryDropped;
    UINT drawInstancedSelected,drawIndexedInstancedSelected;
};
extern "C" FC4_API BOOL WINAPI FC4ReadShaderStats(FC4ShaderStats*) noexcept;
// Exact TXAA shader digest counters; creation is not use. "drawEpisodes"
// counts verified nonzero submitted direct draws after a binding episode.
struct FC4TxaaModeUsage {UINT created,bindings,drawEpisodes;};
struct FC4TxaaUsage {UINT bindingBudget,bindingEpisodes,registryDropped;FC4TxaaModeUsage modes[12];};
extern "C" FC4_API BOOL WINAPI FC4ReadTxaaUsage(FC4TxaaUsage*) noexcept;
// Static-audit candidate usage is separate from temporal descriptor capture.
struct FC4CandidateUsageRow {char sha256[65];UINT created,bindings,drawEpisodes;};
struct FC4CandidateUsage {UINT bindingBudget,bindingEpisodes,registryDropped,count;FC4CandidateUsageRow rows[128];};
extern "C" FC4_API BOOL WINAPI FC4ReadCandidateUsage(FC4CandidateUsage*) noexcept;
// A prior observed temporal RTV matched to a later pixel SRV, identity only.
struct FC4ConsumerLink {UINT64 producerOrdinal,consumerOrdinal;UINT inputSlot;FC4TargetInfo source,target;char consumerSha256[65];};
struct FC4ConsumerLinks {UINT count;FC4ConsumerLink rows[32];};
extern "C" FC4_API BOOL WINAPI FC4ReadConsumerLinks(FC4ConsumerLinks*) noexcept;
// Compute identities and direct dispatch submissions; first-use descriptors only.
struct FC4ComputeStats {UINT created,hashFailed,registryCount,registryDropped,dispatchBudget,dispatches,unknownDispatches;};
struct FC4ComputeRow {char sha256[65];UINT bytes,dispatches;INT depthSlot,uavSlot;FC4TargetInfo depth,output;UINT groups[3];UINT threads[3];FC4TargetInfo boundSrvs[16],boundUavs[8];};
extern "C" FC4_API BOOL WINAPI FC4ReadComputeStats(FC4ComputeStats*) noexcept;
extern "C" FC4_API BOOL WINAPI FC4ReadComputeRow(UINT,FC4ComputeRow*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4WriteComputeInventory(const wchar_t*) noexcept;
// Bounded active PS inventory, first nonempty direct submissions regardless
// of exact signature. Small full-viewport draw descriptors are leads only.
struct FC4ActivePixelStats {UINT budget,draws,unknown,nullShader;};
struct FC4ActivePixelRow {
    char sha256[65];UINT draws;UINT64 firstOrdinal,fullscreenOrdinal;
    BOOL depthBound;FC4TargetInfo output,inputs[8];
};
extern "C" FC4_API BOOL WINAPI FC4ReadActivePixelStats(FC4ActivePixelStats*) noexcept;
// Dense creation-order row index, not a shader ID. FALSE for unused or
// unobserved rows; indices are local to the current runtime generation.
extern "C" FC4_API BOOL WINAPI FC4ReadActivePixelRow(UINT,FC4ActivePixelRow*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4WriteActivePixelInventory(const wchar_t*) noexcept;
// SHA-256 only, no shader bytecode, pointers or game assets. CREATE_NEW.
extern "C" FC4_API HRESULT WINAPI FC4WriteShaderInventory(const wchar_t* reportPath) noexcept;
// Owner-thread control, outside draw callbacks. Pause preserves the budget;
// resuming refreshes the currently bound shader. No resource changes.
extern "C" FC4_API BOOL WINAPI FC4SetObservationEnabled(BOOL enabled) noexcept;
// Opt-in factory interception in an existing, quiescent owner-thread session.
// Captures the first successful legacy CreateSwapChain for the observed device.
// Cross-thread factory creation is accepted only for non-SINGLETHREADED devices.
// Context access and report callbacks remain restricted to the original owner.
// Retains the chain until FC4Stop; no retained backbuffer or view references.
extern "C" FC4_API BOOL WINAPI FC4WatchFactory(IDXGIFactory*) noexcept;
// Explicit owner-thread query; refreshes the actual backbuffer after a resize.
extern "C" FC4_API BOOL WINAPI FC4ReadSwapChain(FC4SwapInfo*) noexcept;
// Adopt an already-created chain only if it belongs to the observed device.
extern "C" FC4_API BOOL WINAPI FC4AdoptSwapChain(IDXGISwapChain*) noexcept;
// Explicit render-owner native-resolution route. Borrowed views are valid
// during callbacks only. Capture returns S_OK only if depth/motion were staged;
// compose returns S_OK for a submitted replacement with valid provisional
// history, or FC4_NATIVE_SUBMITTED_CANCELLED for a submitted replacement
// with revoked history. Both suppress replay of the original Draw(4,0).
// Otherwise native Draw runs unchanged. Cancel is CPU-only, idempotent and noexcept.
// Callbacks must restore context state; no teardown or reentrant game work.
// The independently configured host owns the primary chain and SDK session,
// supplies per-frame temporal constants and selects this AA-off route.
// Private isolated NGX evaluation completed; native compose MUST still run.
// Distinct from S_OK (replacement submitted) and S_FALSE (no success).
inline constexpr HRESULT FC4_NATIVE_EVALUATED=MAKE_HRESULT(SEVERITY_SUCCESS,FACILITY_ITF,0x201);
// Private output ready; native compose MUST run, then exact adjacent blit.
inline constexpr HRESULT FC4_NATIVE_PRIVATE_COMPOSED=MAKE_HRESULT(SEVERITY_SUCCESS,FACILITY_ITF,0x202);
// ReadGeometryFrame only: explicit private partial-raster snapshot, not S_OK.
inline constexpr HRESULT FC4_NATIVE_DIAGNOSTIC_RASTER=MAKE_HRESULT(SEVERITY_SUCCESS,FACILITY_ITF,0x203);
// Native replacement already submitted; never replay, never confirm history.
inline constexpr HRESULT FC4_NATIVE_SUBMITTED_CANCELLED=MAKE_HRESULT(SEVERITY_SUCCESS,FACILITY_ITF,0x204);
struct FC4NativeDlaaCallbacks {
    void* user;
    // Null motion is reserved for the explicitly opted-in private prototype
    // same-interval late depth refresh. All ordinary hosts receive nonnull motion.
    HRESULT (WINAPI* capture)(void*,ID3D11DeviceContext*,UINT64,ID3D11UnorderedAccessView*,ID3D11ShaderResourceView*) noexcept;
    HRESULT (WINAPI* compose)(void*,ID3D11DeviceContext*,UINT64,ID3D11ShaderResourceView*,ID3D11RenderTargetView*,ID3D11RenderTargetView*) noexcept;
    void (WINAPI* cancel)(void*) noexcept;
    // Only the explicit private SR route uses this appended callback.
    // Return one owning SRV reference for the just-composed interval.
    HRESULT (WINAPI* privateColor)(void*,UINT64,ID3D11ShaderResourceView**) noexcept{};
};
// Explicit host, after attaching the selected chain, observation paused.
// Null callbacks detach on render owner. Detach before stopping the hooks.
// No default activation, no allocation interception or chain guessing.
extern "C" FC4_API HRESULT WINAPI FC4SetNativeDlaaRoute(IDXGISwapChain*,const FC4NativeDlaaCallbacks*) noexcept;
// Optional live same-interval matrix input, exact audited motion PS b0.
// Sixteen raw floats in shader storage order, borrowed during the callback.
// Nonblocking GPU map only; if unavailable, cancel and execute native draw.
// No attestation of camera transforms or meaning of other CB fields.
using FC4NativeDlaaMatrixSink = HRESULT (WINAPI*)(void*,UINT64,const float*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4SetNativeDlaaRouteWithMatrix(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4NativeDlaaMatrixSink) noexcept;
// 232 raw float words from the exact 928-byte geometry VS b0 range,
// linked to the depth input of this interval. No previous-frame reuse.
using FC4NativeDlaaCameraSink = HRESULT (WINAPI*)(void*,UINT64,const float*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4SetNativeDlaaRouteWithInputs(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4NativeDlaaMatrixSink,FC4NativeDlaaCameraSink) noexcept;
// Distinct ABI: capture receives original incoming t1 before native matrix
// draw (not corrected t0 before copy). Host MUST snapshot synchronously,
// reconstruct camera fallback before SDK evaluation, and cancel on rejection.
// The native matrix and copy are still executed and identity checked.
extern "C" FC4_API HRESULT WINAPI FC4SetNativeDlaaRouteWithIncoming(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4NativeDlaaMatrixSink,FC4NativeDlaaCameraSink) noexcept;
// During the exact native compose callback only: return an owning reference
// to the audited bound VS with absent viewport-index output, no HS/DS/GS,
// triangle strip and a full first viewport. No state changes.
// Explicit experimental geometry route; combined route has a separate API.
// All pointers are borrowed for the synchronous callback only.
struct FC4NativeGeometryDraw {
    ID3D11DeviceContext* context;
    ID3D11Buffer* source;
    ID3D11VertexShader* vertex;
    ID3D11PixelShader* pixel;
    ID3D11DepthStencilView* depth;
    UINT width,height;
    UINT64 interval,ordinal;
    FC4DrawKind kind;
    UINT elements,instances;
    BOOL fixedJitter;
    float jitter[2];
    // 1 archived VS, 2 position-only candidate, 3 previous-motion varying
    // candidate, 4 private GS depth-only, 5 private GS motion candidate,
    // 7 private VS color-only material with unchanged PS bindings,
    // 8 private final DS depth-only, 9 private final DS color-only material,
    // 10 private final DS motion candidate, 11 private GS color-only material,
    // 12 private final GS after tessellation, verified depth-only,
    // 13 private final GS after tessellation, color-only material,
    // 14 private final GS after tessellation, motion candidate.
    // Every class still
    // requires independent field-use approval.
    UINT vertexClass;
    char vertexSha256[65],pixelSha256[65];
    // Final raster stage reflected with no viewport-array-index output.
    // For classes 1-3 HS/DS/GS must be absent. Classes 4-5/11-14 have an exact GS.
    // Rebuild all private DLLs together.
    BOOL viewportZeroVerified{};
    // Private trial only: exact reflected position-only VS/null PS or
    // stable VS varyings with a reflected coverage-only PS. Actual depth-only
    // raster state required; original PS constants remain bound. No motion producer.
    BOOL depthOnlyVerified{};
    // Private built-in host only: validate the same draw without changing
    // GPU state or calling the submit callback. Caller forwards original.
    BOOL preflightOnly{};
    // Classes 4-6/11-14: exact retained final GS, borrowed during synchronous
    // callback. Older class 1-3 callers never access this appended field.
    ID3D11GeometryShader* geometry{};
    // Class 6, private viewport trial only. Borrowed canonical MRT4
    // identity, retained by the synchronous native caller, or null.
    IUnknown* viewportMotionTarget{};
    BOOL viewportLateColorOnly{};
    // Class 6 only: final DS, no GS, complete tessellation pair.
    // Private ABI: rebuild all DLLs together.
    ID3D11DomainShader* viewportDomain{};
    // Classes 8-10/12-14 only. Borrowed exact identities, synchronous callback;
    // caller established structural linkage and upstream dependency proof.
    ID3D11HullShader* projectionHull{};
    ID3D11DomainShader* projectionDomain{};
    D3D11_PRIMITIVE_TOPOLOGY projectionTopology{};
    // Private depth-only classes 1-4/8/12: registered coverage-only PS,
    // exact stage link and invariant non-position varyings. Rebuild together.
    BOOL projectionCoveragePixel{};
    // Private material classes 7/9/11/13: exact reflected SV_Target mask.
    // Zero is unproved; rebuild all private DLLs together.
    UINT projectionMaterialSlots{};
    // Exact reflected camera fields; PS b0 must be the original full
    // projection source. Only a proven XY subtraction permits substitution.
    BOOL projectionMaterialCameraB0{};
    BOOL projectionMaterialCompensatedXY{};
    // Nonzero only for a structurally proved plain chroma PS; private
    // callback rechecks original distinct b0 and full viewport.
    UINT projectionMaterialNativeChromaBytes{};
};
using FC4NativeGeometrySubmit=void (*)(void*) noexcept;
using FC4NativeGeometryApply=HRESULT (WINAPI*)(void*,const FC4NativeGeometryDraw*,FC4NativeGeometrySubmit,void*) noexcept;
struct FC4NativeGeometryCallbacks {void* user;FC4NativeGeometryApply apply;};
// Host must supply independently verified coverage and quiescent lifecycle.
// Null callbacks detach. Initial interval stays native until ordinary Present.
// This route alone cannot establish whole-scene coverage or enable DLAA.
extern "C" FC4_API HRESULT WINAPI FC4SetNativeGeometryRoute(IDXGISwapChain*,const FC4NativeGeometryCallbacks*) noexcept;
// Atomic combined route. begin selects one pixel offset; seal must
// independently attest whole-scene coverage, all writers and depth identity.
// Callbacks execute synchronously on the owner, without rendering/teardown.
using FC4NativeGeometryBegin=HRESULT (WINAPI*)(void*,UINT64,UINT,UINT,float*) noexcept;
using FC4NativeGeometrySeal=HRESULT (WINAPI*)(void*,UINT64,ID3D11Resource*,UINT64,const float*) noexcept;
struct FC4NativeCombinedGeometry {
    FC4NativeGeometryCallbacks draw;
    FC4NativeGeometryBegin begin;
    FC4NativeGeometrySeal seal;
    // Built-in private bring-up only: native geometry untouched, evaluate
    // isolated output, never publish it. Rebuild matching DLLs together.
    BOOL unjitteredEvaluationOnly{};
    // Private state-based shared raster route. Matrix sink is called
    // before camera candidates; camera sink must return S_FALSE for a
    // nonmatching candidate, S_OK for a match, hard failure on ambiguity.
    // Only this private flag permits multiple camera sink calls per interval.
    BOOL viewportTrial{};
    // Explicit trusted SR host only. Both zero retain native resolution.
    // Exact fixed SDK-optimal render extent, not a resize request.
    // Rebuild all matching modules; not available in archived trials.
    UINT renderWidth{},renderHeight{};
    BOOL privateSrComposition{};
};
extern "C" FC4_API HRESULT WINAPI FC4SetNativeDlaaCombinedRoute(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,
    FC4NativeDlaaMatrixSink,FC4NativeDlaaCameraSink,const FC4NativeCombinedGeometry*) noexcept;
// Candidate provenance of the actual compose t0, not proof of shader
// semantics, complete writes, color encoding or full scene coverage.
struct FC4NativeSceneWriter {
    UINT64 interval,ordinal;
    UINT vertices,instances;
    BOOL depthBound;
    char pixelSha256[65];
    BOOL fullscreenStateCandidate; // observed pipeline state, not shader coverage or color semantics
};
extern "C" FC4_API HRESULT WINAPI FC4ReadNativeSceneWriter(ID3D11DeviceContext*,FC4NativeSceneWriter*) noexcept;
// Current consecutive compose interval CPU wall time in milliseconds.
// Only available inside the sealed combined compose callback.
extern "C" FC4_API HRESULT WINAPI FC4ReadNativeFrameDelta(ID3D11DeviceContext*,UINT64,float*) noexcept;
// Join a retained canonical MRT4 identity to the actual pending incoming
// motion SRV. Only valid during the sealed combined compose callback.
extern "C" FC4_API HRESULT WINAPI FC4MatchNativeIncomingMotion(ID3D11DeviceContext*,UINT64,IUnknown*) noexcept;
// S_OK: sealed raster coverage and actual jitter. S_FALSE is reserved
// for sealed, unarmed private viewport inputs with incomplete coverage,
// with both actual jitter components zero. All other failures are errors.
extern "C" FC4_API HRESULT WINAPI FC4ReadNativeGeometryFrame(ID3D11DeviceContext*,UINT64,float*) noexcept;
// Candidate only: no complete writer coverage or GPU trust attestation.
extern "C" FC4_API HRESULT WINAPI FC4ReadNativeUploadCandidate(ID3D11DeviceContext*,ID3D11Buffer*,float*,UINT,UINT64*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4ReadNativeDlaaComposeVertex(ID3D11DeviceContext*,ID3D11VertexShader**) noexcept;
// Lightweight bounded-sample query, without display/HDR discovery.
extern "C" FC4_API BOOL WINAPI FC4ReadBackBuffer(FC4TargetInfo*) noexcept;
// Explicit controlled host only. Configure before chain creation; callback
// occurs on owner thread after successful non-test legacy Present. No teardown
// or reentrant rendering from callback. No Present1 interception.
using FC4PresentSink = void (WINAPI*)() noexcept;
// Experimental opt-in before factory/observer configuration. Select once on
// successful Present from a thread observed using the exact immediate context.
extern "C" FC4_API BOOL WINAPI FC4EnableRenderDiscovery() noexcept;
// Direct NGX only: learn candidates on ordinary successful Present, select
// after two consecutive audited compose/blit -> actual backbuffer -> Present
// intervals. No upgrade, no diagnostic follow, no SDK initialization.
// Same exclusive startup contract as FC4EnableRenderDiscovery.
extern "C" FC4_API BOOL WINAPI FC4EnableNativePublicationDiscovery() noexcept;
// Separate, one-shot private activation boundary, NOT the Present observer.
// Configure on startup owner before observer/factory. Invoked only after
// exact chain selection on successful ordinary Present, on render owner.
// Callback must establish exclusive graphics access and its own GPU fence.
using FC4NativePublicationActivation=HRESULT (WINAPI*)(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*) noexcept;
extern "C" FC4_API BOOL WINAPI FC4EnableNativePublicationActivation(FC4NativePublicationActivation,BOOL qualityPrepareOnly=FALSE) noexcept;
// Owning reference on selected render thread; S_FALSE before selection.
// Do not initialize SDK/reenter rendering inside the Present sink.
extern "C" FC4_API HRESULT WINAPI FC4ReadSelectedPublicationChain(IDXGISwapChain**) noexcept;
struct FC4QualityGeometry {UINT renderWidth{},renderHeight{},outputWidth{},outputHeight{};};
// Observed dimensions, not semantic evidence or SDK optimal settings.
extern "C" FC4_API HRESULT WINAPI FC4ReadSelectedQualityGeometry(FC4QualityGeometry*) noexcept;
extern "C" FC4_API BOOL WINAPI FC4EnablePresentObserver(FC4PresentSink) noexcept;
extern "C" FC4_API BOOL WINAPI FC4PresentWatching() noexcept;
// One explicit diagnostic capture, exact audited signature and 112-byte buffer only.
// Arm before the bounded draw budget is exhausted. Poll outside a draw, owner thread.
// Explicit opt-in, at most eight vertex-buffer samples of named matrices.
struct FC4CameraSample {
    char sha256[65];
    UINT64 commandOrdinal;
    UINT interval,slot,offset,storage,bufferBytes,firstConstant,constantCount,state;
    float viewport[6];
    UINT words[16]; // IEEE-754 binary32 raw words, only if state==FC4ConstantsReady
    // Optional inverse projection, current and previous view-rotation projection.
    // Storage 0 = absent, 2/3 = reflected row/column layout.
    UINT extraOffset[3],extraStorage[3],extraWords[3][16];
    UINT64 sceneConsumerOrdinal; // same-interval RTV identity observed as scene SRV, not last-writer proof
    UINT viewportCount,viewportIndex; // candidate only, selected index not proven to be used
    UINT layoutKind,usedMask; // 1=audited FC4 layout; bits 0..3 are RDEF USED, not actual access
    UINT viewportSelection; // 0=single/unique extent, 1=unverified fallback, 2=no usable viewport
    UINT depthWidth,depthHeight,depthFormat,depthSamples;
    UINT64 depthConsumerOrdinal; // same-interval DSV identity at audited motion prepass t0
    UINT fullLayout,fullUsedMask,fullPresentMask,fullWords[86]; // optional exact FC4 fields, not semantic proof
};
extern "C" FC4_API HRESULT WINAPI FC4ArmCamera() noexcept;
extern "C" FC4_API UINT WINAPI FC4CameraSampleCount() noexcept;
extern "C" FC4_API BOOL WINAPI FC4ReadCameraSample(UINT,FC4CameraSample*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4WriteCameraInventory(const wchar_t*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4ArmConstants() noexcept;
extern "C" FC4_API UINT WINAPI FC4PollConstants() noexcept;
extern "C" FC4_API BOOL WINAPI FC4ReadConstants(FC4ConstantSample*) noexcept;
#endif
