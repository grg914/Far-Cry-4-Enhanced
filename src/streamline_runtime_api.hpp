#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>
#include <sl.h>
#include "dunia_conversion.hpp"
#ifdef FC4Streamline_EXPORTS
#define FC4_SL_API __declspec(dllexport)
#else
#define FC4_SL_API __declspec(dllimport)
#endif
struct FC4SlHandle;
// Single explicit controlled-host session, before the first graphics hooks.
// Directory must be trusted, local and contain the four exact audited binaries.
// Opening resolves exports only; no SDK initialization, rendering or OTA.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlOpen(const wchar_t* directory,FC4SlHandle**) noexcept;
// Optional Reflex/PCL runtime; validates two additional pinned binaries before SDK init.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlOpenWithReflex(const wchar_t*,FC4SlHandle**) noexcept;
// Numeric mode: caller supplies a legitimately assigned NVIDIA application ID.
// projectId must be null; use FC4SlStartProject for a project GUID.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStart(FC4SlHandle*,UINT width,UINT height,
    BOOL experimentalM,UINT appId,const char* projectId,BOOL beforeGraphics) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlBindDevice(FC4SlHandle*,ID3D11Device*) noexcept;
// Stable wrapper mode values (not the numerical SDK DLSSMode enum).
// 0 = Quality (legacy K/M flag), 1 = Balanced K, 2 = Performance M, 3 = DLAA K.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStartMode(FC4SlHandle*,UINT width,UINT height,
    UINT mode,BOOL experimentalM,UINT appId,const char* projectId,BOOL beforeGraphics) noexcept;
// Documented Streamline/NGX project identity mode, eCustom engine.
// Caller supplies an actual project GUID and nonempty engine version.
// No numeric application ID, borrowed game identity or automatic OTA.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStartProject(FC4SlHandle*,UINT width,UINT height,
    UINT mode,BOOL experimentalM,const char* projectId,const char* engineVersion,BOOL beforeGraphics) noexcept;
// Initialize the SDK before graphics creation, without guessing output size.
// The first owning swapchain supplies its real extent during BindPresentation.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStartProjectDeferred(FC4SlHandle*,UINT mode,BOOL experimentalM,
    const char* projectId,const char* engineVersion,BOOL beforeGraphics) noexcept;
