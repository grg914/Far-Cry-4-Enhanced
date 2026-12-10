#pragma once
#ifdef _WIN32
#include "d3d11_bridge.hpp"
#include "session.hpp"
#include "dunia_conversion.hpp"
#include "../third_party/fc5-dlss/gpu_probe.h"
#include "../third_party/fc5-dlss/perf_counter.h"
namespace fc4 {
// All resources and constants must be supplied by a verified host. This is not
// a shader discovery routine. Output is isolated, caller publishes only on success.
struct D3DFrame {
    ID3D11Texture2D* color{},*output{},*depth{},*motion{},*exposure{};
    sl::Constants constants{};
    uint32_t index{};
    bool semanticsVerified{},resolutionSeparated{},hudSeparate{},safeBoundary{};
    bool hdr{},autoExposure{};
    float preExposure{1.f};
    bool cameraOnlyDiagnostic{}; // private mode must match evidence; never strict object-motion proof
};
HRESULT createDlssOutput(ID3D11Device*,UINT width,UINT height,ID3D11Texture2D**) noexcept;
// Current process budget on the actual device adapter, not physical VRAM capacity.
// Single-node local memory segment. Call at controlled intervals, not per draw.
// Query failure leaves a zeroed snapshot; zero budget is not usable evidence.
struct LocalMemoryBudget {uint64_t budget{},usage{},availableForReservation{},reservation{};};
HRESULT queryLocalMemoryBudget(ID3D11Device*,LocalMemoryBudget&) noexcept;
// Logical payload of the persistent native adapter textures. Not actual
// residency: excludes SDK, driver, resource alignment and game allocations.
struct NativeTexturePlan {
    UINT64 inputs{},output{},postFx{};
    constexpr UINT64 total() const noexcept{return inputs+output+postFx;}
};
constexpr NativeTexturePlan nativeTexturePlan(UINT rw,UINT rh,UINT ow,UINT oh,
    bool incomingMotion,bool privatePostFx) noexcept {
    if(!rw||!rh||!ow||!oh||rw>16384||rh>16384||ow>16384||oh>16384)return {};
    const UINT64 r=UINT64(rw)*rh,o=UINT64(ow)*oh;
    return {r*(incomingMotion?20u:16u),o*8u,privatePostFx?o*5u:0u};
}
// Headroom is saturating, not an allocation guarantee or a residency limit.
constexpr UINT64 localMemoryHeadroom(const LocalMemoryBudget& b) noexcept {
    return b.budget>b.usage?b.budget-b.usage:0;
}
static_assert(nativeTexturePlan(3840,2160,3840,2160,true,false).total()==232243200ull);
static_assert(nativeTexturePlan(2560,1440,3840,2160,true,true).total()==181555200ull);
static_assert(nativeTexturePlan(16385,2160,3840,2160,true,true).total()==0);
static_assert(localMemoryHeadroom({100,120,0,0})==0);
// Host must independently verify that this exact sampler/view pairing is
// exclusively used by opaque scene material sampling with implicit LOD.
// High-frequency, alpha-tested and shared/secondary-pass samplers excluded.
// Create once per verified pairing and prepared mode; never bind globally.
struct SceneSamplerEvidence {
    bool opaqueMaterialVerified{},exclusivePairVerified{},implicitLodVerified{};
};
HRESULT createSceneSamplerVariant(ID3D11Device*,const Session&,ID3D11SamplerState* original,
    ID3D11ShaderResourceView* material,const SceneSamplerEvidence&,UINT anisotropy,
    ID3D11SamplerState** out) noexcept;
// Explicit verified affine decode of typed SRV RG values into signed normalized
// previous-minus-current UV displacement, +Y down. Not a Dunia format guess.
// Host attests dense finite motion including camera movement, no invalid
// sentinel, correct jitter convention, same frame and a safe command boundary.
struct MotionDecode {
    float scaleX{},scaleY{},biasX{},biasY{};
    UINT frame{},sourceFrame{};
    bool encodingVerified{},sameFrameVerified{},denseValid{},safeBoundary{};
};
HRESULT createNormalizedMotion(ID3D11Device*,UINT width,UINT height,ID3D11Texture2D**) noexcept;
// Exact audited zero-vector camera fallback contract, on private SDK inputs.
// The supplied camera transform and independent engine matrix are unjittered.
// Object vector convention must be supplied, not inferred from texture format.
// currentViewportShifted assumes the previous varying is unjittered and
// the current coordinate includes the viewport translation. A separately
// established zero-sentinel contract is mandatory for that path.
enum class DuniaObjectMotionConvention : unsigned { unjittered=0,currentViewportShifted=1 };
// The input depth is projective [0,1], sampled at the jittered raster pixel.
struct DuniaCameraMotion {
    CameraTransforms camera{};
    std::array<float,16> nativeMatrixColumnMajor{};
    sl::float2 rasterJitter{};
    UINT frame{},depthFrame{},motionFrame{};
    bool routeVerified{},rasterVerified{},objectMotionVerified{},depthVerified{},denseValid{},safeBoundary{};
    DuniaObjectMotionConvention objectConvention{};
    bool zeroSentinelPreserved{};
    bool cameraOnly{}; // private diagnostic: reconstruct every pixel, never use object vectors
};
// Explicit proof for the incoming-object branch; the remaining camera,
// depth and frame checks are shared with the existing assembly.
struct DuniaIncomingMotionEvidence {
    bool objectMotionVerified{},denseValid{};
    DuniaObjectMotionConvention objectConvention{};
    bool zeroSentinelPreserved{};
    bool cameraOnly{}; // private diagnostic: reconstruct every pixel, never use object vectors
};
// Only finite perspective projection with positive view-axis Z, not radial
// distance, log depth or an inferred engine convention.
struct DepthDecode {
    float scale{},bias{},nearPlane{},farPlane{};
    sl::float4x4 projection{};
    UINT frame{},sourceFrame{};
    bool reversedZ{},encodingVerified{},projectionVerified{},sameFrameVerified{},denseValid{},safeBoundary{};
};
HRESULT createProjectiveDepth(ID3D11Device*,UINT width,UINT height,ID3D11Texture2D**) noexcept;
// Optional controlled-host resources. No engine allocations are intercepted.
// All resources are created transactionally; existing bundles are not overwritten.
struct D3DRenderTargets {
    ComPtr<ID3D11Texture2D> color,depth,motion,output;
    ComPtr<ID3D11RenderTargetView> colorRtv,motionRtv;
    ComPtr<ID3D11DepthStencilView> depthDsv;
    ComPtr<ID3D11ShaderResourceView> colorSrv,depthSrv,motionSrv,outputSrv;
    bool empty() const noexcept {
        return !color&&!depth&&!motion&&!output&&!colorRtv&&!motionRtv&&!depthDsv&&!colorSrv&&!depthSrv&&!motionSrv&&!outputSrv;
    }
};
HRESULT createRenderTargets(ID3D11Device*,UINT renderWidth,UINT renderHeight,UINT outputWidth,UINT outputHeight,D3DRenderTargets&,bool dlaa=false) noexcept;
// Controlled-host output-resolution post-FX MRT pair, not engine allocation
// interception. The host must independently verify producer/consumer roles,
// native coverage, matching DSV (if any), luminance readers and color transfer.
// Allocate once per output extent; never call this in a per-draw path.
// BGRA8 is post-tonemap SDR, not a DLSS input or HDR scene surface.
struct D3DPostFxTargets {
    ComPtr<ID3D11Texture2D> color,luminance;
    ComPtr<ID3D11RenderTargetView> colorRtv,luminanceRtv;
    ComPtr<ID3D11ShaderResourceView> colorSrv,luminanceSrv;
    bool empty() const noexcept {
        return !color&&!luminance&&!colorRtv&&!luminanceRtv&&!colorSrv&&!luminanceSrv;
    }
};
HRESULT createSingleSamplePostFxTargets(ID3D11Device*,UINT outputWidth,UINT outputHeight,D3DPostFxTargets&) noexcept;
// Controlled host has configured the exact native producer for output-sized
// SDR MRTs and independently verified its geometry, other inputs/constants,
// color transfer/exposure and absence of external side effects. No game hook.
// The original FP16 scene must be bound at PS t0, and the output SRV must
// be the actual isolated DLSS output. Only one direct Draw is supported.
struct D3DPostFxRoute {
    ID3D11PixelShader* producer{};
    ID3D11ShaderResourceView* reconstructed{};
    const D3DPostFxTargets* targets{};
    UINT vertexCount{},startVertex{};
    bool routeVerified{},geometryVerified{},sameColorEncoding{},auxiliaryInputsVerified{};
    // Optional exact viewport-zero route (mandatory for multiple viewports):
    // independently audited exact VS and actual draw proven to route every
    // primitive to viewport 0, even when only one viewport is bound. In particular
    // no SV_ViewportArrayIndex override, including on OPTIONS3-capable devices.
    // The bound VS must match and no HS/DS/GS may be active.
    ID3D11VertexShader* viewport0Vertex{};
    bool viewport0OnlyVerified{};
    // Optional first-integration route: preserve existing native 2x BGRA8/R8
    // MRTs and all downstream resolves/readers. Host verifies their exact role,
    // complete overwrite and safety; no allocation interception or AA override.
    // The default remains the original controlled single-sample route.
    bool preserveNativeMsaaVerified{};
    // Explicit controlled SR route for a render-sized native compose pair.
    // The caller owns preallocated, distinct display-sized private MRTs,
    // attests normalized fullscreen UV/constant semantics at the larger
    // viewport, no active queries and no native bindings of private MRTs.
    // A successful draw writes ONLY private targets. Native compose must
    // still execute once; the host must separately join final publication.
    const D3DPostFxTargets* privateOutput{};
    bool privateOutputVerified{};
};


// Verified controlled-host route, not a diagnostic candidate. The expected
// consumer shader object and both native resources are supplied independently.
struct D3DHandoffRoute {
    ID3D11Texture2D* nativeTemporalOutput{};
    ID3D11Texture2D* destination{};
    ID3D11PixelShader* consumerShader{};
    UINT inputSlot{};
    bool routeVerified{},sameColorEncoding{};
};
// Actual typed base-mip views from the same verified engine frame.
// Depth is the R32_FLOAT UAV produced by the audited non-MSAA pass.
// No inference of role, color transfer or temporal convention from formats.
struct D3DFrameViews {
    ID3D11ShaderResourceView* color{};
    ID3D11UnorderedAccessView* depth{};
    ID3D11ShaderResourceView* motion{};
};
struct D3DInputSnapshot {
    ComPtr<ID3D11Texture2D> color,depth,motion;
    UINT width{},height{};
    bool empty()const noexcept{return !color&&!depth&&!motion;}
};
class D3DFrameExecutor {
    ComPtr<ID3D11Device> device_;
    ComPtr<ID3D11DeviceContext1> context_;
    ComPtr<ID3DDeviceContextState> scratch_,previous_;
    ComPtr<ID3D11ComputeShader> motionDecodeShader_;
    ComPtr<ID3D11Buffer> motionDecodeConstants_;
    ComPtr<ID3D11ComputeShader> cameraMotionShader_;
    ComPtr<ID3D11Buffer> cameraMotionConstants_;
    ComPtr<ID3D11ComputeShader> depthDecodeShader_;
    ComPtr<ID3D11Buffer> depthDecodeConstants_;
    D3DInputSnapshot inputs_;
    ComPtr<ID3D11Texture2D> reconstructedMotion_;
    ComPtr<ID3D11ShaderResourceView> incomingDepthSrv_,incomingMotionSrv_;
    ComPtr<ID3D11UnorderedAccessView> reconstructedMotionUav_;
    UINT failedMotionWidth_{},failedMotionHeight_{};
    UINT failedInputWidth_{},failedInputHeight_{};
    UINT failedColorWidth_{},failedColorHeight_{};
    DWORD owner_{};
    bool active_{};
    bool timingEnabled_{};
    FC5::GPUProbe timing_;
    FC5::PerfCounter evaluationWall_;
    struct Pending {
        FrameSession* session{};
        uint32_t index{};
        UINT slot{};
        bool postFx{},splitInputs{},incomingMotion{},preserveNativeBindings{},depthRefreshed{};
        ComPtr<ID3D11Texture2D> originalDepth,originalMotion;
        ComPtr<ID3D11Texture2D> result,nativeOutput,destination;
        ComPtr<ID3D11PixelShader> shader;
    } pending_;
    HRESULT ensureInputStorage(UINT width,UINT height,bool needColor=true) noexcept;
    HRESULT ensureReconstructedMotion() noexcept;
    HRESULT ensureCameraMotionProgram() noexcept;
    // Optional matrix is private to a successful same-frame assembly.
    // The public reconstruction API always derives it independently.
    HRESULT reconstructDuniaCameraMotionImpl(ID3D11ShaderResourceView*,ID3D11ShaderResourceView*,
        ID3D11Texture2D*,const DuniaCameraMotion&,const sl::float4x4* assembled) noexcept;
    bool save() noexcept;
    void restore() noexcept;
    Reply renderImpl(FrameSession&,const D3DFrame&,ID3D11Texture2D* destination);
    Reply validatePostFx(FrameSession&,const D3DFrame&,const D3DPostFxRoute&) noexcept;
    Reply renderPostFxImpl(FrameSession&,const D3DFrame&,const D3DPostFxRoute&,bool alreadyEvaluated);
    Reply assembleDunia(FrameSession&,D3DFrame&,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&);
public:
    D3DFrameExecutor()=default;
    D3DFrameExecutor(const D3DFrameExecutor&)=delete;
    D3DFrameExecutor& operator=(const D3DFrameExecutor&)=delete;
    ~D3DFrameExecutor(){restore();}
    HRESULT initialize(ID3D11DeviceContext*,ID3D11Device* expected) noexcept;
    // Native attachment preparation: allocate all private inputs and compile
    // the incoming-motion program before geometry callbacks can arm jitter.
    // No commands, snapshots or SDK evaluation; only the owner may call.
    HRESULT prepareNativeInputStorage(UINT width,UINT height,bool incomingMotion) noexcept;
    // Opt-in controlled host measurement, never a game hook or Present wait.
    // GPU segments: before evaluation, evaluation, after evaluation/publication.
    // CPU wall time is not GPU time or application FPS. Single owner thread.
    struct Timing {uint64_t gpuSamples{},gpuDropped{},gpuInvalid{},cpuSamples{};double gpuMs[3]{},cpuTotalMs{},cpuPeakMs{};bool gpuFailed{};};
    bool setTimingEnabled(bool) noexcept;
    bool readTiming(Timing&) noexcept;
    // S_OK = conversion submitted, not GPU completion. Caller owns the
    // destination; use only after success, and use mvecScale={1,1}.
    HRESULT normalizeMotion(ID3D11ShaderResourceView*,ID3D11Texture2D*,const MotionDecode&) noexcept;
    HRESULT projectDepth(ID3D11ShaderResourceView*,ID3D11Texture2D*,const DepthDecode&) noexcept;
    // Reads incoming (before native fallback) motion, not corrected motion.
    // Caller-owned distinct RG32_FLOAT or RG16_FLOAT output. No engine writes.
    HRESULT reconstructDuniaCameraMotion(ID3D11ShaderResourceView* depth,ID3D11ShaderResourceView* incoming,
        ID3D11Texture2D* destination,const DuniaCameraMotion&) noexcept;
    // Copy actual typed views into private typed textures. No shader conversion,
    // CPU readback or game writes. Out owns references and must initially be empty.
    // The executor retains a reusable allocation; contents are overwritten next call.
    HRESULT snapshotInputs(const D3DFrameViews&,UINT width,UINT height,D3DInputSnapshot& out) noexcept;
    // Call only after GPU quiescence and SDK release of all tagged inputs.
    // Drop executor-owned storage before a resize or mode change; external
    // snapshot references remain owned by their callers. Clear OOM latch.
    HRESULT releaseInputStorage(bool graphicsQuiescent) noexcept;
    // Logical texture bytes only, excluding driver padding and SDK allocations.
    UINT64 inputStorageBytes() const noexcept {
        return UINT64(inputs_.width)*inputs_.height*((inputs_.color?8u:0u)+(inputs_.depth?4u:0u)+(inputs_.motion?4u:0u)+(reconstructedMotion_?4u:0u));
    }
    Reply render(FrameSession&,const D3DFrame&);
    // Evaluate then feed the reconstructed FP16 SRV directly to the original
    // post-FX draw, restoring t0. Other bindings remain unchanged. rendered
    // means draw submitted, not GPU completion. On rejection before draw use
    // native path; never publish private MRTs after a failed evaluation.
    Reply renderPostFx(FrameSession&,const D3DFrame&,const D3DPostFxRoute&);
    // Read-only preflight of the exact late compose state while an early
    // depth/motion snapshot is pending. No evaluation or draw on success.
    // Publication independently revalidates the same state.
    Reply preflightSplitPostFx(FrameSession&,uint32_t frame,ID3D11ShaderResourceView* scene,
        ID3D11Texture2D* output,const D3DPostFxRoute&) noexcept;
    // Evaluate at a verified temporal boundary using actual engine views.
    // Retain original scene identity and isolated output, not a copy of native
    // scene for later publication. The native passes must still run.
    // The host must prove that views.color is the same image/encoding consumed
    // by the eventual post-FX t0; no inferred equivalence between textures.
    Reply stageDuniaPostFx(FrameSession&,D3DFrame,const D3DFrameViews&,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&,ID3D11PixelShader* producer,bool routeVerified);
    // Capture the verified completed depth and corrected-motion resources
    // at their earlier boundary, then consume once when FP16 scene color
    // is ready in the same frame. No CPU readback or native writes.
    HRESULT captureDuniaDepthMotion(FrameSession&,uint32_t frame,ID3D11UnorderedAccessView*,
        ID3D11ShaderResourceView*,bool routeVerified,bool safeBoundary,bool incomingMotion=false,
        bool preserveNativeBindings=false) noexcept;
    // Same pending camera-only frame, one private depth copy; no new
    // motion snapshot, no session advancement, no native binding change.
    HRESULT refreshDuniaSplitDepth(FrameSession&,uint32_t frame,ID3D11UnorderedAccessView*) noexcept;
    Reply stageDuniaSplitPostFx(FrameSession&,D3DFrame,ID3D11ShaderResourceView*,
        const DuniaTemporalRaw&,const DuniaConvention&,const CameraTransforms&,
        const DuniaFrameEvidence&,ID3D11PixelShader*,bool routeVerified,
        const DuniaIncomingMotionEvidence* incoming=nullptr,bool allowDirectScene=false);
    bool splitInputsPending() const noexcept{return pending_.session&&pending_.splitInputs;}
    // Single-use, same-frame consumption. Host must prove original scene
    // provenance unchanged (no intervening conflicting writes) and safe
    // pre-HUD boundary. Cancel at Present/resize/shutdown if not consumed.
    // Only rendered means the original producer Draw was submitted.
    Reply publishPostFx(FrameSession&,uint32_t frame,const D3DPostFxRoute&,bool nativeSceneUnchanged,bool beforeHud);