struct FC4SlRenderSize {
    UINT optimalWidth,optimalHeight,minWidth,minHeight,maxWidth,maxHeight;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlQueryOptimal(FC4SlHandle*,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// Upgrade the caller's owning swapchain reference in place immediately after creation.
// Caller must use the returned pointer, even on error, and never keep an obsolete copy.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlBindPresentation(FC4SlHandle*,IDXGISwapChain**,BOOL beforeFirstUse) noexcept;
// Optional one-time startup -> render-thread handoff, after successful
// initialization (before device selection or before presentation bind), or
// after successful presentation bind, before any executor exists. The old
// owner makes this its final call, with destination waiting and all graphics/SDK
// work quiescent. New owner completes binding/prepare/evaluate/shutdown/close.
// No implicit handoff, concurrent access, or migration after first evaluation.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlTransferStartupOwner(FC4SlHandle*,DWORD targetThreadId,BOOL quiescent) noexcept;
// Requires the actual single-sample backbuffer to match the configured output dimensions.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlPrepare(FC4SlHandle*,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// Explicit two-stage resize of the existing upgraded swapchain, not a new chain.
// Caller stops frame submissions and completes outstanding GPU work first.
// Release all caller-owned old render targets before ResizeBuffers.
// No automatic ResizeBuffers, GPU wait, or game hook occurs here.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlBeginResize(FC4SlHandle*,BOOL graphicsQuiescent) noexcept;
// Call after successful host resize (or after restoring the old dimensions).
// Derives output extent from the actual new backbuffer of the same chain.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlFinishResize(FC4SlHandle*,IDXGISwapChain*,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// Mode transition is only accepted after BeginResize; may retain the same output extent.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlFinishResizeMode(FC4SlHandle*,IDXGISwapChain*,UINT mode,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// The SDK constants must be populated using verified engine conventions.
struct FC4SlFrameInput {
    ID3D11Texture2D* color,*output,*depth,*motion,*exposure;
    const sl::Constants* constants;
    UINT index;
    // resolutionSeparated attests independent scene/output resources and verified extents;
    // DLAA permits identical dimensions, never resource aliasing or unverified boundaries.
    BOOL semanticsVerified,resolutionSeparated,hudSeparate,safeBoundary,hdr,autoExposure;
    float preExposure;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCreateOutput(FC4SlHandle*,ID3D11Texture2D**) noexcept;
// Optional verified affine motion decode at the prepared internal resolution.
// Allocate once per extent; caller owns the returned reference. No game hook.
struct FC4SlMotionDecode {
    float scaleX,scaleY,biasX,biasY;
    UINT frame,sourceFrame;
    BOOL encodingVerified,sameFrameVerified,denseValid,safeBoundary;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCreateNormalizedMotion(FC4SlHandle*,ID3D11Texture2D**) noexcept;
// S_OK means submitted. The source must be dense valid 2D motion including
// camera movement. Caller must use this frame's result with mvecScale={1,1}
// and matching jitter metadata, never double-normalize. On failure fallback.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlNormalizeMotion(FC4SlHandle*,ID3D11DeviceContext*,
    ID3D11ShaderResourceView*,ID3D11Texture2D*,const FC4SlMotionDecode*) noexcept;
// Explicit linear view-axis depth -> device Z. Projection must match the
// same frame and finite D3D perspective. Use corresponding depthInverted flag.
struct FC4SlDepthDecode {
    float scale,bias,nearPlane,farPlane;
    const sl::float4x4* projection;
    UINT frame,sourceFrame;
    BOOL reversedZ,encodingVerified,projectionVerified,sameFrameVerified,denseValid,safeBoundary;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCreateProjectiveDepth(FC4SlHandle*,ID3D11Texture2D**) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlProjectDepth(FC4SlHandle*,ID3D11DeviceContext*,
    ID3D11ShaderResourceView*,ID3D11Texture2D*,const FC4SlDepthDecode*) noexcept;
// Optional caller-owned targets, allocated at the SDK-recommended internal extent
// and the current output extent. Initialize every pointer to null before calling.
// On success release each returned COM reference (including views) separately;
// on failure none are transferred. The host still renders the actual scene.
struct FC4SlRenderTargets {
    ID3D11Texture2D *color,*depth,*motion,*output;
    ID3D11RenderTargetView *colorRtv,*motionRtv;
    ID3D11DepthStencilView *depthDsv;
    ID3D11ShaderResourceView *colorSrv,*depthSrv,*motionSrv,*outputSrv;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCreateRenderTargets(FC4SlHandle*,FC4SlRenderTargets*) noexcept;
// S_OK only when the isolated output is ready. Otherwise run the original
// renderer and never publish this texture. Caller owns all texture references.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlEvaluate(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*) noexcept;
// Optional same-frame publication to a distinct, caller-verified pre-HUD FP16 scene target.
// Exact size/format, no scaling, tonemap, UI composition or Present. On failure use native rendering.
// Destination is not touched if resource validation or DLSS evaluation fails.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlEvaluateTo(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,ID3D11Texture2D* sceneDestination) noexcept;
// Explicit evidence-based path: input.constants must be null; generated constants
// come only from this verified frame evidence. All references remain caller-owned.
struct FC4SlDuniaEvidence {
    const fc4::DuniaTemporalRaw* temporal;
    const fc4::DuniaConvention* convention;
    const fc4::CameraTransforms* camera;
    const fc4::DuniaFrameEvidence* frame;
};
// Isolated evaluation from actual typed views on the caller's verified frame.
// input.color/depth/motion/constants must be null. Output remains private;
// never suppress native rendering based on this return value.
struct FC4SlDuniaViews {
    ID3D11ShaderResourceView* color;
    ID3D11UnorderedAccessView* depth;
    ID3D11ShaderResourceView* motion;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlEvaluateDuniaSnapshot(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,const FC4SlDuniaViews*,const FC4SlDuniaEvidence*) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlEvaluateDuniaTo(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,const FC4SlDuniaEvidence*,ID3D11Texture2D* sceneDestination) noexcept;
// Deferred publication route: caller independently verifies shader, resources,
// native execution, color encoding, and the pre-HUD boundary. Diagnostic
// candidate identity alone is insufficient. References retained until consumed.
struct FC4SlHandoffRoute {
    ID3D11Texture2D* nativeTemporalOutput,*destination;
    ID3D11PixelShader* consumerShader;
    UINT inputSlot;
    BOOL routeVerified,sameColorEncoding;
};
// S_OK means isolated output staged, NOT published. Always execute the native
// temporal pass. Ordinary evaluation is blocked while this route is pending.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStageHandoff(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,const FC4SlHandoffRoute*) noexcept;
// Same as stage above, but input.constants must be null; independently verified
// Dunia evidence is converted by the existing constants assembly contract.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStageDuniaHandoff(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,const FC4SlDuniaEvidence*,const FC4SlHandoffRoute*) noexcept;
// S_OK alone permits omission of the verified consumer; on failure run native.
// One attempt per staged result. Caller must cancel any skipped consumer before
// Present. BeginResize and Shutdown cancel pending work automatically.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlPublishHandoff(FC4SlHandle*,ID3D11DeviceContext*,UINT frame,BOOL nativeSubmitted,BOOL beforeHud) noexcept;
// Deferred post-FX path from verified actual scene views; the same snapshot
// contract applies. S_OK stages the output only; native passes must continue.
// No route discovery, game interception, or implicit evidence is supplied.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStageDuniaPostFx(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,
    const FC4SlDuniaViews*,const FC4SlDuniaEvidence*,ID3D11PixelShader* producer,BOOL routeVerified) noexcept;
// Earlier verified completed depth/corrected-motion boundary. Capture
// private GPU copies, never evaluate or publish here. Cancel at frame end.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCaptureDuniaDepthMotion(FC4SlHandle*,ID3D11DeviceContext*,UINT frame,
    ID3D11UnorderedAccessView*,ID3D11ShaderResourceView*,BOOL routeVerified,BOOL safeBoundary) noexcept;
// Same-frame color boundary, consumes early copies exactly once. Input
// resource pointers/constants remain null. S_OK means staged, not published.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStageDuniaSplitPostFx(FC4SlHandle*,ID3D11DeviceContext*,const FC4SlFrameInput*,
    ID3D11ShaderResourceView*,const FC4SlDuniaEvidence*,ID3D11PixelShader*,BOOL routeVerified) noexcept;
// Exact caller-verified bound producer, geometry and output attachments.
// All pointers are borrowed for this synchronous call. The reconstructed view
// must address the staged isolated result. PreserveNativeMsaaVerified selects
// the 2x native-style BGRA8/R8 pair; otherwise both attachments must be 1x.
struct FC4SlPostFxRoute {
    ID3D11PixelShader* producer;
    ID3D11ShaderResourceView* reconstructed;
    ID3D11RenderTargetView* colorRtv,*luminanceRtv;
    ID3D11VertexShader* viewport0Vertex;
    UINT vertexCount,startVertex;
    BOOL routeVerified,geometryVerified,sameColorEncoding,auxiliaryInputsVerified;
    BOOL viewport0OnlyVerified,preserveNativeMsaaVerified;
};
// S_OK means the actual producer Draw was submitted with the isolated output.
// Do not submit it again. Any other result requires native fallback. Consume
// the pending route once; cancel skipped draws before Present.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlPublishPostFx(FC4SlHandle*,ID3D11DeviceContext*,UINT frame,
    const FC4SlPostFxRoute*,BOOL nativeSceneUnchanged,BOOL beforeHud) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCancelHandoff(FC4SlHandle*) noexcept;
// Render-owner binding for FC4NativeDlaaCallbacks (same callback ABI).
// Host owns this storage, prepared handle, selected chain, private output
// and its SRV until detachment. Initialize counters to zero; choose frameBase
// so the resulting SDK frame indices never repeat in this session.
// Provider fills per-frame evidence without rendering or changing state;
// pointed-to data stays valid until compose returns. No inferred semantics.
struct FC4SlNativeDlaaFrame {
    FC4SlFrameInput input{};
    FC4SlDuniaEvidence evidence{};
    FC4SlPostFxRoute route{};
};
struct FC4SlNativeDlaaBinding {
    FC4SlHandle* handle{};
    IDXGISwapChain* primary{};
    ID3D11Texture2D* output{};
    ID3D11ShaderResourceView* reconstructed{};
    void* user{};
    HRESULT (WINAPI* frameEvidence)(void*,ID3D11DeviceContext*,UINT,FC4SlNativeDlaaFrame*) noexcept{};
    UINT frameBase{};
    UINT64 lastInterval{},pendingInterval{};
    // Use with FC4SetNativeDlaaRouteWithMatrix; no previous-frame reuse.
    BOOL useLiveMatrix{};
    UINT64 matrixInterval{};
    std::array<float,16> liveMatrix{};
    BOOL useLiveCamera{};
    UINT64 cameraInterval{};
    std::array<float,232> liveCamera{};
    // Explicit auto-exposure contract: scene is linear HDR, not pre-exposed.
    // This is not a statement about the monitor HDR mode.
    BOOL nativeAutoExposure{};
    UINT64 publishedInterval{};
    // Optional proof query from the native installer's own module.
    HRESULT (WINAPI* composeVertex)(ID3D11DeviceContext*,ID3D11VertexShader**) noexcept{};
};
// Install together using FC4SetNativeDlaaRoute. Detach before resize, mode
// transition, shutdown, releasing resources or binding. Host still supplies
// the real temporal contract and prepared session.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlNativeDlaaCapture(void*,ID3D11DeviceContext*,UINT64,
    ID3D11UnorderedAccessView*,ID3D11ShaderResourceView*) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlNativeDlaaCompose(void*,ID3D11DeviceContext*,UINT64,
    ID3D11ShaderResourceView*,ID3D11RenderTargetView*,ID3D11RenderTargetView*) noexcept;
extern "C" FC4_SL_API void WINAPI FC4SlNativeDlaaCancel(void*) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlNativeDlaaMatrix(void*,UINT64,const float*) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlNativeDlaaCamera(void*,UINT64,const float*) noexcept;
// Managed live attachment for the already selected and upgraded main chain.
// The caller supplies FC4SetNativeDlaaRouteWithInputs from FC4Enhanced.dll,
// retains that module until detach, and attests the linear, non-pre-exposed
// scene contract. Actual game selection/ownership is not inferred here.
// Output, SRV, binding and callback storage are retained by the handle.
struct FC4NativeDlaaCallbacks;
using FC4SlNativeDlaaSink=HRESULT (WINAPI*)(void*,UINT64,const float*) noexcept;
using FC4SlNativeDlaaInstaller=HRESULT (WINAPI*)(IDXGISwapChain*,const FC4NativeDlaaCallbacks*,FC4SlNativeDlaaSink,FC4SlNativeDlaaSink) noexcept;
using FC4SlNativeDlaaProvider=HRESULT (WINAPI*)(void*,ID3D11DeviceContext*,UINT,FC4SlNativeDlaaFrame*) noexcept;
// Requires presentation_bound or prepared with matching auto-exposure options,
// native DLAA, owner thread, observation paused and verified primary identity.
// If prepare succeeds but attach fails, session remains prepared, without live
// callbacks; retry or shutdown is safe. On reattach use a frameBase at least
// as large as the last captured SDK frame index (globally monotonic).
extern "C" FC4_SL_API HRESULT WINAPI FC4SlAttachNativeDlaa(FC4SlHandle*,IDXGISwapChain*,FC4SlNativeDlaaInstaller,
    void* user,FC4SlNativeDlaaProvider,BOOL linearNonPreExposedScene,UINT frameBase) noexcept;
// Quiescent detach first; then resize/mode change or SDK shutdown.
// On detach failure retain all callback storage and resources.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlDetachNativeDlaa(FC4SlHandle*,BOOL graphicsQuiescent) noexcept;
// Explicit main-chain lifecycle notification. Call on the owner before frame
// evaluation and before the selected chain's Present (frameEnding=TRUE).
// Pass only the verified primary chain, never secondary/probe Presents.
// A mismatch (including null, denoting loss of the primary chain) permanently
// disables this session; host renders/presents natively and shuts down when
// quiescent. No new chain is upgraded and no native Present is intercepted.
// S_OK means the chain still matches; at frame end any unpublished handoff
// has been canceled. Existing callers still must cancel skipped consumers.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlCheckPresentation(FC4SlHandle*,IDXGISwapChain* primary,BOOL frameEnding) noexcept;
// Serial verified engine boundaries only. Modes: 0 Off, 1 On, 2 Boost.
// Markers 0..5 match the pinned PCL SDK; 8 is a genuine consumed PCL ping.
// Begin is the independently verified sleep point, NOT Present.
// S_FALSE means unavailable/rejected; no successful measurement implied.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlReflexCapabilities(FC4SlHandle*,BOOL*,UINT*) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlReflexMode(FC4SlHandle*,UINT) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlReflexBegin(FC4SlHandle*,UINT,BOOL) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlReflexMarker(FC4SlHandle*,UINT,UINT,BOOL) noexcept;
struct FC4SlReflexTimingSample {UINT frame;double simulationToGpuEndMs;};
// Not full PC latency: excludes sampling and display; never use as PCL.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlReflexTiming(FC4SlHandle*,FC4SlReflexTimingSample*) noexcept;
// Stop SDK first (after GPU quiescence); runtime releases its retained
// selected-chain reference only on successful shutdown. Host then releases
// all upgraded interfaces before closing/unloading the host.
// Caller explicitly attests release by calling FC4SlClose after this sequence.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlShutdown(FC4SlHandle*) noexcept;
// Raw last sl::Result numeric value for diagnostics. HRESULT reports wrapper errors.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlLastResult(FC4SlHandle*,std::int32_t*) noexcept;
// Stop before destroying graphics objects; retain the handle if shutdown fails.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlClose(FC4SlHandle*) noexcept;
#endif