    // Isolated output only, using real engine views and independently verified
    // evidence. No publication, even on success. Caller must run native path.
    Reply renderDuniaSnapshot(FrameSession&,D3DFrame,const D3DFrameViews&,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&);
    // Optional controlled-host scene publication, same-size FP16 copy only.
    // Destination must be independently verified as safe before HUD, not a guessed game target.
    Reply renderTo(FrameSession&,const D3DFrame&,ID3D11Texture2D* destination);
    Reply renderDuniaTo(FrameSession&,D3DFrame,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&,ID3D11Texture2D* destination);
    // Evaluate into isolated output while leaving the native temporal draw
    // and its history intact. Caller runs native draw even on success.
    Reply stageHandoff(FrameSession&,const D3DFrame&,const D3DHandoffRoute&);
    Reply stageDuniaHandoff(FrameSession&,D3DFrame,const DuniaTemporalRaw&,const DuniaConvention&,
        const CameraTransforms&,const DuniaFrameEvidence&,const D3DHandoffRoute&);
    // Call before the independently verified native consumer, at most once.
    // Only rendered means the caller may omit that consumer. Otherwise run it.
    Reply publishHandoff(FrameSession&,uint32_t frame,bool nativeSubmitted,bool beforeHud);
    // Required before Present, resize, shutdown, or any skipped consumer.
    // Session and executor must outlive a pending route; single owner thread.
    bool cancelHandoff(FrameSession&) noexcept;
    bool handoffPending() const noexcept{return pending_.session!=nullptr;}
    bool postFxPending() const noexcept{return pending_.session!=nullptr&&pending_.postFx;}
    bool matches(ID3D11DeviceContext* c) const noexcept;
};
}
#endif
