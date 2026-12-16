// Direct DLAA route — Windows runtime. See direct_dlaa_runtime.hpp.
#include "direct_dlaa_runtime.hpp"
#include "nr_hdr_guard_policy.hpp"
#include "subres_color.hpp"
#include "af16_scope.hpp"
#include "dxbc_rdef.hpp"
#include "enhanced_menu.hpp"
#include "latewarp_capture.hpp"
#include "latewarp_historical_join.hpp"
#include "latewarp_hud_witness.hpp"
#include "latewarp_camera_capture.hpp"
#include "latewarp_camera_sites.hpp"
#include "latewarp_query_boundary.hpp"
#include "framewarp_live.hpp"
#include "framewarp_pass.hpp"
#include "framegen_math.hpp"
#include "framewarp_input.hpp"
#include "menu_pacing.hpp"
#include "../private-ngx/latewarp_parameter_contract.hpp"
#include "../native-runtime/fps_overlay.hpp"
#include "../native-runtime/final_post.hpp"
#include "../native-runtime/dx12_present.hpp"
#include <d3d11_1.h>
#if defined(_M_X64) || defined(__SSE2__)
#include <emmintrin.h>
#endif
#include <d3dcompiler.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <MinHook.h>
#if defined(_MSC_VER)
#include <intrin.h>
#define FC4_CALLER() _ReturnAddress()
#else
#define FC4_CALLER() __builtin_return_address(0)
#endif
#include <algorithm>
#include <atomic>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <cwchar>
#include <mutex>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#include <unordered_map>
#include <vector>

namespace fc4direct {
namespace {
using Microsoft::WRL::ComPtr;

// ---------------------------------------------------------------- originals
using PFN_Present = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT);
using PFN_ResizeBuffers = HRESULT(STDMETHODCALLTYPE*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);
using PFN_CreateSwapChain = HRESULT(STDMETHODCALLTYPE*)(IDXGIFactory*, IUnknown*, DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**);
using PFN_CreatePixelShader = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11PixelShader**);
using PFN_CreateVertexShader = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const void*, SIZE_T, ID3D11ClassLinkage*, ID3D11VertexShader**);
using PFN_PSSetShader = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11PixelShader*, ID3D11ClassInstance* const*, UINT);
using PFN_Draw = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT);
using PFN_DrawIndexed = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, INT);
using PFN_DrawInstanced = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT, UINT);
using PFN_DrawIndexedInstanced = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT, INT, UINT);
using PFN_OMSetRenderTargets = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*, ID3D11DepthStencilView*);
using PFN_OMSetRenderTargetsAndUAVs = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, ID3D11RenderTargetView* const*,
    ID3D11DepthStencilView*, UINT, UINT, ID3D11UnorderedAccessView* const*, const UINT*);
using PFN_RSSetViewports = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, const D3D11_VIEWPORT*);
using PFN_ClearState = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*);
using PFN_ExecuteCommandList = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11CommandList*, BOOL);
using PFN_SetConstantBuffers = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, ID3D11Buffer* const*);
using PFN_TexGetDesc = void(STDMETHODCALLTYPE*)(ID3D11Texture2D*, D3D11_TEXTURE2D_DESC*);
using PFN_RSSetScissorRects = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, const D3D11_RECT*);
using PFN_CreateTexture2D = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_TEXTURE2D_DESC*, const D3D11_SUBRESOURCE_DATA*, ID3D11Texture2D**);
using PFN_CopySubresourceRegion = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, UINT, UINT, UINT, UINT, ID3D11Resource*, UINT, const D3D11_BOX*);
using PFN_CopyResource = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, ID3D11Resource*);
using PFN_ResolveSubresource = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, UINT, ID3D11Resource*, UINT, DXGI_FORMAT);
using PFN_Dispatch = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, UINT);
using PFN_Map = HRESULT(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, UINT, D3D11_MAP, UINT, D3D11_MAPPED_SUBRESOURCE*);
using PFN_Unmap = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, UINT);
using PFN_UpdateSubresource = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11Resource*, UINT, const D3D11_BOX*, const void*, UINT, UINT);
using PFN_CSSetUnorderedAccessViews = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, ID3D11UnorderedAccessView* const*, const UINT*);
using PFN_PSSetShaderResources = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, UINT, UINT, ID3D11ShaderResourceView* const*);
using PFN_CreateShaderResourceView = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, ID3D11Resource*, const D3D11_SHADER_RESOURCE_VIEW_DESC*, ID3D11ShaderResourceView**);

PFN_Present oPresent{};
PFN_ResizeBuffers oResizeBuffers{};
PFN_CreateSwapChain oCreateSwapChain{};
PFN_CreatePixelShader oCreatePixelShader{};
PFN_CreateVertexShader oCreateVertexShader{};
PFN_PSSetShader oPSSetShader{};
PFN_Draw oDraw{};
PFN_DrawIndexed oDrawIndexed{};
PFN_DrawInstanced oDrawInstanced{};
PFN_DrawIndexedInstanced oDrawIndexedInstanced{};
PFN_OMSetRenderTargets oOMSetRenderTargets{};
PFN_OMSetRenderTargetsAndUAVs oOMSetRenderTargetsAndUAVs{};
PFN_RSSetViewports oRSSetViewports{};
PFN_ClearState oClearState{};
PFN_SetConstantBuffers oVSSetConstantBuffers{}, oPSSetConstantBuffers{};
ID3D11Buffer* gBoundCb[2][D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{}; // Pass 239, see noteBoundCb
PFN_RSSetScissorRects oRSSetScissorRects{};
PFN_TexGetDesc oTexGetDesc{};
PFN_CreateTexture2D oCreateTexture2D{};
PFN_CopySubresourceRegion oCopySubresourceRegion{};
PFN_CopyResource oCopyResource{};
PFN_ResolveSubresource oResolveSubresource{};
PFN_CSSetUnorderedAccessViews oCSSetUnorderedAccessViews{};
PFN_Dispatch oDispatch{};
PFN_Map oMap{}; PFN_Unmap oUnmap{}; PFN_UpdateSubresource oUpdateSubresource{};
PFN_PSSetShaderResources oPSSetShaderResources{};
PFN_CreateShaderResourceView oCreateShaderResourceView{};
// Pass 236: DLSS texture mip bias (DLSS programming guide: LOD bias =
// log2(render width / display width)). Without it the game picks texture
// mips for the render resolution: blurry textures, worst in Ultra
// Performance (720p). Only anisotropic samplers (material textures) get it;
// post-process, shadow comparison and the mod's own samplers are untouched.
using PFN_CreateSamplerState = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, const D3D11_SAMPLER_DESC*, ID3D11SamplerState**);
PFN_CreateSamplerState oCreateSamplerState{};
std::atomic<unsigned> gBiasedSamplers{0};
std::atomic<unsigned> gAf16Samplers{0};

// Pass 255: ground and road sharpness. Terrain pixel shaders read
// _VTextureMipBias (cbuffer CTerrainSectorVTextureParameterProvider) to pick the
// virtual texture level, where the roads are painted; the same value drives the
// page requests, so a lower bias asks the engine for finer pages further away.
// The shaders keep their reflection data: the slot and offset are read from it
// at creation, and the menu's bias is added to the game's value when the game
// writes that buffer. Lock-free table keyed by shader (creation threads write,
// the render thread reads): bit 63 valid, cbuffer size << 32, slot << 16, offset.
std::atomic<float> gVtBias{0.f};
std::atomic<float> gPostSharpen{0.f}, gPostVibrance{0.f}; // Pass 259, menu rows
// Pass 272: our image grade (menu rows, ideas from SweetFX / Golden Path, our
// own shader and values): contrast and saturation (0 = game's, negative less),
// exposure in EV. Same pass as the sharpening (DLSS output or final image).
std::atomic<float> gPostContrast{0.f}, gPostSaturation{0.f}, gPostExposure{0.f};
// Pass 283 (idea from a DLSS mod for another game, our own pass): small bright
// particles (sparks, embers) that DLSS dims are brought back from its input.
std::atomic<float> gPostSparks{0.f};
bool gradeActive() noexcept;
bool postActive() noexcept { return gPostSparks.load(std::memory_order_relaxed) > 0.f || gradeActive(); }
bool gradeActive() noexcept {
    return gPostSharpen.load(std::memory_order_relaxed) > 0.f || gPostVibrance.load(std::memory_order_relaxed) > 0.f ||
        gPostContrast.load(std::memory_order_relaxed) != 0.f || gPostSaturation.load(std::memory_order_relaxed) != 0.f ||
        gPostExposure.load(std::memory_order_relaxed) != 0.f;
}
std::atomic<bool> gPostFinal{false};                     // Pass 262: on the final image (at Present) instead of the DLSS output
std::atomic<bool> gLite{false};                          // Pass 262: mode "Desactive": only the final-image pass is hooked
std::atomic<ULONGLONG> gLastPublishTick{0};              // Pass 286: last DLSS/DLAA frame published (GetTickCount64)
fc4native::FinalPost* gFinalPost = nullptr;              // Pass 262, created at the first use, never freed
ComPtr<ID3D11Device> gLiteDevice;                        // Pass 262: device of the light install
unsigned gFinalLogs = 0;
// Pass 269: "affichage DX12" and HDR (native-runtime/dx12_present.cpp). The
// compose pass (tone mapping) inputs and output are copied while HDR runs, so
// the HDR pass knows the scene's range and where the interface is.
std::atomic<bool> gDx12{false}, gHdrOn{false};
std::atomic<float> gHdrPaper{0.f};
fc4native::Dx12Presenter* gPresenter = nullptr;          // created at the first use, never freed
bool gHdrCapture = false;                                // render thread: copy the compose pass this frame
uint64_t gDx12Presents = 0; unsigned gDx12Fails = 0; const char* gDx12Why = nullptr;
struct HdrCapture {
    ComPtr<ID3D11Texture2D> tex[4]; ComPtr<ID3D11ShaderResourceView> srv[4]; D3D11_TEXTURE2D_DESC desc[4]{};
    bool fresh[4]{}; unsigned logs{};
    DXGI_FORMAT viewFormat[4]{};
    ComPtr<ID3D11Texture2D> composeOutput;
    fc4native::HdrSourceStamp stamp;
    // Pass 277 (2026-12-15 trial: dx12 composition=1 but sources=0 in every
    // sample, so no highlight expansion): why the Present-time join fails.
    uint64_t composeFrame{}; unsigned frameComposes{}, composesMax{};
    uint64_t joinOk{}, joinPending{}, joinNone{}, joinFrame{}, joinScene{}, joinOutput{}, keptFirst{};
    void invalidate() noexcept {
        fresh[0]=fresh[1]=fresh[2]=fresh[3]=false;stamp.clear();composeOutput.Reset();
    }
} gHdrCap; // slots: 0 scene, 1 bloom, 2 compose RT0, 3 exact Final Blit reference
// Pass 289: live Reflex 2 Frame Warp (Enhanced method, DLAA and DLSS, SDR).
// See framewarp_live.hpp / framewarp_pass.hpp. Render thread only, except the flag.
std::atomic<bool> gFrameWarp{false};
struct FrameWarpLive {
    fc4fw::FrameWarpPass pass;
    fc4fw::Predictor predictor;
    uint64_t hudlessFrame{~0ull};
    bool composePending{}, inputsTried{}, dead{};
    const char* inputs{"none"};
    ComPtr<ID3D11ShaderResourceView> depthSrv; ID3D11Texture2D* depthFor{};
    unsigned prepareFailures{};
    // Log counters (framewarp_summary every ~10 s).
    uint64_t frames{}, warped{}, still{}, noCamera{}, noHudless{}, untrusted{}, noFrame{}, other{}, failures{};
    const char* lastOther{"none"};
    double sumYaw{}, sumPitch{};
    unsigned refusalLogs{};
    unsigned traceLeft{}, traceBursts{}, calibrationLogs{}; uint64_t traceNext{~0ull}; // Pass 298
    // Pass 300 (trial 17:01: the predicted late turn equals the next frame's
    // turn on every traced frame, yet the owner sees jerks with the warp
    // only): F7 cycles the turn given to NGX to find what is wrong in game.
    // 1 normal, 2 opposite sign, 3 half, 0 the pass with no turn. The
    // counter shows the digit once F7 was pressed.
    int variant{1}; bool variantShown{}, f7Down{};
};
std::atomic<int> gFrameWarpTag{-1}; // Pass 300: digit after the counter, -1 none
FrameWarpLive* gFw = nullptr; // never freed (process lifetime, like the presenter)
inline bool frameWarpObserving() noexcept { return gFw && !gFw->dead && gFrameWarp.load(std::memory_order_relaxed); }
// Pass 293: DLSS Frame Generation (Streamline DLSS-G on the DX12 presenter).
// It reads the same camera and image without interface as Frame Warp.
std::atomic<int> gFrameGenWanted{0};       // generated frames per real one (menu, live)
std::atomic<bool> gFrameGenObserve{false}; // presenter ready and generation wanted: capture camera + hudless
std::atomic<float> gFrameGenShown{1.f}; // Pass 297: images shown per real frame (last ~half second), for the counter
wchar_t gFrameGenDir[MAX_PATH]{};          // Streamline folder; empty: not loaded this launch
inline bool cameraObserving() noexcept {
    return gFw && ((!gFw->dead && gFrameWarp.load(std::memory_order_relaxed)) || gFrameGenObserve.load(std::memory_order_relaxed));
}
// Pass 299: the game camera of the frame (upload bound at VS b0 with the main
// depth), for Frame Warp, frame generation and the menu scanner. The main menu
// draws a 3D scene through DLSS at ~125 fps (no frame cap) but never with this
// camera (trials 16:15 and 16:45: no_camera on every main-menu frame, a camera
// on every play frame), so "a camera in the last 1.5 s" tells play from the
// main menu. Render thread only, except the two atomics.
struct CameraWatch {
    struct Upload { ID3D11Resource* buffer{}; fc4fw::Camera cam{}; };
    Upload uploads[4]{}; unsigned uploadNext{};
    fc4fw::Camera frameCam{};
    uint64_t camFrame{~0ull}, camCheckFrame{~0ull};
    unsigned camChecks{};
} gCam;
std::atomic<ULONGLONG> gCameraTick{0};  // GetTickCount64 of the last frame with the game camera
std::atomic<bool> gCameraEver{false};
struct FrameGenFrame {
    bool valid{}; uint64_t frame{};
    fc4native::FrameGenSource src{};
    fc4fw::Camera prevCam{}; uint64_t prevFrame{~0ull};
    float jitterX{}, jitterY{}; bool reset{}; uint64_t evalFrame{~0ull};
    const char* lastState{""}; int lastWanted{-1}; unsigned refusals{};
} gFg;
// Pass 262: depth of field off. The DOF pixel shaders keep cbuffer
// CPostFxDepthOfFieldParameterProvider with _BlurScale; the same table and
// buffer patch as the terrain bias carry it, tagged with kVtKindDof (bit 61),
// and the game's value is replaced by 0 when the row is on.
std::atomic<bool> gDofOff{false};
constexpr uint64_t kVtKindDof = 1ull << 61;
// Pass 272: the variable's size in float4 lanes (1..4) sits in bits 56-58. It was
// the byte size << 56 before, which ran into the kind bits: every DOF write was
// refused ("bytes" read 0x24 and more), so the DOF row never changed anything.
constexpr unsigned kVtLaneShift = 56;
constexpr uint64_t kVtLaneMask = 7ull << kVtLaneShift;
// Pass 272: vignetting off. The compose pass (130fccec, CPostFxHDRBloomEffectsParameterProvider)
// darkens the corners by pow(1 - r^2, _VignetteNoiseParams.x): x = 0 removes it.
constexpr uint64_t kVtKindVignette = 1ull << 55;
std::atomic<bool> gVignetteOff{false};
std::atomic<unsigned> gVignetteShaders{0};
std::atomic<uint64_t> gVignettePatches{0};
std::atomic<unsigned> gDofShaders{0};
std::atomic<uint64_t> gDofPatches{0};
// Pass 262: the camera angle the game sends to the GPU (_CameraDirection_FOVDeg.w,
// cbuffer CViewportShaderParameterProvider), read when the game writes it; a few
// shaders are enough to learn the shared buffer. Never changed here.
constexpr uint64_t kVtKindFov = 1ull << 60;
// Pass 263: off. In the 12:29 trial every buffer read held 90 whatever the
// FOV factor (not the player camera), and the 64 shaders filled the buffer
// table that the DOF and terrain patches need.
constexpr bool kReadCameraFov = false;
std::atomic<unsigned> gFovShaders{0};
std::atomic<float> gCameraFovDeg{0.f};
std::atomic<bool> gFovTracking{false}; // reads only while the menu's FOV row asks
std::atomic<uint64_t> gFovReads{0};
constexpr unsigned kVtTable = 4096;
struct VtEntry { std::atomic<const void*> key{}; std::atomic<uint64_t> info{}; };
VtEntry gVtTable[kVtTable];
std::atomic<unsigned> gVtShaders{0}, gVtVsShaders{0};
inline unsigned vtHash(const void* p) noexcept {
    uint64_t v = reinterpret_cast<uintptr_t>(p); v ^= v >> 17; v *= 0x9E3779B97F4A7C15ull; return unsigned(v >> 40) & (kVtTable - 1);
}
void vtStore(const void* key, uint64_t info) noexcept {
    const unsigned h = vtHash(key);
    for (unsigned i = 0; i < 64; ++i) {
        VtEntry& e = gVtTable[(h + i) & (kVtTable - 1)];
        const void* cur = e.key.load(std::memory_order_acquire);
        if (!cur) {
            if (!info) return; // nothing to forget
            if (e.key.compare_exchange_strong(cur, key)) { e.info.store(info, std::memory_order_release); return; }
        }
        if (cur == key) { e.info.store(info, std::memory_order_release); return; }
    }
}
uint64_t vtLookup(const void* key) noexcept {
    if (!key || !gVtShaders.load(std::memory_order_relaxed)) return 0;
    const unsigned h = vtHash(key);
    for (unsigned i = 0; i < 64; ++i) {
        const VtEntry& e = gVtTable[(h + i) & (kVtTable - 1)];
        const void* cur = e.key.load(std::memory_order_acquire);
        if (!cur) return 0;
        if (cur == key) return e.info.load(std::memory_order_acquire);
    }
    return 0;
}

// ---------------------------------------------------------------- global state
std::atomic<bool> gInstalled{false}, gDead{false}, gChainHooked{false};
// Far Cry Enhanced menu (live settings): Reflex level, counter mode, NGX feature re-creation (preset).
std::atomic<int> gReflexLevel{0}, gCounterMode{3};
std::atomic<bool> gRecreateFeature{false};
// DLSS Quality: display (swapchain) size, and textures created at render scale.
std::atomic<UINT> gDisplayW{0}, gDisplayH{0};
std::atomic<unsigned> gShrunkTextures{0};
// Pass 261: render-scale textures still alive. The safety stop used to count
// every creation since launch: the game creates display-size targets by the
// hundred at its first world load, so 512 was reached before the first armed
// frame and every target the game re-created afterwards (soft shadows on,
// shadow distance, other settings) kept its 4K size among render-scale
// targets: DLSS lost the frame (pixelation) and those passes ran in 4K.
std::atomic<unsigned> gLiveShrunk{0};
std::atomic<bool> gShrinkCapLogged{false};
// Attached to each render-scale texture (SetPrivateDataInterface): the
// texture releases it when it is destroyed, which counts it out.
struct ShrinkSentinel final : IUnknown {
    std::atomic<ULONG> refs{1};
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        if (id == __uuidof(IUnknown)) { *out = static_cast<IUnknown*>(this); AddRef(); return S_OK; }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return refs.fetch_add(1) + 1; }
    ULONG STDMETHODCALLTYPE Release() override {
        const ULONG n = refs.fetch_sub(1) - 1;
        if (!n) { gLiveShrunk.fetch_sub(1, std::memory_order_relaxed); delete this; }
        return n;
    }
};
// {c3a85e2f-6b14-4d97-8e0a-51f7b2d9c640}
constexpr GUID kShrinkSentinel{0xc3a85e2f, 0x6b14, 0x4d97, {0x8e, 0x0a, 0x51, 0xf7, 0xb2, 0xd9, 0xc6, 0x40}};
// {9b1c6f43-5d2e-4c8a-9f1e-2a7d3c4b5e61}: set on every texture created at render scale.
constexpr GUID kRenderScaled{0x9b1c6f43, 0x5d2e, 0x4c8a, {0x9f, 0x1e, 0x2a, 0x7d, 0x3c, 0x4b, 0x5e, 0x61}};
// {4e7d2a19-8c3b-4f61-b2d5-7a90c1e3f482}: set on a full-size texture (display or
// half size, kept at its size, e.g. a compute output) and on its shader views.
constexpr GUID kFullSizeRead{0x4e7d2a19, 0x8c3b, 0x4f61, {0xb2, 0xd5, 0x7a, 0x90, 0xc1, 0xe3, 0xf4, 0x82}};
UINT scaledSize(UINT v) noexcept; // render scale of gCfg (defined after it)
// The real size of a texture, even when the game is shown its own size.
void realDesc(ID3D11Texture2D* t, D3D11_TEXTURE2D_DESC* d) noexcept { if (oTexGetDesc) oTexGetDesc(t, d); else t->GetDesc(d); }
// DLSS Quality: the game is shown the size it asked for. Its render-target
// pool compares descriptions; a smaller size made it recreate 16 textures per
// frame until the process ran out of memory (crash at launch, Pass 211).
// Pass 232: NVIDIA HBAO+ (GFSDK_SSAO.win64.dll, the game's ambient occlusion)
// sizes its own buffers from GetDesc and sets its own viewports. Shown the
// game's 4K size over 1440p depth, it computed the occlusion 1.5x off: the
// ghost shadows of DLSS Quality (gone with ambient occlusion off, owner's
// trial b85c5cb). Calls made from that library see real sizes and keep their
// viewports and scissors unscaled, so HBAO+ runs wholly at render scale.
std::atomic<uintptr_t> gAoLo{0}, gAoHi{0};
std::atomic<unsigned> gAoProbe{0};
// Pass 233: HBAO+ 2.2 RenderAO checks the game's input viewport against the
// depth texture size (status 7, nothing drawn: black scene in the 9da3c5f
// trial). Shown the real 1440p size, the game's 4K viewport failed that
// check. RenderAO (context vtable slot 2, RVA 0x10880 of the shipped DLL,
// timestamp 0x53cd0b49) is hooked: the viewport the game points to at
// InputData+0x20 (a D3D11_VIEWPORT, read at DepthData+0x20 by the DLL) is
// scaled to the depth texture's real size for the call, then restored.
void logRaw(const char* text) noexcept;
using RenderAOFn = int(__fastcall*)(void*, ID3D11DeviceContext*, const void*, const void*, const void*, int);
RenderAOFn oRenderAO = nullptr;
std::atomic<unsigned> gAoCalls{0}, gAoScaled{0};
std::atomic<int> gAoLastStatus{-1};
bool aoSegBegin() noexcept; // Pass 237: HBAO+ GPU time (`gpu_split` ao)
void aoSegEnd(bool track) noexcept;
int __fastcall hkRenderAO(void* self, ID3D11DeviceContext* ctx, const void* input, const void* params, const void* output, int mask) {
    D3D11_VIEWPORT* vp = nullptr; D3D11_VIEWPORT saved{};
    if (input) {
        vp = *reinterpret_cast<D3D11_VIEWPORT* const*>(static_cast<const BYTE*>(input) + 0x20);
        auto* srv = *reinterpret_cast<ID3D11ShaderResourceView* const*>(static_cast<const BYTE*>(input) + 0x18);
        if (vp && srv) {
            ComPtr<ID3D11Resource> r; srv->GetResource(r.GetAddressOf());
            uint32_t logical = 0; UINT size = sizeof(logical); ComPtr<ID3D11Texture2D> t;
            if (r && SUCCEEDED(r->GetPrivateData(kRenderScaled, &size, &logical)) && size == sizeof(logical) && SUCCEEDED(r.As(&t))) {
                D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d);
                const float lw = float(logical & 0xffff), lh = float(logical >> 16);
                if (lw > 0.f && lh > 0.f && d.Width && d.Height) {
                    saved = *vp;
                    const float sx = float(d.Width) / lw, sy = float(d.Height) / lh;
                    vp->TopLeftX = saved.TopLeftX * sx; vp->TopLeftY = saved.TopLeftY * sy;
                    vp->Width = (std::min)(saved.Width * sx, float(d.Width) - vp->TopLeftX);
                    vp->Height = (std::min)(saved.Height * sy, float(d.Height) - vp->TopLeftY);
                    gAoScaled.fetch_add(1, std::memory_order_relaxed);
                } else vp = nullptr;
            } else vp = nullptr;
        } else vp = nullptr;
    }
    const bool track = aoSegBegin();
    const int status = oRenderAO(self, ctx, input, params, output, mask);
    aoSegEnd(track);
    if (vp) *vp = saved;
    const unsigned n = gAoCalls.fetch_add(1, std::memory_order_relaxed);
    if (n < 4 || gAoLastStatus.exchange(status, std::memory_order_relaxed) != status) {
        if (n < 4) gAoLastStatus.store(status, std::memory_order_relaxed);
        char line[160]; std::snprintf(line, sizeof(line), "quality_ao_render status=%d call=%u viewport=%.0fx%.0f scaled=%u\r\n",
            status, n, vp ? saved.Width : 0.f, vp ? saved.Height : 0.f, gAoScaled.load(std::memory_order_relaxed));
        logRaw(line);
    }
    return status;
}
std::atomic<bool> gAoHookTried{false};
void hookRenderAO(HMODULE m) noexcept {
    if (gAoHookTried.exchange(true)) return;
    const auto* base = reinterpret_cast<const BYTE*>(m);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(m)->e_lfanew);
    static const BYTE kProlog[] = {0x40, 0x53, 0x57, 0x48, 0x81, 0xEC, 0x88, 0x01, 0x00, 0x00};
    void* target = const_cast<BYTE*>(base) + 0x10880;
    const bool match = nt->FileHeader.TimeDateStamp == 0x53cd0b49u && nt->OptionalHeader.SizeOfImage == 733184u &&
        std::memcmp(target, kProlog, sizeof(kProlog)) == 0;
    MH_STATUS st = MH_UNKNOWN;
    if (match) {
        st = MH_CreateHook(target, reinterpret_cast<void*>(&hkRenderAO), reinterpret_cast<void**>(&oRenderAO));
        if (st == MH_OK) st = MH_EnableHook(target);
    }
    char line[128]; std::snprintf(line, sizeof(line), "quality_ao_hook match=%d status=%d\r\n", match ? 1 : 0, int(st));
    logRaw(line);
}
bool fromAoLibrary(const void* ret) noexcept {
    uintptr_t lo = gAoLo.load(std::memory_order_acquire);
    if (!lo) {
        if ((gAoProbe.fetch_add(1, std::memory_order_relaxed) & 255u) != 0) return false; // look again now and then until it loads
        HMODULE m = GetModuleHandleW(L"GFSDK_SSAO.win64.dll");
        if (!m) return false;
        const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(m);
        const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(reinterpret_cast<const BYTE*>(m) + dos->e_lfanew);
        gAoHi.store(reinterpret_cast<uintptr_t>(m) + nt->OptionalHeader.SizeOfImage, std::memory_order_relaxed);
        lo = reinterpret_cast<uintptr_t>(m);
        gAoLo.store(lo, std::memory_order_release);
        hookRenderAO(m);
    }
    const uintptr_t a = reinterpret_cast<uintptr_t>(ret);
    return a >= lo && a < gAoHi.load(std::memory_order_relaxed);
}
std::atomic<unsigned> gAoDescCalls{0};
void STDMETHODCALLTYPE hkTexGetDesc(ID3D11Texture2D* t, D3D11_TEXTURE2D_DESC* d) {
    oTexGetDesc(t, d);
    if (!d) return; // the mod's own code reads real sizes through realDesc()
    if (fromAoLibrary(FC4_CALLER())) { gAoDescCalls.fetch_add(1, std::memory_order_relaxed); return; }
    uint32_t logical = 0; UINT size = sizeof(logical);
    if (SUCCEEDED(t->GetPrivateData(kRenderScaled, &size, &logical)) && size == sizeof(logical)) {
        d->Width = logical & 0xffff; d->Height = logical >> 16;
    }
}
// Only installed for explicit Latewarp capture. Retain the exact context
// before hooks become visible, including before the first Present binds gR.
ComPtr<ID3D11DeviceContext> gWarpQueryContext;
fc4native::NativeActiveQueries gWarpQueries;
using WarpQueryFn=void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Asynchronous*);
WarpQueryFn oWarpBegin{},oWarpEnd{};
std::atomic<DWORD> gOwner{0};
thread_local int tInside = 0; // >0: mod work or original Present in progress on this thread
BCRYPT_ALG_HANDLE gSha{};
Backend* gBackend{};
RuntimeConfig gCfg{};
UINT scaledSize(UINT v) noexcept { return UINT(double(v) * double(gCfg.scale) + 0.5); }
enum Role { roleMotion, roleAnchor, roleCompose, roleCount, roleNone = roleCount };
unsigned char gRoleHash[roleCount][32]{};
// The engine may create the same bytecode more than once; every live instance
// must be recognized. AddRef'd, compared only; a full role evicts round-robin.
constexpr unsigned kRoleSlots = 4;
std::atomic<ID3D11PixelShader*> gRole[roleCount][kRoleSlots]{};
std::atomic<unsigned> gRoleEvict[roleCount]{};
Role roleOf(ID3D11PixelShader* ps) noexcept {
    if (!ps) return roleNone;
    for (int r = 0; r < roleCount; ++r)
        for (const auto& slot : gRole[r]) if (slot.load(std::memory_order_relaxed) == ps) return Role(r);
    return roleNone;
}
// Pass 261 (miss diagnosis): role shaders bound on deferred contexts, and
// command lists the immediate context executed, since the last Present.
std::atomic<unsigned> gDefRole[roleCount]{};
std::atomic<unsigned> gCmdLists{0};

// Everything below is owned by the render (presenting) thread.
struct Render {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11DeviceContext1> ctx1;
    IDXGISwapChain* lastChain{}; bool lastChainOurs{};
    Controller controller{};
    Decision decision{};
    // frame
    bool motionSeen{}, anchorSeen{}, published{}, backendFailed{};
    LatewarpCapture warpCapture;
    HistoricalComposeJoin warpHistoricalJoin;
    unsigned warpHistoricalLogs{},warpHistoricalAttempts{};std::uint64_t warpHistoricalFrame{UINT64_MAX};
    LatewarpHudWitness warpHud;unsigned warpHudAttempts{},warpColorAttempts{};
    std::uint64_t warpColorAttemptFrame{UINT64_MAX};
    LatewarpCameraCapture warpCamera;
    unsigned warpCameraLogs{},warpCameraAttempts{},warpConsumerRefusalLogs{};
    unsigned warpCaptureLogs{},warpHudProducerFrames{},warpHdrRouteLogs{},warpHdrProbeFrames{},warpForegroundLogs{};
    std::array<std::array<unsigned char,32>,16> warpForegroundSeen{};
    std::uint64_t warpHudProducerFrame{},warpHdrProbeFrame{UINT64_MAX};
    bool warpComposePending{},warpBoundaryRefused{};
    unsigned warpBoundaryLogs{};
    // Pass 251: what an armed frame without publication drew (owner: the
    // "filter" vanishes for seconds when firing = misses -> fallback).
    ID3D11PixelShader* framePs[24]{}; UINT framePsCount{}, frameDraws{};
    bool roleMotionBound{}, roleAnchorBound{};
    unsigned missLogs{}, okLogs{}, missRun{};
    // Pass 252: the anchor drawn by another shader (firing, water...: the
    // hash-listed anchor/compose are not drawn at all). The anchor is the
    // first draw after the motion pass that reads the HDR scene at t0.
    ComPtr<ID3D11Resource> lastScene;                     // HDR scene texture of the last anchor
    ID3D11PixelShader* preReaders[32]{}; UINT preReaderCount{};   // read the scene before the listed anchor: never adopted
    ID3D11PixelShader* frameReaders[8]{}; UINT frameReaderCount{}; // this frame's candidates (committed if it published by hash)
    ID3D11PixelShader* adopted[16]{}; UINT adoptedCount{};
    ID3D11PixelShader* adoptedThisFrame{};
    bool anchorByHash{}, lastMissed{};
    UINT adoptChecks{}; unsigned adoptLogs{};
    // Pass 254: frames with the motion pass but no hash-listed anchor in a
    // row. Other game settings (LightingQuality ultrahigh, 667d934 trial)
    // draw other shader variants: the listed anchor never comes, so the route
    // never armed. Past kStructuralAfter such frames the anchor is found by
    // its structure alone: first draw after the motion pass reading a
    // full-extent RGBA16 scene texture at t0 (what e93204fe is).
    unsigned noHashFrames{};
    bool structuralLogged{};
    // Pass 257: a hash-listed anchor or compose draw was seen this frame, even
    // after an adopted anchor already fired. 1f572a8b (first scene reader
    // after the motion pass) was adopted in the main menu (structural) and,
    // once known, fired before the listed anchor in every game frame: the
    // passes in between ran after DLAA on jittered inputs (owner: leaves and
    // distant landscape shimmer). Adoption now needs a previous frame with no
    // hash anchor at all.
    bool hashDrawnThisFrame{}; unsigned hashResumeLogs{};
    // Pass 264: the Pass 257 gate (no adoption in a frame that follows a frame
    // with the listed anchor) also refused the firing frames, which alternate
    // with normal ones (a25264f trial, soft shadows: miss / ok / miss...,
    // motion=1 anchor=0): DLSS fell back and the image pixelated while
    // firing. Adoption is open again; an adopted anchor followed by the listed
    // anchor in the same frame is the Pass 257 case: it is dropped and
    // becomes a pre-reader (one frame). Scene readers of a frame that drew the
    // motion pass but no anchor are remembered and adopted at their next
    // appearance (alternating misses never had lastMissed set).
    ID3D11PixelShader* missCandidates[16]{}; UINT missCandidateCount{};
    // Pass 265 (3119b0f trial: firing frames still fell back, 8 misses in a
    // row with no candidate logged). Fullscreen draws (<= 6 vertices or
    // indices, one instance) are always checked: firing adds hundreds of
    // particle draws after the motion pass and the 256-check budget ran out
    // before the anchor. A reader of another full-extent RGBA16 scene texture
    // (not the last anchor's) is a candidate too. Counted for frame_miss.
    bool fsDraw{},hdrQuadDraw{}; unsigned fsAfterMotion{}, readsScene{}, readsShaped{};
    bool listedAfterAdopt{}; unsigned unadoptLogs{};
    // Pass 267 (6f62f59 trial, soft shadows): the first firing frame still
    // fell back once: its anchor (6aa862e8, another variant of the scene
    // shader) was unknown, remembered, and adopted only on the next frame.
    // The targets the hash-listed anchor draws into are remembered: a
    // fullscreen reader of the last anchor's scene that draws into one of
    // them, in a frame with the motion pass and no anchor yet, is the same
    // pass in another variant and is adopted at its first draw. If a reader
    // of the normal chain (before the listed anchor) ever matches, the route
    // is off for the session (sigAmbiguous). Adopted anchors are also kept
    // in anchors-learned.txt (work folder) for the next launches.
    ComPtr<ID3D11Resource> anchorRts[4]; UINT anchorRtCount{}, anchorRtNext{};
    bool frameReaderSig{}, sigAmbiguous{}, adoptedBySig{}, adoptedKeep{};
    ID3D11PixelShader* targetMatches[16]{}; UINT targetMatchCount{}; // Pass 270: diagnosis only
    bool jitteredThisFrame{}; // a shifted viewport was submitted during this frame
    ComPtr<ID3D11ShaderResourceView> depthSrv;
    // identity of the main scene depth and extent
    ComPtr<ID3D11Resource> mainDepth;
    UINT width{}, height{};
    // viewport tracking
    ID3D11PixelShader* currentPS{}; Role currentRole{roleNone};
    D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT vpCount{}; bool vpValid{}, mainBound{}, vpJittered{};
    bool sceneStarted{}; // main depth was bound this frame (jitter scope "scene")
    // DLSS Quality: the bound target is a texture created at render scale.
    bool targetScaled{}, vpScaledSubmitted{};
    bool currentNeedsFull{}; unsigned scissorLines{}; // DLSS: the bound pixel shader loads texels at full-size coordinates (Pass 222)
    bool targetFull{}; // the bound target is a full-size (display or half) texture kept at its size
    UINT targetW{}, targetH{};             // real size of the bound target
    D3D11_RECT scissors[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT scissorCount{}; bool scissorValid{}, scissorScaledSubmitted{};
    bool vpNative{}, scissorNative{}; unsigned aoLines{}; // Pass 232: set by HBAO+ (GFSDK_SSAO), applied unscaled
    // DLSS Quality publication: the 4K output replaces the render-scale scene
    // texture in the anchor and compose draws of this frame.
    ID3D11Resource* publishedScene{};      // identity only, valid until Present
    ComPtr<ID3D11ShaderResourceView> outputSrv;
    ID3D11ShaderResourceView* swappedOriginal[16]{}; UINT swappedMask{};
    ID3D11Buffer* cbOriginal[2][D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{}; UINT cbMask[2]{}; unsigned cbLines{}; // Pass 224: [0] PS, [1] VS (Pass 225)
    bool postAnchor{}; // the scene is resolved: the rest of the frame (post, UI) is never shifted
    Jitter vpOffset{};
    // private resources
    ComPtr<ID3D11ComputeShader> prepareCs;
    // DLSS Quality: scaled copies between textures of different real size.
    ComPtr<ID3D11VertexShader> blitVs; ComPtr<ID3D11PixelShader> blitPs;
    ComPtr<ID3D11SamplerState> blitSampler; ComPtr<ID3D11Buffer> blitCb;
    ComPtr<ID3D11Texture2D> blitSrcTmp, blitDstTmp; bool blitFailed{}, blitPoint{}; // blitPoint: nearest texel (small twins: data, not colour)
    unsigned copyLines{};
    // DLSS Quality: full-size stand-in for a render-scale depth bound with a
    // full-size render target (D3D11 drops a binding of mismatched sizes).
    ComPtr<ID3D11PixelShader> depthPs; ComPtr<ID3D11DepthStencilState> depthWriteAll; ComPtr<ID3D11SamplerState> pointSampler;
    ComPtr<ID3D11PixelShader> stencilPs[8]; ComPtr<ID3D11DepthStencilState> stencilBit[8]; bool stencilTried{}, stencilOk{}; unsigned stencilLines{}; // Pass 231
    ID3D11Resource* fullDepthSource{}; // identity only
    ComPtr<ID3D11Texture2D> fullDepth; ComPtr<ID3D11DepthStencilView> fullDsv; DXGI_FORMAT fullDsvFormat{};
    bool fullDepthDirty{true}; unsigned bindLines{};
    bool standInBound{}, fullDepthTouched{}; // Pass 291: stand-in bound now / written by a draw since its fill
    // DLSS Quality, after the anchor: the rest of the frame (compose, post,
    // interface) runs on full-size twins of the render-scale textures.
    struct Twin { ComPtr<ID3D11Resource> game; ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11DepthStencilView> fillDsv; uint64_t frame{~0ull}, preFrame{~0ull}, preGen{}; bool written{}, depth{}; };
    uint64_t scaledGen{1}; // bumped whenever a render-scale texture may be written (bound as target, copied into)
    std::unordered_map<ID3D11Resource*, Twin> twins;
    struct ViewTwin { ComPtr<ID3D11View> game; ComPtr<ID3D11Resource> res; ComPtr<ID3D11View> twin; };
    std::unordered_map<ID3D11View*, ViewTwin> viewTwins;
    bool fullPhase{}; uint64_t frameNo{}; unsigned twinLines{};
    // DLSS Quality, before the anchor: render-scale copies ("small twins") of
    // full-size textures, read by passes drawing into render-scale targets.
    struct SmallTwin { ComPtr<ID3D11Resource> game; ComPtr<ID3D11Texture2D> tex; uint64_t frame{~0ull}; bool dirty{true}, failed{}; };
    std::unordered_map<ID3D11Resource*, SmallTwin> smallTwins;
    std::unordered_map<ID3D11View*, ViewTwin> smallViews;
    UINT fullSizeSlots{}; // pixel-shader slots holding a view of a full-size texture
    unsigned smallLines{};
    // GPU time of one armed frame in 240: scene (Present to the DLSS call),
    // DLSS, and the rest (to the next Present). Read back without stalling.
    ComPtr<ID3D11Query> gpuDisjoint, gpuTs[4]; bool gpuSampling{}, gpuPending{}, gpuAnchor{};
    // Twin fills of the current frame (scene compute passes / after the anchor), and of the timed frame.
    unsigned fillsCompute{}, fillsPost{}, fillsSmall{}, gpuFillsCompute{}, gpuFillsPost{}, gpuFillsSmall{};
    // Pass 237: GPU time of the sampled frame split by kind of work (`gpu_split`).
    // A timestamp is taken whenever the kind changes; segment i lasts until mark i+1.
    static constexpr unsigned kSegMax = 2048;
    ComPtr<ID3D11Query> segQ[kSegMax]; unsigned char segCat[kSegMax]{}; unsigned segN{}, segRead{}; bool segOverflow{};
    unsigned char segCur{}; int segLock{}; // segLock > 0: HBAO+ is drawing, its target binds keep the category
    UINT64 segT[kSegMax]{};
    // Pass 237: depth stand-ins and twins get their stencil only when something
    // can observe it (stencil-enabled draw, stencil view, copy): the eight
    // per-bit passes at 4K cost GPU time every frame and nothing used them.
    struct StencilPending { ID3D11Resource* res{}; ComPtr<ID3D11DepthStencilView> dsv; ComPtr<ID3D11Resource> src; DXGI_FORMAT srv{}; UINT w{}, h{}; };
    std::vector<StencilPending> stencilPending;
    unsigned stencilCopies{}, stencilSkipped{}, gpuStencilCopies{}, gpuStencilSkipped{};
    ComPtr<ID3D11Buffer> params, engineCb; UINT engineCbBytes{};
    ComPtr<ID3D11Texture2D> motion, depth, output, colorCopy; // output at display size in Quality
    ComPtr<ID3D11UnorderedAccessView> motionUav, depthUav;
    // Pass 259: our sharpening / vibrance pass on the DLSS output (copy -> CS -> output).
    ComPtr<ID3D11Texture2D> postCopy; ComPtr<ID3D11ShaderResourceView> postSrv; ComPtr<ID3D11UnorderedAccessView> outputUav;
    ComPtr<ID3D11ComputeShader> postCs; ComPtr<ID3D11Buffer> postCb; bool postFailed{}; unsigned postLogs{};
    ComPtr<ID3D11ShaderResourceView> sparksSrv; bool sparksFailed{}; // Pass 283: DLSS input (colorCopy) for the sparks
    UINT sizedW{}, sizedH{}, sizedOutW{}, sizedOutH{};
    UINT prepareFailures{};
    // Pass 271: engine SubResolution route (gCfg.subres). Per frame: motion and
    // depth prepared at the motion pass, the game's last small LDR target, the
    // display-size target it enlarges it into, and whether DLSS replaced it.
    bool subresPrepared{}, subresEnlarged{}, subresRan{}, subresSmallSrgb{}, subresLargeSrgb{};
    ComPtr<ID3D11Texture2D> subresSmall, subresLarge; UINT subresLargeDraws{};
    ComPtr<ID3D11UnorderedAccessView> colorUav;                  // colorCopy, filled from the small picture
    ComPtr<ID3D11ComputeShader> subresInCs, subresOutCs; ComPtr<ID3D11Buffer> subresCb; bool subresFailed{};
    ComPtr<ID3D11Texture2D> subresResult; ComPtr<ID3D11UnorderedAccessView> subresResultUav;
    ComPtr<ID3D11Texture2D> subresSmallViewTex, subresLargeViewTex;  // cached views of the game's textures
    ComPtr<ID3D11ShaderResourceView> subresSmallView, subresLargeView;
    unsigned subresRtLogs{}, subresRunLogs{}, subresSkipLogs{};
    uint64_t subresRuns{}, subresEnlargedFrames{}, subresPreparedFrames{};
    uint64_t subresLateJitterEnds{}; // Pass 275: frames whose scene jitter was still on at the enlarged picture (no anchor seen)
    LARGE_INTEGER lastPresent{}, frequency{};
    bool foreignPresentLogged{};
    float frameMs{16.6f};
    double msSum{}, msMax{}; unsigned msCount{}; // frame pacing since the last log line
    RuntimeStats st{};
};
Render* gR{};
// Pass 299: Every frame when Frame Warp / frame generation read the camera or DLSS
// upscales (constant buffers get CPU shadows anyway); one frame in 8 with
// DLAA, enough for the scanner's 1.5 s window.
inline bool cameraWatching() noexcept {
    return gCfg.quality || cameraObserving() || (gR && (gR->frameNo & 7) == 0);
}
// ---- Pass 237: GPU time by kind of work in the sampled frame (`gpu_split`).
enum Seg : unsigned char { segNone, segScene, segFull, segOther, segCompute, segAo, segDlss, segPost,
    segFillSmall, segFillFull, segFillPost, segDepth, segStencil, segWriteback, segCount };
const char* const kSegNames[segCount]{"none", "scene", "full", "other", "compute", "ao", "dlss", "post",
    "fill_small", "fill_full", "fill_post", "depth", "stencil", "writeback"};
void segSet(unsigned char cat) noexcept {
    if (!gR || !gR->gpuSampling || cat == gR->segCur) return;
    gR->segCur = cat;
    if (gR->segN >= Render::kSegMax) { gR->segOverflow = true; return; }
    auto& q = gR->segQ[gR->segN];
    if (!q) {
        D3D11_QUERY_DESC qd{D3D11_QUERY_TIMESTAMP, 0};
        if (FAILED(gR->device->CreateQuery(&qd, q.GetAddressOf()))) { gR->segOverflow = true; return; }
    }
    gR->ctx->End(q.Get());
    gR->segCat[gR->segN++] = cat;
}
// Mod work of one kind; the previous kind resumes after it.
struct SegScope {
    unsigned char prev{}; bool on{};
    explicit SegScope(unsigned char cat, bool track = true) noexcept {
        on = track && gR && gR->gpuSampling;
        if (on) { prev = gR->segCur; segSet(cat); }
    }
    ~SegScope() { if (on && gR->gpuSampling) segSet(prev); }
    SegScope(const SegScope&) = delete;
    SegScope& operator=(const SegScope&) = delete;
};
bool owner() noexcept;
// ---- Pass 238: CPU time of the hooks in the sampled frame (`cpu_split`).
// For the outermost hook on the render thread: its whole time and the time
// of the original D3D11 call inside it; the difference is the mod's work.
enum CpuCat : int { cpuDraw, cpuBind, cpuConst, cpuCopy, cpuDispatch, cpuCount };
const char* const kCpuNames[cpuCount]{"draw", "bind", "const", "copy", "dispatch"};
struct CpuStats { LONGLONG total[cpuCount]{}, orig[cpuCount]{}; unsigned calls[cpuCount]{}; LONGLONG ngx{}; LARGE_INTEGER start{}; };
CpuStats gCpu;
thread_local int tCpuDepth = 0;
thread_local int tCpuCat = -1;
inline LONGLONG qpcNow() noexcept { LARGE_INTEGER t; QueryPerformanceCounter(&t); return t.QuadPart; }
struct CpuHook {
    LONGLONG t0{}; int cat; bool counted{}, outer{};
    explicit CpuHook(int k) noexcept : cat(k) {
        if (!gR || !gR->gpuSampling || !owner()) return;
        counted = true; outer = tCpuDepth++ == 0;
        if (outer) { tCpuCat = k; t0 = qpcNow(); }
    }
    ~CpuHook() {
        if (!counted) return;
        --tCpuDepth;
        if (outer) { gCpu.total[cat] += qpcNow() - t0; ++gCpu.calls[cat]; tCpuCat = -1; }
    }
    CpuHook(const CpuHook&) = delete;
    CpuHook& operator=(const CpuHook&) = delete;
};
// Around the original call inside a probed hook.
struct CpuOrig {
    LONGLONG t0{}; int cat{-1};
    CpuOrig() noexcept { if (tCpuDepth == 1 && tCpuCat >= 0) { cat = tCpuCat; t0 = qpcNow(); } }
    ~CpuOrig() { if (cat >= 0) gCpu.orig[cat] += qpcNow() - t0; }
    CpuOrig(const CpuOrig&) = delete;
    CpuOrig& operator=(const CpuOrig&) = delete;
};
unsigned char gAoSegPrev{};
bool aoSegBegin() noexcept {
    if (!gR || !owner() || gDead.load(std::memory_order_relaxed)) return false;
    gAoSegPrev = gR->segCur; segSet(segAo); ++gR->segLock;
    return true;
}
void aoSegEnd(bool track) noexcept {
    if (!track) return;
    --gR->segLock; segSet(gAoSegPrev);
}
// DLSS upscaling diagnostic (FC4_DIRECT_DLSS_DIAG=1): F9 cycles variants shown
// after the FPS counter. 0 normal, 1 no small twins, 2 no compute twins,
// 3 skip blended depth-tested draws into render-scale targets before the
// anchor, 4 skip blended draws without depth test there.
int gDiag{0}; bool gDiagKeys{}; bool gDiagKeyDown{};
// Pixel-shader bisection (FC4_DIRECT_DLSS_DIAG=1, replaces the F9 variants):
// the pixel shaders drawing before the anchor are listed; F11 starts, then
// half of the remaining candidates are skipped. F9: the defect is gone (it is
// in the skipped half), F10: still there (it is in the other half). The digit
// after the FPS counter is the number of steps left; at 0 the shader is logged.
struct Bisect {
    std::vector<const void*> list; std::unordered_map<const void*, size_t> index;
    size_t lo{}, hi{}; bool active{}, reported{}; bool keys[3]{};
};
Bisect gBisect;
std::mutex gPsIdMutex; std::unordered_map<const void*, uint32_t> gPsId; // first bytes of each pixel shader's SHA-256
// Pass 227 (DLSS Quality ghost-shadow capture): bytecode of the pixel shaders
// under study and of every vertex shader (bounded), dumped into the log once
// at their first scene draw so they can be disassembled offline.
constexpr uint32_t kCaptureIds[]{0xcef26076u, 0x678abf14u, 0xed344c53u, 0xb096b322u};
bool captureId(uint32_t id) noexcept { for (uint32_t c : kCaptureIds) if (c == id) return true; return false; }
struct ShaderCode { uint32_t id{}; std::vector<unsigned char> code; };
std::unordered_map<const void*, ShaderCode> gShaderCode; size_t gShaderCodeBytes = 0; // guarded by gPsIdMutex
void keepCode(const void* shader, uint32_t id, const void* code, size_t size) noexcept {
    try {
        std::lock_guard<std::mutex> lock(gPsIdMutex);
        if (gShaderCodeBytes + size > (64u << 20)) return;
        auto& e = gShaderCode[shader]; e.id = id; e.code.assign(static_cast<const unsigned char*>(code), static_cast<const unsigned char*>(code) + size);
        gShaderCodeBytes += size;
    } catch (...) {}
}
ReflexApplication gDriverLevel{};
double gLatencyMs{}; // average PC latency from the Reflex markers (simulation start to end of GPU work), 0 when unknown
void markSmallDirty(ID3D11Resource* r) noexcept;
void sourceDepthWritten(ID3D11Resource* r) noexcept;
void markSmallDirtyView(ID3D11View* v) noexcept;

bool owner() noexcept { return gOwner.load(std::memory_order_acquire) == GetCurrentThreadId(); }
// Fast pass-through predicate shared by every context hook.
bool onRender(ID3D11DeviceContext* c) noexcept {
    return !tInside && !gDead.load(std::memory_order_relaxed) && owner() && c == gR->ctx.Get();
}

struct Inside { Inside() noexcept { ++tInside; } ~Inside() { --tInside; } };
// Track even internal timing queries, and even before the first Present.
// Never claim independent simulation or ignore a foreign-thread boundary.
void STDMETHODCALLTYPE hkWarpBegin(ID3D11DeviceContext* c,ID3D11Asynchronous* a) noexcept {
    if(c==gWarpQueryContext.Get()&&!gDead.load(std::memory_order_relaxed)){
        if(gOwner.load(std::memory_order_acquire)&&!owner())gWarpQueries.opaqueExecution();
        gWarpQueries.begin(a);
    }
    oWarpBegin(c,a);
}
void STDMETHODCALLTYPE hkWarpEnd(ID3D11DeviceContext* c,ID3D11Asynchronous* a) noexcept {
    oWarpEnd(c,a);
    if(c==gWarpQueryContext.Get()&&!gDead.load(std::memory_order_relaxed)){
        if(gOwner.load(std::memory_order_acquire)&&!owner())gWarpQueries.opaqueExecution();
        gWarpQueries.end(a);
    }
}
bool warpQueryReady(std::uint64_t& epoch) noexcept {
    return gR&&owner()&&!gR->warpBoundaryRefused&&
        latewarpQueryBoundary(gR->ctx.Get(),gWarpQueryContext.Get(),gWarpQueries,epoch);
}
void rejectWarpBoundary() noexcept {
    gR->warpBoundaryRefused=true;gR->warpCapture.invalidate();gR->warpHistoricalJoin.clear();
    if(!gR->warpCamera.pending())gR->warpCamera.invalidate();
    gR->warpComposePending=false;
}

// Bindings touched by the runtime's own compute pass, saved and restored by
// hand. No SwapDeviceContextState in the middle of the game's frame: in game,
// every armed frame that swapped the whole context state hung the GPU
// (DXGI_ERROR_DEVICE_HUNG after three frames, with and without NGX), while
// the same work at the Present boundary did not. Copies need no binding, and
// NGX preserves the immediate context state itself (DLSS guide 5.2.5).
class ComputeScope {
public:
    explicit ComputeScope(ID3D11DeviceContext* c, bool twoSrvs = false) noexcept : c_(c), srvCount_(twoSrvs ? 2u : 1u) {
        c->CSGetShader(cs_.GetAddressOf(), nullptr, nullptr);
        ID3D11ShaderResourceView* raw[2]{};
        c->CSGetShaderResources(0, srvCount_, raw);
        for (UINT i = 0; i < srvCount_; ++i) srv_[i].Attach(raw[i]);
        c->CSGetConstantBuffers(0, 2, reinterpret_cast<ID3D11Buffer**>(cb_));
        c->CSGetUnorderedAccessViews(0, 2, reinterpret_cast<ID3D11UnorderedAccessView**>(uav_));
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, reinterpret_cast<ID3D11RenderTargetView**>(rtv_), dsv_.GetAddressOf());
        // The engine depth is read by the compute pass: it must not stay bound
        // as the depth target meanwhile (the runtime would drop the SRV).
        c->OMSetRenderTargetsAndUnorderedAccessViews(0, nullptr, nullptr, D3D11_KEEP_UNORDERED_ACCESS_VIEWS, 0, nullptr, nullptr);
    }
    void unbindPrivateViews() noexcept {
        if (viewsUnbound_) return;
        ID3D11ShaderResourceView* noSrv[2]{};
        ID3D11UnorderedAccessView* noUav[2]{};
        c_->CSSetShaderResources(0, srvCount_, noSrv);
        c_->CSSetUnorderedAccessViews(0, 2, noUav, nullptr);
        viewsUnbound_ = true;
    }
    ~ComputeScope() {
        unbindPrivateViews();
        c_->CSSetShader(cs_.Get(), nullptr, 0);
        ID3D11ShaderResourceView* saved[2]{srv_[0].Get(), srv_[1].Get()};
        c_->CSSetShaderResources(0, srvCount_, saved);
        c_->CSSetConstantBuffers(0, 2, reinterpret_cast<ID3D11Buffer* const*>(cb_));
        const UINT keep[2]{UINT(-1), UINT(-1)};
        c_->CSSetUnorderedAccessViews(0, 2, reinterpret_cast<ID3D11UnorderedAccessView* const*>(uav_), keep);
        c_->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
            reinterpret_cast<ID3D11RenderTargetView* const*>(rtv_), dsv_.Get(), D3D11_KEEP_UNORDERED_ACCESS_VIEWS, 0, nullptr, nullptr);
        for (auto& b : cb_) b.Reset();
        for (auto& u : uav_) u.Reset();
        for (auto& r : rtv_) r.Reset();
    }
    ComputeScope(const ComputeScope&) = delete;
    ComputeScope& operator=(const ComputeScope&) = delete;
private:
    Inside inside_; // the runtime's own calls are never observed by its hooks
    ID3D11DeviceContext* c_;
    ComPtr<ID3D11ComputeShader> cs_;
    ComPtr<ID3D11ShaderResourceView> srv_[2];
    UINT srvCount_;
    bool viewsUnbound_{};
    ComPtr<ID3D11Buffer> cb_[2];
    ComPtr<ID3D11UnorderedAccessView> uav_[2];
    ComPtr<ID3D11RenderTargetView> rtv_[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
    ComPtr<ID3D11DepthStencilView> dsv_;
};

// ---------------------------------------------------------------- logging
// The log stays open for the process lifetime: no file-system call on the
// render thread per tick. Shared for writing with the backend's own notes.
HANDLE gLog = INVALID_HANDLE_VALUE;
bool gLogFailed{};
// Lines written before the log opens (texture creation at startup), flushed
// when it opens (Pass 230). Bounded.
std::mutex gPendingMutex; std::string gPending;
void logPending(const char* text) noexcept {
    if (!gCfg.logPath[0] || gLogFailed) return;
    try { std::lock_guard<std::mutex> lock(gPendingMutex); if (gPending.size() < 32768) gPending += text; } catch (...) {}
}
void logLine(const char* reason) noexcept {
    if (!gCfg.logPath[0] || !gR || gLogFailed) return;
    if (gLog == INVALID_HANDLE_VALUE) {
        gLog = CreateFileW(gCfg.logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (gLog == INVALID_HANDLE_VALUE) { gLogFailed = true; return; }
        std::lock_guard<std::mutex> lock(gPendingMutex);
        if (!gPending.empty()) { DWORD w = 0; WriteFile(gLog, gPending.data(), DWORD(gPending.size()), &w, nullptr); gPending.clear(); gPending.shrink_to_fit(); }
    }
    const HANDLE f = gLog;
    const auto& s = gR->controller.stats();
    char line[768];
    const int n = std::snprintf(line, sizeof(line),
        "%s mode=%s extent=%ux%u presents=%llu published=%llu consecutive=%llu max_consecutive=%llu misses=%llu "
        "fallbacks=%llu backend_failures=%llu evaluations=%llu motion=%llu anchors=%llu jittered_viewports=%llu "
        "unjittered=%llu shrunk_textures=%u shrunk_live=%u foreign_presents=%llu last_backend=0x%08lx device_removed=0x%08lx frame_ms_avg=%.2f frame_ms_max=%.2f pc_latency_ms=%.1f reflex=%d reflex_applied=%d\r\n",
        reason, modeName(gR->controller.mode()), gR->width, gR->height,
        (unsigned long long)s.presents, (unsigned long long)s.published, (unsigned long long)s.consecutive,
        (unsigned long long)s.maxConsecutive, (unsigned long long)s.misses, (unsigned long long)s.fallbacks,
        (unsigned long long)s.backendFailures, (unsigned long long)gR->st.evaluations,
        (unsigned long long)gR->st.motionCaptures, (unsigned long long)gR->st.anchors,
        (unsigned long long)gR->st.jitteredViewports, (unsigned long long)gR->st.unjitteredFrames, gShrunkTextures.load(std::memory_order_relaxed), gLiveShrunk.load(std::memory_order_relaxed),
        (unsigned long long)gR->st.foreignPresents, (unsigned long)gR->st.lastBackend, (unsigned long)gR->st.deviceRemoved,
        gR->msCount ? gR->msSum / gR->msCount : 0.0, gR->msMax, gLatencyMs, gReflexLevel.load(std::memory_order_relaxed),gDriverLevel.applied);
    gR->msSum = gR->msMax = 0; gR->msCount = 0;
    DWORD written = 0;
    if (n > 0) WriteFile(f, line, DWORD(n < int(sizeof(line)) ? n : int(sizeof(line)) - 1), &written, nullptr);
}

// One free-form line (scene-pass probe), same file as the ticks.
void logRaw(const char* text) noexcept {
    if (gLite.load(std::memory_order_relaxed) && gCfg.logPath[0] && !gLogFailed && gLog == INVALID_HANDLE_VALUE) { // Pass 262: no gR there
        gLog = CreateFileW(gCfg.logPath, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (gLog == INVALID_HANDLE_VALUE) { gLogFailed = true; return; }
    }
    if (!gCfg.logPath[0] || (!gR && !gLite.load(std::memory_order_relaxed)) || gLogFailed || gLog == INVALID_HANDLE_VALUE) { logPending(text); return; }
    DWORD written = 0; WriteFile(gLog, text, DWORD(std::strlen(text)), &written, nullptr);
}

// ---------------------------------------------------------------- scene-pass probe (DLSS Quality groundwork)
// How each pixel shader reads its inputs, from its DXBC token stream: sampled
// through interpolated coordinates (normalized UVs, would follow a smaller
// render rectangle only if the UVs are scaled) or loaded by integer pixel
// position (follows a viewport-scaled render rectangle as is). Read-only.
struct PsReads { char id[9]{}; uint16_t samples{}, loads{}; bool position{}; bool parsed{}; };
std::mutex gPsMutex;
std::atomic<bool> gProbeOpen{true}; // closed after kProbeFrames armed frames: no probe cost afterwards
constexpr unsigned kProbeFrames = 1200;
std::unordered_map<const void*, PsReads> gPsReads; // keyed by shader object, never dereferenced

PsReads scanDxbc(const unsigned char* code, size_t size, const unsigned char (&digest)[32]) noexcept {
    PsReads r{};
    std::snprintf(r.id, sizeof(r.id), "%02x%02x%02x%02x", digest[0], digest[1], digest[2], digest[3]);
    if (size < 32 || std::memcmp(code, "DXBC", 4)) return r;
    uint32_t chunks = 0; std::memcpy(&chunks, code + 28, 4);
    if (chunks > 64 || 32 + size_t(chunks) * 4 > size) return r;
    for (uint32_t c = 0; c < chunks; ++c) {
        uint32_t off = 0; std::memcpy(&off, code + 32 + c * 4, 4);
        if (size_t(off) + 8 > size) return r;
        uint32_t len = 0; std::memcpy(&len, code + off + 4, 4);
        if (std::memcmp(code + off, "SHEX", 4) && std::memcmp(code + off, "SHDR", 4)) continue;
        if (size_t(off) + 8 + len > size || len < 8) return r;
        const uint32_t* t = reinterpret_cast<const uint32_t*>(code + off + 8);
        const size_t n = len / 4;
        for (size_t i = 2; i < n;) {
            const uint32_t op = t[i] & 0x7ff;
            size_t l = (t[i] >> 24) & 0x7f;
            if (op == 0x35) l = i + 1 < n ? t[i + 1] : 0; // customdata: length in the next token
            if (!l) return r;
            if ((op >= 0x45 && op <= 0x4a) || op == 0x6d || (op >= 0x7e && op <= 0x80)) ++r.samples; // sample*, gather4*
            if (op == 0x2d || op == 0x2e) ++r.loads; // ld, ld_ms
            if (op == 0x64 && i + 3 < n && t[i + 3] == 1) r.position = true; // dcl_input_ps_siv ... position (0x64; 0x63 is _sgv)
            i += l;
        }
        r.parsed = true;
        return r;
    }
    return r;
}
void notePixelShader(const void* ps, const void* code, size_t size, const unsigned char (&digest)[32]) noexcept {
    if (!gProbeOpen.load(std::memory_order_relaxed) && !gCfg.quality) return; // DLSS upscaling reads the scan of every shader
    const PsReads r = scanDxbc(static_cast<const unsigned char*>(code), size, digest);
    try { std::lock_guard<std::mutex> lock(gPsMutex); if (gPsReads.size() < 16384) gPsReads[ps] = r; } catch (...) {}
}
// Called for draws that do not test depth while the scene is jittered: the
// full-screen scene passes. One line per shader, at most 96.
std::unordered_map<const void*, bool> gProbeSeen;
// Texture probe (DLSS Quality step 1): which large render targets the scene
// writes. Each texture of at least 1920x1080 with a render-target, depth or
// UAV binding gets a creation ordinal; writes are classed by frame phase:
// before the first main-depth bind (pre), scene (until the anchor) or post.
struct TexUse { unsigned ordinal{}; UINT w{}, h{}; DXGI_FORMAT fmt{}; UINT bind{}; uint32_t writes[3]{}; uint32_t copyIn[3]{}, copyOut[3]{}; };
std::mutex gTexMutex;
std::unordered_map<const void*, TexUse> gTex; // keyed by resource, never dereferenced
unsigned gTexOrdinal = 0;
void noteTexture(const void* res, const D3D11_TEXTURE2D_DESC& d) noexcept {
    if (d.Width < 1920 || d.Height < 1080 || !(d.BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_UNORDERED_ACCESS))) return;
    try {
        std::lock_guard<std::mutex> lock(gTexMutex);
        TexUse t{}; t.ordinal = gTexOrdinal++; t.w = d.Width; t.h = d.Height; t.fmt = d.Format; t.bind = d.BindFlags;
        if (gTex.size() < 4096) gTex[res] = t;
    } catch (...) {}
}
void dumpTextures() noexcept {
    try {
        std::lock_guard<std::mutex> lock(gTexMutex);
        for (const auto& kv : gTex) {
            const auto& t = kv.second;
            const uint32_t any = t.writes[0] + t.writes[1] + t.writes[2] + t.copyIn[0] + t.copyIn[1] + t.copyIn[2] + t.copyOut[0] + t.copyOut[1] + t.copyOut[2];
            if (!any) continue;
            char line[256];
            std::snprintf(line, sizeof(line), "tex ordinal=%u main_depth=%d size=%ux%u fmt=%d bind=0x%x write_pre=%u write_scene=%u write_post=%u copy_to_pre=%u copy_to_scene=%u copy_to_post=%u copy_from_pre=%u copy_from_scene=%u copy_from_post=%u\r\n",
                t.ordinal, gR && kv.first == gR->mainDepth.Get() ? 1 : 0, t.w, t.h, int(t.fmt), t.bind, t.writes[0], t.writes[1], t.writes[2], t.copyIn[0], t.copyIn[1], t.copyIn[2], t.copyOut[0], t.copyOut[1], t.copyOut[2]);
            logRaw(line);
        }
        std::unordered_map<const void*, TexUse>().swap(gTex);
    } catch (...) {}
}
void closeProbe() noexcept {
    gProbeOpen = false;
    dumpTextures();
    // DLSS upscaling keeps the scans: beforeDraw reads them every frame (Pass 223,
    // the clear here had emptied the table, so Pass 222 never reached cef26076/678abf14).
    if (!gCfg.quality) try { std::lock_guard<std::mutex> lock(gPsMutex); std::unordered_map<const void*, PsReads>().swap(gPsReads); } catch (...) {}
    std::unordered_map<const void*, bool>().swap(gProbeSeen);
}
unsigned gProbeLogged = 0, gProbeFrames = 0;
void probeScenePass() noexcept {
    auto& logged = gProbeLogged;
    auto& seen = gProbeSeen;
    const void* ps = gR->currentPS;
    if (logged >= 96 || !ps) return;
    try {
        if (!seen.emplace(ps, true).second) return;
        PsReads r{};
        { std::lock_guard<std::mutex> lock(gPsMutex); auto it = gPsReads.find(ps); if (it != gPsReads.end()) r = it->second; }
        ComPtr<ID3D11RenderTargetView> rtv; gR->ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
        UINT rw = 0, rh = 0; DXGI_FORMAT fmt = DXGI_FORMAT_UNKNOWN;
        if (rtv) {
            ComPtr<ID3D11Resource> res; rtv->GetResource(res.GetAddressOf()); ComPtr<ID3D11Texture2D> tex;
            if (res && SUCCEEDED(res.As(&tex))) { D3D11_TEXTURE2D_DESC d{}; realDesc(tex.Get(), &d); rw = d.Width; rh = d.Height; fmt = d.Format; }
        }
        char line[192];
        std::snprintf(line, sizeof(line), "scene_pass ps=%s parsed=%d sample=%u load=%u position_input=%d main_depth=%d rtv=%ux%u fmt=%d\r\n",
            r.id[0] ? r.id : "unknown", r.parsed ? 1 : 0, r.samples, r.loads, r.position ? 1 : 0, gR->mainBound ? 1 : 0, rw, rh, int(fmt));
        logRaw(line); ++logged;
    } catch (...) {}
}

// ---------------------------------------------------------------- shader identity
bool hexToBytes(const char* hex, unsigned char (&out)[32]) noexcept {
    if (!hex || std::strlen(hex) != 64) return false;
    auto nib = [](char c) -> int { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; };
    for (int i = 0; i < 32; ++i) {
        const int a = nib(hex[2 * i]), b = nib(hex[2 * i + 1]);
        if (a < 0 || b < 0) return false;
        out[i] = static_cast<unsigned char>(a * 16 + b);
    }
    return true;
}

// Pass 255: records (or forgets, for a reused address) the shader's _VTextureMipBias location.
void noteVtShader(const void* sh, const void* code, size_t size, bool vertex) noexcept {
    fc4direct::CbVariable v{};
    if (!vertex && fc4direct::findCbVariable(code, size, "_VignetteNoiseParams", &v, "CPostFxHDRBloomEffectsParameterProvider") && v.size == 16 &&
        v.offset % 16 == 0 && v.offset + 16 <= v.cbSize) { // Pass 272
        vtStore(sh, (1ull << 63) | kVtKindVignette | (uint64_t(v.cbSize & 0x7fffff) << 32) | (uint64_t(v.slot) << 16) | v.offset);
        const unsigned n = gVignetteShaders.fetch_add(1, std::memory_order_relaxed) + 1;
        gVtShaders.fetch_add(1, std::memory_order_relaxed);
        if (n <= 4 || (n & (n - 1)) == 0) {
            char line[128]; std::snprintf(line, sizeof(line), "vignette_shader n=%u slot=%u off=%u cb_size=%u\r\n", n, v.slot, v.offset, v.cbSize); logRaw(line);
        }
        return;
    }
    v = {};
    if (!vertex && fc4direct::findCbVariable(code, size, "_BlurScale", &v, "CPostFxDepthOfFieldParameterProvider") && v.size >= 4 && v.size <= 16 &&
        v.offset % 4 == 0 && v.offset + v.size <= v.cbSize) {
        vtStore(sh, (1ull << 63) | kVtKindDof | (uint64_t((v.size + 3) / 4) << kVtLaneShift) | (uint64_t(v.cbSize & 0x7fffff) << 32) | (uint64_t(v.slot) << 16) | v.offset);
        const unsigned n = gDofShaders.fetch_add(1, std::memory_order_relaxed) + 1;
        gVtShaders.fetch_add(1, std::memory_order_relaxed); // turns the table lookups on
        if (n <= 4 || (n & (n - 1)) == 0) {
            char line[128]; std::snprintf(line, sizeof(line), "dof_shader n=%u slot=%u off=%u size=%u cb_size=%u\r\n", n, v.slot, v.offset, v.size, v.cbSize); logRaw(line);
        }
        return;
    }
    v = {};
    const bool has = fc4direct::findCbVariable(code, size, "VTextureMipBias", &v) && v.size >= 4 && v.offset % 4 == 0 && v.offset + 4 <= v.cbSize;
    if (vertex) {
        if (has && gVtVsShaders.fetch_add(1, std::memory_order_relaxed) < 2) {
            char line[128]; std::snprintf(line, sizeof(line), "vt_shader stage=vs slot=%u off=%u cb_size=%u\r\n", v.slot, v.offset, v.cbSize); logRaw(line);
        }
        return;
    }
    if (kReadCameraFov && !has && gFovShaders.load(std::memory_order_relaxed) < 64) {
        fc4direct::CbVariable f{};
        if (fc4direct::findCbVariable(code, size, "_CameraDirection_FOVDeg", &f) && f.size == 16 && f.offset % 16 == 0 && f.offset + 16 <= f.cbSize) {
            vtStore(sh, (1ull << 63) | kVtKindFov | (4ull << kVtLaneShift) | (uint64_t(f.cbSize & 0x7fffff) << 32) | (uint64_t(f.slot) << 16) | f.offset);
            const unsigned n = gFovShaders.fetch_add(1, std::memory_order_relaxed) + 1;
            gVtShaders.fetch_add(1, std::memory_order_relaxed);
            if (n <= 2) { char line[128]; std::snprintf(line, sizeof(line), "fov_shader n=%u slot=%u off=%u cb_size=%u\r\n", n, f.slot, f.offset, f.cbSize); logRaw(line); }
            return;
        }
    }
    if (!has) { if (gVtShaders.load(std::memory_order_relaxed)) vtStore(sh, 0); return; }
    vtStore(sh, (1ull << 63) | (uint64_t(v.cbSize) << 32) | (uint64_t(v.slot) << 16) | v.offset);
    const unsigned n = gVtShaders.fetch_add(1, std::memory_order_relaxed) + 1;
    if (n <= 4 || (n & (n - 1)) == 0) {
        char line[128]; std::snprintf(line, sizeof(line), "vt_shader stage=ps n=%u slot=%u off=%u cb_size=%u\r\n", n, v.slot, v.offset, v.cbSize); logRaw(line);
    }
}
// Exact archived camera VS from CameraCapture::matchesLiveCamera.
const GUID kWarpCameraTag={0x31365b07,0x774c,0x475d,{0x83,0xcc,0x91,0x72,0x5a,0x0b,0x3d,0x11}};
void tagWarpCamera(ID3D11VertexShader* shader,const void* code,SIZE_T bytes,const unsigned char* hash) noexcept {
    if(!shader||!code||!bytes||!hash)return;
    if(!std::memcmp(hash,kHistoricalFinalVertexHash,32)&&historicalVertexUsesViewportZero(code,bytes)){
        const UINT tag=1;shader->SetPrivateData(kHistoricalFinalVertexTag,sizeof(tag),&tag);
    }
    if(!gCfg.latewarpCapture)return;
    shader->SetPrivateData(kWarpTailShaderTag,32,hash); // exact VS identity for candidate foreground diagnostics
    const UINT hudRole=warpHudVertexRole(hash,bytes);
    if(hudRole)shader->SetPrivateData(kWarpHudVertexTag,sizeof(hudRole),&hudRole);
    const UINT mark=warpCameraConsumerRole(hash);
    if(!mark)return;
    // Match the reflected exact layout as well as the SHA-256.
    for(const auto& field:{std::pair<const char*,unsigned>{"_ViewMatrix",560},{"_InvViewMatrix",416},{"_ProjectionMatrix",480},{"_ViewRotProjectionMatrix",704}}){
        CbVariable v{};
        if(!findCbVariable(code,bytes,field.first,&v)||v.slot||v.offset!=field.second||v.size!=64||v.cbSize!=928)return;
    }
    shader->SetPrivateData(kWarpCameraTag,sizeof(mark),&mark);
}
HRESULT STDMETHODCALLTYPE hkCreateVertexShader(ID3D11Device* d, const void* code, SIZE_T size,
    ID3D11ClassLinkage* linkage, ID3D11VertexShader** out) {
    const HRESULT hr = oCreateVertexShader(d, code, size, linkage, out);
    if (SUCCEEDED(hr) && out && *out && code && size && !tInside) noteVtShader(*out, code, size, true);
    if (FAILED(hr) || !out || !*out || !code || !size || size > ULONG_MAX || gDead.load() || tInside || (!gCfg.quality&&!gCfg.latewarpCapture)||!gSha) return hr;
    unsigned char digest[32]{};
    if (BCryptHash(gSha, nullptr, 0, static_cast<PUCHAR>(const_cast<void*>(code)), ULONG(size), digest, sizeof(digest)) != 0) return hr;
    tagWarpCamera(*out,code,size,digest);
    if(gCfg.quality)keepCode(*out, (uint32_t(digest[0]) << 24) | (uint32_t(digest[1]) << 16) | (uint32_t(digest[2]) << 8) | digest[3], code, size);
    return hr;
}
HRESULT STDMETHODCALLTYPE hkCreatePixelShader(ID3D11Device* d, const void* code, SIZE_T size,
    ID3D11ClassLinkage* linkage, ID3D11PixelShader** out) {
    const HRESULT hr = oCreatePixelShader(d, code, size, linkage, out);
    if (SUCCEEDED(hr) && out && *out && code && size && !tInside) noteVtShader(*out, code, size, false);
    if (FAILED(hr) || !out || !*out || !code || !size || size > ULONG_MAX || gDead.load() || tInside) return hr;
    unsigned char digest[32]{};
    if (BCryptHash(gSha, nullptr, 0, static_cast<PUCHAR>(const_cast<void*>(code)), ULONG(size), digest, sizeof(digest)) != 0) return hr;
    if(gCfg.latewarpCapture||(gCfg.quality&&(historicalTailRole(digest)==HistoricalTailRole::compose||historicalTailRole(digest)==HistoricalTailRole::finalBlit)))
        (*out)->SetPrivateData(kWarpTailShaderTag,sizeof(digest),digest);
    notePixelShader(*out, code, size, digest);
    try { std::lock_guard<std::mutex> lock(gPsIdMutex); if (gPsId.size() < 65536) gPsId[*out] = (uint32_t(digest[0]) << 24) | (uint32_t(digest[1]) << 16) | (uint32_t(digest[2]) << 8) | digest[3]; } catch (...) {}
    if (gCfg.quality) { const uint32_t id = (uint32_t(digest[0]) << 24) | (uint32_t(digest[1]) << 16) | (uint32_t(digest[2]) << 8) | digest[3]; if (captureId(id)) keepCode(*out, id, code, size); }
    for (int r = 0; r < roleCount; ++r) {
        if (std::memcmp(digest, gRoleHash[r], 32)) continue;
        bool known = false;
        for (const auto& slot : gRole[r]) known = known || slot.load() == *out;
        if (known) continue; // the runtime returned an instance already held
        (*out)->AddRef();
        bool stored = false;
        for (auto& slot : gRole[r]) {
            ID3D11PixelShader* empty = nullptr;
            if (slot.compare_exchange_strong(empty, *out)) { stored = true; break; }
        }
        if (!stored) {
            auto& slot = gRole[r][gRoleEvict[r].fetch_add(1) % kRoleSlots];
            if (auto* old = slot.exchange(*out)) old->Release();
        }
    }
    return hr;
}

// ---------------------------------------------------------------- viewport jitter
// Scope "depth": only while the main depth is bound. Scope "scene" (Pass 204):
// every full-extent pass from the first main-depth bind to the anchor, so the
// deferred lighting and shadow passes reconstruct positions with the same
// sub-pixel offset as the jittered depth they read.
bool jitterWanted() noexcept {
    return gCfg.jitter && gR->decision.jitter && !gR->postAnchor && gR->width && gR->height &&
           (gR->mainBound || (gCfg.jitterScene && gR->sceneStarted));
}

// A viewport for a render-scale target: the game only knows its own size
// (GetDesc shows it), so every viewport it sets is in full-size pixels and is
// scaled by the render scale, edges included. Pass 226: before, only those
// overflowing the smaller texture were scaled; a smaller one (light bounds,
// partial passes) stayed at full-size coordinates, 1.5x off.
bool needsScale(const D3D11_VIEWPORT& v) noexcept {
    (void)v;
    return gR->targetScaled && !gR->vpNative; // Pass 232: HBAO+ viewports are already at render scale
}
// Apply the game's last viewports, scaled to a render-scale target and
// shifted when required. Returns whether a shifted viewport was submitted.
bool submitViewports(UINT n, const D3D11_VIEWPORT* vps) noexcept {
    D3D11_VIEWPORT tmp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    if (!n || n > D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE) {
        oRSSetViewports(gR->ctx.Get(), n, vps); gR->vpJittered = false; gR->vpScaledSubmitted = false; return false;
    }
    bool scaled = false, shifted = false;
    const bool want = jitterWanted();
    for (UINT i = 0; i < n; ++i) {
        tmp[i] = vps[i];
        if (needsScale(tmp[i])) {
            const float k = gCfg.scale;
            tmp[i].TopLeftX *= k; tmp[i].TopLeftY *= k; tmp[i].Width = float(scaledSize(UINT(tmp[i].Width + 0.5f)));
            tmp[i].Height = float(scaledSize(UINT(tmp[i].Height + 0.5f))); scaled = true;
        }
        const Viewport v{tmp[i].TopLeftX, tmp[i].TopLeftY, tmp[i].Width, tmp[i].Height, tmp[i].MinDepth, tmp[i].MaxDepth};
        if (want && fullExtentViewport(v, gR->width, gR->height)) {
            tmp[i].TopLeftX += gR->decision.offset.x; tmp[i].TopLeftY += gR->decision.offset.y; shifted = true;
        }
    }
    oRSSetViewports(gR->ctx.Get(), n, (scaled || shifted) ? tmp : vps);
    gR->vpScaledSubmitted = gR->targetScaled;
    gR->vpJittered = shifted;
    if (shifted) {
        gR->vpOffset = gR->decision.offset; ++gR->st.jitteredViewports;
        gR->jitteredThisFrame = true;
    }
    return shifted;
}
// Re-issue the cached viewports when the wanted jitter or the target scale
// differs from the submitted one (target change, new frame offset, mode change).
void refreshViewports() noexcept {
    if (!gR->vpValid) return;
    const bool want = jitterWanted();
    const bool scaleSame = gR->vpScaledSubmitted == gR->targetScaled;
    if (scaleSame && !want && !gR->vpJittered) return;
    if (scaleSame && want && gR->vpJittered && gR->vpOffset.x == gR->decision.offset.x && gR->vpOffset.y == gR->decision.offset.y) return;
    submitViewports(gR->vpCount, gR->vps);
}
void submitScissors() noexcept {
    const UINT n = gR->scissorCount;
    gR->scissorScaledSubmitted = gR->targetScaled;
    if (!gR->targetScaled || gR->scissorNative) { oRSSetScissorRects(gR->ctx.Get(), n, gR->scissors); return; }
    D3D11_RECT tmp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE];
    for (UINT i = 0; i < n; ++i) {
        // Pass 226: every scissor is in the game's full-size pixels, the
        // light-bounding ones inside 2560x1440 too (they stayed unscaled: the
        // shadowed lights were clipped to rectangles 1.5x off, the ghost
        // shadows of DLSS Quality, absent in DLAA). Rounded outwards.
        const RECT g = gR->scissors[i];
        const double k = double(gCfg.scale);
        tmp[i].left = LONG(std::floor(double(g.left > 0 ? g.left : 0) * k));
        tmp[i].top = LONG(std::floor(double(g.top > 0 ? g.top : 0) * k));
        tmp[i].right = LONG(std::ceil(double(g.right > 0 ? g.right : 0) * k));
        tmp[i].bottom = LONG(std::ceil(double(g.bottom > 0 ? g.bottom : 0) * k));
        if (gR->scissorLines < 8 && (g.right <= LONG(gR->targetW) && g.bottom <= LONG(gR->targetH)) && (g.right > g.left && g.bottom > g.top)) {
            ++gR->scissorLines;
            char line[128]; std::snprintf(line, sizeof(line), "quality_scissor game=%ld,%ld,%ld,%ld scaled=%ld,%ld,%ld,%ld\r\n",
                long(g.left), long(g.top), long(g.right), long(g.bottom), long(tmp[i].left), long(tmp[i].top), long(tmp[i].right), long(tmp[i].bottom));
            logRaw(line);
        }
    }
    oRSSetScissorRects(gR->ctx.Get(), n, tmp);
}
void STDMETHODCALLTYPE hkRSSetScissorRects(ID3D11DeviceContext* c, UINT n, const D3D11_RECT* r) {
    CpuHook cpu(cpuBind);
    if (!onRender(c) || !gCfg.quality || n > D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE || (n && !r)) {
        if (onRender(c)) gR->scissorValid = false;
        oRSSetScissorRects(c, n, r); return;
    }
    gR->scissorCount = n; if (n) std::memcpy(gR->scissors, r, n * sizeof(D3D11_RECT));
    gR->scissorValid = true;
    gR->scissorNative = fromAoLibrary(FC4_CALLER());
    submitScissors();
}
// Render-scale state of the targets just bound (first RTV, else the DSV).
void updateTargetScale(UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept {
    if (!gCfg.quality) return;
    ID3D11View* view = nullptr;
    for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT && !view; ++i) view = rtv[i];
    if (!view) view = dsv;
    bool scaled = false; UINT w = 0, h = 0;
    gR->targetFull = false;
    if (view) {
        ComPtr<ID3D11Resource> r; view->GetResource(r.GetAddressOf());
        uint32_t logical = 0; UINT size = sizeof(logical);
        ComPtr<ID3D11Texture2D> t;
        if (r && SUCCEEDED(r->GetPrivateData(kRenderScaled, &size, &logical)) && size == sizeof(logical) && SUCCEEDED(r.As(&t))) {
            D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d); scaled = true; w = d.Width; h = d.Height;
        } else if (r && SUCCEEDED(r.As(&t))) {
            D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d);
            const UINT W = gDisplayW.load(std::memory_order_relaxed), H = gDisplayH.load(std::memory_order_relaxed);
            gR->targetFull = W && ((d.Width == W && d.Height == H) || (d.Width == W / 2 && d.Height == H / 2));
        }
    }
    if (scaled) ++gR->scaledGen;
    if (scaled == gR->targetScaled && w == gR->targetW && h == gR->targetH) return;
    gR->targetScaled = scaled; gR->targetW = w; gR->targetH = h;
    refreshViewports();
    if (gR->scissorValid && gR->scissorScaledSubmitted != scaled) submitScissors();
}
// Pass 237: the kind of the game's work that follows a target binding.
void segTarget() noexcept {
    if (!gR->gpuSampling || gR->segLock) return;
    segSet(gR->fullPhase ? segPost : gR->targetScaled ? segScene : gR->targetFull ? segFull : segOther);
}
void STDMETHODCALLTYPE hkRSSetViewports(ID3D11DeviceContext* c, UINT n, const D3D11_VIEWPORT* vps) {
    CpuHook cpu(cpuBind);
    if (!onRender(c)) { oRSSetViewports(c, n, vps); return; }
    if (n > D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE || (n && !vps)) {
        gR->vpValid = gR->vpJittered = false;
        oRSSetViewports(c, n, vps);
        return;
    }
    gR->vpCount = n; if (n) std::memcpy(gR->vps, vps, n * sizeof(D3D11_VIEWPORT));
    gR->vpValid = true;
    // HBAO+ sets viewports from real sizes; when it restores the game's
    // state it re-sets the viewports read back from the device, which are
    // the scaled ones. Either way they are applied as they are.
    gR->vpNative = gCfg.quality && fromAoLibrary(FC4_CALLER());
    if (gR->vpNative && n && gR->aoLines < 6) {
        ++gR->aoLines;
        char line[128]; std::snprintf(line, sizeof(line), "quality_ao viewport=%.0fx%.0f at=%.0f,%.0f target_scaled=%d desc_calls=%u\r\n",
            vps[0].Width, vps[0].Height, vps[0].TopLeftX, vps[0].TopLeftY, gR->targetScaled ? 1 : 0, gAoDescCalls.load(std::memory_order_relaxed));
        logRaw(line);
    }
    submitViewports(n, vps);
}
void updateMainBound(ID3D11DepthStencilView* dsv) noexcept {
    bool now = false;
    if (dsv && gR->mainDepth) {
        ComPtr<ID3D11Resource> r; dsv->GetResource(r.GetAddressOf());
        now = r.Get() == gR->mainDepth.Get();
    }
    if (now) gR->sceneStarted = true;
    if (now == gR->mainBound) return;
    gR->mainBound = now;
    refreshViewports();
}
// ---- texture probe hooks (active only while the scene probe is open, armed)
bool texProbing() noexcept { return gProbeOpen.load(std::memory_order_relaxed) && gR->controller.mode() == Mode::armed; }
int framePhase() noexcept { return !gR->sceneStarted ? 0 : gR->postAnchor ? 2 : 1; }
enum class TexEvent { write, copyIn, copyOut };
void noteUse(ID3D11View* view, TexEvent e) noexcept {
    if (!view) return;
    ComPtr<ID3D11Resource> r; view->GetResource(r.GetAddressOf());
    if (!r) return;
    try {
        std::lock_guard<std::mutex> lock(gTexMutex);
        auto it = gTex.find(r.Get()); if (it == gTex.end()) return;
        const int ph = framePhase();
        (e == TexEvent::write ? it->second.writes : e == TexEvent::copyIn ? it->second.copyIn : it->second.copyOut)[ph]++;
    } catch (...) {}
}
void noteResource(ID3D11Resource* res, TexEvent e) noexcept {
    if (!res) return;
    try {
        std::lock_guard<std::mutex> lock(gTexMutex);
        auto it = gTex.find(res); if (it == gTex.end()) return;
        const int ph = framePhase();
        (e == TexEvent::write ? it->second.writes : e == TexEvent::copyIn ? it->second.copyIn : it->second.copyOut)[ph]++;
    } catch (...) {}
}
void noteTargets(UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept {
    if (!texProbing()) return;
    for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) noteUse(rtv[i], TexEvent::write);
    noteUse(dsv, TexEvent::write);
}
// DLSS Quality: the game's full- and half-resolution render targets (and
// depth / UAV textures) are created at 2/3 of their size. Every reader samples
// them through normalized coordinates (Pass 206), and their writers get
// viewports and scissors scaled by the same factor (submitViewports).
constexpr unsigned kMaxLiveShrunk = 512;
bool shrinkable(const D3D11_TEXTURE2D_DESC& d) noexcept {
    const UINT W = gDisplayW.load(std::memory_order_relaxed), H = gDisplayH.load(std::memory_order_relaxed);
    if (!gCfg.quality || !W || !H || d.ArraySize != 1 || d.MipLevels != 1 || d.SampleDesc.Count != 1 || d.Usage != D3D11_USAGE_DEFAULT ||
        (d.CPUAccessFlags) || !(d.BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_DEPTH_STENCIL)) ||
        (d.BindFlags & D3D11_BIND_UNORDERED_ACCESS))
        return false;
    // Textures with a UAV keep their size (Pass 216). The scene's compute
    // passes work in full-size pixel coordinates and constants: shrunk with
    // their dispatch (Pass 215) the image filled the screen, but shadows and
    // lighting came out offset and scaled. They now run at full size on
    // full-size twins of their render-scale inputs (hkDispatch).
    // Safety stop: the game creates its render targets once; hundreds of
    // creations mean it keeps rebuilding them, and the process would run out
    // of memory. Later textures keep the game's size.
    // Pass 261: counted while alive (see gLiveShrunk), not since launch.
    if (gLiveShrunk.load(std::memory_order_relaxed) >= kMaxLiveShrunk) return false;
    return (d.Width == W && d.Height == H) || (d.Width == W / 2 && d.Height == H / 2);
}
// DLSS Quality: a texture of display or half size that keeps its size (it has
// a UAV, Pass 216) and can be read by pixel shaders. Passes drawing into
// render-scale targets read it through a render-scale copy (Pass 217).
bool fullSizeRead(const D3D11_TEXTURE2D_DESC& d) noexcept {
    const UINT W = gDisplayW.load(std::memory_order_relaxed), H = gDisplayH.load(std::memory_order_relaxed);
    if (!gCfg.quality || !W || !H || d.ArraySize != 1 || d.MipLevels != 1 || d.SampleDesc.Count != 1 || d.Usage != D3D11_USAGE_DEFAULT ||
        d.CPUAccessFlags || !(d.BindFlags & D3D11_BIND_SHADER_RESOURCE) || (d.BindFlags & D3D11_BIND_DEPTH_STENCIL) || shrinkable(d))
        return false;
    return (d.Width == W && d.Height == H) || (d.Width == W / 2 && d.Height == H / 2);
}
unsigned gKeepIndex = 0;
HRESULT STDMETHODCALLTYPE hkCreateTexture2D(ID3D11Device* d, const D3D11_TEXTURE2D_DESC* desc, const D3D11_SUBRESOURCE_DATA* init, ID3D11Texture2D** out) {
    // Pass 230 (bisection of the ghost shadows): candidates without a depth
    // binding are numbered in creation order; those set in keepMask keep the
    // game's size and are read through render-scale copies (Pass 217).
    bool keep = false;
    if (desc && !init && out && !tInside && !gDead.load(std::memory_order_relaxed) && shrinkable(*desc) && !(desc->BindFlags & D3D11_BIND_DEPTH_STENCIL)) {
        const unsigned idx = gKeepIndex++;
        keep = idx < 64 && ((gCfg.keepMask >> idx) & 1u);
        if (idx < 64) {
            char line[160]; std::snprintf(line, sizeof(line), "quality_candidate idx=%u size=%ux%u fmt=%d bind=0x%x keep=%d\r\n", idx, desc->Width, desc->Height, int(desc->Format), desc->BindFlags, keep ? 1 : 0);
            logRaw(line);
        }
    }
    if (keep) {
        const HRESULT hr = oCreateTexture2D(d, desc, init, out);
        if (SUCCEEDED(hr) && *out && (desc->BindFlags & D3D11_BIND_SHADER_RESOURCE)) { const uint32_t one = 1; (*out)->SetPrivateData(kFullSizeRead, sizeof(one), &one); }
        return hr;
    }
    if (desc && !init && out && !tInside && !gDead.load(std::memory_order_relaxed) && shrinkable(*desc)) {
        D3D11_TEXTURE2D_DESC reduced = *desc; reduced.Width = scaledSize(desc->Width); reduced.Height = scaledSize(desc->Height);
        const HRESULT hr = oCreateTexture2D(d, &reduced, nullptr, out);
        if (SUCCEEDED(hr) && *out) {
            const uint32_t logical = (desc->Width & 0xffff) | (desc->Height << 16);
            (*out)->SetPrivateData(kRenderScaled, sizeof(logical), &logical);
            gShrunkTextures.fetch_add(1, std::memory_order_relaxed);
            // Counted in here, counted out by the sentinel's last release: when
            // the texture is destroyed, or right away if it cannot hold it.
            gLiveShrunk.fetch_add(1, std::memory_order_relaxed);
            if (auto* sentinel = new (std::nothrow) ShrinkSentinel()) {
                (*out)->SetPrivateDataInterface(kShrinkSentinel, sentinel);
                sentinel->Release();
            } else gLiveShrunk.fetch_sub(1, std::memory_order_relaxed);
            if (gLiveShrunk.load(std::memory_order_relaxed) >= kMaxLiveShrunk && !gShrinkCapLogged.exchange(true)) logRaw("quality_shrink_cap live=512\r\n");
            if (gProbeOpen.load(std::memory_order_relaxed)) noteTexture(*out, reduced);
            return hr;
        }
        // Fall back to the game's own size if the smaller texture is refused.
    }
    const HRESULT hr = oCreateTexture2D(d, desc, init, out);
    if (SUCCEEDED(hr) && desc && out && *out && !tInside && fullSizeRead(*desc)) { const uint32_t one = 1; (*out)->SetPrivateData(kFullSizeRead, sizeof(one), &one); }
    if (SUCCEEDED(hr) && desc && out && *out && !tInside && gProbeOpen.load(std::memory_order_relaxed)) noteTexture(*out, *desc);
    return hr;
}
// Its shader views carry the mark too: one lookup per bound slot.
bool hasMark(ID3D11DeviceChild* o, const GUID& g) noexcept {
    uint32_t v = 0; UINT size = sizeof(v);
    return o && SUCCEEDED(o->GetPrivateData(g, &size, &v)) && size == sizeof(v);
}
HRESULT STDMETHODCALLTYPE hkCreateShaderResourceView(ID3D11Device* d, ID3D11Resource* r, const D3D11_SHADER_RESOURCE_VIEW_DESC* desc, ID3D11ShaderResourceView** out) {
    const HRESULT hr = oCreateShaderResourceView(d, r, desc, out);
    if (SUCCEEDED(hr) && out && *out && !tInside && gCfg.quality && hasMark(r, kFullSizeRead)) { const uint32_t one = 1; (*out)->SetPrivateData(kFullSizeRead, sizeof(one), &one); }
    return hr;
}
void logRaw(const char* text) noexcept;
HRESULT STDMETHODCALLTYPE hkCreateSamplerState(ID3D11Device* d, const D3D11_SAMPLER_DESC* desc, ID3D11SamplerState** out) {
    if (!desc || tInside) return oCreateSamplerState(d, desc, out);
    const bool bias = (gCfg.quality || gCfg.subres) && gCfg.mipBias && gCfg.scale > 0.f && gCfg.scale < 1.f &&
        (desc->Filter == D3D11_FILTER_ANISOTROPIC || desc->Filter == D3D11_FILTER_MINIMUM_ANISOTROPIC || desc->Filter == D3D11_FILTER_MAXIMUM_ANISOTROPIC);
    D3D11_SAMPLER_DESC sd = *desc;
    // Pass 250, ChatGPT's AF16 rule (af16_scope.hpp): only ordinary anisotropic
    // samplers with wrap/mirror U/V (material textures), 1..15x -> 16x; nothing
    // else of the descriptor changes. Applied when the game creates them.
    const bool af = gCfg.af16 && fc4direct::af16Descriptor(*desc, sd);
    if (!bias && !af) return oCreateSamplerState(d, desc, out);
    if (bias) sd.MipLODBias = (std::max)(-16.f, (std::min)(15.99f, sd.MipLODBias + std::log2(gCfg.scale)));
    const HRESULT hr = oCreateSamplerState(d, &sd, out);
    if (bias && gBiasedSamplers.fetch_add(1, std::memory_order_relaxed) < 3) {
        char line[128]; std::snprintf(line, sizeof(line), "quality_mip_bias game=%.2f applied=%.2f aniso=%u hr=0x%08lx\r\n",
            desc->MipLODBias, sd.MipLODBias, desc->MaxAnisotropy, (unsigned long)hr);
        logRaw(line);
    }
    if (af) {
        const unsigned n = gAf16Samplers.fetch_add(1, std::memory_order_relaxed) + 1;
        if (n <= 3 || (n & (n - 1)) == 0) {
            char line[128]; std::snprintf(line, sizeof(line), "af16_sampler n=%u game_aniso=%u hr=0x%08lx\r\n", n, desc->MaxAnisotropy, (unsigned long)hr);
            logRaw(line);
        }
    }
    return hr;
}
// ---- DLSS Quality: copies between a render-scale texture and a full-size
// one. The game copies its final image (and a few others) with
// CopyResource / CopySubresourceRegion; once one side is smaller the GPU
// drops the copy, and the screen stayed black (Quality trial 2, Pass 212).
// Such copies become a scaled draw; copies between two render-scale
// textures get their box and offsets scaled. Everything else is untouched.
bool sizesOf(ID3D11Resource* r, ComPtr<ID3D11Texture2D>& t, D3D11_TEXTURE2D_DESC& real, UINT& lw, UINT& lh, bool& marked) noexcept {
    if (!r) return false;
    D3D11_RESOURCE_DIMENSION dim{}; r->GetType(&dim);
    if (dim != D3D11_RESOURCE_DIMENSION_TEXTURE2D || FAILED(r->QueryInterface(IID_PPV_ARGS(t.GetAddressOf())))) return false;
    realDesc(t.Get(), &real);
    uint32_t logical = 0; UINT size = sizeof(logical);
    marked = SUCCEEDED(r->GetPrivateData(kRenderScaled, &size, &logical)) && size == sizeof(logical);
    lw = marked ? (logical & 0xffff) : real.Width; lh = marked ? (logical >> 16) : real.Height;
    return true;
}
// Format a texture is read or written through in the scaled copy; UNKNOWN
// when it cannot be (depth, integer, block-compressed).
DXGI_FORMAT blitFormat(const D3D11_TEXTURE2D_DESC& d) noexcept {
    if (d.BindFlags & D3D11_BIND_DEPTH_STENCIL) return DXGI_FORMAT_UNKNOWN;
    switch (d.Format) {
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_B8G8R8X8_TYPELESS: case DXGI_FORMAT_B8G8R8X8_UNORM: case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8X8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    case DXGI_FORMAT_R16G16B16A16_TYPELESS: case DXGI_FORMAT_R16G16B16A16_FLOAT: return DXGI_FORMAT_R16G16B16A16_FLOAT;
    case DXGI_FORMAT_R16G16B16A16_UNORM: return d.Format;
    case DXGI_FORMAT_R32G32B32A32_TYPELESS: case DXGI_FORMAT_R32G32B32A32_FLOAT: return DXGI_FORMAT_R32G32B32A32_FLOAT;
    case DXGI_FORMAT_R11G11B10_FLOAT: return d.Format;
    case DXGI_FORMAT_R16G16_TYPELESS: case DXGI_FORMAT_R16G16_FLOAT: return DXGI_FORMAT_R16G16_FLOAT;
    case DXGI_FORMAT_R16G16_UNORM: return d.Format;
    case DXGI_FORMAT_R32_TYPELESS: case DXGI_FORMAT_R32_FLOAT: return DXGI_FORMAT_R32_FLOAT;
    case DXGI_FORMAT_R16_FLOAT: case DXGI_FORMAT_R16_UNORM: return d.Format;
    case DXGI_FORMAT_R16_TYPELESS: return DXGI_FORMAT_R16_UNORM; // bit-exact with point sampling (small twins)
    case DXGI_FORMAT_R8_TYPELESS: case DXGI_FORMAT_R8_UNORM: return DXGI_FORMAT_R8_UNORM;
    case DXGI_FORMAT_R8G8_TYPELESS: case DXGI_FORMAT_R8G8_UNORM: return DXGI_FORMAT_R8G8_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}
constexpr char kBlitShader[] = R"(
Texture2D<float4> Src : register(t0);
SamplerState Linear : register(s0);
cbuffer Rect : register(b0) { float4 UvRect; }; // origin xy, size zw
void vs(uint id : SV_VertexID, out float4 pos : SV_Position, out float2 uv : TEXCOORD0) {
    float2 t = float2((id << 1) & 2, id & 2);
    pos = float4(t * float2(2, -2) + float2(-1, 1), 0, 1);
    uv = UvRect.xy + t * UvRect.zw;
}
float4 ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Target { return Src.SampleLevel(Linear, uv, 0); }
)";
HRESULT ensureBlit() noexcept {
    if (gR->blitVs && gR->blitPs && gR->blitSampler && gR->blitCb) return S_OK;
    if (gR->blitFailed) return E_FAIL;
    gR->blitFailed = true;
    ComPtr<ID3DBlob> vsb, psb;
    HRESULT hr = D3DCompile(kBlitShader, sizeof(kBlitShader) - 1, "fc4_direct_blit", nullptr, nullptr, "vs", "vs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, vsb.GetAddressOf(), nullptr);
    if (SUCCEEDED(hr)) hr = D3DCompile(kBlitShader, sizeof(kBlitShader) - 1, "fc4_direct_blit", nullptr, nullptr, "ps", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, psb.GetAddressOf(), nullptr);
    if (SUCCEEDED(hr)) hr = gR->device->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, gR->blitVs.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) hr = gR->device->CreatePixelShader(psb->GetBufferPointer(), psb->GetBufferSize(), nullptr, gR->blitPs.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) {
        D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX; sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        hr = gR->device->CreateSamplerState(&sd, gR->blitSampler.ReleaseAndGetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        hr = gR->device->CreateBuffer(&bd, nullptr, gR->blitCb.ReleaseAndGetAddressOf());
    }
    if (SUCCEEDED(hr)) gR->blitFailed = false;
    return hr;
}
// A private texture with the given size and format, reused while it matches.
HRESULT ensureTemp(ComPtr<ID3D11Texture2D>& t, UINT w, UINT h, DXGI_FORMAT f, UINT bind) noexcept {
    if (t) { D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d); if (d.Width == w && d.Height == h && d.Format == f && d.BindFlags == bind) return S_OK; }
    t.Reset();
    D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = f;
    d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = bind;
    return oCreateTexture2D(gR->device.Get(), &d, nullptr, t.GetAddressOf());
}
// Graphics bindings touched by the scaled copy, saved and restored by hand
// (never SwapDeviceContextState mid-frame, see ComputeScope).
class BlitScope {
public:
    explicit BlitScope(ID3D11DeviceContext* c) noexcept : c_(c) {
        c->IAGetInputLayout(il_.GetAddressOf()); c->IAGetPrimitiveTopology(&topo_);
        c->VSGetShader(vs_.GetAddressOf(), nullptr, nullptr); c->VSGetConstantBuffers(0, 1, vsCb_.GetAddressOf());
        c->HSGetShader(hs_.GetAddressOf(), nullptr, nullptr); c->DSGetShader(ds_.GetAddressOf(), nullptr, nullptr);
        c->GSGetShader(gs_.GetAddressOf(), nullptr, nullptr);
        c->PSGetShader(ps_.GetAddressOf(), nullptr, nullptr); c->PSGetShaderResources(0, 1, psSrv_.GetAddressOf());
        c->PSGetSamplers(0, 1, psSampler_.GetAddressOf());
        c->RSGetState(rs_.GetAddressOf()); vpCount_ = D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE; c->RSGetViewports(&vpCount_, vps_);
        c->OMGetBlendState(blend_.GetAddressOf(), blendFactor_, &sampleMask_); c->OMGetDepthStencilState(dss_.GetAddressOf(), &stencilRef_);
        c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, reinterpret_cast<ID3D11RenderTargetView**>(rtv_), dsv_.GetAddressOf());
    }
    ~BlitScope() {
        ID3D11ShaderResourceView* noSrv[1]{};
        c_->PSSetShaderResources(0, 1, noSrv);
        c_->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,
            reinterpret_cast<ID3D11RenderTargetView* const*>(rtv_), dsv_.Get(), D3D11_KEEP_UNORDERED_ACCESS_VIEWS, 0, nullptr, nullptr);
        c_->IASetInputLayout(il_.Get()); c_->IASetPrimitiveTopology(topo_);
        c_->VSSetShader(vs_.Get(), nullptr, 0); c_->VSSetConstantBuffers(0, 1, vsCb_.GetAddressOf());
        c_->HSSetShader(hs_.Get(), nullptr, 0); c_->DSSetShader(ds_.Get(), nullptr, 0); c_->GSSetShader(gs_.Get(), nullptr, 0);
        oPSSetShader(c_, ps_.Get(), nullptr, 0);
        c_->PSSetShaderResources(0, 1, psSrv_.GetAddressOf()); c_->PSSetSamplers(0, 1, psSampler_.GetAddressOf());
        c_->RSSetState(rs_.Get()); oRSSetViewports(c_, vpCount_, vpCount_ ? vps_ : nullptr);
        c_->OMSetBlendState(blend_.Get(), blendFactor_, sampleMask_); c_->OMSetDepthStencilState(dss_.Get(), stencilRef_);
        for (auto& r : rtv_) r.Reset();
    }
    BlitScope(const BlitScope&) = delete;
    BlitScope& operator=(const BlitScope&) = delete;
private:
    Inside inside_;
    ID3D11DeviceContext* c_;
    ComPtr<ID3D11InputLayout> il_; D3D11_PRIMITIVE_TOPOLOGY topo_{};
    ComPtr<ID3D11VertexShader> vs_; ComPtr<ID3D11Buffer> vsCb_;
    ComPtr<ID3D11HullShader> hs_; ComPtr<ID3D11DomainShader> ds_; ComPtr<ID3D11GeometryShader> gs_;
    ComPtr<ID3D11PixelShader> ps_; ComPtr<ID3D11ShaderResourceView> psSrv_; ComPtr<ID3D11SamplerState> psSampler_;
    ComPtr<ID3D11RasterizerState> rs_; D3D11_VIEWPORT vps_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{}; UINT vpCount_{};
    ComPtr<ID3D11BlendState> blend_; FLOAT blendFactor_[4]{}; UINT sampleMask_{};
    ComPtr<ID3D11DepthStencilState> dss_; UINT stencilRef_{};
    ComPtr<ID3D11RenderTargetView> rtv_[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT];
    ComPtr<ID3D11DepthStencilView> dsv_;
};
void noteCopy(const char* kind, const D3D11_TEXTURE2D_DESC& s, UINT slw, UINT slh, const D3D11_TEXTURE2D_DESC& d, UINT dlw, UINT dlh, bool region) noexcept {
    if (gR->copyLines >= 16) return;
    ++gR->copyLines;
    char line[224];
    std::snprintf(line, sizeof(line), "quality_copy kind=%s region=%d src=%ux%u(logical %ux%u) fmt=%d bind=0x%x dst=%ux%u(logical %ux%u) fmt=%d bind=0x%x\r\n",
        kind, region ? 1 : 0, s.Width, s.Height, slw, slh, int(s.Format), s.BindFlags, d.Width, d.Height, dlw, dlh, int(d.Format), d.BindFlags);
    logRaw(line);
}
// Copies src (box in logical texels, null = all) to dst at logical (x, y).
// Returns false when the copy is not the runtime's business: the caller then
// issues the game's own copy.
bool scaledCopy(ID3D11DeviceContext* c, ID3D11Resource* dst, UINT dsub, UINT x, UINT y, ID3D11Resource* src, UINT ssub, const D3D11_BOX* box, bool region) noexcept {
    if (!gCfg.quality || !dst || !src || dst == src) return false;
    ComPtr<ID3D11Texture2D> st, dt; D3D11_TEXTURE2D_DESC sd{}, dd{}; UINT slw = 0, slh = 0, dlw = 0, dlh = 0; bool sm = false, dm = false;
    if (!sizesOf(src, st, sd, slw, slh, sm) || !sizesOf(dst, dt, dd, dlw, dlh, dm) || (!sm && !dm)) return false;
    // Shrunk textures have a single subresource (shrinkable()).
    if (ssub || dsub || sd.ArraySize != 1 || dd.ArraySize != 1 || sd.MipLevels != 1 || dd.MipLevels != 1 || sd.SampleDesc.Count != 1 || dd.SampleDesc.Count != 1) {
        noteCopy("skipped_subresource", sd, slw, slh, dd, dlw, dlh, region); return false;
    }
    D3D11_BOX b{0, 0, 0, slw, slh, 1};
    if (box) b = *box;
    if (b.right <= b.left || b.bottom <= b.top || b.right > slw || b.bottom > slh) return false;
    const double sx = double(sd.Width) / slw, sy = double(sd.Height) / slh, dx = double(dd.Width) / dlw, dy = double(dd.Height) / dlh;
    auto rnd = [](double v) { return UINT(v + 0.5); };
    if (sd.Width == dd.Width && sd.Height == dd.Height && slw == dlw && slh == dlh && !box && !x && !y) return false; // same real size
    if (sm && dm && sx == dx && sy == dy) { // both at render scale: same copy, real coordinates
        D3D11_BOX r{rnd(b.left * sx), rnd(b.top * sy), 0, rnd(b.right * sx), rnd(b.bottom * sy), 1};
        r.right = std::min<UINT>(r.right, sd.Width); r.bottom = std::min<UINT>(r.bottom, sd.Height);
        Inside inside;
        oCopySubresourceRegion(c, dst, 0, rnd(x * dx), rnd(y * dy), 0, src, 0, &r);
        noteCopy("scaled_box", sd, slw, slh, dd, dlw, dlh, region);
        return true;
    }
    const DXGI_FORMAT sf = blitFormat(sd), df = blitFormat(dd);
    if (sf == DXGI_FORMAT_UNKNOWN || df == DXGI_FORMAT_UNKNOWN || FAILED(ensureBlit())) { noteCopy("skipped_format", sd, slw, slh, dd, dlw, dlh, region); return false; }
    Inside inside;
    // Source view: the texture itself when it can be sampled, else a copy.
    ID3D11Texture2D* readTex = st.Get();
    if (!(sd.BindFlags & D3D11_BIND_SHADER_RESOURCE)) {
        if (FAILED(ensureTemp(gR->blitSrcTmp, sd.Width, sd.Height, sf, D3D11_BIND_SHADER_RESOURCE))) return false;
        oCopyResource(c, gR->blitSrcTmp.Get(), src); readTex = gR->blitSrcTmp.Get();
    }
    // Target view: the texture itself when it is a render target, else a copy back.
    ID3D11Texture2D* writeTex = dt.Get();
    const bool viaTemp = !(dd.BindFlags & D3D11_BIND_RENDER_TARGET);
    if (viaTemp) {
        if (FAILED(ensureTemp(gR->blitDstTmp, dd.Width, dd.Height, df, D3D11_BIND_RENDER_TARGET))) return false;
        oCopyResource(c, gR->blitDstTmp.Get(), dst); writeTex = gR->blitDstTmp.Get(); // keep texels outside the region
    }
    ComPtr<ID3D11ShaderResourceView> srv; ComPtr<ID3D11RenderTargetView> rtv;
    D3D11_SHADER_RESOURCE_VIEW_DESC svd{}; svd.Format = sf; svd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; svd.Texture2D.MipLevels = 1;
    D3D11_RENDER_TARGET_VIEW_DESC rvd{}; rvd.Format = df; rvd.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
    if (FAILED(gR->device->CreateShaderResourceView(readTex, &svd, srv.GetAddressOf())) ||
        FAILED(gR->device->CreateRenderTargetView(writeTex, &rvd, rtv.GetAddressOf()))) { noteCopy("skipped_view", sd, slw, slh, dd, dlw, dlh, region); return false; }
    const float rect[4]{float(b.left) / slw, float(b.top) / slh, float(b.right - b.left) / slw, float(b.bottom - b.top) / slh};
    {
        BlitScope scope(c);
        c->UpdateSubresource(gR->blitCb.Get(), 0, nullptr, rect, 0, 0);
        ID3D11RenderTargetView* rtvs[]{rtv.Get()};
        c->OMSetRenderTargets(1, rtvs, nullptr);
        c->OMSetBlendState(nullptr, nullptr, 0xffffffff); c->OMSetDepthStencilState(nullptr, 0);
        c->RSSetState(nullptr);
        D3D11_VIEWPORT vp{float(x * dx), float(y * dy), float((b.right - b.left) * dx), float((b.bottom - b.top) * dy), 0.f, 1.f};
        oRSSetViewports(c, 1, &vp);
        c->IASetInputLayout(nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(gR->blitVs.Get(), nullptr, 0); c->VSSetConstantBuffers(0, 1, gR->blitCb.GetAddressOf());
        c->HSSetShader(nullptr, nullptr, 0); c->DSSetShader(nullptr, nullptr, 0); c->GSSetShader(nullptr, nullptr, 0);
        oPSSetShader(c, gR->blitPs.Get(), nullptr, 0);
        ID3D11ShaderResourceView* srvs[]{srv.Get()};
        c->PSSetShaderResources(0, 1, srvs); c->PSSetSamplers(0, 1, (gR->blitPoint && gR->pointSampler ? gR->pointSampler : gR->blitSampler).GetAddressOf());
        oDraw(c, 3, 0);
    }
    if (viaTemp) oCopyResource(c, dst, gR->blitDstTmp.Get());
    noteCopy(viaTemp ? "blit_via_copy" : "blit", sd, slw, slh, dd, dlw, dlh, region);
    return true;
}
ID3D11Resource* twinResource(ID3D11DeviceContext* c, ID3D11Resource* r, bool write) noexcept;
void warpTailWrite(ID3D11DeviceContext* c,ID3D11Resource* res) noexcept {
    if(onRender(c)&&(gCfg.latewarpCapture||gHdrCapture)){
        gR->warpHistoricalJoin.noteWrite(res);
        if(gCfg.latewarpCapture){gR->warpCapture.noteWrite(res);gR->warpCamera.noteOpaqueWrite(c,res);}
    }
}
void warpTailOpaque(ID3D11DeviceContext* c) noexcept {
    if(onRender(c)&&(gCfg.latewarpCapture||gHdrCapture)){
        gR->warpHistoricalJoin.clear();if(gCfg.latewarpCapture)gR->warpCapture.noteOpaque();
    }
}
void STDMETHODCALLTYPE hkCopySubresourceRegion(ID3D11DeviceContext* c, ID3D11Resource* dst, UINT ds, UINT x, UINT y, UINT z, ID3D11Resource* src, UINT ss, const D3D11_BOX* box) {
    warpTailWrite(c,dst);
    CpuHook cpu(cpuCopy);
    if (gCfg.quality && gR && gR->fullPhase && onRender(c)) {
        ID3D11Resource* s2 = twinResource(c, src, false); ID3D11Resource* d2 = twinResource(c, dst, true);
        oCopySubresourceRegion(c, d2, ds, x, y, z, s2, ss, box);
    } else if (!(gCfg.quality && !z && (!box || (box->front == 0 && box->back == 1)) && onRender(c) && scaledCopy(c, dst, ds, x, y, src, ss, box, true)))
        oCopySubresourceRegion(c, dst, ds, x, y, z, src, ss, box);
    if (gCfg.quality && onRender(c)) { markSmallDirty(dst); ++gR->scaledGen; sourceDepthWritten(dst); }
    if (onRender(c) && texProbing()) { noteResource(dst, TexEvent::copyIn); noteResource(src, TexEvent::copyOut); }
}
void STDMETHODCALLTYPE hkCopyResource(ID3D11DeviceContext* c, ID3D11Resource* dst, ID3D11Resource* src) {
    warpTailWrite(c,dst);
    CpuHook cpu(cpuCopy);
    if (gCfg.quality && gR && gR->fullPhase && onRender(c)) {
        ID3D11Resource* s2 = twinResource(c, src, false); ID3D11Resource* d2 = twinResource(c, dst, true);
        oCopyResource(c, d2, s2);
    } else if (!(gCfg.quality && onRender(c) && scaledCopy(c, dst, 0, 0, 0, src, 0, nullptr, false)))
        oCopyResource(c, dst, src);
    if (gCfg.quality && onRender(c)) { markSmallDirty(dst); ++gR->scaledGen; sourceDepthWritten(dst); }
    if (onRender(c) && texProbing()) { noteResource(dst, TexEvent::copyIn); noteResource(src, TexEvent::copyOut); }
}
// Pass 237: clears change textures without binding them. A cleared
// render-scale texture invalidates the twins filled from it (scaledGen), a
// cleared full-size one its render-scale copy, the scene depth its stand-in.
using PFN_ClearRenderTargetView = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11RenderTargetView*, const FLOAT[4]);
using PFN_ClearDepthStencilView = void(STDMETHODCALLTYPE*)(ID3D11DeviceContext*, ID3D11DepthStencilView*, UINT, FLOAT, UINT8);
PFN_ClearRenderTargetView oClearRenderTargetView{};
PFN_ClearDepthStencilView oClearDepthStencilView{};
void clearedView(ID3D11View* v) noexcept {
    if (!v || gR->fullPhase) return;
    ComPtr<ID3D11Resource> r; v->GetResource(r.GetAddressOf());
    if (!r) return;
    if (hasMark(r.Get(), kRenderScaled)) ++gR->scaledGen;
    markSmallDirty(r.Get());
    sourceDepthWritten(r.Get());
}
void STDMETHODCALLTYPE hkClearRenderTargetView(ID3D11DeviceContext* c, ID3D11RenderTargetView* v, const FLOAT color[4]) {
    if(onRender(c)&&(gCfg.latewarpCapture||gHdrCapture)&&v){ComPtr<ID3D11Resource> res;v->GetResource(res.GetAddressOf());gR->warpHistoricalJoin.noteWrite(res.Get());if(gCfg.latewarpCapture)gR->warpCapture.noteWrite(res.Get());}
    CpuHook cpu(cpuCopy);
    { CpuOrig o; oClearRenderTargetView(c, v, color); }
    if (gCfg.quality && onRender(c)) clearedView(v);
}
void STDMETHODCALLTYPE hkClearDepthStencilView(ID3D11DeviceContext* c, ID3D11DepthStencilView* v, UINT flags, FLOAT depth, UINT8 stencil) {
    CpuHook cpu(cpuCopy);
    { CpuOrig o; oClearDepthStencilView(c, v, flags, depth, stencil); }
    if (gCfg.quality && onRender(c)) clearedView(v);
}
void STDMETHODCALLTYPE hkResolveSubresource(ID3D11DeviceContext* c, ID3D11Resource* dst, UINT ds, ID3D11Resource* src, UINT ss, DXGI_FORMAT f) {
    warpTailWrite(c,dst);
    oResolveSubresource(c, dst, ds, src, ss, f);
    if (onRender(c) && texProbing()) { noteResource(dst, TexEvent::copyIn); noteResource(src, TexEvent::copyOut); }
}
ID3D11ShaderResourceView* twinSrvForCompute(ID3D11DeviceContext* c, ID3D11ShaderResourceView* v) noexcept;
// DLSS Quality: a compute pass reads render-scale textures through full-size
// twins, refreshed for this dispatch, so its pixel coordinates and size
// constants (all full size) match what it reads.
bool bisectSkip(const void* shader, bool compute) noexcept;
void logWarpWriterChain(std::uint64_t frame,const char* phase,const WarpWriterChain& chain) noexcept {
    char line[240];std::snprintf(line,sizeof(line),"latewarp_camera_stack frame=%llu phase=%s anchored=%d frames=%u candidate_only\r\n",
        static_cast<unsigned long long>(frame),phase,chain.anchored?1:0,chain.count);logRaw(line);
    for(unsigned i=0;i<chain.count;++i){
        const auto& s=chain.frames[i];
        std::snprintf(line,sizeof(line),"latewarp_camera_stack_site frame=%llu phase=%s index=%u module=%s return_rva=%u begin_rva=%u end_rva=%u candidate_only\r\n",
            static_cast<unsigned long long>(frame),phase,i,s.module,s.rva,s.beginRva,s.endRva);logRaw(line);
    }
}
void observeWarpConsumer(ID3D11DeviceContext* c,bool compute,const void* caller) noexcept {
    if(!gCfg.latewarpCapture||!onRender(c))return;
    LatewarpCameraCapture::ConsumerRefusal refusal{};
    if(gR->warpCamera.noteBoundConsumer(c,compute,&refusal)&&gR->warpConsumerRefusalLogs<8){
        ++gR->warpConsumerRefusalLogs;
        const auto site=fc4native::startupCaller(caller);
        char line[320];std::snprintf(line,sizeof(line),
            "latewarp_camera_consumer_refused frame=%llu stage=%u slot=%u draw_ordinal=%u module=%s return_rva=%u begin_rva=%u end_rva=%u possible_nonlate_constant_buffer_use\r\n",
            static_cast<unsigned long long>(refusal.frame),refusal.stage,refusal.slot,unsigned(gR->frameDraws),
            site.module,site.rva,site.beginRva,site.endRva);logRaw(line);
        logWarpWriterChain(refusal.frame,"refused_render",refusal.writer.renderChain);
        logWarpWriterChain(refusal.frame,"refused_late",refusal.writer.lateChain);
        if(!compute){
            ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
            unsigned char digest[32]{};UINT size=sizeof(digest);
            if(ps&&SUCCEEDED(ps->GetPrivateData(kWarpTailShaderTag,&size,digest))&&size==sizeof(digest)){
                char sha[65]{};constexpr char hex[]="0123456789abcdef";
                for(unsigned i=0;i<32;++i){sha[2*i]=hex[digest[i]>>4];sha[2*i+1]=hex[digest[i]&15];}
                std::snprintf(line,sizeof(line),"latewarp_camera_refused_pixel_shader frame=%llu sha256=%s candidate_only\r\n",
                    static_cast<unsigned long long>(refusal.frame),sha);logRaw(line);
            }
        }
    }
}
void STDMETHODCALLTYPE hkDispatch(ID3D11DeviceContext* c, UINT x, UINT y, UINT z) {
    if(x&&y&&z){warpTailOpaque(c);observeWarpConsumer(c,true,FC4_CALLER());}
    if (!(gCfg.quality && onRender(c))) { oDispatch(c, x, y, z); return; }
    CpuHook cpu(cpuDispatch);
    if (gDiagKeys && !gR->fullPhase && gR->sceneStarted) {
        ComPtr<ID3D11ComputeShader> cs; c->CSGetShader(cs.GetAddressOf(), nullptr, nullptr);
        if (cs && bisectSkip(cs.Get(), true)) return;
    }
    ID3D11ShaderResourceView* views[16]{}; ID3D11ShaderResourceView* swapped[16]{}; UINT mask = 0;
    c->CSGetShaderResources(0, 16, views);
    for (UINT i = 0; i < 16; ++i) {
        if (!views[i]) continue;
        if (gDiag == 2 && !gR->fullPhase) continue;
        if (ID3D11ShaderResourceView* t = twinSrvForCompute(c, views[i])) { swapped[i] = t; mask |= 1u << i; }
    }
    if (mask) {
        Inside inside;
        for (UINT i = 0; i < 16; ++i) if (mask & (1u << i)) c->CSSetShaderResources(i, 1, &swapped[i]);
        static bool told = false;
        if (!told) { told = true; char line[96]; std::snprintf(line, sizeof(line), "quality_compute_twins groups=%ux%ux%u views=0x%x\r\n", x, y, z, mask); logRaw(line); }
    }
    { SegScope seg(segCompute, !gR->segLock); CpuOrig o; oDispatch(c, x, y, z); }
    if (!gR->smallTwins.empty()) {
        ID3D11UnorderedAccessView* uav[8]{};
        c->CSGetUnorderedAccessViews(0, 8, uav);
        for (auto* u : uav) if (u) { markSmallDirtyView(u); u->Release(); }
    }
    if (mask) { Inside inside; for (UINT i = 0; i < 16; ++i) if (mask & (1u << i)) c->CSSetShaderResources(i, 1, &views[i]); }
    for (auto* v : views) if (v) v->Release();
}
void STDMETHODCALLTYPE hkCSSetUnorderedAccessViews(ID3D11DeviceContext* c, UINT start, UINT n, ID3D11UnorderedAccessView* const* uav, const UINT* counts) {
    oCSSetUnorderedAccessViews(c, start, n, uav, counts);
    if (onRender(c) && texProbing() && uav) for (UINT i = 0; i < n && i < D3D11_1_UAV_SLOT_COUNT; ++i) noteUse(uav[i], TexEvent::write);
}

// ---- DLSS Quality: a render-scale depth bound with a full-size target.
// D3D11 refuses render targets and depth of different sizes: the whole
// binding is dropped and every following draw goes nowhere. The game draws
// its final image and interface into the swapchain with the scene depth
// bound (main depth written after the anchor in every frame, Pass 209
// probe), so the screen stayed black (Quality trials 2 and 3, Pass 213).
// Such a depth is replaced by a full-size copy, refreshed from the scene
// depth (scaled, SV_Depth) whenever the scene depth was bound since.
constexpr char kDepthShader[] = R"(
Texture2D<float> Src : register(t0);
SamplerState Point : register(s0);
cbuffer Rect : register(b0) { float4 UvRect; };
float ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) : SV_Depth { return Src.SampleLevel(Point, uv, 0); }
)";
// Pass 231: the stencil of a render-scale depth, copied bit by bit into its
// full-size stand-in or twin (stencil write mask = one bit, reference 0xFF,
// pixels whose source bit is clear discarded). The fill used to clear it to
// 0: passes testing the stencil (deferred light and shadow masks) drawn with
// a stand-in or reading a twin saw no stencil at all.
constexpr char kStencilShader[] = R"(
Texture2D<uint2> Sten : register(t0);
void ps(float4 pos : SV_Position, float2 uv : TEXCOORD0) {
    uint w, h; Sten.GetDimensions(w, h);
    uint2 p = min(uint2(uv * float2(w, h)), uint2(w - 1, h - 1));
    if ((Sten.Load(int3(p, 0)).g & (1u << BIT)) == 0) discard;
}
)";
DXGI_FORMAT stencilSrvFormat(DXGI_FORMAT depthSrv) noexcept {
    if (depthSrv == DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS) return DXGI_FORMAT_X32_TYPELESS_G8X24_UINT;
    if (depthSrv == DXGI_FORMAT_R24_UNORM_X8_TYPELESS) return DXGI_FORMAT_X24_TYPELESS_G8_UINT;
    return DXGI_FORMAT_UNKNOWN;
}
bool ensureStencilCopy() noexcept {
    if (gR->stencilTried) return gR->stencilOk;
    gR->stencilTried = true;
    for (int b = 0; b < 8; ++b) {
        char bit[4]; std::snprintf(bit, sizeof(bit), "%d", b);
        const D3D_SHADER_MACRO macros[]{{"BIT", bit}, {nullptr, nullptr}};
        ComPtr<ID3DBlob> code;
        if (FAILED(D3DCompile(kStencilShader, sizeof(kStencilShader) - 1, "fc4_direct_stencil", macros, nullptr, "ps", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, code.GetAddressOf(), nullptr)) ||
            FAILED(gR->device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, gR->stencilPs[b].GetAddressOf()))) return false;
        D3D11_DEPTH_STENCIL_DESC d{}; d.DepthEnable = FALSE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO; d.DepthFunc = D3D11_COMPARISON_ALWAYS;
        d.StencilEnable = TRUE; d.StencilReadMask = 0xff; d.StencilWriteMask = UINT8(1u << b);
        d.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_REPLACE, D3D11_COMPARISON_ALWAYS};
        d.BackFace = d.FrontFace;
        if (FAILED(gR->device->CreateDepthStencilState(&d, gR->stencilBit[b].GetAddressOf()))) return false;
    }
    gR->stencilOk = true;
    return true;
}
struct DepthFormats { DXGI_FORMAT tex, dsv, srv; };
bool depthFormats(DXGI_FORMAT viewFormat, DepthFormats& f) noexcept {
    switch (viewFormat) {
    case DXGI_FORMAT_D32_FLOAT_S8X24_UINT: f = {DXGI_FORMAT_R32G8X24_TYPELESS, viewFormat, DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS}; return true;
    case DXGI_FORMAT_D24_UNORM_S8_UINT: f = {DXGI_FORMAT_R24G8_TYPELESS, viewFormat, DXGI_FORMAT_R24_UNORM_X8_TYPELESS}; return true;
    case DXGI_FORMAT_D32_FLOAT: f = {DXGI_FORMAT_R32_TYPELESS, viewFormat, DXGI_FORMAT_R32_FLOAT}; return true;
    case DXGI_FORMAT_D16_UNORM: f = {DXGI_FORMAT_R16_TYPELESS, viewFormat, DXGI_FORMAT_R16_UNORM}; return true;
    default: return false;
    }
}
HRESULT ensureDepthBlit() noexcept {
    if (gR->depthPs && gR->depthWriteAll && gR->pointSampler) return S_OK;
    HRESULT hr = ensureBlit(); // vertex shader and constant buffer
    if (FAILED(hr)) return hr;
    ComPtr<ID3DBlob> b;
    hr = D3DCompile(kDepthShader, sizeof(kDepthShader) - 1, "fc4_direct_depth", nullptr, nullptr, "ps", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, b.GetAddressOf(), nullptr);
    if (SUCCEEDED(hr)) hr = gR->device->CreatePixelShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, gR->depthPs.ReleaseAndGetAddressOf());
    if (SUCCEEDED(hr)) {
        D3D11_DEPTH_STENCIL_DESC d{}; d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL; d.DepthFunc = D3D11_COMPARISON_ALWAYS;
        hr = gR->device->CreateDepthStencilState(&d, gR->depthWriteAll.ReleaseAndGetAddressOf());
    }
    if (SUCCEEDED(hr)) {
        D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX; sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        hr = gR->device->CreateSamplerState(&sd, gR->pointSampler.ReleaseAndGetAddressOf());
    }
    if (FAILED(hr)) { gR->depthPs.Reset(); gR->depthWriteAll.Reset(); gR->pointSampler.Reset(); }
    return hr;
}
// Fills a full-size depth view from a render-scale depth (scaled, SV_Depth).
// Pass 237: its stencil is copied later, only if something observes it
// (flushStencil), into `res` (the texture behind dst).
void dropStencil(ID3D11Resource* res) noexcept {
    auto& v = gR->stencilPending;
    for (size_t i = 0; i < v.size(); ++i) if (v[i].res == res) { v.erase(v.begin() + ptrdiff_t(i)); ++gR->stencilSkipped; return; }
}
// The stand-in's source depth changed outside a binding (copy, clear).
void sourceDepthWritten(ID3D11Resource* r) noexcept {
    if (!r || r != gR->fullDepthSource) return;
    gR->fullDepthDirty = true;
    if (gR->fullDepth) dropStencil(gR->fullDepth.Get());
}
bool upscaleDepth(ID3D11DeviceContext* c, ID3D11Resource* src, DXGI_FORMAT srvFormat, ID3D11DepthStencilView* dst, UINT w, UINT h) noexcept {
    if (FAILED(ensureDepthBlit())) return false;
    SegScope seg(segDepth);
    ComPtr<ID3D11ShaderResourceView> srv;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; sd.Format = srvFormat; sd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels = 1;
    if (FAILED(gR->device->CreateShaderResourceView(src, &sd, srv.GetAddressOf()))) return false;
    const float rect[4]{0.f, 0.f, 1.f, 1.f};
    {
        BlitScope scope(c);
        c->ClearDepthStencilView(dst, D3D11_CLEAR_DEPTH | D3D11_CLEAR_STENCIL, 1.f, 0);
        c->UpdateSubresource(gR->blitCb.Get(), 0, nullptr, rect, 0, 0);
        c->OMSetRenderTargets(0, nullptr, dst);
        c->OMSetBlendState(nullptr, nullptr, 0xffffffff); c->OMSetDepthStencilState(gR->depthWriteAll.Get(), 0);
        c->RSSetState(nullptr);
        D3D11_VIEWPORT vp{0.f, 0.f, float(w), float(h), 0.f, 1.f};
        oRSSetViewports(c, 1, &vp);
        c->IASetInputLayout(nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(gR->blitVs.Get(), nullptr, 0); c->VSSetConstantBuffers(0, 1, gR->blitCb.GetAddressOf());
        c->HSSetShader(nullptr, nullptr, 0); c->DSSetShader(nullptr, nullptr, 0); c->GSSetShader(nullptr, nullptr, 0);
        oPSSetShader(c, gR->depthPs.Get(), nullptr, 0);
        ID3D11ShaderResourceView* srvs[]{srv.Get()};
        c->PSSetShaderResources(0, 1, srvs); c->PSSetSamplers(0, 1, gR->pointSampler.GetAddressOf());
        oDraw(c, 3, 0);
    }
    ComPtr<ID3D11Resource> res; dst->GetResource(res.GetAddressOf());
    dropStencil(res.Get());
    if (stencilSrvFormat(srvFormat) != DXGI_FORMAT_UNKNOWN) {
        Render::StencilPending p{}; p.res = res.Get(); p.dsv = dst; p.src = src; p.srv = srvFormat; p.w = w; p.h = h;
        try { gR->stencilPending.push_back(std::move(p)); } catch (...) {}
        if (gR->stencilPending.size() > 64) { gR->stencilPending.erase(gR->stencilPending.begin()); ++gR->stencilSkipped; }
    }
    return true;
}
// The stencil of a render-scale depth, copied bit by bit into the stand-in or
// twin `res` (Pass 231), now that something reads or tests it.
void flushStencil(ID3D11DeviceContext* c, ID3D11Resource* res) noexcept {
    auto& v = gR->stencilPending;
    size_t i = 0;
    while (i < v.size() && v[i].res != res) ++i;
    if (i == v.size()) return;
    Render::StencilPending p = std::move(v[i]); v.erase(v.begin() + ptrdiff_t(i));
    Inside inside;
    SegScope seg(segStencil);
    D3D11_SHADER_RESOURCE_VIEW_DESC ssd{}; ssd.Format = stencilSrvFormat(p.srv); ssd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; ssd.Texture2D.MipLevels = 1;
    ComPtr<ID3D11ShaderResourceView> ssrv;
    const bool ok = SUCCEEDED(ensureDepthBlit()) && ensureStencilCopy() && SUCCEEDED(gR->device->CreateShaderResourceView(p.src.Get(), &ssd, ssrv.GetAddressOf()));
    if (ok) {
        const float rect[4]{0.f, 0.f, 1.f, 1.f};
        BlitScope scope(c);
        c->UpdateSubresource(gR->blitCb.Get(), 0, nullptr, rect, 0, 0);
        c->OMSetRenderTargets(0, nullptr, p.dsv.Get());
        c->OMSetBlendState(nullptr, nullptr, 0xffffffff);
        c->RSSetState(nullptr);
        D3D11_VIEWPORT vp{0.f, 0.f, float(p.w), float(p.h), 0.f, 1.f};
        oRSSetViewports(c, 1, &vp);
        c->IASetInputLayout(nullptr); c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(gR->blitVs.Get(), nullptr, 0); c->VSSetConstantBuffers(0, 1, gR->blitCb.GetAddressOf());
        c->HSSetShader(nullptr, nullptr, 0); c->DSSetShader(nullptr, nullptr, 0); c->GSSetShader(nullptr, nullptr, 0);
        ID3D11ShaderResourceView* s1[]{ssrv.Get()};
        c->PSSetShaderResources(0, 1, s1);
        for (int b = 0; b < 8; ++b) { c->OMSetDepthStencilState(gR->stencilBit[b].Get(), 0xff); oPSSetShader(c, gR->stencilPs[b].Get(), nullptr, 0); oDraw(c, 3, 0); }
        ++gR->stencilCopies;
    }
    if (gR->stencilLines < 4) {
        ++gR->stencilLines;
        char line[112]; std::snprintf(line, sizeof(line), "quality_stencil_copy size=%ux%u fmt=%d ok=%d lazy=1\r\n", p.w, p.h, int(ssd.Format), ok ? 1 : 0);
        logRaw(line);
    }
}
bool stencilFormatView(DXGI_FORMAT f) noexcept {
    return f == DXGI_FORMAT_X32_TYPELESS_G8X24_UINT || f == DXGI_FORMAT_X24_TYPELESS_G8_UINT;
}
// Before a draw: the bound depth's pending stencil is copied if the draw
// tests or writes the stencil.
void stencilForDraw() noexcept {
    ComPtr<ID3D11DepthStencilView> dsv; gR->ctx->OMGetRenderTargets(0, nullptr, dsv.GetAddressOf());
    if (!dsv) return;
    ComPtr<ID3D11Resource> res; dsv->GetResource(res.GetAddressOf());
    bool pending = false;
    for (const auto& p : gR->stencilPending) if (p.res == res.Get()) { pending = true; break; }
    if (!pending) return;
    ComPtr<ID3D11DepthStencilState> state; UINT ref = 0;
    gR->ctx->OMGetDepthStencilState(state.GetAddressOf(), &ref);
    if (!state) return; // default state: stencil off
    D3D11_DEPTH_STENCIL_DESC d{}; state->GetDesc(&d);
    if (d.StencilEnable) flushStencil(gR->ctx.Get(), res.Get());
}
bool realSizeOf(ID3D11View* v, ComPtr<ID3D11Resource>& r, UINT& w, UINT& h, bool& marked) noexcept {
    if (!v) return false;
    v->GetResource(r.ReleaseAndGetAddressOf());
    ComPtr<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC d{}; UINT lw = 0, lh = 0;
    if (!sizesOf(r.Get(), t, d, lw, lh, marked)) return false;
    w = d.Width; h = d.Height;
    return true;
}
// The depth view to bind with these render targets: the game's own, or a
// full-size stand-in when the game's depth is at render scale and the
// targets are not. nullptr when no stand-in can be made.
ID3D11DepthStencilView* depthFor(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept {
    if (!dsv) return dsv;
    ComPtr<ID3D11Resource> dr; UINT dw = 0, dh = 0; bool dm = false;
    if (!realSizeOf(dsv, dr, dw, dh, dm) || !dm) return dsv;
    ID3D11RenderTargetView* first = nullptr;
    for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT && !first; ++i) first = rtv[i];
    ComPtr<ID3D11Resource> rr; UINT rw = 0, rh = 0; bool rm = false;
    if (!first || !realSizeOf(first, rr, rw, rh, rm) || (rw == dw && rh == dh)) { // the scene depth itself
        gR->fullDepthDirty = true;
        if (gR->fullDepth) dropStencil(gR->fullDepth.Get()); // refilled, with its stencil, before its next use
        return dsv;
    }
    D3D11_DEPTH_STENCIL_VIEW_DESC vd{}; dsv->GetDesc(&vd);
    DepthFormats f{};
    const bool usable = vd.ViewDimension == D3D11_DSV_DIMENSION_TEXTURE2D && !vd.Texture2D.MipSlice && depthFormats(vd.Format, f) && SUCCEEDED(ensureDepthBlit());
    if (gR->bindLines < 8) {
        ++gR->bindLines;
        char line[160]; std::snprintf(line, sizeof(line), "quality_depth_standin target=%ux%u depth=%ux%u dsv_fmt=%d usable=%d\r\n", rw, rh, dw, dh, int(vd.Format), usable ? 1 : 0);
        logRaw(line);
    }
    if (!usable) return nullptr; // draw without depth rather than not at all
    Inside inside;
    if (gR->fullDepthSource != dr.Get() || !gR->fullDepth || gR->fullDsvFormat != f.dsv) {
        D3D11_TEXTURE2D_DESC td{}; td.Width = rw; td.Height = rh; td.MipLevels = td.ArraySize = 1; td.Format = f.tex;
        td.SampleDesc.Count = 1; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_DEPTH_STENCIL;
        if (gR->fullDepth) dropStencil(gR->fullDepth.Get());
        gR->fullDepth.Reset(); gR->fullDsv.Reset(); gR->fullDepthSource = nullptr;
        D3D11_DEPTH_STENCIL_VIEW_DESC nd{}; nd.Format = f.dsv; nd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (FAILED(oCreateTexture2D(gR->device.Get(), &td, nullptr, gR->fullDepth.GetAddressOf())) ||
            FAILED(gR->device->CreateDepthStencilView(gR->fullDepth.Get(), &nd, gR->fullDsv.GetAddressOf()))) { gR->fullDepth.Reset(); gR->fullDsv.Reset(); return nullptr; }
        gR->fullDepthSource = dr.Get(); gR->fullDsvFormat = f.dsv; gR->fullDepthDirty = true;
    }
    D3D11_TEXTURE2D_DESC fd{}; realDesc(gR->fullDepth.Get(), &fd);
    if (fd.Width != rw || fd.Height != rh) { gR->fullDepthSource = nullptr; return nullptr; } // target size changed: rebuilt next time
    if (gR->fullDepthDirty) {
        if (!upscaleDepth(c, dr.Get(), f.srv, gR->fullDsv.Get(), rw, rh)) return nullptr;
        gR->fullDepthDirty = false; gR->fullDepthTouched = false;
    }
    gR->standInBound = true;
    return gR->fullDsv.Get();
}
// ---- DLSS Quality, after the anchor: full-size twins.
// Trial on a475a9d: the scene filled only the top-left 2/3 of the screen and
// the sky the rest. The final passes read the scene and its depth by pixel
// position (Load at SV_Position): on a render-scale texture they see the
// whole image in 2/3 of the screen, and "far" depth beyond it (Pass 214).
// From the anchor to Present, every render-scale texture the game binds
// (target, depth, pixel-shader view, copy) is replaced by a full-size twin.
// A twin is filled from its texture (scaled) when first used in a frame; the
// published scene's twin receives the DLSS output itself. Twins written
// after the anchor are scaled back into their texture at Present, for the
// next frame's readers.
bool depthFromTexture(DXGI_FORMAT tex, DepthFormats& f) noexcept {
    switch (tex) {
    case DXGI_FORMAT_R32G8X24_TYPELESS: return depthFormats(DXGI_FORMAT_D32_FLOAT_S8X24_UINT, f);
    case DXGI_FORMAT_R24G8_TYPELESS: return depthFormats(DXGI_FORMAT_D24_UNORM_S8_UINT, f);
    case DXGI_FORMAT_R32_TYPELESS: return depthFormats(DXGI_FORMAT_D32_FLOAT, f);
    case DXGI_FORMAT_R16_TYPELESS: return depthFormats(DXGI_FORMAT_D16_UNORM, f);
    default: return false;
    }
}
void forgetTwins() noexcept {
    gR->stencilPending.clear(); gR->fullDepthDirty = true;
    gR->viewTwins.clear(); gR->twins.clear(); gR->fullPhase = false;
    gR->smallViews.clear(); gR->smallTwins.clear();
}
Render::Twin* twinOf(ID3D11Resource* r) noexcept {
    if (!r) return nullptr;
    auto it = gR->twins.find(r);
    if (it != gR->twins.end()) return &it->second;
    ComPtr<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC d{}; UINT lw = 0, lh = 0; bool marked = false;
    if (!sizesOf(r, t, d, lw, lh, marked) || !marked) return nullptr;
    if (gR->twins.size() >= 96) forgetTwins(); // the game rebuilt its targets: start over
    Render::Twin tw{};
    D3D11_TEXTURE2D_DESC td = d; td.Width = lw; td.Height = lh;
    td.BindFlags = d.BindFlags & (D3D11_BIND_RENDER_TARGET | D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE);
    tw.depth = (d.BindFlags & D3D11_BIND_DEPTH_STENCIL) != 0;
    HRESULT hr = oCreateTexture2D(gR->device.Get(), &td, nullptr, tw.tex.GetAddressOf());
    if (SUCCEEDED(hr) && tw.depth) {
        DepthFormats f{};
        hr = depthFromTexture(d.Format, f) ? S_OK : E_INVALIDARG;
        D3D11_DEPTH_STENCIL_VIEW_DESC nd{}; nd.Format = f.dsv; nd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
        if (SUCCEEDED(hr)) hr = gR->device->CreateDepthStencilView(tw.tex.Get(), &nd, tw.fillDsv.GetAddressOf());
    }
    if (gR->twinLines < 48) {
        ++gR->twinLines;
        char line[160]; std::snprintf(line, sizeof(line), "quality_twin real=%ux%u full=%ux%u fmt=%d bind=0x%x hr=0x%08lx\r\n", d.Width, d.Height, lw, lh, int(d.Format), d.BindFlags, static_cast<unsigned long>(hr));
        logRaw(line);
    }
    if (FAILED(hr)) return nullptr;
    tw.game = r;
    return &(gR->twins[r] = std::move(tw));
}
// Pass 291: the full-size stand-in of the scene depth (depthFor) already holds
// this depth scaled up when nothing wrote the depth since: copy it into the
// twin instead of drawing the 4K SV_Depth pass again. A stencil still waiting
// in the stand-in (lazy copy, Pass 237) is queued for the twin as well.
unsigned gDepthReuse = 0, gDepthReuseLines = 0;
bool reuseStandIn(ID3D11DeviceContext* c, Render::Twin& t, const D3D11_TEXTURE2D_DESC& d) noexcept {
    if (gR->fullDepthDirty || gR->fullDepthTouched || !gR->fullDepth || gR->fullDepthSource != t.game.Get()) return false;
    D3D11_TEXTURE2D_DESC fd{}; realDesc(gR->fullDepth.Get(), &fd);
    if (fd.Format != d.Format || fd.Width != d.Width || fd.Height != d.Height || fd.SampleDesc.Count != d.SampleDesc.Count ||
        fd.MipLevels != d.MipLevels || fd.ArraySize != d.ArraySize) return false;
    Render::StencilPending carried{};
    bool pending = false;
    for (const auto& p : gR->stencilPending)
        if (p.res == gR->fullDepth.Get()) { carried = p; pending = true; break; }
    {
        Inside inside;
        SegScope seg(segDepth);
        oCopyResource(c, t.tex.Get(), gR->fullDepth.Get()); // unhooked: our own copy
    }
    dropStencil(t.tex.Get());
    if (pending) {
        carried.res = t.tex.Get(); carried.dsv = t.fillDsv;
        try { gR->stencilPending.push_back(std::move(carried)); } catch (...) {}
    }
    ++gDepthReuse;
    if (gDepthReuseLines < 4) {
        ++gDepthReuseLines;
        char line[96]; std::snprintf(line, sizeof(line), "quality_depth_reuse %ux%u stencil_pending=%d n=%u\r\n", d.Width, d.Height, int(pending), gDepthReuse); logRaw(line);
    }
    return true;
}
// First use in this frame: scale the render-scale content up into the twin.
void fillTwin(ID3D11DeviceContext* c, Render::Twin& t, bool force = false) noexcept {
    if (t.frame == gR->frameNo && !force) return;
    t.frame = gR->frameNo; t.written = false;
    ++(force ? gR->fillsCompute : gR->fillsPost);
    SegScope seg(gR->fullPhase ? segFillPost : segFillFull);
    if (t.depth) {
        D3D11_TEXTURE2D_DESC d{}; realDesc(t.tex.Get(), &d); DepthFormats f{};
        if (reuseStandIn(c, t, d)) return;
        if (depthFromTexture(d.Format, f)) upscaleDepth(c, t.game.Get(), f.srv, t.fillDsv.Get(), d.Width, d.Height);
    } else {
        scaledCopy(c, t.tex.Get(), 0, 0, 0, t.game.Get(), 0, nullptr, false);
    }
}
// The twin view standing for a game view of a render-scale texture, or
// nullptr when the view is not one (left as it is).
template <class View, class Desc, class Create>
View* twinView(ID3D11DeviceContext* c, View* v, bool write, Create create) noexcept {
    if (!v) return nullptr;
    ComPtr<ID3D11Resource> r; v->GetResource(r.GetAddressOf());
    Render::Twin* t = twinOf(r.Get());
    if (!t) return nullptr;
    fillTwin(c, *t);
    if (write) t->written = true;
    if (t->depth && !gR->stencilPending.empty()) {
        if constexpr (std::is_same<View, ID3D11ShaderResourceView>::value) {
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; v->GetDesc(&sd);
            if (stencilFormatView(sd.Format)) flushStencil(c, t->tex.Get());
        }
    }
    auto it = gR->viewTwins.find(v);
    if (it != gR->viewTwins.end() && it->second.res.Get() == r.Get()) return static_cast<View*>(it->second.twin.Get());
    if (gR->viewTwins.size() >= 512) gR->viewTwins.clear();
    Desc d{}; v->GetDesc(&d);
    ComPtr<View> out;
    if (FAILED(create(t->tex.Get(), &d, out.GetAddressOf()))) return nullptr;
    Render::ViewTwin vt{}; vt.game = v; vt.res = r; vt.twin = out;
    gR->viewTwins[v] = std::move(vt);
    return out.Get();
}
ID3D11ShaderResourceView* twinSrv(ID3D11DeviceContext* c, ID3D11ShaderResourceView* v) noexcept;
ID3D11ShaderResourceView* twinSrvForCompute(ID3D11DeviceContext* c, ID3D11ShaderResourceView* v) noexcept {
    Inside inside;
    ComPtr<ID3D11Resource> r; v->GetResource(r.GetAddressOf());
    Render::Twin* t = gR->fullPhase ? nullptr : twinOf(r.Get());
    // Before the anchor the texture keeps changing: refresh unless no
    // render-scale texture was written since the last refresh in this frame.
    if (t && !(t->preFrame == gR->frameNo && t->preGen == gR->scaledGen)) {
        ensureDepthBlit(); gR->blitPoint = true; // nearest texel: these readers load exact texels (data, not colour)
        fillTwin(c, *t, true); gR->blitPoint = false;
        t->preFrame = gR->frameNo; t->preGen = gR->scaledGen;
    }
    // Pass 237: filled above or still current (no render-scale texture
    // written since): twinSrv must not fill it again. It used to, with a
    // bilinear 4K fill (and for depth eight stencil passes) for every
    // further reader of the same texture in the frame.
    if (t) t->frame = gR->frameNo;
    ID3D11ShaderResourceView* out = twinSrv(c, v);
    if (t) t->frame = ~0ull; // filled for this compute pass only: refilled when next used
    return out;
}
ID3D11ShaderResourceView* twinSrv(ID3D11DeviceContext* c, ID3D11ShaderResourceView* v) noexcept {
    return twinView<ID3D11ShaderResourceView, D3D11_SHADER_RESOURCE_VIEW_DESC>(c, v, false,
        [](ID3D11Resource* r, const D3D11_SHADER_RESOURCE_VIEW_DESC* d, ID3D11ShaderResourceView** o) { return gR->device->CreateShaderResourceView(r, d, o); });
}
ID3D11RenderTargetView* twinRtv(ID3D11DeviceContext* c, ID3D11RenderTargetView* v) noexcept {
    return twinView<ID3D11RenderTargetView, D3D11_RENDER_TARGET_VIEW_DESC>(c, v, true,
        [](ID3D11Resource* r, const D3D11_RENDER_TARGET_VIEW_DESC* d, ID3D11RenderTargetView** o) { return gR->device->CreateRenderTargetView(r, d, o); });
}
ID3D11DepthStencilView* twinDsv(ID3D11DeviceContext* c, ID3D11DepthStencilView* v) noexcept {
    return twinView<ID3D11DepthStencilView, D3D11_DEPTH_STENCIL_VIEW_DESC>(c, v, true,
        [](ID3D11Resource* r, const D3D11_DEPTH_STENCIL_VIEW_DESC* d, ID3D11DepthStencilView** o) { return gR->device->CreateDepthStencilView(r, d, o); });
}
// Maps the targets to their twins; returns whether any was replaced.
bool mapTargets(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv,
    ID3D11RenderTargetView** outRtv, ID3D11DepthStencilView** outDsv) noexcept {
    Inside inside;
    bool any = false;
    for (UINT i = 0; i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) {
        outRtv[i] = rtv ? rtv[i] : nullptr;
        if (auto* t = twinRtv(c, outRtv[i])) { outRtv[i] = t; any = true; }
    }
    *outDsv = dsv;
    if (auto* t = twinDsv(c, dsv)) { *outDsv = t; any = true; }
    return any;
}
ID3D11Resource* twinResource(ID3D11DeviceContext* c, ID3D11Resource* r, bool write) noexcept {
    Inside inside;
    Render::Twin* t = twinOf(r);
    if (!t) return r;
    fillTwin(c, *t);
    if (write) t->written = true;
    if (t->depth) flushStencil(c, t->tex.Get()); // a copy carries the stencil
    return t->tex.Get();
}
void updateTargetScale(UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept;
// Called once the DLSS output is published: the scene texture's twin holds
// it, and the targets bound for the anchor draw move to their twins.
void beginFullPhase(ID3D11DeviceContext* c, ID3D11Resource* scene) noexcept {
    gR->fullPhase = true;
    {
        Inside inside;
        if (Render::Twin* t = twinOf(scene)) {
            oCopyResource(c, t->tex.Get(), gR->output.Get());
            t->frame = gR->frameNo; t->written = false; // a copy of DLSS, nothing to write back
        }
    }
    ID3D11RenderTargetView* rtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{}; ComPtr<ID3D11DepthStencilView> dsv;
    c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv.GetAddressOf());
    ID3D11RenderTargetView* mapped[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{}; ID3D11DepthStencilView* mappedDsv = nullptr;
    if (mapTargets(c, D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, rtv, dsv.Get(), mapped, &mappedDsv)) {
        Inside inside;
        c->OMSetRenderTargetsAndUnorderedAccessViews(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, mapped, mappedDsv, D3D11_KEEP_UNORDERED_ACCESS_VIEWS, 0, nullptr, nullptr);
    }
    updateTargetScale(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT, mapped, mappedDsv);
    for (auto* v : rtv) if (v) v->Release();
}
// At Present: twins written after the anchor are scaled back.
void endFullPhase(ID3D11DeviceContext* c) noexcept {
    if (!gR->fullPhase) return;
    gR->fullPhase = false;
    Inside inside;
    SegScope seg(segWriteback);
    for (auto& kv : gR->twins) {
        auto& t = kv.second;
        if (t.frame != gR->frameNo || !t.written) continue;
        t.written = false;
        if (!t.depth) scaledCopy(c, t.game.Get(), 0, 0, 0, t.tex.Get(), 0, nullptr, false);
    }
}
void subresTargets(UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept; // Pass 271
void subresDraw() noexcept;
void STDMETHODCALLTYPE hkOMSetRenderTargets(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) {
    CpuHook cpu(cpuBind);
    if (gR && onRender(c)) gR->standInBound = false; // depthFor sets it again (Pass 291)
    if (gCfg.subres && onRender(c)) subresTargets(n, rtv, dsv);
    if (gCfg.quality && gR && gR->fullPhase && onRender(c) && n <= D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT) {
        ID3D11RenderTargetView* m[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{}; ID3D11DepthStencilView* md = nullptr;
        mapTargets(c, n, rtv, dsv, m, &md);
        { CpuOrig o; oOMSetRenderTargets(c, n, m, md); } updateTargetScale(n, m, md); updateMainBound(dsv); segTarget(); return;
    }
    if (gCfg.quality && onRender(c)) {
        ID3D11DepthStencilView* bound = depthFor(c, n, rtv, dsv);
        { CpuOrig o; oOMSetRenderTargets(c, n, rtv, bound); }
        updateTargetScale(n, rtv, dsv); updateMainBound(dsv); noteTargets(n, rtv, dsv);
        for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) markSmallDirtyView(rtv[i]);
        segTarget();
        return;
    }
    oOMSetRenderTargets(c, n, rtv, dsv);
    if (onRender(c)) { updateTargetScale(n, rtv, dsv); updateMainBound(dsv); noteTargets(n, rtv, dsv); segTarget(); }
}
void STDMETHODCALLTYPE hkOMSetRenderTargetsAndUAVs(ID3D11DeviceContext* c, UINT n, ID3D11RenderTargetView* const* rtv,
    ID3D11DepthStencilView* dsv, UINT slot, UINT uavs, ID3D11UnorderedAccessView* const* uav, const UINT* counts) {
    CpuHook cpu(cpuBind);
    ID3D11DepthStencilView* bound = dsv;
    ID3D11RenderTargetView* m[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ID3D11RenderTargetView* const* targets = rtv;
    if (gCfg.subres && n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL && onRender(c)) subresTargets(n, rtv, dsv);
    if (gCfg.quality && n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL && onRender(c)) {
        gR->standInBound = false; // depthFor sets it again (Pass 291)
        if (gR->fullPhase && n <= D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT) { mapTargets(c, n, rtv, dsv, m, &bound); targets = m; }
        else bound = depthFor(c, n, rtv, dsv);
    }
    { CpuOrig o; oOMSetRenderTargetsAndUAVs(c, n, targets, bound, slot, uavs, uav, counts); }
    if (onRender(c) && n != D3D11_KEEP_RENDER_TARGETS_AND_DEPTH_STENCIL) {
        updateTargetScale(n, targets, bound); updateMainBound(dsv); noteTargets(n, rtv, dsv);
        if (gCfg.quality) {
            for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) markSmallDirtyView(rtv[i]);
            if (uav && uavs != D3D11_KEEP_UNORDERED_ACCESS_VIEWS) for (UINT i = 0; i < uavs && i < D3D11_1_UAV_SLOT_COUNT; ++i) markSmallDirtyView(uav[i]);
        }
        if (texProbing() && uav && uavs != D3D11_KEEP_UNORDERED_ACCESS_VIEWS)
            for (UINT i = 0; i < uavs && i < D3D11_1_UAV_SLOT_COUNT; ++i) noteUse(uav[i], TexEvent::write);
        segTarget();
    }
}
// ---- Pass 255/256: ground/road virtual texture bias, on every context.
// FC4 draws the terrain on deferred contexts from its worker threads (256
// trial: 13 terrain shaders created, none drawn on the immediate context), so
// the shader bound last is kept per thread (one context per thread at a time)
// and the buffers found at a terrain shader's _VTextureMipBias slot go into a
// lock-free table: buffer -> bit 63 valid, bit 62 mixed (seen with two
// offsets, never changed), width << 16, offset. The bias is added each time
// any context fills such a buffer (Map WRITE_DISCARD/Unmap or a full
// UpdateSubresource); a game value outside +-8 is left alone.
ID3D11Buffer* constantBuffer(ID3D11Resource* r, UINT* width) noexcept;
thread_local ID3D11DeviceContext* tVtCtx = nullptr;
thread_local uint64_t tVt = 0;
constexpr unsigned kVtBufTable = 4096;
VtEntry gVtBufTable[kVtBufTable];
std::atomic<unsigned> gVtBuffers{0}, gVtLines{0}, gVtContexts{0};
std::atomic<uint64_t> gVtDrawsImmediate{0}, gVtDrawsDeferred{0}, gVtPatches{0};
std::atomic<bool> gVtFull{false};
constexpr uint64_t kVtValid = 1ull << 63, kVtMixed = 1ull << 62;
VtEntry* vtBufSlot(const void* key, bool insert) noexcept {
    const unsigned h = vtHash(key);
    for (unsigned i = 0; i < 64; ++i) {
        VtEntry& e = gVtBufTable[(h + i) & (kVtBufTable - 1)];
        const void* cur = e.key.load(std::memory_order_acquire);
        if (cur == key) return &e;
        if (!cur) {
            if (!insert) return nullptr;
            if (e.key.compare_exchange_strong(cur, key)) return &e;
            if (cur == key) return &e;
        }
    }
    return nullptr;
}
void vtLog(const char* text) noexcept { if (gVtLines.fetch_add(1, std::memory_order_relaxed) < 16) logRaw(text); }
void vtDraw(ID3D11DeviceContext* c) noexcept {
    const uint64_t info = tVt;
    const UINT slot = UINT(info >> 16) & 0xffff, offset = UINT(info) & 0xffff;
    const bool immediate = gR && c == gR->ctx.Get();
    (immediate ? gVtDrawsImmediate : gVtDrawsDeferred).fetch_add(1, std::memory_order_relaxed);
    thread_local ID3D11DeviceContext* told = nullptr;
    if (!immediate && told != c) {
        told = c;
        if (gVtContexts.fetch_add(1, std::memory_order_relaxed) < 4) { char line[96]; std::snprintf(line, sizeof(line), "vt_context deferred tid=%lu\r\n", GetCurrentThreadId()); vtLog(line); }
    }
    if (gVtFull.load(std::memory_order_relaxed) || slot >= D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT) return;
    ID3D11Buffer* b = nullptr; c->PSGetConstantBuffers(slot, 1, &b);
    if (!b) return;
    UINT w = 0;
    if (constantBuffer(b, &w) && w >= offset + 4 && w < 65536) {
        const uint64_t want = kVtValid | (info & (kVtKindDof | kVtKindFov | kVtKindVignette | kVtLaneMask)) | (uint64_t(w) << 16) | offset;
        VtEntry* e = vtBufSlot(b, false);
        if (!e) {
            e = vtBufSlot(b, true);
            if (!e) { if (!gVtFull.exchange(true)) vtLog("vt_bias buffers_full\r\n"); }
            else {
                uint64_t none = 0;
                if (e->info.compare_exchange_strong(none, want)) {
                    const unsigned n = gVtBuffers.fetch_add(1, std::memory_order_relaxed) + 1;
                    if (n <= 4 || (n & (n - 1)) == 0) { char line[128]; std::snprintf(line, sizeof(line), "vt_buffer n=%u width=%u off=%u immediate=%d\r\n", n, w, offset, immediate ? 1 : 0); vtLog(line); }
                }
            }
        }
        if (e) {
            const uint64_t cur = e->info.load(std::memory_order_acquire);
            if (cur && cur != want && !(cur & kVtMixed)) {
                e->info.fetch_or(kVtMixed);
                char line[96]; std::snprintf(line, sizeof(line), "vt_buffer_mixed off=%u/%u\r\n", UINT(cur) & 0xffff, offset); vtLog(line);
            }
        }
    }
    b->Release();
}
// Offset of the bias in this buffer, or -1: unknown, mixed, bias off, or another buffer at a reused address.
int vtOffset(ID3D11Resource* r, uint64_t* kind = nullptr) noexcept {
    const bool bias = gVtBias.load(std::memory_order_relaxed) != 0.f, dof = gDofOff.load(std::memory_order_relaxed);
    const bool fov = gFovTracking.load(std::memory_order_relaxed), vignette = gVignetteOff.load(std::memory_order_relaxed);
    if (!gVtBuffers.load(std::memory_order_relaxed) || (!bias && !dof && !fov && !vignette)) return -1;
    VtEntry* e = vtBufSlot(r, false);
    if (!e) return -1;
    const uint64_t info = e->info.load(std::memory_order_acquire);
    if (!(info & kVtValid) || (info & kVtMixed)) return -1;
    if ((info & kVtKindVignette) ? !vignette : (info & kVtKindDof) ? !dof : (info & kVtKindFov) ? !fov : !bias) return -1;
    if (kind) *kind = info & (kVtKindDof | kVtKindFov | kVtKindVignette | kVtLaneMask);
    UINT w = 0;
    if (!constantBuffer(r, &w) || w != (UINT(info >> 16) & 0xffff)) { e->info.fetch_or(kVtMixed); return -1; }
    return int(info & 0xffff);
}
void vtPatch(void* data, UINT offset, UINT width, uint64_t kind = 0) noexcept {
    auto* at = static_cast<unsigned char*>(data) + offset;
    if (kind & kVtKindFov) { // Pass 262: read only
        if (offset + 16 > width) return;
        float fov; std::memcpy(&fov, at + 12, 4);
        if (fov > 5.f && fov < 175.f) {
            gCameraFovDeg.store(fov, std::memory_order_relaxed);
            if (gFovReads.fetch_add(1, std::memory_order_relaxed) < 2) { char line[96]; std::snprintf(line, sizeof(line), "fov_read deg=%.2f\r\n", double(fov)); vtLog(line); }
        }
        return;
    }
    if (kind & kVtKindVignette) { // Pass 272: _VignetteNoiseParams.x -> 0 (no vignetting); y, z, w kept
        if (offset + 16 > width) return;
        float g[4]{}; std::memcpy(g, at, 16);
        if (!(g[0] >= 0.f && g[0] < 64.f)) return; // not an exponent (NaN fails too)
        if (gVignettePatches.fetch_add(1, std::memory_order_relaxed) < 4) {
            char line[160]; std::snprintf(line, sizeof(line), "vignette_patch game=%.3f,%.3f,%.3f,%.3f\r\n", double(g[0]), double(g[1]), double(g[2]), double(g[3])); vtLog(line);
        }
        const float zero = 0.f; std::memcpy(at, &zero, 4);
        return;
    }
    if (kind & kVtKindDof) { // Pass 262: _BlurScale -> 0 (no blur); only plain finite game values
        const UINT bytes = 4 * (UINT(kind >> kVtLaneShift) & 7);
        if (bytes < 4 || bytes > 16 || offset + bytes > width) return;
        float g[4]{}; std::memcpy(g, at, bytes);
        for (UINT i = 0; i < bytes / 4; ++i) if (!(std::fabs(g[i]) < 1.0e4f)) return;
        if (gDofPatches.fetch_add(1, std::memory_order_relaxed) < 4) {
            char line[160]; std::snprintf(line, sizeof(line), "dof_patch game=%.3f,%.3f,%.3f,%.3f bytes=%u\r\n", double(g[0]), double(g[1]), double(g[2]), double(g[3]), bytes); vtLog(line);
        }
        std::memset(at, 0, bytes);
        return;
    }
    float game; std::memcpy(&game, at, 4);
    if (!(std::fabs(game) <= 8.f)) return; // not a mip bias (NaN fails too)
    const float v = game + gVtBias.load(std::memory_order_relaxed);
    if (gVtPatches.fetch_add(1, std::memory_order_relaxed) < 4) { // the whole float4 once, to see what the game keeps next to the bias
        float w[4]{}; std::memcpy(w, at, offset + 16 <= width ? 16 : 4);
        char line[160]; std::snprintf(line, sizeof(line), "vt_bias_patch game=%.3f new=%.3f next=%.3f,%.3f,%.3f\r\n", double(game), double(v), double(w[1]), double(w[2]), double(w[3])); vtLog(line);
    }
    std::memcpy(at, &v, 4);
}
// Maps in flight on this thread (a deferred context and the immediate one never share a thread here).
struct VtMapped { ID3D11Resource* r; void* data; UINT offset, width; uint64_t kind; };
thread_local VtMapped tVtMapped[8]{};
thread_local unsigned tVtMappedCount = 0;
void vtAfterMap(ID3D11Resource* r, UINT sub, D3D11_MAP type, const D3D11_MAPPED_SUBRESOURCE* m, HRESULT hr) noexcept {
    if (FAILED(hr) || !m || !m->pData || type != D3D11_MAP_WRITE_DISCARD || sub || tInside || tVtMappedCount >= 8) return;
    uint64_t kind = 0;
    const int off = vtOffset(r, &kind);
    UINT w = 0;
    if (off >= 0 && constantBuffer(r, &w)) tVtMapped[tVtMappedCount++] = VtMapped{r, m->pData, UINT(off), w, kind}; // what the game writes: the driver's mapping or the Pass 238 copy
}
void vtBeforeUnmap(ID3D11Resource* r, UINT sub) noexcept {
    for (unsigned i = 0; i < tVtMappedCount; ++i) {
        if (tVtMapped[i].r != r) continue;
        if (!sub) vtPatch(tVtMapped[i].data, tVtMapped[i].offset, tVtMapped[i].width, tVtMapped[i].kind);
        tVtMapped[i] = tVtMapped[--tVtMappedCount];
        break;
    }
}
const void* vtUpdateData(ID3D11Resource* r, UINT sub, const D3D11_BOX* box, const void* data) noexcept {
    if (box || sub || !data || tInside) return data;
    uint64_t kind = 0;
    const int off = vtOffset(r, &kind);
    UINT w = 0;
    if (off < 0 || !constantBuffer(r, &w)) return data;
    thread_local std::vector<unsigned char> scratch;
    try {
        scratch.assign(static_cast<const unsigned char*>(data), static_cast<const unsigned char*>(data) + w);
        vtPatch(scratch.data(), UINT(off), w, kind);
        return scratch.data();
    } catch (...) { return data; }
}
// Pass 256: deferred contexts, when their methods are not the immediate
// context's (then they are hooked here on the first CreateDeferredContext).
using PFN_CreateDeferredContext = HRESULT(STDMETHODCALLTYPE*)(ID3D11Device*, UINT, ID3D11DeviceContext**);
PFN_CreateDeferredContext oCreateDeferredContext{};
PFN_PSSetShader oDPSSetShader{}; PFN_Draw oDDraw{}; PFN_DrawIndexed oDDrawIndexed{}; PFN_DrawInstanced oDDrawInstanced{};
PFN_DrawIndexedInstanced oDDrawIndexedInstanced{}; PFN_Map oDMap{}; PFN_Unmap oDUnmap{}; PFN_UpdateSubresource oDUpdateSubresource{}; PFN_ClearState oDClearState{};
void* gImmediateVt[111]{}; // the immediate context's methods, from install()
std::atomic<bool> gDeferredChecked{false};
void STDMETHODCALLTYPE hkDPSSetShader(ID3D11DeviceContext* c, ID3D11PixelShader* ps, ID3D11ClassInstance* const* ci, UINT n) {
    oDPSSetShader(c, ps, ci, n);
    if (ps) { const Role r = roleOf(ps); if (r != roleNone) gDefRole[r].fetch_add(1, std::memory_order_relaxed); }
    if (gVtShaders.load(std::memory_order_relaxed)) { tVtCtx = c; tVt = vtLookup(ps); }
}
void STDMETHODCALLTYPE hkDDraw(ID3D11DeviceContext* c, UINT a, UINT b) { if (tVt && tVtCtx == c) vtDraw(c); oDDraw(c, a, b); }
void STDMETHODCALLTYPE hkDDrawIndexed(ID3D11DeviceContext* c, UINT a, UINT b, INT v) { if (tVt && tVtCtx == c) vtDraw(c); oDDrawIndexed(c, a, b, v); }
void STDMETHODCALLTYPE hkDDrawInstanced(ID3D11DeviceContext* c, UINT a, UINT b, UINT d, UINT e) { if (tVt && tVtCtx == c) vtDraw(c); oDDrawInstanced(c, a, b, d, e); }
void STDMETHODCALLTYPE hkDDrawIndexedInstanced(ID3D11DeviceContext* c, UINT a, UINT b, UINT d, INT v, UINT e) { if (tVt && tVtCtx == c) vtDraw(c); oDDrawIndexedInstanced(c, a, b, d, v, e); }
HRESULT STDMETHODCALLTYPE hkDMap(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE* m) {
    const HRESULT hr = oDMap(c, r, sub, type, flags, m); vtAfterMap(r, sub, type, m, hr); return hr;
}
void STDMETHODCALLTYPE hkDUnmap(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub) { vtBeforeUnmap(r, sub); oDUnmap(c, r, sub); }
void STDMETHODCALLTYPE hkDUpdateSubresource(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub, const D3D11_BOX* box, const void* data, UINT pitch, UINT depth) {
    oDUpdateSubresource(c, r, sub, box, vtUpdateData(r, sub, box, data), pitch, depth);
}
void STDMETHODCALLTYPE hkDClearState(ID3D11DeviceContext* c) { oDClearState(c); if (c == tVtCtx) tVt = 0; }
void hookDeferred(ID3D11DeviceContext* ctx) noexcept {
    if (gDeferredChecked.exchange(true)) return;
    void** v = *reinterpret_cast<void***>(ctx);
    const int idx[] = {9, 12, 13, 20, 21, 14, 15, 48, 110};
    unsigned same = 0;
    for (int i : idx) same += v[i] == gImmediateVt[i] ? 1u : 0u;
    char line[96]; std::snprintf(line, sizeof(line), "vt_deferred_context same_methods=%u/9\r\n", same); vtLog(line);
    if (same == 9) return; // already hooked through the immediate context
    struct H { int i; void* detour; void** original; };
    const H hooks[]{
        {9, reinterpret_cast<void*>(&hkDPSSetShader), reinterpret_cast<void**>(&oDPSSetShader)},
        {12, reinterpret_cast<void*>(&hkDDrawIndexed), reinterpret_cast<void**>(&oDDrawIndexed)},
        {13, reinterpret_cast<void*>(&hkDDraw), reinterpret_cast<void**>(&oDDraw)},
        {20, reinterpret_cast<void*>(&hkDDrawIndexedInstanced), reinterpret_cast<void**>(&oDDrawIndexedInstanced)},
        {21, reinterpret_cast<void*>(&hkDDrawInstanced), reinterpret_cast<void**>(&oDDrawInstanced)},
        {14, reinterpret_cast<void*>(&hkDMap), reinterpret_cast<void**>(&oDMap)},
        {15, reinterpret_cast<void*>(&hkDUnmap), reinterpret_cast<void**>(&oDUnmap)},
        {48, reinterpret_cast<void*>(&hkDUpdateSubresource), reinterpret_cast<void**>(&oDUpdateSubresource)},
        {110, reinterpret_cast<void*>(&hkDClearState), reinterpret_cast<void**>(&oDClearState)},
    };
    unsigned hooked = 0;
    for (const auto& h : hooks) {
        if (v[h.i] == gImmediateVt[h.i]) continue; // shared method: the immediate hook sees it
        if (MH_CreateHook(v[h.i], h.detour, h.original) == MH_OK && MH_EnableHook(v[h.i]) == MH_OK) ++hooked;
    }
    std::snprintf(line, sizeof(line), "vt_deferred_hooks hooked=%u\r\n", hooked); vtLog(line);
}
HRESULT STDMETHODCALLTYPE hkCreateDeferredContext(ID3D11Device* d, UINT flags, ID3D11DeviceContext** out) {
    const HRESULT hr = oCreateDeferredContext(d, flags, out);
    if (SUCCEEDED(hr) && out && *out && !gDead.load()) hookDeferred(*out);
    return hr;
}
// The context's state is back to its defaults: forget what was tracked.
void forgetBoundState(ID3D11DeviceContext* c) noexcept {
    if (c == tVtCtx) tVt = 0;
    if (gR && c == gR->ctx.Get()) std::memset(gBoundCb, 0, sizeof(gBoundCb)); // Pass 239: every slot unbound
    if (!onRender(c)) return;
    gR->vpValid = gR->mainBound = gR->vpJittered = false; gR->vpCount = 0; gR->currentPS = nullptr; gR->currentRole = roleNone;
    gR->targetScaled = gR->vpScaledSubmitted = gR->scissorValid = gR->scissorScaledSubmitted = false; gR->targetW = gR->targetH = 0;
    gR->fullSizeSlots = 0;
}
void STDMETHODCALLTYPE hkClearState(ID3D11DeviceContext* c) {
    oClearState(c);
    forgetBoundState(c);
}
// Pass 261: work recorded on deferred contexts reaches the GPU here. Counted
// for the miss diagnosis; without RestoreContextState the immediate context
// is left in its default state (D3D11 spec), as after ClearState.
PFN_ExecuteCommandList oExecuteCommandList{};
void STDMETHODCALLTYPE hkExecuteCommandList(ID3D11DeviceContext* c, ID3D11CommandList* list, BOOL restore) {
    if(list&&c==gWarpQueryContext.Get()&&!gDead.load(std::memory_order_relaxed))gWarpQueries.opaqueExecution();
    warpTailOpaque(c);
    if(gCfg.latewarpCapture&&onRender(c)&&list)gR->warpCamera.noteCommandList(c);
    oExecuteCommandList(c, list, restore);
    if (!gR || c != gR->ctx.Get()) return;
    gCmdLists.fetch_add(1, std::memory_order_relaxed);
    gR->fullDepthTouched = true; // Pass 291: recorded work may write the source depth, no stand-in reuse
    if (!restore) forgetBoundState(c);
}
void STDMETHODCALLTYPE hkPSSetShader(ID3D11DeviceContext* c, ID3D11PixelShader* ps, ID3D11ClassInstance* const* ci, UINT n) {
    CpuHook cpu(cpuBind);
    { CpuOrig o; oPSSetShader(c, ps, ci, n); }
    if (gVtShaders.load(std::memory_order_relaxed)) { tVtCtx = c; tVt = vtLookup(ps); }
    // Pass 238: no more locked lookup of the Pass 222 flag here (its routing
    // was removed by Pass 224; nothing read it).
    if (onRender(c)) {
        gR->currentPS = ps; gR->currentRole = roleOf(ps);
        if (gR->currentRole == roleMotion) gR->roleMotionBound = true; else if (gR->currentRole != roleNone) gR->roleAnchorBound = true;
    }
}

// ---------------------------------------------------------------- private GPU work
constexpr char kPrepareShader[] = R"(
Texture2D<float> Depth : register(t0);
cbuffer Params : register(b0) { float2 Jitter; uint2 Extent; };
// Engine motion-pass constants. The first 16 words are the native
// current-clip -> previous-clip matrix, stored column by column.
cbuffer Engine : register(b1) { float4 EngineWords[4]; };
RWTexture2D<float2> Motion : register(u0);
RWTexture2D<float> DepthOut : register(u1);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= Extent)) return;
    float z = Depth.Load(int3(id.xy, 0));
    bool valid = !(isnan(z) || isinf(z));
    DepthOut[id.xy] = valid ? saturate(z) : 0;
    float4x4 M = transpose(float4x4(EngineWords[0], EngineWords[1], EngineWords[2], EngineWords[3]));
    // Unjittered position of the surface rasterized at this pixel.
    float2 uv = (float2(id.xy) + 0.5 - Jitter) / float2(Extent);
    float4 prev = mul(float4(2 * uv.x - 1, 1 - 2 * uv.y, z, 1), M);
    float2 motion = 0;
    if (valid && !any(isnan(prev) || isinf(prev)) && prev.w > 1e-8) {
        float2 ndc = prev.xy / prev.w;
        motion = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) - uv;
        if (any(isnan(motion) || isinf(motion)) || any(abs(motion) > 4.0)) motion = 0;
    }
    Motion[id.xy] = motion;
}
)";

// Pass 259: our own post pass on the DLSS/DLAA output, before the game's
// tone mapping and post effects (the HUD is drawn later, never touched).
// Works on a compressed copy of the HDR scene (x / (1 + x)) so highlights
// get no halo. Sharpening: the centre is pushed away from its 4 neighbours,
// less where the local contrast is already high, and kept inside the
// neighbours' min/max. Vibrance: saturation raised most on dull colours.
// Pass 272: then our grade, on the linear scene before the game's tone
// mapping: exposure (x 2^EV), contrast around mid grey (0.18) in log space on
// the luminance (hues kept), saturation around the luminance. Pass 284: the
// contrast gain fades back to 1x between luminance 1 and 4, and saturation /
// vibrance never lift a channel above the pixel's brightest one (highlights).
// Pass 283: first, "sparks": where the DLSS input (render size) holds a small
// isolated highlight (brighter than 1.0 and than 3x its 4 neighbours) that the
// output lost, the output goes back toward the input's colour (HDR scene only).
constexpr char kPostShader[] = R"(
Texture2D<float4> Src : register(t0);
Texture2D<float4> Input : register(t1);
RWTexture2D<float4> Dst : register(u0);
cbuffer Post : register(b0) { float Sharpen, Vibrance; uint W, H; float Contrast, Saturation, Gain, Ldr; float Sparks; uint InW, InH, Pad; };
float3 squash(float3 x) { x = max(x, 0); return Ldr != 0 ? saturate(x) : x / (1 + x); }
float3 expand(float3 r) { if (Ldr != 0) return saturate(r); r = min(r, 0.9995); return r / (1 - r); }
float luma(float3 x) { return dot(x, float3(0.2126, 0.7152, 0.0722)); }
float3 sparks(int2 p, float3 o) {
    int2 q = min(int2((float2(p) + 0.5) * float2(InW, InH) / float2(W, H)), int2(InW - 1, InH - 1));
    float3 a = max(Input[q].rgb, 0);
    float la = luma(a);
    if (!(la > 1.0) || isinf(la)) return o;
    int2 mi = int2(InW - 1, InH - 1);
    float ln = 0.25 * (luma(max(Input[clamp(q + int2(1, 0), 0, mi)].rgb, 0)) + luma(max(Input[clamp(q - int2(1, 0), 0, mi)].rgb, 0)) +
                       luma(max(Input[clamp(q + int2(0, 1), 0, mi)].rgb, 0)) + luma(max(Input[clamp(q - int2(0, 1), 0, mi)].rgb, 0)));
    if (la < 3.0 * ln + 0.25 || luma(o) >= la) return o;
    return lerp(o, max(o, a), Sparks);
}
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= W || id.y >= H) return;
    int2 p = int2(id.xy), m = int2(W - 1, H - 1);
    float4 c4 = Src[p];
    if (Sparks > 0 && Ldr == 0) c4.rgb = sparks(p, max(c4.rgb, 0));
    float3 c = squash(c4.rgb);
    if (Sharpen > 0) {
        float3 n = squash(Src[clamp(p + int2(0, -1), 0, m)].rgb), s = squash(Src[clamp(p + int2(0, 1), 0, m)].rgb);
        float3 w = squash(Src[clamp(p + int2(-1, 0), 0, m)].rgb), e = squash(Src[clamp(p + int2(1, 0), 0, m)].rgb);
        float3 lo = min(c, min(min(n, s), min(w, e))), hi = max(c, max(max(n, s), max(w, e)));
        float3 room = saturate(min(lo, 1 - hi) / max(hi, 1e-4));
        float3 amount = Sharpen * sqrt(room);
        c = clamp(c + (4 * c - n - s - w - e) * 0.25 * amount, lo, hi);
    }
    if (Gain != 1 || Contrast != 0) {
        float3 x = expand(c) * Gain;
        float l = dot(x, float3(0.2126, 0.7152, 0.0722));
        if (Contrast != 0 && l > 1e-5) {
            float f = 0.18 * pow(min(l, 1.0) / 0.18, 1 + Contrast) / min(l, 1.0);
            x *= lerp(f, 1.0, saturate(log2(max(l, 1.0)) * 0.5)); // Pass 284: back to 1x at l >= 4
        }
        c = squash(x);
    }
    // Pass 284: a channel may not rise above the brightest channel it had: in
    // the compressed HDR space 0.9 -> 0.99 is x9 -> x99 once expanded (the red
    // candle glows of trial 2026-12-15 19:02 with saturation "fort").
    float top = max(c.r, max(c.g, c.b));
    if (Vibrance > 0) {
        float l = dot(c, float3(0.2126, 0.7152, 0.0722));
        float sat = max(c.r, max(c.g, c.b)) - min(c.r, min(c.g, c.b));
        c = saturate(l + (c - l) * (1 + Vibrance * (1 - sat)));
    }
    if (Saturation != 0) {
        float l = dot(c, float3(0.2126, 0.7152, 0.0722));
        c = saturate(l + (c - l) * (1 + Saturation));
    }
    // At most +25% on the brightest channel, in linear values.
    if (Ldr == 0) { float t = top / (1 - min(top, 0.9995)) * 1.25; c = min(c, t / (1 + t)); }
    Dst[p] = float4(expand(c), c4.a);
}
)";
bool ensurePost() noexcept {
    if (gR->postFailed) return false;
    if (!gR->postCs) {
        ComPtr<ID3DBlob> blob;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 48; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        if (FAILED(D3DCompile(kPostShader, sizeof(kPostShader) - 1, "fc4_direct_post", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0,
                blob.GetAddressOf(), nullptr)) ||
            FAILED(gR->device->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, gR->postCs.ReleaseAndGetAddressOf())) ||
            FAILED(gR->device->CreateBuffer(&bd, nullptr, gR->postCb.ReleaseAndGetAddressOf()))) {
            gR->postFailed = true; logRaw("post_failed compile\r\n"); return false;
        }
    }
    if (gR->postCopy && gR->outputUav) return true;
    D3D11_TEXTURE2D_DESC d{}; gR->output->GetDesc(&d);
    d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    if (FAILED(gR->device->CreateTexture2D(&d, nullptr, gR->postCopy.ReleaseAndGetAddressOf())) ||
        FAILED(gR->device->CreateShaderResourceView(gR->postCopy.Get(), nullptr, gR->postSrv.ReleaseAndGetAddressOf())) ||
        FAILED(gR->device->CreateUnorderedAccessView(gR->output.Get(), nullptr, gR->outputUav.ReleaseAndGetAddressOf()))) {
        gR->postFailed = true; gR->postCopy.Reset(); gR->postSrv.Reset(); gR->outputUav.Reset(); logRaw("post_failed resources\r\n"); return false;
    }
    return true;
}
// Runs on the output NGX just wrote, before it is published.
void applyPost(ID3D11DeviceContext* c) noexcept {
    const float sharpen = gPostSharpen.load(std::memory_order_relaxed), vibrance = gPostVibrance.load(std::memory_order_relaxed);
    const float contrast = gPostContrast.load(std::memory_order_relaxed), saturation = gPostSaturation.load(std::memory_order_relaxed);
    const float exposure = gPostExposure.load(std::memory_order_relaxed);
    // Pass 283: sparks need the DLSS input, so they stay here even when the
    // other effects run on the final image instead (post_final).
    const bool finalOnly = gPostFinal.load(std::memory_order_relaxed) && !gHdrCapture;
    float sparkAmount = gCfg.subres ? 0.f : gPostSparks.load(std::memory_order_relaxed);
    if (sparkAmount > 0.f && gR->colorCopy && !gR->sparksSrv && !gR->sparksFailed &&
        FAILED(gR->device->CreateShaderResourceView(gR->colorCopy.Get(), nullptr, gR->sparksSrv.GetAddressOf()))) {
        gR->sparksFailed = true; logRaw("post_sparks_failed srv\r\n");
    }
    if (!gR->sparksSrv) sparkAmount = 0.f;
    if (!postActive() || (finalOnly && sparkAmount <= 0.f) || !gR->output || !ensurePost()) return;
    D3D11_TEXTURE2D_DESC d{}; gR->output->GetDesc(&d);
    D3D11_TEXTURE2D_DESC in{}; if (gR->colorCopy) gR->colorCopy->GetDesc(&in);
    struct alignas(16) Params { float sharpen, vibrance; UINT w, h; float contrast, saturation, gain, ldr; float sparks; UINT inW, inH, pad; } p{
        finalOnly ? 0.f : sharpen, finalOnly ? 0.f : vibrance, d.Width, d.Height,
        finalOnly ? 0.f : contrast, finalOnly ? 0.f : saturation, finalOnly ? 1.f : std::exp2(exposure), gCfg.subres ? 1.f : 0.f,
        sparkAmount, in.Width ? in.Width : 1u, in.Height ? in.Height : 1u, 0u};
    c->UpdateSubresource(gR->postCb.Get(), 0, nullptr, &p, 0, 0);
    c->CopyResource(gR->postCopy.Get(), gR->output.Get());
    {
        ComputeScope scope(c);
        ID3D11ShaderResourceView* srvs[]{gR->postSrv.Get(), sparkAmount > 0.f ? gR->sparksSrv.Get() : nullptr};
        ID3D11Buffer* cbs[]{gR->postCb.Get(), nullptr};
        ID3D11UnorderedAccessView* uavs[]{gR->outputUav.Get(), nullptr};
        c->CSSetShader(gR->postCs.Get(), nullptr, 0);
        c->CSSetShaderResources(0, 2, srvs);
        c->CSSetConstantBuffers(0, 2, cbs);
        c->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
        c->Dispatch((d.Width + 7) / 8, (d.Height + 7) / 8, 1);
    }
    ++gR->st.postPasses;
    if (gR->postLogs < 4) {
        ++gR->postLogs;
        char line[224]; std::snprintf(line, sizeof(line), "post_apply sharpen=%.2f vibrance=%.2f contrast=%.2f saturation=%.2f exposure=%.2f sparks=%.2f final_only=%d size=%ux%u input=%ux%u\r\n",
            double(p.sharpen), double(p.vibrance), double(p.contrast), double(p.saturation), double(finalOnly ? 0.f : exposure), double(sparkAmount), int(finalOnly), d.Width, d.Height, p.inW, p.inH);
        logRaw(line);
    }
}

HRESULT ensureProgram() noexcept {
    if (gR->prepareCs && gR->params) return S_OK;
    ComPtr<ID3DBlob> blob;
    HRESULT hr = D3DCompile(kPrepareShader, sizeof(kPrepareShader) - 1, "fc4_direct_prepare", nullptr, nullptr,
        "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, blob.GetAddressOf(), nullptr);
    if (FAILED(hr)) return hr;
    hr = gR->device->CreateComputeShader(blob->GetBufferPointer(), blob->GetBufferSize(), nullptr, gR->prepareCs.ReleaseAndGetAddressOf());
    if (FAILED(hr)) return hr;
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    return gR->device->CreateBuffer(&bd, nullptr, gR->params.ReleaseAndGetAddressOf());
}

void releaseSized() noexcept {
    gR->motion.Reset(); gR->depth.Reset(); gR->output.Reset(); gR->colorCopy.Reset(); gR->outputSrv.Reset();
    gR->motionUav.Reset(); gR->depthUav.Reset(); gR->sizedW = gR->sizedH = gR->sizedOutW = gR->sizedOutH = 0;
    gR->postCopy.Reset(); gR->postSrv.Reset(); gR->outputUav.Reset(); gR->sparksSrv.Reset();
    gR->colorUav.Reset();
}

// DLSS Quality: the output is at display size; DLAA: at render size.
UINT outputWidth() noexcept { return gCfg.quality || gCfg.subres ? gDisplayW.load(std::memory_order_relaxed) : gR->width; }
UINT outputHeight() noexcept { return gCfg.quality || gCfg.subres ? gDisplayH.load(std::memory_order_relaxed) : gR->height; }
HRESULT ensureSized() noexcept {
    if (gCfg.quality && (scaledSize(outputWidth()) != gR->width || scaledSize(outputHeight()) != gR->height)) return E_INVALIDARG;
    const UINT ow = outputWidth(), oh = outputHeight();
    if (!gR->width || !gR->height || ow < gR->width || oh < gR->height) return E_INVALIDARG;
    if (sameSizedResources(gR->width, gR->height, ow, oh, gR->sizedW, gR->sizedH,
            gR->sizedOutW, gR->sizedOutH) && gR->output) return S_OK;
    releaseSized();
    auto make = [&](DXGI_FORMAT f, ComPtr<ID3D11Texture2D>& t, ComPtr<ID3D11UnorderedAccessView>* uav, bool display = false) -> HRESULT {
        D3D11_TEXTURE2D_DESC d{}; d.Width = display ? ow : gR->width; d.Height = display ? oh : gR->height; d.MipLevels = d.ArraySize = 1;
        d.Format = f; d.SampleDesc.Count = 1; d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_UNORDERED_ACCESS;
        HRESULT hr = gR->device->CreateTexture2D(&d, nullptr, t.GetAddressOf());
        if (SUCCEEDED(hr) && uav) hr = gR->device->CreateUnorderedAccessView(t.Get(), nullptr, uav->GetAddressOf());
        return hr;
    };
    HRESULT hr = make(DXGI_FORMAT_R16G16_FLOAT, gR->motion, &gR->motionUav);
    if (SUCCEEDED(hr)) hr = make(DXGI_FORMAT_R32_FLOAT, gR->depth, &gR->depthUav);
    if (SUCCEEDED(hr)) hr = make(DXGI_FORMAT_R16G16B16A16_FLOAT, gR->output, nullptr, true);
    if (SUCCEEDED(hr) && (gCfg.quality || gCfg.subres)) hr = gR->device->CreateShaderResourceView(gR->output.Get(), nullptr, gR->outputSrv.GetAddressOf());
    // NGX only ever sees resources owned here: it caches views of the
    // resources it is given, and engine textures are released and reallocated
    // at world transitions (stale view -> GPU fault -> device removed).
    // Pass 271: never `cond ? &comPtr : nullptr`: WRL's ComPtr::operator& makes a
    // ComPtrRef, nullptr becomes ComPtrRef(nullptr), and its conversion to
    // ComPtr* writes through that null pointer (the WARP test's segfault).
    ComPtr<ID3D11UnorderedAccessView>* const colorUav = gCfg.subres ? std::addressof(gR->colorUav) : nullptr;
    if (SUCCEEDED(hr)) hr = make(DXGI_FORMAT_R16G16B16A16_FLOAT, gR->colorCopy, colorUav);
    if (FAILED(hr)) { releaseSized(); return hr; }
    gR->sizedW = gR->width; gR->sizedH = gR->height; gR->sizedOutW = ow; gR->sizedOutH = oh;
    return S_OK;
}

// Forget the main depth identity and everything sized from it.
void forgetScene() noexcept {
    gHdrCap.invalidate();
    gR->warpCapture.release();gR->warpHistoricalJoin.clear();gR->warpCamera.invalidate();gR->warpHud.invalidate();gR->warpComposePending=false;
    forgetTwins();
    gR->lastScene.Reset(); gR->preReaderCount = gR->adoptedCount = gR->missCandidateCount = 0;
    for (auto& rt : gR->anchorRts) rt.Reset();
    gR->anchorRtCount = gR->anchorRtNext = 0;
    // Invalidate the same-frame engine route on depth/scene identity change.
    gR->subresPrepared = gR->subresEnlarged = gR->subresRan = false; gR->subresLargeDraws = 0;
    gR->subresSmall.Reset(); gR->subresLarge.Reset(); gR->subresResult.Reset(); gR->subresResultUav.Reset(); // Pass 271
    gR->subresSmallViewTex.Reset(); gR->subresSmallView.Reset(); gR->subresLargeViewTex.Reset(); gR->subresLargeView.Reset();
    gR->depthSrv.Reset(); gR->mainDepth.Reset(); gR->mainBound = false;
    gR->width = gR->height = 0;
    releaseSized();
    if (gBackend) { Inside inside; gBackend->release(gR->ctx.Get()); }
    gR->controller.restart();
    gR->decision = gR->controller.decision();
    refreshViewports(); // never leave the rest of the frame shifted
}

// Both the original DXGI and the DX12 SDR presenter consume the game's
// backbuffer AFTER this diagnostic. Final post/overlay also run later.
// Snapshot options on the render thread; a mid-frame transition refuses
// the pair. Native HDR has a separate unwarped HDR source contract.
WarpPresentationRoute warpPresentationRoute() noexcept {
    return {gDx12.load(std::memory_order_relaxed),gHdrOn.load(std::memory_order_relaxed),
            gPostFinal.load(std::memory_order_relaxed),gHdrCapture};
}
// The source must be the selected chain's actual backbuffer, not an
// intermediate texture guessed by dimensions. Copies never modify Dunia.
void captureWarpCandidate(ID3D11Texture2D* scene,LatewarpCapture::Seam seam,bool diagnosticOnly=false) noexcept {
    if(!gCfg.latewarpCapture||!gR->published||!gR->motionSeen||!gR->lastChainOurs||!gR->lastChain||!scene)return;
    const auto route=warpPresentationRoute();
    // Inspect the typed SDR game buffer even when DX12 HDR conversion is
    // requested. The result is never a display-linear HDR or live warp proof.
    diagnosticOnly|=!route.sdrCandidate();
    // Count only real selected-backbuffer candidates, not intermediate compose RTs.
    ComPtr<ID3D11Texture2D> back;
    if(FAILED(gR->lastChain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||scene!=back.Get())return;
    // This is a bounded diagnostic, not a permanent per-frame capture.
    // Allow same-frame duplicate calls to retain ambiguity detection.
    if(gR->warpColorAttemptFrame!=gR->frameNo){
        if(gR->warpColorAttempts>=32)return;
        gR->warpColorAttemptFrame=gR->frameNo;++gR->warpColorAttempts;
    }
    Inside inside;
    std::uint64_t epoch=0;
    if(!warpQueryReady(epoch)){rejectWarpBoundary();return;}
    gR->warpCapture.capture(gR->ctx.Get(),scene,back.Get(),gR->depth.Get(),gR->motion.Get(),gR->frameNo,seam,realDesc,route,diagnosticOnly);
    if(!gWarpQueries.clearSince(epoch))rejectWarpBoundary();
}
void observeWarpCamera(const void* caller) noexcept {
    if(!gCfg.latewarpCapture||gR->warpCamera.pending()||
       (!gR->warpCamera.observing()&&gR->warpCameraAttempts>=24)||!gR->mainBound||
       !gR->mainDepth||gR->postAnchor||!gR->ctx1||!gR->width||!gR->height)return;
    auto* c=gR->ctx.Get();
    ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
    UINT mark=0,bytes=sizeof(mark);
    if(!vs||FAILED(vs->GetPrivateData(kWarpCameraTag,&bytes,&mark))||bytes!=sizeof(mark)||(mark!=1&&mark!=2))return;
    ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
    c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
    if(gs||hs||ds)return;
    ComPtr<ID3D11DepthStencilView> dsv;c->OMGetRenderTargets(0,nullptr,dsv.GetAddressOf());
    ComPtr<ID3D11Resource> depth;if(dsv)dsv->GetResource(depth.GetAddressOf());
    if(depth.Get()!=gR->mainDepth.Get())return;
    ComPtr<ID3D11Buffer> cb;UINT first=0,count=0;
    gR->ctx1->VSGetConstantBuffers1(0,1,cb.GetAddressOf(),&first,&count);
    if(!cb||first||count<58)return;
    Inside inside;
    std::uint64_t epoch=0;
    if(!warpQueryReady(epoch)){rejectWarpBoundary();return;}
    const bool already=gR->warpCamera.observing();
    if(gR->warpCamera.begin(c,cb.Get(),gR->frameNo,gR->width,gR->height,caller,mark)&&!already)++gR->warpCameraAttempts;
    if(!gWarpQueries.clearSince(epoch))rejectWarpBoundary();
}
void finishWarpCandidate(IDXGISwapChain* chain) noexcept {
    if(!gCfg.latewarpCapture)return;
    Inside inside;
    std::uint64_t epoch=0;
    if(!warpQueryReady(epoch)){
        rejectWarpBoundary();
        if(gR->warpBoundaryLogs++<8){
            char line[128];std::snprintf(line,sizeof(line),"latewarp_boundary_refused query_loss=%u query_clear=%d candidate_only\r\n",
                gWarpQueries.lossMask(),gWarpQueries.clear()?1:0);logRaw(line);
        }
        // Per-frame refusal may recover on a new frame. Sticky observer loss
        // is never reset at Present, resize or option change.
        gR->warpBoundaryRefused=false;return;
    }
    LatewarpHudWitness::Report hud{};
    const auto hudResult=gR->warpHud.poll(gR->ctx.Get(),hud);
    if(hudResult!=LatewarpHudWitness::Status::none&&hudResult!=LatewarpHudWitness::Status::pending){
        char sha[65]{};constexpr char hex[]="0123456789abcdef";
        for(unsigned i=0;i<32;++i){sha[i*2]=hex[hud.shaderHash[i]>>4];sha[i*2+1]=hex[hud.shaderHash[i]&15];}
        char line[384];std::snprintf(line,sizeof(line),"latewarp_hud_rgb frame=%llu result=%d sha256=%s premul=%d pixels=%llu mismatch=%llu partial_alpha=%llu visible=%llu diagnostic_only layers=%u\r\n",
            static_cast<unsigned long long>(hud.frame),int(hudResult),sha,hud.premultiplied?1:0,
            static_cast<unsigned long long>(hud.pixels),static_cast<unsigned long long>(hud.mismatches),
            static_cast<unsigned long long>(hud.partialAlpha),static_cast<unsigned long long>(hud.visibleChange),hud.layers);logRaw(line);
        for(unsigned i=0;i<hud.layers;++i){
            for(unsigned j=0;j<32;++j){sha[j*2]=hex[hud.layerHashes[i][j]>>4];sha[j*2+1]=hex[hud.layerHashes[i][j]&15];}
            char row[180];std::snprintf(row,sizeof(row),"latewarp_hud_layer frame=%llu index=%u sha256=%s premul=%d candidate_only\r\n",
                static_cast<unsigned long long>(hud.frame),i,sha,hud.layerPremultiplied[i]?1:0);logRaw(row);
        }
        char gpu[384];std::snprintf(gpu,sizeof(gpu),"latewarp_gpu_join frame=%llu guides_prepared=%d native=%d guide_extent=%ux%u hud_submitted=%d hud_compared=%d expected_mismatch=%llu native_mismatch=%llu alpha_mismatch=%llu pre_hdr_sdr=%d diagnostic_only_no_publication\r\n",
            static_cast<unsigned long long>(hud.frame),hud.guidesPrepared?1:0,hud.guidesNative?1:0,hud.guideWidth,hud.guideHeight,
            hud.gpuSubmitted?1:0,hud.gpuCompared?1:0,static_cast<unsigned long long>(hud.gpuExpectedMismatch),
            static_cast<unsigned long long>(hud.gpuNativeMismatch),static_cast<unsigned long long>(hud.gpuAlphaMismatch),hud.preHdrDiagnostic?1:0);logRaw(gpu);
    }
    std::uint64_t witnessFrame=0;
    unsigned lateUpdates=0,lateDiscards=0;
    WarpCameraObservation cameraObservation{};
    LatewarpCameraCapture::ProducerWitness producer{};
    const auto witness=gR->warpCamera.poll(gR->ctx.Get(),witnessFrame,&lateUpdates,&cameraObservation,&lateDiscards,&producer);
    if(witness!=WarpCameraResult::none&&witness!=WarpCameraResult::pending&&gR->warpCameraLogs++<12){
        const bool decoded=witness!=WarpCameraResult::invalid&&gBackend&&gBackend->inspectLatewarpCamera(cameraObservation);
        char line[280];std::snprintf(line,sizeof(line),"latewarp_camera_witness frame=%llu result=%d full_updates_after_last_draw=%u completed_discards_after_last_draw=%u canonical_dunia_pair=%d color_paired=%d candidate_only no_late_input_proof\r\n",
            static_cast<unsigned long long>(witnessFrame),int(witness),lateUpdates,lateDiscards,decoded?1:0,producer.colorPaired?1:0);logRaw(line);
        // Bounded provenance linked to the exact same asynchronous camera
        // witness. StartupCaller emits only process_exe/fc64/unknown and
        // relative executable PC and runtime-function metadata.
        const auto site=[&](const char* phase,const fc4native::StartupCaller& s)noexcept{
            char row[240];std::snprintf(row,sizeof(row),"latewarp_camera_producer frame=%llu phase=%s module=%s return_rva=%u begin_rva=%u end_rva=%u candidate_only\r\n",
                static_cast<unsigned long long>(witnessFrame),phase,s.module,s.rva,s.beginRva,s.endRva);logRaw(row);
        };
        if(witness!=WarpCameraResult::invalid){
            site("draw",producer.draw);site("render_update",producer.renderUpdate);site("render_map",producer.renderMap);
            site("render_unmap",producer.renderUnmap);site("late_update",producer.lateUpdate);
            site("late_map",producer.lateMap);site("late_unmap",producer.lateUnmap);
            logWarpWriterChain(witnessFrame,"render",producer.renderChain);logWarpWriterChain(witnessFrame,"late",producer.lateChain);
            char row[384];std::snprintf(row,sizeof(row),"latewarp_camera_producer_summary frame=%llu late_events=%u unknown_sites=%u budget_exceeded=%u cpu_pair=%d cpu_result=%d cpu_matches_gpu=%d consumer_roles=%u last_consumer_role=%u stack_budget_exceeded=%u no_input_or_abi_proof\r\n",
                static_cast<unsigned long long>(witnessFrame),producer.lateEvents,producer.unknownSites,producer.budgetExceeded,
                producer.cpuPair?1:0,int(producer.cpuResult),producer.cpuMatchesGpu?1:0,producer.consumerRoles,producer.lastConsumerRole,producer.stackBudgetExceeded);logRaw(row);
        }
    }
    ComPtr<ID3D11Texture2D> back;
    const bool paired=gWarpQueries.clearSince(epoch)&&gR->published&&!gR->backendFailed&&
        SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))&&
        gR->warpCapture.finish(gR->ctx.Get(),back.Get(),gR->frameNo,realDesc,warpPresentationRoute());
    // Actual loaded instruction comparison, once per process, only after
    // an accepted capture. No original bytes or pointers emitted.
    if(paired||gR->warpCamera.observing()){static bool sitesChecked=false;if(!sitesChecked){sitesChecked=true;observeHistoricalCameraSites(logRaw);}}
    if(paired&&gR->warpCaptureLogs++<8)
        logLine(gR->warpCapture.seam()==LatewarpCapture::Seam::compose?
            "latewarp_capture_pair compose candidate_only no_camera_or_ui_alpha":
            gR->warpCapture.seam()==LatewarpCapture::Seam::finalBlit?
            "latewarp_capture_pair final_blit candidate_only no_camera_or_ui_alpha":
            "latewarp_capture_pair engine_enlarge candidate_only no_camera_or_ui_alpha");
    if(paired&&gR->warpCaptureLogs<=8){
        const auto route=gR->warpCapture.presentationRoute();
        char line[340];std::snprintf(line,sizeof(line),"latewarp_tail draws=%u opaque=%d alpha_source_candidate=%d source_hud_role_leads=%u direct_hud_role_leads=%u no_hud_proof layers=%u dx12_sdr=%d final_post=%d before_grade_overlay_present\r\n",
            gR->warpCapture.tailDraws(),gR->warpCapture.tailOpaque()?1:0,gR->warpCapture.hudSourceCandidate()?1:0,
            gR->warpCapture.sourceHudRoleLeads(),gR->warpCapture.directHudRoleLeads(),gR->warpCapture.hudLayerCount(),route.dx12?1:0,route.finalPost?1:0);logRaw(line);
    }
    if(paired&&gR->warpCaptureLogs<=8){
        const auto& e=gR->warpCapture.tailBlendEvidence();
        char line[320];std::snprintf(line,sizeof(line),
            "latewarp_tail_blend frame=%llu format=%s sha335bd390=%u/%u/%u/%u sha5983c82a=%u/%u/%u/%u other=%u/%u/%u/%u counts=draws/straight/premultiplied/other candidate_only\r\n",
            static_cast<unsigned long long>(gR->frameNo),gR->warpCapture.format()==DXGI_FORMAT_R8G8B8A8_UNORM?"rgba8":"bgra8",
            e[0].draws,e[0].straight,e[0].premultiplied,e[0].other,e[1].draws,e[1].straight,e[1].premultiplied,e[1].other,
            e[2].draws,e[2].straight,e[2].premultiplied,e[2].other);logRaw(line);
    }
    // At most two attempts per process: actual captured guides and private
    // T41 GPU recomposition, asynchronous comparison to native final. No
    // waits, NGX call or game writes. Query epoch remains mandatory.
    if(paired&&gWarpQueries.clearSince(epoch)&&(gR->warpCapture.hudLayerCount()||gR->warpCapture.hudAbsentCandidate())&&
       !gR->warpHud.pending()&&gR->warpHudAttempts<2){
        ++gR->warpHudAttempts;gR->warpHud.begin(gR->ctx.Get(),gR->warpCapture,gR->frameNo);
    }
    // Synchronous CPU candidate uses only uploads completed before this
    // boundary. The existing asynchronous witness later checks both copies.
    // Neither result establishes independent simulation/input or enables NGX.
    const bool cameraPaired=paired&&gWarpQueries.clearSince(epoch);
    // Join actual current CPU candidate with the same color frame and the
    // existing canonical decoder before sealing. No provenance promotion.
    WarpCameraObservation current{};
    if(gR->warpCamera.currentCpuObservation(gR->ctx.Get(),gR->frameNo,cameraPaired,current)&&
       gBackend&&gBackend->inspectLatewarpCamera(current)&&gR->warpCameraLogs<12)
        logRaw("latewarp_current_camera_pair decoded_candidate_only no_independent_input_proof\r\n");
    if(gWarpQueries.clearSince(epoch)&&chain==gR->lastChain&&gR->lastChainOurs)
        gR->warpCamera.sealDiagnostic(gR->ctx.Get(),gR->frameNo,cameraPaired);
    else if(!gR->warpCamera.pending())gR->warpCamera.invalidate();
    if(!gWarpQueries.clearSince(epoch)){gR->warpCamera.invalidate();gR->warpHud.invalidate();}
    // No warp evaluation or publication until real late camera and HUD contract.
    if(gR->warpColorAttempts>=32)gR->warpCapture.release();else gR->warpCapture.invalidate();
    gR->warpHistoricalJoin.clear();gR->warpComposePending=false;gR->warpBoundaryRefused=false;
}
void subresPrepare() noexcept; // Pass 271
// Engine motion pass: capture depth SRV + reprojection constants (GPU copy).
void captureMotion() noexcept {
    auto* c = gR->ctx.Get();
    ComPtr<ID3D11ShaderResourceView> srv; c->PSGetShaderResources(0, 1, srv.GetAddressOf());
    ComPtr<ID3D11Buffer> cb; c->PSGetConstantBuffers(0, 1, cb.GetAddressOf());
    if (!srv || !cb) return;
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; srv->GetDesc(&vd);
    if (vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || vd.Texture2D.MostDetailedMip ||
        (vd.Format != DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS && vd.Format != DXGI_FORMAT_R32_FLOAT)) return;
    ComPtr<ID3D11Resource> res; srv->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> tex;
    if (!res || FAILED(res.As(&tex))) return;
    D3D11_TEXTURE2D_DESC td{}; realDesc(tex.Get(), &td);
    if (td.SampleDesc.Count != 1 || td.ArraySize != 1 || td.Width < 64 || td.Height < 36) return;
    D3D11_BUFFER_DESC bd{}; cb->GetDesc(&bd);
    if (bd.ByteWidth < 64 || bd.ByteWidth > 4096 || !(bd.BindFlags & D3D11_BIND_CONSTANT_BUFFER)) return;
    if (gR->ctx1) { // the matrix must start at the beginning of the bound range
        ComPtr<ID3D11Buffer> ranged; UINT first = 0, count = 0;
        gR->ctx1->PSGetConstantBuffers1(0, 1, ranged.GetAddressOf(), &first, &count);
        if (ranged.Get() != cb.Get() || first) return;
    }
    if (gR->mainDepth.Get() != res.Get() || gR->width != td.Width || gR->height != td.Height) {
        const bool known = gR->mainDepth != nullptr;
        if (known) { forgetScene(); logLine("scene_identity_changed"); }
        gR->mainDepth = res; gR->width = td.Width; gR->height = td.Height;
    }
    Inside inside;
    if (gR->engineCbBytes != bd.ByteWidth) {
        D3D11_BUFFER_DESC copy{}; copy.ByteWidth = bd.ByteWidth; copy.Usage = D3D11_USAGE_DEFAULT; copy.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        gR->engineCb.Reset(); gR->engineCbBytes = 0;
        if (FAILED(gR->device->CreateBuffer(&copy, nullptr, gR->engineCb.GetAddressOf()))) return;
        gR->engineCbBytes = bd.ByteWidth;
    }
    c->CopyResource(gR->engineCb.Get(), cb.Get()); // ordered on the GPU, no CPU readback
    gR->depthSrv = srv; gR->motionSeen = true; ++gR->st.motionCaptures;
    if (gCfg.subres) subresPrepare();
}

// Motion vectors and depth for the backend, from the engine depth and the
// reprojection constants captured at the motion pass (our own textures).
void dispatchPrepare(ID3D11DeviceContext* c) noexcept {
    struct alignas(16) Params { float jx, jy; UINT w, h; } p{gCfg.jitter ? gR->decision.offset.x : 0.f, gCfg.jitter ? gR->decision.offset.y : 0.f, gR->width, gR->height};
    c->UpdateSubresource(gR->params.Get(), 0, nullptr, &p, 0, 0);
    ComputeScope scope(c);
    ID3D11ShaderResourceView* srvs[]{gR->depthSrv.Get()};
    ID3D11Buffer* cbs[]{gR->params.Get(), gR->engineCb.Get()};
    ID3D11UnorderedAccessView* uavs[]{gR->motionUav.Get(), gR->depthUav.Get()};
    c->CSSetShader(gR->prepareCs.Get(), nullptr, 0);
    c->CSSetShaderResources(0, 1, srvs);
    c->CSSetConstantBuffers(0, 2, cbs);
    c->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
    c->Dispatch((gR->width + 7) / 8, (gR->height + 7) / 8, 1);
} // outputs unbound before the backend reads them

// HDR scene anchor: evaluate DLAA and copy the result into the engine texture
// that this draw (and the following compose) reads. On any failure the engine
// texture is left untouched.
void gpuMark(int i) noexcept;
void onAnchor() noexcept {
    gR->anchorSeen = true; ++gR->st.anchors;
    if (gR->controller.mode() != Mode::armed || !gR->decision.jitter || !gR->motionSeen || !gR->depthSrv || !gR->engineCb) return;
    // Never present an unshifted frame to DLAA as jittered: if no main-depth
    // viewport was shifted this frame, the engine stays native (counted miss).
    if (gCfg.jitter && !gR->jitteredThisFrame) { ++gR->st.unjitteredFrames; return; }
    auto* c = gR->ctx.Get();
    ComPtr<ID3D11ShaderResourceView> srv; c->PSGetShaderResources(0, 1, srv.GetAddressOf());
    if (!srv) return;
    ComPtr<ID3D11Resource> res; srv->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> scene;
    if (!res || FAILED(res.As(&scene))) return;
    D3D11_TEXTURE2D_DESC sd{}; realDesc(scene.Get(), &sd);
    const bool typed = sd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT;
    if ((!typed && sd.Format != DXGI_FORMAT_R16G16B16A16_TYPELESS) || sd.Width != gR->width || sd.Height != gR->height ||
        sd.MipLevels != 1 || sd.ArraySize != 1 || sd.SampleDesc.Count != 1 || sd.Usage != D3D11_USAGE_DEFAULT ||
        res.Get() == gR->mainDepth.Get()) return;
    gR->lastScene = res;
    if (gCfg.subres) return; // Pass 271: DLSS runs on the game's final small picture (subresRun)
    if (FAILED(ensureProgram()) || FAILED(ensureSized()) || !gR->colorCopy) return;
    Inside inside;
    SegScope seg(segDlss); // motion/depth preparation, DLSS, publication
    dispatchPrepare(c);
    c->CopyResource(gR->colorCopy.Get(), scene.Get()); // never hand the engine texture to NGX
    ID3D11Texture2D* color = gR->colorCopy.Get();
    BackendInputs in{};
    in.color = color; in.depth = gR->depth.Get(); in.motion = gR->motion.Get(); in.output = gR->output.Get();
    in.width = gR->width; in.height = gR->height;
    in.physicalDesc = realDesc;
    if (gCfg.jitter) {
        in.rasterX=gR->decision.offset.x; in.rasterY=gR->decision.offset.y;
        in.jitterX=in.rasterX*gCfg.jitterSignX; in.jitterY=in.rasterY*gCfg.jitterSignY;
    }
    else { in.jitterX = in.jitterY = 0.f; } // A/B trial: DLAA without jitter
    in.mvScaleX = float(gR->width); in.mvScaleY = float(gR->height);
    in.reset = gR->decision.reset; in.frameTimeMs = gR->frameMs;
    ++gR->st.evaluations;
    gpuMark(1);
    const LONGLONG ngx0 = qpcNow();
    const HRESULT hr = gBackend->evaluate(c, in);
    if (gR->gpuSampling) gCpu.ngx += qpcNow() - ngx0;
    gpuMark(2);
    gR->st.lastBackend = hr;
    if (FAILED(hr)) { gR->backendFailed = true; return; }
    gFg.jitterX = in.jitterX; gFg.jitterY = in.jitterY; gFg.reset = in.reset; gFg.evalFrame = gR->frameNo; // Pass 293
    applyPost(c);
    if (gCfg.quality) {
        gR->publishedScene = res.Get();
        beginFullPhase(c, res.Get()); // the rest of the frame runs on full-size twins
        seg.prev = segPost;
        static bool told = false;
        if (!told) {
            told = true;
            ComPtr<ID3D11RenderTargetView> rtv; c->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
            D3D11_TEXTURE2D_DESC td{}; ComPtr<ID3D11Resource> tr; ComPtr<ID3D11Texture2D> tt;
            if (rtv) { rtv->GetResource(tr.GetAddressOf()); if (tr && SUCCEEDED(tr.As(&tt))) realDesc(tt.Get(), &td); }
            char line[160]; std::snprintf(line, sizeof(line), "quality_first_publish render=%ux%u output=%ux%u anchor_target=%ux%u render_scale_target=%d\r\n",
                gR->width, gR->height, outputWidth(), outputHeight(), td.Width, td.Height, gR->targetScaled ? 1 : 0);
            logRaw(line);
        }
    }
    else c->CopyResource(scene.Get(), gR->output.Get());
    gR->published = true; ++gR->st.copies;
}

// ---------------------------------------------------------------- Pass 271: engine SubResolution route
// Idea, structure offsets and code pattern from FarCry4-DLSS by s1910238061
// (MIT, github.com/s1910238061/FarCry4-DLSS, src/low_resolution.cpp and
// src/scene_finder.cpp); written again here. FC64 keeps a console-only
// "SubResolution": the 3D scene and its post effects are drawn at a smaller
// size, then enlarged into a display-size picture before the HUD. Its video
// settings: +0x20/+0x24 window size, +0x60 enabled, +0x64/+0x68 size. Found by
// the code that reads them (cmp [rdx+60h],0 / mov r8d,[rdx+64h] / mov
// r9d,[rdx+68h]) after mov rdx,[rip+X]. On the owner's FC64.dll: pattern at
// RVA 0x2ae3e2, settings pointer at RVA 0x2dd6e08 (dump, 2026-12-13).
// DLSS here runs on the game's final small picture (LDR, native LDR NGX
// contract since T10) and its output replaces
// the enlarged picture; the HUD is drawn on top afterwards at display size.
// Nothing is shrunk by the mod (gCfg.quality is false) and no shader hash is
// needed to find the frame's structure.
int** gSubresSettings = nullptr; bool gSubresSearched = false; unsigned gSubresSetLogs = 0, gSubresWindowLogs = 0;
SubresLease gSubresLease{}; // selected render-thread Present only
uintptr_t gSubresPatternRva = 0, gSubresSettingsRva = 0;
bool readableRegion(const void* p) noexcept {
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(p, &mbi, sizeof(mbi)) || mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) return false;
    return (mbi.Protect & (PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY)) != 0;
}
// Unique match of the pattern in the executable sections; 0 or more than one: nullptr.
uint8_t* subresScan(uint8_t* game, int* count) noexcept {
    static const uint8_t kPattern[] = {0x83, 0x7a, 0x60, 0x00, 0x44, 0x8b, 0x42, 0x64, 0x44, 0x8b, 0x4a, 0x68};
    uint8_t* found = nullptr; *count = 0;
    __try {
        auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(game + reinterpret_cast<IMAGE_DOS_HEADER*>(game)->e_lfanew);
        auto* sec = IMAGE_FIRST_SECTION(nt);
        for (WORD i = 0; i < nt->FileHeader.NumberOfSections; ++i, ++sec) {
            if (!(sec->Characteristics & IMAGE_SCN_MEM_EXECUTE) || sec->Misc.VirtualSize < sizeof(kPattern)) continue;
            uint8_t* at = game + sec->VirtualAddress;
            uint8_t* const end = at + sec->Misc.VirtualSize - sizeof(kPattern);
            while (at < end) {
                MEMORY_BASIC_INFORMATION mbi{};
                if (!VirtualQuery(at, &mbi, sizeof(mbi))) break;
                uint8_t* regionEnd = static_cast<uint8_t*>(mbi.BaseAddress) + mbi.RegionSize;
                if (regionEnd > end) regionEnd = end;
                if (readableRegion(at))
                    for (uint8_t* p = at; p < regionEnd;) {
                        p = static_cast<uint8_t*>(std::memchr(p, kPattern[0], size_t(regionEnd - p)));
                        if (!p) break;
                        if (!std::memcmp(p, kPattern, sizeof(kPattern))) { found = p; ++*count; }
                        ++p;
                    }
                at = regionEnd;
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) { *count = -1; return nullptr; }
    return *count == 1 ? found : nullptr;
}
int** subresGlobal(uint8_t* found) noexcept {
    __try {
        for (uint8_t* code = found - 7; code > found - 48; --code)
            if (code[0] == 0x48 && code[1] == 0x8b && code[2] == 0x15) {
                int32_t rel = 0; std::memcpy(&rel, code + 3, 4);
                return reinterpret_cast<int**>(code + 7 + rel);
            }
    } __except (EXCEPTION_EXECUTE_HANDLER) {}
    return nullptr;
}
void subresFind() noexcept {
    if (gSubresSearched) return;
    gSubresSearched = true;
    auto* game = reinterpret_cast<uint8_t*>(GetModuleHandleW(L"FC64.dll"));
    if (!game) { logRaw("subres_not_found no_module\r\n"); return; }
    int count = 0;
    uint8_t* found = subresScan(game, &count);
    if (found) gSubresSettings = subresGlobal(found);
    char line[160];
    if (gSubresSettings) {
        gSubresPatternRva = uintptr_t(found - game); gSubresSettingsRva = uintptr_t(reinterpret_cast<uint8_t*>(gSubresSettings) - game);
        std::snprintf(line, sizeof(line), "subres_found pattern_rva=0x%llx settings_rva=0x%llx expected=%d\r\n", (unsigned long long)gSubresPatternRva,
            (unsigned long long)gSubresSettingsRva, int(gSubresPatternRva == 0x2ae3e2 && gSubresSettingsRva == 0x2dd6e08));
    } else std::snprintf(line, sizeof(line), "subres_not_found matches=%d\r\n", count);
    logRaw(line);
}
// 0 written or unchanged, 1 no settings yet, 2 window size differs,
// 3 fault, 4 restoration relinquished (no current ownership).
int subresWrite(int** global, bool enable, int w, int h, int dispW, int dispH, int* seenW, int* seenH, bool* changed) noexcept {
    __try {
        auto* s = reinterpret_cast<uint8_t*>(*global);
        if (!s) { if (!enable) gSubresLease={}; return 1; }
        int* const window = reinterpret_cast<int*>(s + 0x20);
        int* const sub = reinterpret_cast<int*>(s + 0x60);
        *seenW = window[0]; *seenH = window[1];
        if (enable && (*seenW != dispW || *seenH != dispH)) return 2;
        const SubresValues current{sub[0],sub[1],sub[2]};
        SubresValues target{1,w,h};
        auto next=gSubresLease; // trivially copyable, no SEH unwinding
        const bool write=enable ? next.apply(reinterpret_cast<uintptr_t>(s),current,target) :
            next.restore(reinterpret_cast<uintptr_t>(s),current,target);
        if (write) {
            if (!target.enabled) sub[0]=0; // disable before restoring inactive dimensions
            sub[1]=target.width; sub[2]=target.height;
            if (target.enabled) sub[0]=target.enabled;
            *changed=true;
        }
        gSubresLease=next;
        return !enable&&!write?4:0;
    } __except (EXCEPTION_EXECUTE_HANDLER) { gSubresLease={}; return 3; }
}
void subresRestore() noexcept {
    if (!gSubresSettings || !gSubresLease.object) return;
    int seenW=0,seenH=0;bool changed=false;
    const int result=subresWrite(gSubresSettings,false,0,0,0,0,&seenW,&seenH,&changed);
    char line[100];std::snprintf(line,sizeof(line),"subres_restore result=%d restored=%d\r\n",result,changed?1:0);
    logRaw(line);
}
// Every Present: asks the engine for the render size of the chosen mode.
void subresApply() noexcept {
    subresFind();
    const UINT dw = gDisplayW.load(std::memory_order_relaxed), dh = gDisplayH.load(std::memory_order_relaxed);
    if (!gSubresSettings || !dw || !dh) return;
    const int w = int(engineRenderSize(dw, gCfg.scale)), h = int(engineRenderSize(dh, gCfg.scale));
    if (!w || !h || w >= int(dw) || h >= int(dh)) return;
    int seenW = 0, seenH = 0; bool changed = false;
    const int r = subresWrite(gSubresSettings, true, w, h, int(dw), int(dh), &seenW, &seenH, &changed);
    char line[160];
    if (r == 0 && changed && gSubresSetLogs < 16) {
        ++gSubresSetLogs;
        std::snprintf(line, sizeof(line), "subres_set render=%dx%d window=%dx%d\r\n", w, h, seenW, seenH); logRaw(line);
    } else if (r >= 2 && gSubresWindowLogs < 4) {
        ++gSubresWindowLogs;
        std::snprintf(line, sizeof(line), "subres_refused reason=%s game_window=%dx%d display=%ux%u\r\n", r == 2 ? "window" : "fault", seenW, seenH, dw, dh); logRaw(line);
    }
}

DXGI_FORMAT unormOf(DXGI_FORMAT f) noexcept {
    switch (f) {
    case DXGI_FORMAT_B8G8R8A8_TYPELESS: case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: return DXGI_FORMAT_B8G8R8A8_UNORM;
    case DXGI_FORMAT_R8G8B8A8_TYPELESS: case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: return DXGI_FORMAT_R8G8B8A8_UNORM;
    case DXGI_FORMAT_R10G10B10A2_TYPELESS: case DXGI_FORMAT_R10G10B10A2_UNORM: return DXGI_FORMAT_R10G10B10A2_UNORM;
    default: return DXGI_FORMAT_UNKNOWN;
    }
}
void subresSkip(const char* why) noexcept {
    if (gR->subresSkipLogs >= 12) return;
    ++gR->subresSkipLogs;
    char line[96]; std::snprintf(line, sizeof(line), "subres_skip reason=%s\r\n", why); logRaw(line);
}
bool ensureSubres() noexcept {
    if (gR->subresFailed) return false;
    if (gR->subresInCs && gR->subresOutCs && gR->subresCb) return true;
    ComPtr<ID3DBlob> a, b;
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 16; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    if (FAILED(D3DCompile(kSubresInShader, sizeof(kSubresInShader) - 1, "fc4_subres_in", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, a.GetAddressOf(), nullptr)) ||
        FAILED(D3DCompile(kSubresOutShader, sizeof(kSubresOutShader) - 1, "fc4_subres_out", nullptr, nullptr, "main", "cs_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, b.GetAddressOf(), nullptr)) ||
        FAILED(gR->device->CreateComputeShader(a->GetBufferPointer(), a->GetBufferSize(), nullptr, gR->subresInCs.ReleaseAndGetAddressOf())) ||
        FAILED(gR->device->CreateComputeShader(b->GetBufferPointer(), b->GetBufferSize(), nullptr, gR->subresOutCs.ReleaseAndGetAddressOf())) ||
        FAILED(gR->device->CreateBuffer(&bd, nullptr, gR->subresCb.ReleaseAndGetAddressOf()))) {
        gR->subresFailed = true; logRaw("subres_failed compile\r\n"); return false;
    }
    return true;
}
// A UNORM view of a game texture, kept while the texture stays the same.
ID3D11ShaderResourceView* subresView(ID3D11Texture2D* t, DXGI_FORMAT f, ComPtr<ID3D11Texture2D>& cacheTex, ComPtr<ID3D11ShaderResourceView>& cache) noexcept {
    if (cacheTex.Get() == t && cache) return cache.Get();
    cacheTex.Reset(); cache.Reset();
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; vd.Format = f; vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; vd.Texture2D.MipLevels = 1;
    if (FAILED(gR->device->CreateShaderResourceView(t, &vd, cache.GetAddressOf()))) return nullptr;
    cacheTex = t;
    return cache.Get();
}
bool ensureSubresResult(DXGI_FORMAT f, UINT w, UINT h) noexcept {
    if (gR->subresResult) {
        D3D11_TEXTURE2D_DESC d{}; gR->subresResult->GetDesc(&d);
        if (d.Format == f && d.Width == w && d.Height == h) return true;
        gR->subresResult.Reset(); gR->subresResultUav.Reset();
    }
    UINT support = 0;
    if (FAILED(gR->device->CheckFormatSupport(f, &support)) || !(support & D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW)) {
        char line[64]; std::snprintf(line, sizeof(line), "subres_failed no_uav format=%u\r\n", unsigned(f)); logRaw(line);
        gR->subresFailed = true; return false;
    }
    D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_UNORDERED_ACCESS;
    if (FAILED(gR->device->CreateTexture2D(&d, nullptr, gR->subresResult.GetAddressOf())) ||
        FAILED(gR->device->CreateUnorderedAccessView(gR->subresResult.Get(), nullptr, gR->subresResultUav.GetAddressOf()))) {
        gR->subresResult.Reset(); gR->subresResultUav.Reset(); gR->subresFailed = true; logRaw("subres_failed result\r\n"); return false;
    }
    return true;
}
// At the motion pass of an armed frame: motion and depth for DLSS.
void subresPrepare() noexcept {
    gR->subresPrepared = false; // a subsequent failed capture must not reuse the previous prepared inputs
    if (gR->controller.mode() != Mode::armed || !gR->decision.jitter || !gR->depthSrv || !gR->engineCb) return;
    if (gCfg.jitter && !gR->jitteredThisFrame) { ++gR->st.unjitteredFrames; return; }
    const UINT dw = outputWidth(), dh = outputHeight();
    if (gR->width >= dw || gR->height >= dh ||
        gR->width != engineRenderSize(dw, gCfg.scale) || gR->height != engineRenderSize(dh, gCfg.scale)) {
        subresSkip("engine_extent"); return;
    }
    if (gR->output && !sameSizedResources(gR->width, gR->height, dw, dh,
        gR->sizedW, gR->sizedH, gR->sizedOutW, gR->sizedOutH)) {
        subresSkip("stale_geometry"); return;
    }
    if (FAILED(ensureProgram()) || FAILED(ensureSized()) || !gR->colorCopy || !gR->colorUav || !gR->outputSrv) { subresSkip("resources"); return; }
    Inside inside;
    SegScope seg(segDlss);
    dispatchPrepare(gR->ctx.Get());
    gR->subresPrepared = true; ++gR->subresPreparedFrames;
}
bool hdrCopy(int i, ID3D11Resource* src, DXGI_FORMAT view) noexcept;
// Pass 275: edge probe of the Moteur route (blue band at the bottom and
// right). Four times per run, the bottom 16 rows and right 16 columns of the
// game's small picture, of the game's own enlarged picture and of ours are
// copied to staging textures and read a few frames later without waiting:
// mean colour of the 2 outermost rows/columns against 4 rows/columns further
// in. Tells whether a band comes from the engine or from our DLSS output.
struct EdgeProbe {
    ComPtr<ID3D11Texture2D> strip[3][2]; // source (0 small, 1 game enlarged, 2 ours) x (0 bottom, 1 right)
    DXGI_FORMAT format[3]{};
    bool pending{}; unsigned shots{}, waits{}; uint64_t frame{};
} gEdge;
constexpr uint64_t kEdgeShotRuns[]{240, 1200, 3600, 9000};
bool edgeCopy(ID3D11Texture2D* src, int k) noexcept {
    if (!src) return false;
    D3D11_TEXTURE2D_DESC d{}; realDesc(src, &d);
    if (d.Width < 32 || d.Height < 32 || d.SampleDesc.Count != 1) return false;
    for (int e = 0; e < 2; ++e) {
        D3D11_TEXTURE2D_DESC t{}; t.Width = e ? 16 : d.Width; t.Height = e ? d.Height : 16; t.MipLevels = t.ArraySize = t.SampleDesc.Count = 1;
        t.Format = d.Format; t.Usage = D3D11_USAGE_STAGING; t.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        gEdge.strip[k][e].Reset();
        if (FAILED(gR->device->CreateTexture2D(&t, nullptr, gEdge.strip[k][e].GetAddressOf()))) return false;
        const D3D11_BOX box = e ? D3D11_BOX{d.Width - 16, 0, 0, d.Width, d.Height, 1} : D3D11_BOX{0, d.Height - 16, 0, d.Width, d.Height, 1};
        oCopySubresourceRegion(gR->ctx.Get(), gEdge.strip[k][e].Get(), 0, 0, 0, 0, src, 0, &box);
    }
    gEdge.format[k] = d.Format;
    return true;
}
void edgeMean(const D3D11_MAPPED_SUBRESOURCE& m, UINT w, UINT h, bool right, bool outer, DXGI_FORMAT f, int rgb[3]) noexcept {
    const bool bgra = f == DXGI_FORMAT_B8G8R8A8_TYPELESS || f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB;
    // outer: the 2 rows/columns at the screen edge; inner: 4 rows/columns 10..13 from it.
    const UINT from = outer ? 14 : 2, to = outer ? 16 : 6;
    uint64_t sum[3]{}, n = 0;
    for (UINT y = 0; y < h; ++y) for (UINT x = 0; x < w; ++x) {
        const UINT along = right ? x : y;
        if (along < from || along >= to) continue;
        const auto* p = static_cast<const uint8_t*>(m.pData) + size_t(y) * m.RowPitch + size_t(x) * 4;
        sum[0] += bgra ? p[2] : p[0]; sum[1] += p[1]; sum[2] += bgra ? p[0] : p[2]; ++n;
    }
    for (int i = 0; i < 3; ++i) rgb[i] = n ? int(sum[i] / n) : -1;
}
void edgePoll() noexcept {
    if (!gEdge.pending || !oMap || !oUnmap) return;
    if (gR->frameNo < gEdge.frame + 3) return;
    static const char* const names[3]{"small", "game_enlarged", "ours"};
    bool ready = true;
    for (int k = 0; k < 3 && ready; ++k) for (int e = 0; e < 2 && ready; ++e) {
        if (!gEdge.strip[k][e]) continue;
        D3D11_MAPPED_SUBRESOURCE m{};
        const HRESULT hr = oMap(gR->ctx.Get(), gEdge.strip[k][e].Get(), 0, D3D11_MAP_READ, D3D11_MAP_FLAG_DO_NOT_WAIT, &m);
        if (hr == DXGI_ERROR_WAS_STILL_DRAWING) { ready = false; break; }
        if (SUCCEEDED(hr)) oUnmap(gR->ctx.Get(), gEdge.strip[k][e].Get(), 0);
    }
    if (!ready && ++gEdge.waits < 120) return;
    for (int k = 0; k < 3; ++k) {
        int v[2][2][3]{};
        bool ok = true;
        for (int e = 0; e < 2; ++e) {
            if (!gEdge.strip[k][e]) { ok = false; break; }
            D3D11_TEXTURE2D_DESC t{}; gEdge.strip[k][e]->GetDesc(&t);
            D3D11_MAPPED_SUBRESOURCE m{};
            if (FAILED(oMap(gR->ctx.Get(), gEdge.strip[k][e].Get(), 0, D3D11_MAP_READ, 0, &m))) { ok = false; break; }
            edgeMean(m, t.Width, t.Height, e == 1, true, gEdge.format[k], v[e][0]);
            edgeMean(m, t.Width, t.Height, e == 1, false, gEdge.format[k], v[e][1]);
            oUnmap(gR->ctx.Get(), gEdge.strip[k][e].Get(), 0);
        }
        if (!ok) continue;
        char line[256]; std::snprintf(line, sizeof(line),
            "subres_edges shot=%u frame=%llu src=%s bottom_edge=%d,%d,%d bottom_inner=%d,%d,%d right_edge=%d,%d,%d right_inner=%d,%d,%d\r\n",
            gEdge.shots, (unsigned long long)gEdge.frame, names[k], v[0][0][0], v[0][0][1], v[0][0][2], v[0][1][0], v[0][1][1], v[0][1][2],
            v[1][0][0], v[1][0][1], v[1][0][2], v[1][1][0], v[1][1][1], v[1][1][2]);
        logRaw(line);
    }
    for (auto& a : gEdge.strip) for (auto& t : a) t.Reset();
    gEdge.pending = false; gEdge.waits = 0;
}
// The game has drawn its enlarged picture: DLSS replaces it. why: what triggered it.
void subresRun(const char* why) noexcept {
    Inside inside;
    gR->subresRan = true;
    edgePoll();
    ComPtr<ID3D11Texture2D> smallTex = gR->subresSmall, largeTex = gR->subresLarge;
    const UINT draws = gR->subresLargeDraws;
    gR->subresLarge.Reset();
    if (!gR->subresPrepared || !draws || !gR->subresEnlarged) return; // preserve native output
    if (!smallTex || !largeTex || !gBackend || !gR->colorCopy || !gR->colorUav || !gR->depth || !gR->motion ||
        !gR->output || !gR->outputSrv || !sameSizedResources(gR->width, gR->height, outputWidth(), outputHeight(),
            gR->sizedW, gR->sizedH, gR->sizedOutW, gR->sizedOutH)) { subresSkip("invalidated_inputs"); return; }
    if (!ensureSubres()) return;
    D3D11_TEXTURE2D_DESC sd{}, ld{}; realDesc(smallTex.Get(), &sd); realDesc(largeTex.Get(), &ld);
    if (sd.Width != gR->width || sd.Height != gR->height || ld.Width != outputWidth() || ld.Height != outputHeight()) { subresSkip("sizes"); return; }
    const DXGI_FORMAT sf = unormOf(sd.Format), lf = unormOf(ld.Format);
    if (sf == DXGI_FORMAT_UNKNOWN || lf == DXGI_FORMAT_UNKNOWN || !ensureSubresResult(lf, ld.Width, ld.Height)) { subresSkip("formats"); return; }
    ID3D11ShaderResourceView* smallView = subresView(smallTex.Get(), sf, gR->subresSmallViewTex, gR->subresSmallView);
    ID3D11ShaderResourceView* largeView = (ld.BindFlags & D3D11_BIND_SHADER_RESOURCE) ? subresView(largeTex.Get(), lf, gR->subresLargeViewTex, gR->subresLargeView) : nullptr;
    if (!smallView) { subresSkip("small_view"); return; }
    auto* c = gR->ctx.Get();
    const bool edgeShot = !gEdge.pending && gEdge.shots < 4 && std::strcmp(why, "present") != 0 && gR->subresRuns >= kEdgeShotRuns[gEdge.shots] &&
        edgeCopy(smallTex.Get(), 0) && edgeCopy(largeTex.Get(), 1); // before our picture replaces the game's
    SegScope seg(segDlss);
    struct alignas(16) P { UINT w, h, keepAlpha, encode; };
    const UINT encode = gR->subresLargeSrgb && !gR->subresSmallSrgb ? 1u : !gR->subresLargeSrgb && gR->subresSmallSrgb ? 2u : 0u;
    {
        const P p{gR->width, gR->height, 0, 0};
        c->UpdateSubresource(gR->subresCb.Get(), 0, nullptr, &p, 0, 0);
        ComputeScope scope(c);
        ID3D11ShaderResourceView* srvs[]{smallView};
        ID3D11Buffer* cbs[]{gR->subresCb.Get(), nullptr};
        ID3D11UnorderedAccessView* uavs[]{gR->colorUav.Get(), nullptr};
        c->CSSetShader(gR->subresInCs.Get(), nullptr, 0);
        c->CSSetShaderResources(0, 1, srvs);
        c->CSSetConstantBuffers(0, 2, cbs);
        c->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
        c->Dispatch((gR->width + 7) / 8, (gR->height + 7) / 8, 1);
    }
    BackendInputs in{};
    in.color = gR->colorCopy.Get(); in.depth = gR->depth.Get(); in.motion = gR->motion.Get(); in.output = gR->output.Get();
    in.width = gR->width; in.height = gR->height;
    in.physicalDesc = realDesc;
    if (gCfg.jitter) {
        in.rasterX=gR->decision.offset.x; in.rasterY=gR->decision.offset.y;
        in.jitterX=in.rasterX*gCfg.jitterSignX; in.jitterY=in.rasterY*gCfg.jitterSignY;
    }
    in.mvScaleX = float(gR->width); in.mvScaleY = float(gR->height);
    in.reset = gR->decision.reset; in.frameTimeMs = gR->frameMs;
    ++gR->st.evaluations;
    gpuMark(1);
    const LONGLONG ngx0 = qpcNow();
    const HRESULT hr = gBackend->evaluate(c, in);
    if (gR->gpuSampling) gCpu.ngx += qpcNow() - ngx0;
    gpuMark(2);
    gR->st.lastBackend = hr;
    if (FAILED(hr)) { gR->backendFailed = true; return; }
    applyPost(c);
    {
        const P p{ld.Width, ld.Height, largeView ? 1u : 0u, encode};
        c->UpdateSubresource(gR->subresCb.Get(), 0, nullptr, &p, 0, 0);
        ComputeScope scope(c, true);
        ID3D11ShaderResourceView* srvs[]{gR->outputSrv.Get(), largeView};
        ID3D11Buffer* cbs[]{gR->subresCb.Get(), nullptr};
        ID3D11UnorderedAccessView* uavs[]{gR->subresResultUav.Get(), nullptr};
        c->CSSetShader(gR->subresOutCs.Get(), nullptr, 0);
        c->CSSetShaderResources(0, 2, srvs);
        c->CSSetConstantBuffers(0, 2, cbs);
        c->CSSetUnorderedAccessViews(0, 2, uavs, nullptr);
        c->Dispatch((ld.Width + 7) / 8, (ld.Height + 7) / 8, 1);
        scope.unbindPrivateViews();
        // Copy before restoring the original RTV, with CS reads/writes detached.
        c->CopyResource(largeTex.Get(), gR->subresResult.Get());
        // The HDR shader compares exact output pixels against a pre-UI reference.
        // Only promote the reference if the captured compose output is the very
        // small texture consumed by this successful SR dispatch.
        if (gHdrCapture && gHdrCap.stamp.matches(gR->lastChain,gR->frameNo) &&
            gHdrCap.fresh[0] && gHdrCap.fresh[2] && gHdrCap.composeOutput.Get() == smallTex.Get()) {
            gHdrCap.fresh[2] = false;
            // The Present fallback may already contain the native HUD.
            // Do not promote it into the pre-interface HDR reference.
            if(std::strcmp(why,"present")!=0)hdrCopy(2, gR->subresResult.Get(), lf);
        }
    }
    gR->published = true; ++gR->st.copies; ++gR->subresRuns;
    if (edgeShot && edgeCopy(largeTex.Get(), 2)) { gEdge.pending = true; gEdge.frame = gR->frameNo; ++gEdge.shots; }
    // Present fallback may already contain HUD. Never take it as a pre-HUD candidate.
    if(std::strcmp(why,"present")!=0)captureWarpCandidate(largeTex.Get(),LatewarpCapture::Seam::engineEnlarge);
    if (gR->subresRunLogs < 8) {
        ++gR->subresRunLogs;
        char line[224]; std::snprintf(line, sizeof(line), "subres_run why=%s large_draws=%u render=%ux%u small_fmt=%u output=%ux%u large_fmt=%u alpha=%d encode=%u\r\n",
            why, draws, sd.Width, sd.Height, unsigned(sd.Format), ld.Width, ld.Height, unsigned(ld.Format), largeView ? 1 : 0, encode);
        logRaw(line);
    }
}
// Every target binding of a frame after the motion pass, before the game's
// own call. Finds the small picture and the enlarged one; a new binding after
// the enlarge draw runs DLSS while the enlarged picture is still the target.
void subresTargets(UINT n, ID3D11RenderTargetView* const* rtv, ID3D11DepthStencilView* dsv) noexcept {
    if (!gR->motionSeen || gR->subresRan) return;
    if (gR->subresLarge) {
        if (gR->subresLargeDraws) { subresRun("bind"); return; }
        gR->subresLarge.Reset(); // bound but never drawn into: not the enlarge
    }
    UINT count = 0;
    for (UINT i = 0; rtv && i < n && i < D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT; ++i) if (rtv[i]) ++count;
    if (!count || !rtv[0]) return;
    ComPtr<ID3D11Resource> res; rtv[0]->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> tex;
    if (!res || FAILED(res.As(&tex))) return;
    D3D11_TEXTURE2D_DESC d{}; realDesc(tex.Get(), &d);
    D3D11_RENDER_TARGET_VIEW_DESC vd{}; rtv[0]->GetDesc(&vd);
    const bool srgb = vd.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB || vd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
    const bool ldr = unormOf(d.Format) != DXGI_FORMAT_UNKNOWN && d.SampleDesc.Count == 1 &&
        d.ArraySize == 1 && d.MipLevels == 1 && d.Usage == D3D11_USAGE_DEFAULT &&
        vd.ViewDimension == D3D11_RTV_DIMENSION_TEXTURE2D && vd.Texture2D.MipSlice == 0;
    if (gR->subresRtLogs < 40 && d.Width >= 640) {
        ++gR->subresRtLogs;
        char line[160]; std::snprintf(line, sizeof(line), "subres_rt n=%u fmt=%u view=%u size=%ux%u dsv=%d scene=%ux%u\r\n", count, unsigned(d.Format), unsigned(vd.Format),
            d.Width, d.Height, dsv ? 1 : 0, gR->width, gR->height);
        logRaw(line);
    }
    if (!ldr || dsv) return;
    // Do not end scene jitter on a small unrelated LDR target. Only a
    // render-size finished-picture candidate or its full-size destination
    // can be the SubResolution seam.
    const auto picture = subresPicture(d.Width,d.Height,gR->width,gR->height,
        outputWidth(),outputHeight(),count,gR->subresSmall.Get()!=nullptr);
    if (picture == SubresPicture::unrelated) return;
    // Pass 275: a render-size LDR target does not end the scene jitter any
    // more. In the 2026-12-13 Moteur trial one (BGRA8, no depth) came right
    // after the motion pass, BEFORE the depth-tested HDR passes (RGBA16 +
    // main depth) and before the anchor: those passes ran unjittered over a
    // jittered depth, the mismatch that gave the old bottom bar (Pass 200-205)
    // and the blue band at the bottom and right of the screen with Moteur.
    // The anchor ends the jitter, as with Enhanced; the enlarged picture is
    // the safety net for a frame whose anchor was not recognised.
    if (picture == SubresPicture::renderPicture) { gR->subresSmall = tex; gR->subresSmallSrgb = srgb; }
    else if (picture == SubresPicture::outputPicture) {
        if (!gR->postAnchor) { gR->postAnchor = true; refreshViewports(); ++gR->subresLateJitterEnds; }
        gR->subresLarge = tex; gR->subresLargeDraws = 0; gR->subresLargeSrgb = srgb;
    }
}
// Size alone is insufficient: require the actual small texture at PS t0,
// a fullscreen-like draw, the expected RTV and full viewport/scissor.
// This is a conservative admission discriminator, not shader identity proof.
bool subresEnlargeDraw() noexcept {
    if (!gR->fsDraw || !gR->subresSmall || !gR->subresLarge) return false;
    auto* c = gR->ctx.Get();
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    c->OMGetRenderTargets(1, rtv.GetAddressOf(), dsv.GetAddressOf());
    ComPtr<ID3D11Resource> target;
    if (rtv) rtv->GetResource(target.GetAddressOf());
    if (dsv || target.Get() != gR->subresLarge.Get()) return false;
    ComPtr<ID3D11ShaderResourceView> srv;
    c->PSGetShaderResources(0, 1, srv.GetAddressOf());
    if (!srv) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{}; srv->GetDesc(&sd);
    if (sd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || sd.Texture2D.MostDetailedMip != 0) return false;
    ComPtr<ID3D11Resource> source; srv->GetResource(source.GetAddressOf());
    if (source.Get() != gR->subresSmall.Get()) return false;
    UINT n = 1; D3D11_VIEWPORT vp{}; c->RSGetViewports(&n, &vp);
    if (n != 1) return false;
    ComPtr<ID3D11RasterizerState> state; c->RSGetState(state.GetAddressOf());
    D3D11_RASTERIZER_DESC desc{}; if (state) state->GetDesc(&desc);
    D3D11_RECT rect{};
    if (desc.ScissorEnable) { n = 1; c->RSGetScissorRects(&n, &rect); if (n != 1) return false; }
    return fullOutputRaster({vp.TopLeftX, vp.TopLeftY, vp.Width, vp.Height, vp.MinDepth, vp.MaxDepth},
        outputWidth(), outputHeight(), desc.ScissorEnable != FALSE,
        {rect.left, rect.top, rect.right, rect.bottom});
}
void subresDraw() noexcept {
    if (!gR->subresLarge) return;
    if (gR->subresLargeDraws) { subresRun("draw"); return; }
    if (!subresEnlargeDraw()) {
        subresSkip("enlarge_source_or_raster");
        gR->subresLarge.Reset();
        return;
    }
    gR->subresLargeDraws = 1;
    if (!gR->subresEnlarged) { gR->subresEnlarged = true; ++gR->subresEnlargedFrames; }
}

void swapPublishedScene() noexcept;
void oPSSetShaderResourcesNoHook(UINT slot, ID3D11ShaderResourceView* v) noexcept {
    if (oPSSetShaderResources) oPSSetShaderResources(gR->ctx.Get(), slot, 1, &v); else gR->ctx->PSSetShaderResources(slot, 1, &v);
}
void swapSmallViews() noexcept;
void swapFullViews() noexcept;
// ---------------------------------------------------------------- DLSS: screen-size constants (Pass 224)
// Scene passes drawn into render-scale targets compute texel positions from the
// game's screen-size constants (pairs W,H or 1/W,1/H for display and half size).
// Constant buffers written by the game are mirrored on the CPU when they hold
// such a pair; for a draw into a render-scale target, a patched copy (sizes at
// render scale) is bound in place of the original, restored after the draw.
struct CbShadow { std::vector<uint32_t> data; uint32_t gen{}; ComPtr<ID3D11Buffer> twin; uint32_t twinGen{}; UINT width{}; };
std::unordered_map<ID3D11Buffer*, CbShadow> gCb; // identity only, render thread
void cameraNoteUpload(ID3D11Resource* r, const void* data, UINT width) noexcept;
struct CbShadowSlot;
struct CbPending { void* data{}; UINT width{}; void* real{}; CbShadowSlot* slot{}; }; // real: the driver's mapping when data is a shadow (Pass 238)
// Pass 238: a constant buffer mapped with WRITE_DISCARD is handed to the game
// as a cached CPU copy; at Unmap it is written to the driver's
// write-combined mapping in one go and scanned for size pairs from the copy.
// Reading the mapping itself (uncached) cost CPU time on every update.
// Pass 291: a buffer whose updates never held a screen size for kCbColdAfter
// updates in a row goes "cold": the game writes it straight to the driver's
// mapping again (no copy, no scan), as without the mod, and only one update in
// kCbRecheck is still copied and scanned. A size seen on a re-check pins the
// buffer as watched for the session. Camera-sized buffers are never cold.
struct CbShadowSlot { std::vector<uint32_t> data; uint32_t quiet{}; uint16_t skip{}; bool cold{}, pinned{}; };
constexpr uint32_t kCbColdAfter = 2048;
constexpr uint16_t kCbRecheck = 32;
std::unordered_map<ID3D11Resource*, CbShadowSlot> gCbShadow;
unsigned gCbCold = 0, gCbColdSkips = 0, gCbPinned = 0; // Pass 291 counters (cpu_split)
// Pass 280: constant buffers mapped and not yet unmapped, usually one or two.
// A small table instead of a hash map: no node allocation per Map/Unmap
// (about 3000 of each per frame in play). Full: the buffer is not tracked
// and the game writes straight to the driver's mapping, as without the mod.
struct CbMappedTable {
    struct Entry { ID3D11Resource* r; CbPending p; };
    Entry e[16]{}; unsigned n{};
    bool empty() const noexcept { return !n; }
    CbPending* find(ID3D11Resource* r) noexcept { for (unsigned i = 0; i < n; ++i) if (e[i].r == r) return &e[i].p; return nullptr; }
    CbPending* add(ID3D11Resource* r) noexcept {
        if (CbPending* p = find(r)) return p;
        if (n == 16) return nullptr;
        e[n] = Entry{r, {}}; return &e[n++].p;
    }
    void erase(ID3D11Resource* r) noexcept { for (unsigned i = 0; i < n; ++i) if (e[i].r == r) { e[i] = e[--n]; return; } }
} gCbMapped;
unsigned gCbPatchedBuffers = 0;
ID3D11Buffer* constantBuffer(ID3D11Resource* r, UINT* width) noexcept {
    if (!r) return nullptr;
    D3D11_RESOURCE_DIMENSION dim{}; r->GetType(&dim);
    if (dim != D3D11_RESOURCE_DIMENSION_BUFFER) return nullptr;
    auto* b = static_cast<ID3D11Buffer*>(r);
    D3D11_BUFFER_DESC d{}; b->GetDesc(&d);
    if (!(d.BindFlags & D3D11_BIND_CONSTANT_BUFFER) || d.ByteWidth > 65536) return nullptr;
    *width = d.ByteWidth; return b;
}
// Replaces size pairs in place; returns how many pairs were changed.
unsigned patchSizes(uint32_t* words, size_t n) noexcept {
    const UINT W = gDisplayW.load(std::memory_order_relaxed), H = gDisplayH.load(std::memory_order_relaxed);
    if (!W || !H) return 0;
    const float sizes[2][2]{{float(W), float(H)}, {float(W / 2), float(H / 2)}};
    const float scaled[2][2]{{float(scaledSize(W)), float(scaledSize(H))}, {float(scaledSize(W / 2)), float(scaledSize(H / 2))}};
    unsigned count = 0;
    for (size_t i = 0; i + 1 < n; ++i) {
        float x, y; std::memcpy(&x, words + i, 4); std::memcpy(&y, words + i + 1, 4);
        for (int k = 0; k < 2; ++k) {
            const auto& sz = sizes[k];
            const float sw = scaled[k][0], sh = scaled[k][1];
            float nx = 0, ny = 0;
            if (words[i] == uint32_t(sz[0]) && words[i + 1] == uint32_t(sz[1])) {
                // integer pair: texel coordinates for ld (Pass 225)
                words[i] = uint32_t(sw); words[i + 1] = uint32_t(sh); ++count; ++i; break;
            }
            if (x == sz[0] && y == sz[1]) { nx = sw; ny = sh; }
            else if (x > 0 && y > 0 && std::fabs(x * sz[0] - 1.f) < 1e-4f && std::fabs(y * sz[1] - 1.f) < 1e-4f) { nx = 1.f / sw; ny = 1.f / sh; }
            else continue;
            std::memcpy(words + i, &nx, 4); std::memcpy(words + i + 1, &ny, 4);
            ++count; ++i; break;
        }
    }
    return count;
}
// Pass 239: cheap test run before the copy and the full scan. A pair can be
// patched only where its first word is W or W/2 (integer or float bits) or
// close to 1/W or 2/W; a buffer with no such word gives patchSizes() == 0.
// The reciprocal window is twice patchSizes' tolerance, so nothing it would
// patch is missed.
struct SizeFilter { UINT W{}, H{}; uint32_t bits[4]{}; float lo[2]{}, hi[2]{}; };
SizeFilter gSizeFilter;
bool mayHoldSize(const uint32_t* words, size_t n) noexcept {
    const UINT W = gDisplayW.load(std::memory_order_relaxed), H = gDisplayH.load(std::memory_order_relaxed);
    if (!W || !H || n < 2) return false;
    SizeFilter& f = gSizeFilter;
    if (f.W != W || f.H != H) {
        const float a = float(W), b = float(W / 2);
        f.bits[0] = W; f.bits[1] = W / 2; std::memcpy(&f.bits[2], &a, 4); std::memcpy(&f.bits[3], &b, 4);
        f.lo[0] = (1.f - 2e-4f) / a; f.hi[0] = (1.f + 2e-4f) / a; f.lo[1] = (1.f - 2e-4f) / b; f.hi[1] = (1.f + 2e-4f) / b;
        f.W = W; f.H = H;
    }
    const uint32_t b0 = f.bits[0], b1 = f.bits[1], b2 = f.bits[2], b3 = f.bits[3];
    const float lo0 = f.lo[0], hi0 = f.hi[0], lo1 = f.lo[1], hi1 = f.hi[1];
    size_t i = 0;
#if defined(_M_X64) || defined(__SSE2__)
    // Pass 280: four words at a time (same tests as below; NaN compares false
    // in both). The game updates about 3000 constant buffers per frame.
    {
        const __m128i B0 = _mm_set1_epi32(int(b0)), B1 = _mm_set1_epi32(int(b1)), B2 = _mm_set1_epi32(int(b2)), B3 = _mm_set1_epi32(int(b3));
        const __m128 L0 = _mm_set1_ps(lo0), H0 = _mm_set1_ps(hi0), L1 = _mm_set1_ps(lo1), H1 = _mm_set1_ps(hi1);
        for (; i + 5 <= n; i += 4) { // words i..i+3, all below n - 1
            const __m128i v = _mm_loadu_si128(reinterpret_cast<const __m128i*>(words + i));
            const __m128i eq = _mm_or_si128(_mm_or_si128(_mm_cmpeq_epi32(v, B0), _mm_cmpeq_epi32(v, B1)),
                                            _mm_or_si128(_mm_cmpeq_epi32(v, B2), _mm_cmpeq_epi32(v, B3)));
            const __m128 x = _mm_castsi128_ps(v);
            const __m128 in = _mm_or_ps(_mm_and_ps(_mm_cmpge_ps(x, L0), _mm_cmple_ps(x, H0)),
                                        _mm_and_ps(_mm_cmpge_ps(x, L1), _mm_cmple_ps(x, H1)));
            if (_mm_movemask_ps(_mm_or_ps(in, _mm_castsi128_ps(eq)))) return true;
        }
    }
#endif
    for (; i + 1 < n; ++i) {
        const uint32_t w = words[i];
        if (w == b0 || w == b1 || w == b2 || w == b3) return true;
        float x; std::memcpy(&x, &w, 4);
        if ((x >= lo0 && x <= hi0) || (x >= lo1 && x <= hi1)) return true;
    }
    return false;
}
unsigned gCbSkipped = 0, gCbScanned = 0; // Pass 239 counters, logged in cpu_split
std::vector<uint32_t> gCbScratch; // render thread only (Pass 238: no allocation per update)
// Returns false when the update cannot hold a screen size (Pass 291 uses it).
bool noteConstants(ID3D11Buffer* b, const void* data, UINT width) noexcept {
    try {
        const size_t n = width / 4;
        if (!mayHoldSize(static_cast<const uint32_t*>(data), n)) { ++gCbSkipped; if (!gCb.empty()) gCb.erase(b); return false; }
        ++gCbScanned;
        gCbScratch.resize(n);
        std::memcpy(gCbScratch.data(), data, n * 4);
        if (!patchSizes(gCbScratch.data(), n)) { if (!gCb.empty()) gCb.erase(b); return true; }
        auto& sh = gCb[b];
        if (!sh.twin) ++gCbPatchedBuffers;
        sh.data.swap(gCbScratch); sh.width = width; ++sh.gen;
    } catch (...) {}
    return true;
}
HRESULT STDMETHODCALLTYPE hkMap(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub, D3D11_MAP type, UINT flags, D3D11_MAPPED_SUBRESOURCE* m) {
    CpuHook cpu(cpuConst);
    HRESULT hr;
    { CpuOrig o; hr = oMap(c, r, sub, type, flags, m); }
    if (SUCCEEDED(hr) && m && m->pData && (gCfg.quality || cameraWatching()) && (type == D3D11_MAP_WRITE_DISCARD || type == D3D11_MAP_WRITE_NO_OVERWRITE || type == D3D11_MAP_WRITE) && onRender(c)) {
        UINT w = 0;
        // Pass 289: without DLSS upscaling, only the camera uploads get a CPU shadow (Frame Warp reads them).
        if (constantBuffer(r, &w) && (gCfg.quality || (type == D3D11_MAP_WRITE_DISCARD && !sub && fc4fw::cameraUploadBytes(w)))) {
            try {
                const bool discard = type == D3D11_MAP_WRITE_DISCARD && !sub && w >= 16 && w % 4 == 0;
                CbShadowSlot* sh = nullptr;
                bool direct = false;
                if (discard) {
                    if (gCbShadow.size() > 4096 && gCbMapped.n == 0) { gCbShadow.clear(); gCbCold = 0; }
                    sh = &gCbShadow[r];
                    // Pass 291: cold buffer, written directly except one update in kCbRecheck.
                    if (sh->cold && gCfg.quality && ++sh->skip < kCbRecheck) { ++gCbColdSkips; sh = nullptr; direct = true; }
                    else sh->skip = 0;
                }
                if (CbPending* slot = direct ? nullptr : gCbMapped.add(r)) {
                    CbPending p{m->pData, w, nullptr, sh};
                    if (sh) {
                        sh->data.resize(w / 4); // contents undefined after DISCARD: nothing to preserve
                        p.real = m->pData; p.data = sh->data.data(); m->pData = sh->data.data();
                    }
                    *slot = p;
                }
            } catch (...) {}
        }
    }
    vtAfterMap(r, sub, type, m, hr);
    if(gCfg.latewarpCapture&&onRender(c)&&SUCCEEDED(hr))gR->warpCamera.noteMap(c,r,sub,type,FC4_CALLER(),gR->warpCameraAttempts<24&&!gR->warpBoundaryRefused?gR->frameNo:0);
    return hr;
}
void STDMETHODCALLTYPE hkUnmap(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub) {
    if(onRender(c)&&(gCfg.latewarpCapture||gHdrCapture)){gR->warpHistoricalJoin.noteWrite(r);if(gCfg.latewarpCapture)gR->warpCapture.noteWrite(r);}
    CpuHook cpu(cpuConst);
    vtBeforeUnmap(r, sub);
    // Not onRender(): a shadow handed out at Map must reach the driver even
    // if the runtime died or is inside its own work in between.
    if (gR && owner() && c == gR->ctx.Get() && !gCbMapped.empty()) {
        if (const CbPending* found = gCbMapped.find(r)) {
            const CbPending it = *found;
            gCbMapped.erase(r);
            if (it.real) {
                std::memcpy(it.real, it.data, it.width); // the game's data reaches the driver first
                if (onRender(c)) cameraNoteUpload(r, it.data, it.width);
                if(gCfg.latewarpCapture&&onRender(c))
                    gR->warpCamera.noteShadowBeforeUnmap(c,r,sub,it.data,it.width,
                        gR->warpCameraAttempts<24&&!gR->warpBoundaryRefused?gR->frameNo:0);
            }
            if (onRender(c) && gCfg.quality) {
                const bool held = noteConstants(static_cast<ID3D11Buffer*>(r), it.data, it.width);
                if (CbShadowSlot* sh = it.slot) { // Pass 291: cold / pinned bookkeeping
                    if (held) {
                        sh->quiet = 0;
                        if (sh->cold) { sh->cold = false; sh->pinned = true; ++gCbPinned; if (gCbCold) --gCbCold; }
                    } else if (!sh->cold && !sh->pinned && ++sh->quiet >= kCbColdAfter && !fc4fw::cameraUploadBytes(it.width)) {
                        sh->cold = true; ++gCbCold;
                    }
                }
            }
        }
    }
    { CpuOrig o; oUnmap(c, r, sub); }
    if(gCfg.latewarpCapture&&onRender(c))gR->warpCamera.noteUnmap(c,r,sub,FC4_CALLER(),gR->warpCameraAttempts<24&&!gR->warpBoundaryRefused?gR->frameNo:0);
}
void STDMETHODCALLTYPE hkUpdateSubresource(ID3D11DeviceContext* c, ID3D11Resource* r, UINT sub, const D3D11_BOX* box, const void* data, UINT pitch, UINT depth) {
    CpuHook cpu(cpuConst);
    data = vtUpdateData(r, sub, box, data);
    { CpuOrig o; oUpdateSubresource(c, r, sub, box, data, pitch, depth); }
    if(!gCfg.latewarpCapture&&onRender(c)&&gHdrCapture)gR->warpHistoricalJoin.noteWrite(r);
    if(gCfg.latewarpCapture&&onRender(c)){gR->warpCapture.noteWrite(r);gR->warpHistoricalJoin.noteWrite(r);if(!sub&&!box&&data)gR->warpCamera.noteFullUpdate(c,r,FC4_CALLER(),data,gR->warpCameraAttempts<24&&!gR->warpBoundaryRefused?gR->frameNo:0);else gR->warpCamera.noteOpaqueWrite(c,r);}
    if (!box && data && gCfg.quality && onRender(c)) {
        UINT w = 0;
        if (auto* b = constantBuffer(r, &w)) { noteConstants(b, data, w); if (!sub) cameraNoteUpload(r, data, w); }
    } else if (!box && !sub && data && onRender(c) && cameraWatching()) {
        UINT w = 0;
        if (constantBuffer(r, &w)) cameraNoteUpload(r, data, w);
    }
}
// Pass 239: VS/PS constant buffers bound on the render context, by slot
// (identity only, no reference), so that a draw into a render-scale target
// no longer reads all 2 x 14 slots back (28 AddRef/Release per draw). Checked
// against the real bindings on the first 4096 swaps and then on 1 swap in
// 128; any difference turns the tracking off for the session (full read-back
// as before), e.g. if the game binds through the *SetConstantBuffers1 calls.
enum { cbTrackLearning, cbTrackOn, cbTrackOff };
int gCbTrack = cbTrackLearning;
unsigned gCbTrackChecks = 0;
const char* cbTrackState() noexcept { return gCbTrack == cbTrackOn ? "on" : gCbTrack == cbTrackOff ? "off" : "learning"; }
inline void noteBoundCb(int stage, ID3D11DeviceContext* c, UINT start, UINT n, ID3D11Buffer* const* b) noexcept {
    // Every call on the render context, ours included (tInside), so the
    // table always matches what the context holds.
    if (!gCfg.quality || !gR || c != gR->ctx.Get()) return;
    for (UINT i = 0; i < n && start + i < D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT; ++i) gBoundCb[stage][start + i] = b ? b[i] : nullptr;
}
void STDMETHODCALLTYPE hkVSSetConstantBuffers(ID3D11DeviceContext* c, UINT start, UINT n, ID3D11Buffer* const* b) {
    oVSSetConstantBuffers(c, start, n, b); noteBoundCb(1, c, start, n, b);
}
void STDMETHODCALLTYPE hkPSSetConstantBuffers(ID3D11DeviceContext* c, UINT start, UINT n, ID3D11Buffer* const* b) {
    oPSSetConstantBuffers(c, start, n, b); noteBoundCb(0, c, start, n, b);
}
void cbTrackMismatch(int stage, UINT slot) noexcept {
    if (gCbTrack == cbTrackOff) return;
    gCbTrack = cbTrackOff;
    char line[96]; std::snprintf(line, sizeof(line), "quality_cb_track off stage=%s slot=%u checks=%u\r\n", stage ? "vs" : "ps", slot, gCbTrackChecks); logRaw(line);
}
void swapScaledConstantsStage(int stage) noexcept;
void swapScaledConstants() noexcept {
    if (gCb.empty()) return;
    swapScaledConstantsStage(0); swapScaledConstantsStage(1);
}
void swapScaledConstantsStage(int stage) noexcept {
    constexpr UINT kSlots = D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT;
    ID3D11Buffer* cbs[kSlots]{};
    ++gCbTrackChecks;
    if (gCbTrack != cbTrackOn || (gCbTrackChecks & 127) == 0) {
        if (stage) gR->ctx->VSGetConstantBuffers(0, kSlots, cbs); else gR->ctx->PSGetConstantBuffers(0, kSlots, cbs);
        if (gCbTrack != cbTrackOff) {
            for (UINT i = 0; i < kSlots; ++i) if (cbs[i] != gBoundCb[stage][i]) { cbTrackMismatch(stage, i); break; }
            if (gCbTrack == cbTrackLearning && gCbTrackChecks >= 4096) {
                gCbTrack = cbTrackOn; logRaw("quality_cb_track on\r\n");
            }
        }
    } else {
        // Only the slots whose bound buffer has a patched copy are read back.
        for (UINT i = 0; i < kSlots; ++i) {
            ID3D11Buffer* t = gBoundCb[stage][i];
            if (!t || gCb.find(t) == gCb.end()) continue;
            if (stage) gR->ctx->VSGetConstantBuffers(i, 1, &cbs[i]); else gR->ctx->PSGetConstantBuffers(i, 1, &cbs[i]);
            if (cbs[i] != t) {
                cbTrackMismatch(stage, i);
                for (UINT j = 0; j <= i; ++j) if (cbs[j]) cbs[j]->Release();
                swapScaledConstantsStage(stage); return; // full read-back
            }
        }
    }
    for (UINT i = 0; i < D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT; ++i) {
        if (!cbs[i]) continue;
        auto it = gCb.find(cbs[i]);
        UINT w = 0;
        if (it == gCb.end() || !constantBuffer(cbs[i], &w) || w != it->second.width) { cbs[i]->Release(); continue; }
        auto& sh = it->second;
        if (!sh.twin) {
            D3D11_BUFFER_DESC d{}; d.ByteWidth = sh.width; d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
            if (FAILED(gR->device->CreateBuffer(&d, nullptr, sh.twin.GetAddressOf()))) { cbs[i]->Release(); continue; }
            sh.twinGen = sh.gen - 1;
        }
        if (sh.twinGen != sh.gen) { oUpdateSubresource(gR->ctx.Get(), sh.twin.Get(), 0, nullptr, sh.data.data(), 0, 0); sh.twinGen = sh.gen; }
        ID3D11Buffer* t = sh.twin.Get();
        if (stage) gR->ctx->VSSetConstantBuffers(i, 1, &t); else gR->ctx->PSSetConstantBuffers(i, 1, &t);
        gR->cbOriginal[stage][i] = cbs[i]; gR->cbMask[stage] |= 1u << i; // reference kept until restored
        if (gR->cbLines < 48) {
            static std::unordered_map<const void*, UINT> told;
            auto& m = told[gR->currentPS];
            const UINT bit = 1u << (i + 16 * stage);
            if (!(m & bit)) {
                m |= bit; ++gR->cbLines;
                uint32_t id = 0;
                { std::lock_guard<std::mutex> lock(gPsIdMutex); auto jt = gPsId.find(gR->currentPS); if (jt != gPsId.end()) id = jt->second; }
                char line[96]; std::snprintf(line, sizeof(line), "quality_constants ps=%08x %s slot=%u bytes=%u\r\n", id, stage ? "vs" : "ps", i, sh.width); logRaw(line);
            }
        }
    }
}
void restoreConstants() noexcept {
    for (int stage = 0; stage < 2; ++stage) {
        for (UINT i = 0; i < D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT; ++i) {
            if (!(gR->cbMask[stage] & (1u << i))) continue;
            if (stage) gR->ctx->VSSetConstantBuffers(i, 1, &gR->cbOriginal[stage][i]);
            else gR->ctx->PSSetConstantBuffers(i, 1, &gR->cbOriginal[stage][i]);
            gR->cbOriginal[stage][i]->Release(); gR->cbOriginal[stage][i] = nullptr;
        }
        gR->cbMask[stage] = 0;
    }
}
void roleDraw() noexcept;
void swapScaledConstants() noexcept;
void stencilForDraw() noexcept;
// Pass 291: a draw that may write depth or stencil into the stand-in makes it
// differ from the scaled-up source: the twin then gets its own fill again.
void standInWriteCheck() noexcept {
    ComPtr<ID3D11DepthStencilState> state; UINT ref = 0;
    gR->ctx->OMGetDepthStencilState(state.GetAddressOf(), &ref);
    if (!state) { gR->fullDepthTouched = true; return; } // default state writes depth
    D3D11_DEPTH_STENCIL_DESC d{}; state->GetDesc(&d);
    if ((d.DepthEnable && d.DepthWriteMask != D3D11_DEPTH_WRITE_MASK_ZERO) || (d.StencilEnable && d.StencilWriteMask)) gR->fullDepthTouched = true;
}
void hdrBeforeCompose() noexcept;
void hdrAfterCompose() noexcept;
void cameraBind() noexcept;
void beforeDraw() noexcept {
    ++gR->frameDraws;
    if (gR->mainBound && gCam.camFrame != gR->frameNo && cameraWatching()) cameraBind(); // Pass 289, 299
    if (gCfg.subres) subresDraw();
    if (!gR->stencilPending.empty()) stencilForDraw();
    if (gR->standInBound && !gR->fullDepthTouched) standInWriteCheck(); // Pass 291
    roleDraw();
    if (!gR->fullPhase && gR->targetScaled && gR->sceneStarted) swapScaledConstants();
    if (gR->fullPhase) swapPublishedScene();
    else if (gR->fullSizeSlots && gR->targetScaled && gDiag != 1) swapSmallViews();
    else if (gR->targetFull && gR->sceneStarted && gDiag != 3) swapFullViews();
    if(gR->currentRole==roleCompose){
        // Observe the source even if the alternate presenter refused to
        // start. Do NOT set gHdrCapture or change final post/presentation.
        bool probe=gCfg.latewarpCapture&&gR->published&&gDx12.load(std::memory_order_relaxed)&&
            gHdrOn.load(std::memory_order_relaxed)&&!gPostFinal.load(std::memory_order_relaxed)&&
            (gR->warpHdrProbeFrames<8||gR->warpHdrProbeFrame==gR->frameNo);
        if(probe&&gR->warpHdrProbeFrame!=gR->frameNo){gR->warpHdrProbeFrame=gR->frameNo;++gR->warpHdrProbeFrames;}
        if(gHdrCapture||probe)hdrBeforeCompose();
    }
    gR->warpComposePending=gCfg.latewarpCapture&&!gCfg.subres&&gR->published&&gR->currentRole==roleCompose;
    // Pass 289: the frame's first compose draw gives the Frame Warp its picture without HUD.
    if (gR->currentRole == roleCompose && gR->published && !gCfg.subres && gFw && gFw->hudlessFrame != gR->frameNo && cameraObserving())
        gFw->composePending = true;
}
bool inList(ID3D11PixelShader* const* list, UINT n, ID3D11PixelShader* ps) noexcept {
    for (UINT i = 0; i < n; ++i) if (list[i] == ps) return true;
    return false;
}
// Pass 252: a draw of an unlisted shader after the motion pass that reads the
// last anchor's HDR scene texture at t0. Adopted as the anchor if it was
// adopted before (and published), or if the previous armed frame missed;
// shaders seen reading the scene before the listed anchor are never adopted.
constexpr unsigned kStructuralAfter = 120;
// Full-extent single-mip RGBA16 texture other than the main depth: the HDR scene.
bool sceneShaped(ID3D11Resource* res) noexcept {
    ComPtr<ID3D11Texture2D> tex;
    if (!res || res == gR->mainDepth.Get() || FAILED(res->QueryInterface(IID_PPV_ARGS(tex.GetAddressOf())))) return false;
    D3D11_TEXTURE2D_DESC d{}; realDesc(tex.Get(), &d);
    return (d.Format == DXGI_FORMAT_R16G16B16A16_FLOAT || d.Format == DXGI_FORMAT_R16G16B16A16_TYPELESS) &&
        d.Width == gR->width && d.Height == gR->height && d.MipLevels == 1 && d.ArraySize == 1 &&
        d.SampleDesc.Count == 1 && d.Usage == D3D11_USAGE_DEFAULT;
}
// Pass 270 (e14d18b0 trial, 17:13 local): with Pass 267 the first shot no
// longer pixelated, but after switching the game's shadows (soft <-> Ultra)
// leaves and distant landscape shimmered in both: cdc0d2c3 and df5f15eb were
// adopted at their first draw because they draw into the listed anchor's
// target, where the earlier trials adopted 6aa862e8 (after one miss). They are
// earlier passes of the same chain: DLSS ran before the real anchor and the
// passes in between worked on the jittered, already upscaled image. The
// immediate route by target is off; its matches are only logged
// (anchor_target_match) to compare with what is adopted after a miss.
constexpr bool kAnchorTargetNow = false;
uint32_t psIdOf(ID3D11PixelShader* ps) noexcept;
void noteTargetMatch(ID3D11PixelShader* ps) noexcept {
    if (gR->targetMatchCount >= 16 || inList(gR->targetMatches, gR->targetMatchCount, ps)) return;
    gR->targetMatches[gR->targetMatchCount++] = ps;
    char line[64]; std::snprintf(line, sizeof(line), "anchor_target_match ps=%08x\r\n", psIdOf(ps)); logRaw(line);
}
uint32_t psIdOf(ID3D11PixelShader* ps) noexcept {
    std::lock_guard<std::mutex> lock(gPsIdMutex);
    auto it = gPsId.find(ps);
    return it != gPsId.end() ? it->second : 0u;
}
ComPtr<ID3D11Resource> boundTarget0() noexcept {
    ComPtr<ID3D11RenderTargetView> rtv; gR->ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
    ComPtr<ID3D11Resource> res;
    if (rtv) rtv->GetResource(res.GetAddressOf());
    return res;
}
bool drawsIntoAnchorTarget() noexcept {
    if (!gR->anchorRtCount) return false;
    const auto res = boundTarget0();
    if (!res) return false;
    for (UINT i = 0; i < gR->anchorRtCount; ++i) if (gR->anchorRts[i].Get() == res.Get()) return true;
    return false;
}
void noteAnchorTarget() noexcept { // the hash-listed anchor is being drawn
    const auto res = boundTarget0();
    if (!res) return;
    for (UINT i = 0; i < gR->anchorRtCount; ++i) if (gR->anchorRts[i].Get() == res.Get()) return;
    gR->anchorRts[gR->anchorRtNext] = res;
    gR->anchorRtNext = (gR->anchorRtNext + 1) % 4;
    if (gR->anchorRtCount < 4) ++gR->anchorRtCount;
}
// Pass 267: anchors adopted in earlier launches (shader hash ids). Render thread only.
struct LearnedAnchors { uint32_t ids[64]{}; UINT n{}; bool loaded{}; wchar_t path[320]{}; } gLearned;
void saveLearned() noexcept {
    if (!gLearned.path[0]) return;
    FILE* f = nullptr;
    if (_wfopen_s(&f, gLearned.path, L"w") || !f) return;
    for (UINT i = 0; i < gLearned.n; ++i) std::fprintf(f, "%08x\n", gLearned.ids[i]);
    std::fclose(f);
}
void loadLearned() noexcept {
    if (gLearned.loaded) return;
    gLearned.loaded = true;
    if (!fc4menu::workFolderPath(gLearned.path, 280)) { gLearned.path[0] = 0; return; }
    wcscat_s(gLearned.path, L"\\anchors-learned-v2.txt"); // Pass 270: v1 may hold anchors adopted by target (shimmer)
    FILE* f = nullptr;
    if (!_wfopen_s(&f, gLearned.path, L"r") && f) {
        unsigned id = 0;
        while (gLearned.n < 64 && std::fscanf(f, "%x", &id) == 1) if (id) gLearned.ids[gLearned.n++] = id;
        std::fclose(f);
    }
    char line[64]; std::snprintf(line, sizeof(line), "anchors_learned loaded=%u\r\n", gLearned.n); logRaw(line);
}
bool isLearned(uint32_t id) noexcept {
    for (UINT i = 0; id && i < gLearned.n; ++i) if (gLearned.ids[i] == id) return true;
    return false;
}
void learnAnchor(ID3D11PixelShader* ps) noexcept {
    const uint32_t id = psIdOf(ps);
    if (!id || isLearned(id) || gLearned.n >= 64) return;
    gLearned.ids[gLearned.n++] = id;
    saveLearned();
}
void forgetLearned(uint32_t id) noexcept {
    UINT k = 0;
    for (UINT i = 0; i < gLearned.n; ++i) if (gLearned.ids[i] != id) gLearned.ids[k++] = gLearned.ids[i];
    if (k != gLearned.n) { gLearned.n = k; saveLearned(); }
}
bool adoptAnchor(ID3D11PixelShader* ps) noexcept {
    const bool structural = gR->noHashFrames >= kStructuralAfter;
    if (!gR->motionSeen || gR->anchorSeen || (!gR->lastScene && !structural)) return false;
    if (gR->fsDraw) ++gR->fsAfterMotion;
    else if (gR->adoptChecks >= 256) return false;
    else ++gR->adoptChecks;
    ComPtr<ID3D11ShaderResourceView> srv; gR->ctx->PSGetShaderResources(0, 1, srv.GetAddressOf());
    if (!srv) return false;
    ComPtr<ID3D11Resource> res; srv->GetResource(res.GetAddressOf());
    const bool readsLast = res.Get() == gR->lastScene.Get();
    const bool shaped = !readsLast && sceneShaped(res.Get());
    if (readsLast) ++gR->readsScene; else if (shaped) ++gR->readsShaped;
    if (inList(gR->preReaders, gR->preReaderCount, ps)) return false;
    if (structural) {
        if (res.Get() != gR->lastScene.Get() && !sceneShaped(res.Get())) return false;
        if (!gR->structuralLogged) {
            gR->structuralLogged = true;
            char line[64]; std::snprintf(line, sizeof(line), "anchor_structural frames=%u\r\n", gR->noHashFrames); logRaw(line);
        }
    } else if (!readsLast && !shaped) return false; // Pass 265: or another scene-shaped texture
    const bool known = inList(gR->adopted, gR->adoptedCount, ps);
    // Pass 267: why an unknown reader is adopted at its first draw.
    const char* why = known ? "known" : structural ? "structural" : gR->lastMissed ? "after_miss" :
        inList(gR->missCandidates, gR->missCandidateCount, ps) ? "candidate" : nullptr;
    if (!why) {
        loadLearned();
        const bool sig = gR->fsDraw && readsLast && drawsIntoAnchorTarget();
        if (isLearned(psIdOf(ps))) why = "learned";
        else if (sig && kAnchorTargetNow && !gR->sigAmbiguous) { why = "anchor_target"; gR->adoptedBySig = true; }
        else {
            if (sig && kAnchorTargetNow) gR->frameReaderSig = true;
            else if (sig) noteTargetMatch(ps);
            if (gR->frameReaderCount < 8 && !inList(gR->frameReaders, gR->frameReaderCount, ps)) gR->frameReaders[gR->frameReaderCount++] = ps;
            return false;
        }
    }
    gR->adoptedThisFrame = ps;
    // Pass 270: kept across launches only when found the safe way (after a miss, or as a
    // reader of an anchorless frame), never structural (1f572a8b, main menu) or by target.
    gR->adoptedKeep = !std::strcmp(why, "after_miss") || !std::strcmp(why, "candidate");
    if (!known && gR->adoptLogs < 32) { // Pass 265: new adoptions only (known ones fill the log every frame)
        ++gR->adoptLogs;
        char line[128]; std::snprintf(line, sizeof(line), "anchor_adopted ps=%08x known=0 why=%s fs=%d\r\n", psIdOf(ps), why, int(gR->fsDraw)); logRaw(line);
    }
    return true;
}
// Pass 264: an adopted anchor came before the listed anchor in one frame: it
// is a scene reader of the normal chain, never an anchor (Pass 257 shimmer).
void dropFrom(ID3D11PixelShader** list, UINT& n, ID3D11PixelShader* ps) noexcept {
    UINT k = 0;
    for (UINT i = 0; i < n; ++i) if (list[i] != ps) list[k++] = list[i];
    for (UINT i = k; i < n; ++i) list[i] = nullptr;
    n = k;
}
void unadopt(ID3D11PixelShader* ps) noexcept {
    dropFrom(gR->adopted, gR->adoptedCount, ps);
    forgetLearned(psIdOf(ps)); // Pass 267
    dropFrom(gR->missCandidates, gR->missCandidateCount, ps);
    if (gR->preReaderCount < 32 && !inList(gR->preReaders, gR->preReaderCount, ps)) gR->preReaders[gR->preReaderCount++] = ps;
    if (gR->unadoptLogs < 16) {
        ++gR->unadoptLogs;
        uint32_t id = 0;
        { std::lock_guard<std::mutex> lock(gPsIdMutex); auto it = gPsId.find(ps); if (it != gPsId.end()) id = it->second; }
        char line[64]; std::snprintf(line, sizeof(line), "anchor_unadopted ps=%08x\r\n", id); logRaw(line);
    }
}
void roleDraw() noexcept {
    auto* ps = gR->currentPS;
    if (!ps) return;
    if (gR->currentRole == roleNone) {
        if (adoptAnchor(ps)) { onAnchor(); if (!gR->postAnchor) { gR->postAnchor = true; refreshViewports(); } }
        return;
    }
    // Defend against a stale cache (state swapped by a third party).
    ComPtr<ID3D11PixelShader> bound; gR->ctx->PSGetShader(bound.GetAddressOf(), nullptr, nullptr);
    if (bound.Get() != ps) { gR->currentPS = bound.Get(); gR->currentRole = roleOf(bound.Get()); return; }
    const bool motion = gR->currentRole == roleMotion;
    if (motion) { if (!gR->motionSeen) captureMotion(); }
    else if (!gR->anchorSeen) {
        if (gR->currentRole == roleAnchor) noteAnchorTarget(); // Pass 267: before onAnchor rebinds anything
        gR->anchorByHash = true; onAnchor();
    }
    if (!motion) gR->hashDrawnThisFrame = true;
    // Pass 264: the listed anchor after an adopted one. Pass 270: the listed compose
    // too (it follows the anchor of the normal chain; firing frames draw neither).
    if ((gR->currentRole == roleAnchor || gR->currentRole == roleCompose) && gR->adoptedThisFrame) gR->listedAfterAdopt = true;
    if (!motion && !gR->postAnchor) { gR->postAnchor = true; refreshViewports(); }
}
// ---- DLSS Quality, before the anchor: small twins (Pass 217).
// Trial on 27f26c8: shadows came out as large semi-transparent copies of the
// scene, hair and fur showed the sky, distant foliage was blocky. The scene's
// compute outputs stay full size (Pass 216), and the passes drawing into
// render-scale targets read them by pixel position (Load at SV_Position):
// they see the top-left 2/3 of the texture, magnified. Such a draw now reads
// a render-scale copy, refreshed when the texture was written since.
void markSmallDirty(ID3D11Resource* r) noexcept {
    if (!r || gR->smallTwins.empty()) return;
    auto it = gR->smallTwins.find(r);
    if (it != gR->smallTwins.end()) it->second.dirty = true;
}
void markSmallDirtyView(ID3D11View* v) noexcept {
    if (!v || gR->smallTwins.empty()) return;
    ComPtr<ID3D11Resource> r; v->GetResource(r.GetAddressOf());
    markSmallDirty(r.Get());
}
ID3D11ShaderResourceView* smallSrv(ID3D11DeviceContext* c, ID3D11ShaderResourceView* v) noexcept {
    ComPtr<ID3D11Resource> r; v->GetResource(r.GetAddressOf());
    if (!r) return nullptr;
    auto it = gR->smallTwins.find(r.Get());
    if (it == gR->smallTwins.end()) {
        ComPtr<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC d{}; UINT lw = 0, lh = 0; bool marked = false;
        if (!sizesOf(r.Get(), t, d, lw, lh, marked) || marked) return nullptr;
        if (gR->smallTwins.size() >= 32) { gR->smallViews.clear(); gR->smallTwins.clear(); }
        Render::SmallTwin st{}; st.game = r;
        D3D11_TEXTURE2D_DESC sd = d; sd.Width = scaledSize(d.Width); sd.Height = scaledSize(d.Height);
        sd.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET; sd.MiscFlags = 0;
        HRESULT hr = blitFormat(d) == DXGI_FORMAT_UNKNOWN ? E_INVALIDARG : oCreateTexture2D(gR->device.Get(), &sd, nullptr, st.tex.GetAddressOf());
        if (SUCCEEDED(hr)) { const uint32_t logical = (d.Width & 0xffff) | (d.Height << 16); st.tex->SetPrivateData(kRenderScaled, sizeof(logical), &logical); }
        else st.failed = true;
        if (gR->smallLines < 24) {
            ++gR->smallLines;
            char line[160]; std::snprintf(line, sizeof(line), "quality_small_twin full=%ux%u small=%ux%u fmt=%d bind=0x%x hr=0x%08lx\r\n", d.Width, d.Height, sd.Width, sd.Height, int(d.Format), d.BindFlags, static_cast<unsigned long>(hr));
            logRaw(line);
        }
        it = gR->smallTwins.emplace(r.Get(), std::move(st)).first;
    }
    auto& st = it->second;
    if (st.failed) return nullptr;
    if (st.dirty || st.frame != gR->frameNo) {
        SegScope seg(segFillSmall);
        ensureDepthBlit(); // its point sampler
        gR->blitPoint = true;
        const bool copied = scaledCopy(c, st.tex.Get(), 0, 0, 0, r.Get(), 0, nullptr, false);
        gR->blitPoint = false;
        if (!copied) { st.failed = true; return nullptr; }
        st.dirty = false; st.frame = gR->frameNo; ++gR->fillsSmall;
    }
    auto vit = gR->smallViews.find(v);
    if (vit != gR->smallViews.end() && vit->second.res.Get() == r.Get()) return static_cast<ID3D11ShaderResourceView*>(vit->second.twin.Get());
    if (gR->smallViews.size() >= 256) gR->smallViews.clear();
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; v->GetDesc(&vd);
    ComPtr<ID3D11ShaderResourceView> out;
    if (FAILED(oCreateShaderResourceView(gR->device.Get(), st.tex.Get(), &vd, out.GetAddressOf()))) return nullptr;
    Render::ViewTwin vt{}; vt.game = v; vt.res = r; vt.twin = out;
    gR->smallViews[v] = std::move(vt);
    return out.Get();
}
void swapSmallViews() noexcept {
    for (UINT i = 0; i < 16; ++i) {
        if (!(gR->fullSizeSlots & (1u << i))) continue;
        ID3D11ShaderResourceView* v = nullptr;
        gR->ctx->PSGetShaderResources(i, 1, &v);
        if (!v) continue;
        ID3D11ShaderResourceView* out = nullptr;
        { Inside inside; out = smallSrv(gR->ctx.Get(), v); }
        if (out) {
            oPSSetShaderResourcesNoHook(i, out);
            gR->swappedOriginal[i] = v; gR->swappedMask |= 1u << i; // reference kept until restored
            continue;
        }
        v->Release();
    }
}
// Before the anchor, a pass drawing into a full-size target (render target
// and UAV texture kept at its size, e.g. a shadow or lighting mask) runs at
// full size and reads by pixel position: its render-scale inputs are read
// through full-size twins refreshed for this draw (Pass 220). Read directly,
// they put a 1.5x magnified copy of the scene in the mask: the ghost
// shadows of trials 27f26c8 to 990617b.
void swapFullViews() noexcept {
    ID3D11ShaderResourceView* views[16]{};
    gR->ctx->PSGetShaderResources(0, 16, views);
    for (UINT i = 0; i < 16; ++i) {
        if (!views[i]) continue;
        ID3D11ShaderResourceView* out = twinSrvForCompute(gR->ctx.Get(), views[i]);
        if (out) {
            oPSSetShaderResourcesNoHook(i, out);
            gR->swappedOriginal[i] = views[i]; gR->swappedMask |= 1u << i;
            continue;
        }
        views[i]->Release();
    }
}
void STDMETHODCALLTYPE hkPSSetShaderResources(ID3D11DeviceContext* c, UINT start, UINT n, ID3D11ShaderResourceView* const* views) {
    CpuHook cpu(cpuBind);
    { CpuOrig o; oPSSetShaderResources(c, start, n, views); }
    if (!gCfg.quality || !onRender(c)) return;
    for (UINT i = 0; i < n && start + i < 16; ++i) {
        const UINT bit = 1u << (start + i);
        if (views && hasMark(views[i], kFullSizeRead)) gR->fullSizeSlots |= bit; else gR->fullSizeSlots &= ~bit;
    }
}
// DLSS Quality, after the anchor: every pixel-shader view of a render-scale
// texture is replaced by its full-size twin for this draw (the published
// scene's twin holds the DLSS output).
void swapPublishedScene() noexcept {
    ID3D11ShaderResourceView* views[16]{};
    gR->ctx->PSGetShaderResources(0, 16, views);
    for (UINT i = 0; i < 16; ++i) {
        if (!views[i]) continue;
        ID3D11ShaderResourceView* out = nullptr;
        { Inside inside; out = twinSrv(gR->ctx.Get(), views[i]); }
        if (out) {
            oPSSetShaderResourcesNoHook(i, out);
            gR->swappedOriginal[i] = views[i]; gR->swappedMask |= 1u << i; // reference kept until restored
            continue;
        }
        views[i]->Release();
    }
}
void restoreConstants() noexcept;
// Weapon sight/bow/laser roles are not the opaque first-person mesh.
// In a bounded diagnostic, distinguish a depth-bound sight from a UI
// texture and record actual restricted depth viewports as separate leads.
void observeForegroundCandidate(ID3D11DeviceContext* c,ID3D11VertexShader* vs,UINT role) noexcept {
    if(!vs||gR->warpForegroundLogs>=gR->warpForegroundSeen.size())return;
    const bool sight=(role&14u)!=0;
    if(!sight&&(!gR->mainBound||!gR->vpValid||!warpRestrictedDepthViewport(gR->vps,gR->vpCount)))return;
    unsigned char digest[32]{};UINT bytes=sizeof(digest);
    if(FAILED(vs->GetPrivateData(kWarpTailShaderTag,&bytes,digest))||bytes!=sizeof(digest))return;
    for(unsigned i=0;i<gR->warpForegroundLogs;++i)if(!std::memcmp(gR->warpForegroundSeen[i].data(),digest,32))return;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT count=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;c->RSGetViewports(&count,vp);
    const bool restricted=warpRestrictedDepthViewport(vp,count);
    if(!sight&&!restricted)return;
    ComPtr<ID3D11DepthStencilView> depth;ID3D11RenderTargetView* rt[8]{};
    c->OMGetRenderTargets(8,rt,depth.GetAddressOf());
    ComPtr<ID3D11Resource> dres;if(depth)depth->GetResource(dres.GetAddressOf());
    unsigned targets=0;DXGI_FORMAT fmt=DXGI_FORMAT_UNKNOWN;
    for(unsigned i=0;i<8;++i)if(rt[i]){++targets;if(i==0){D3D11_RENDER_TARGET_VIEW_DESC rd{};rt[i]->GetDesc(&rd);fmt=rd.Format;}rt[i]->Release();}
    ComPtr<ID3D11DepthStencilState> ds;UINT stencil=0;c->OMGetDepthStencilState(ds.GetAddressOf(),&stencil);
    D3D11_DEPTH_STENCIL_DESC sd{};if(ds)ds->GetDesc(&sd);
    const bool depthWrite=depth&&(!ds||(sd.DepthEnable&&sd.DepthWriteMask==D3D11_DEPTH_WRITE_MASK_ALL));
    const bool main=dres&&dres.Get()==gR->mainDepth.Get();
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    unsigned char pd[32]{};UINT size=sizeof(pd);
    const bool knownPs=ps&&SUCCEEDED(ps->GetPrivateData(kWarpTailShaderTag,&size,pd))&&size==sizeof(pd);
    auto hex=[](const unsigned char* p,char* out)noexcept{
        constexpr char h[]="0123456789abcdef";for(unsigned i=0;i<32;++i){out[i*2]=h[p[i]>>4];out[i*2+1]=h[p[i]&15];}out[64]=0;
    };
    char vsha[65]{},psha[65]{};hex(digest,vsha);if(knownPs)hex(pd,psha);
    std::memcpy(gR->warpForegroundSeen[gR->warpForegroundLogs++].data(),digest,32);
    char line[480];std::snprintf(line,sizeof(line),"latewarp_foreground_lead frame=%llu ordinal=%u vs=%s ps=%s sight_role=%u depth_bound=%d main_depth=%d depth_write=%d restricted_viewport=%d viewports=%u rt_count=%u rt0_format=%d candidate_only no_pixel_ownership\r\n",
        static_cast<unsigned long long>(gR->frameNo),unsigned(gR->frameDraws),vsha,knownPs?psha:"unknown",role,depth?1:0,main?1:0,depthWrite?1:0,restricted?1:0,count,targets,int(fmt));logRaw(line);
    if(restricted)for(UINT i=0;i<count;++i)if(warpRestrictedDepthViewport(vp+i,1)){
        std::snprintf(line,sizeof(line),"latewarp_foreground_viewport frame=%llu ordinal=%u index=%u min=%.9g max=%.9g candidate_only\r\n",
            static_cast<unsigned long long>(gR->frameNo),unsigned(gR->frameDraws),i,double(vp[i].MinDepth),double(vp[i].MaxDepth));logRaw(line);
    }
}
void observeWarpTail() noexcept {
    if(!gCfg.latewarpCapture)return;
    const bool tail=gR->warpCapture.state()==LatewarpCapture::State::candidate;
    if(!tail&&gR->warpColorAttempts>=32)return;
    if((gR->mainBound||gR->published||tail)&&gR->warpHudProducerFrames<24&&gR->warpHudProducerFrame!=gR->frameNo){
        gR->warpHudProducerFrame=gR->frameNo;++gR->warpHudProducerFrames;
    }
    UINT role=0;
    const bool producers=gR->warpHudProducerFrame==gR->frameNo&&gR->warpHudProducerFrames;
    ComPtr<ID3D11VertexShader> vs;
    if(producers){
        gR->ctx->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        UINT bytes=sizeof(role);
        if(!vs||FAILED(vs->GetPrivateData(kWarpHudVertexTag,&bytes,&role))||bytes!=sizeof(role))role=0;
    }
    if(!tail&&!producers)return;
    Inside inside;std::uint64_t epoch=0;
    if(!warpQueryReady(epoch)){rejectWarpBoundary();return;}
    if(producers){
        observeForegroundCandidate(gR->ctx.Get(),vs.Get(),role);
        gR->warpCapture.noteHudProducer(gR->ctx.Get(),gR->frameNo,role,realDesc);
    }
    if(tail)gR->warpCapture.noteDraw(gR->ctx.Get(),gR->fsDraw,realDesc);
    if(!gWarpQueries.clearSince(epoch))rejectWarpBoundary();
}
// Historical traces show compose RT0 (BGRA8) immediately consumed by
// Final Blit t0 into the selected backbuffer. Re-establish the actual
// resource identity on THIS build/frame, never use archived resource IDs.
void observeHistoricalComposeJoin(bool issued) noexcept {
    auto& join=gR->warpHistoricalJoin;
    const bool diagnostic=gCfg.latewarpCapture&&
        (gR->warpHistoricalAttempts<32||gR->warpHistoricalFrame==gR->frameNo);
    // HDR reconstruction needs this join even when Frame Warp is disabled.
    const bool hdrReference=gHdrCapture&&!gCfg.subres&&gHdrCap.fresh[0]&&
        (gHdrCap.stamp.pending||gHdrCap.stamp.matches(gR->lastChain,gR->frameNo));
    if((!diagnostic&&!hdrReference)||!issued||!gR->published||!gR->lastChainOurs||!gR->lastChain||!gR->fsDraw){join.clear();return;}
    auto* c=gR->ctx.Get();
    // Avoid expensive state queries on ordinary geometry.
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    unsigned char digest[32]{};UINT bytes=sizeof(digest);
    const auto role=ps&&SUCCEEDED(ps->GetPrivateData(kWarpTailShaderTag,&bytes,digest))&&bytes==sizeof(digest)?
        historicalTailRole(digest):HistoricalTailRole::unknown;
    if(role!=HistoricalTailRole::compose&&role!=HistoricalTailRole::finalBlit){join.clear();return;}
    if(role==HistoricalTailRole::finalBlit&&!join.pending())return;
    Inside inside;std::uint64_t epoch=0;
    if(!warpQueryReady(epoch)){rejectWarpBoundary();return;}
    ID3D11RenderTargetView* views[8]{};ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(8,views,depth.GetAddressOf());
    ComPtr<ID3D11RenderTargetView> rtv;unsigned count=0;
    for(unsigned i=0;i<8;++i)if(views[i]){++count;if(!i)rtv=views[i];views[i]->Release();}
    if(!rtv||depth||(role==HistoricalTailRole::finalBlit&&count!=1)){join.clear();return;}
    D3D11_RENDER_TARGET_VIEW_DESC rd{};rtv->GetDesc(&rd);
    ComPtr<ID3D11Resource> target;ComPtr<ID3D11Texture2D> tex;
    rtv->GetResource(target.GetAddressOf());
    if(rd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||rd.Texture2D.MipSlice||!target||FAILED(target.As(&tex))){join.clear();return;}
    D3D11_TEXTURE2D_DESC td{};realDesc(tex.Get(),&td);
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT n=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;c->RSGetViewports(&n,vp);
    if(!historicalViewportCandidate(vp,n,td.Width,td.Height)||
       td.MipLevels!=1||td.ArraySize!=1||td.SampleDesc.Count!=1||td.SampleDesc.Quality||
       (td.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&td.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)){join.clear();return;}
    if(role==HistoricalTailRole::compose){
        if(diagnostic&&gR->warpHistoricalFrame!=gR->frameNo){gR->warpHistoricalFrame=gR->frameNo;++gR->warpHistoricalAttempts;}
        if(gWarpQueries.clearSince(epoch))join.begin(target.Get(),gR->frameNo,gR->frameDraws,epoch);
        else rejectWarpBoundary();
        return;
    }
    ComPtr<ID3D11ShaderResourceView> srv;c->PSGetShaderResources(0,1,srv.GetAddressOf());
    ComPtr<ID3D11Resource> source;ComPtr<ID3D11Texture2D> back;
    if(!srv||FAILED(gR->lastChain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))){join.clear();return;}
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};srv->GetDesc(&sd);
    if(sd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||sd.Texture2D.MostDetailedMip||sd.Texture2D.MipLevels!=1){join.clear();return;}
    srv->GetResource(source.GetAddressOf());
    if(!join.consume(source.Get(),target.Get(),back.Get(),gR->frameNo,gR->frameDraws,epoch))return;
    if(!gWarpQueries.clearSince(epoch)){rejectWarpBoundary();return;}
    if(diagnostic&&gR->warpHistoricalLogs<8){
        ++gR->warpHistoricalLogs;
        char line[192];std::snprintf(line,sizeof(line),"latewarp_historical_join frame=%llu output=%ux%u format=%d source_view=%d viewports=%u candidate_only\r\n",
            static_cast<unsigned long long>(gR->frameNo),td.Width,td.Height,int(td.Format),int(sd.Format),n);logRaw(line);
    }
    // Optional exact output-resolution SDR reference for the existing HDR
    // presenter. Keep the small compose copy in its own allocation (no
    // small/large allocation thrash). Do not infer alpha or activate warp.
    auto& hdr=gHdrCap;
    if(!gCfg.subres&&hdr.fresh[0]&&hdr.fresh[2]&&warpSdrFormat(sd.Format)&&rd.Format==td.Format&&
       sd.Format==hdr.viewFormat[2]&&hdr.stamp.matches(gR->lastChain,gR->frameNo)&&
       hdr.composeOutput.Get()==source.Get()&&
       (hdr.desc[2].Width<td.Width||hdr.desc[2].Height<td.Height)){
        ComPtr<ID3D11BlendState> blend;FLOAT factors[4]{};UINT sampleMask=0;
        c->OMGetBlendState(blend.GetAddressOf(),factors,&sampleMask);
        D3D11_BLEND_DESC bd{};if(blend)blend->GetDesc(&bd);
        ComPtr<ID3D11RasterizerState> raster;c->RSGetState(raster.GetAddressOf());
        D3D11_RASTERIZER_DESC rs{};if(raster)raster->GetDesc(&rs);
        ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        const auto& b=bd.RenderTarget[0];
        ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        UINT marker=0,markerBytes=sizeof(marker);
        const bool vertex=vs&&SUCCEEDED(vs->GetPrivateData(kHistoricalFinalVertexTag,&markerBytes,&marker))&&markerBytes==sizeof(marker)&&marker==1;
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        const bool viewport=historicalFinalViewport(vp,n,td.Width,td.Height,vertex,!gs&&!hs&&!ds,topology);
        const bool overwrite=viewport&&gR->hdrQuadDraw&&(sampleMask&1u)&&(!blend||(!bd.AlphaToCoverageEnable&&!b.BlendEnable&&(b.RenderTargetWriteMask&7u)==7u))&&
            (!raster||(!rs.ScissorEnable&&rs.FillMode==D3D11_FILL_SOLID))&&!gs&&!hs&&!ds;
        if(fc4native::hdrFinalReferenceCandidate(hdr.stamp,gR->lastChain,gR->frameNo,
            static_cast<ID3D11Resource*>(hdr.composeOutput.Get()),source.Get(),target.Get(),
            static_cast<ID3D11Resource*>(back.Get()),hdr.desc[2].Width,hdr.desc[2].Height,td.Width,td.Height,true,overwrite)){
            if(hdrCopy(3,tex.Get(),rd.Format)){
                if(!gWarpQueries.clearSince(epoch)){hdr.fresh[3]=false;rejectWarpBoundary();return;}
                if(hdr.logs<8){++hdr.logs;logRaw("hdr_final_blit_reference verified_viewport_zero=1 candidate_only\r\n");}
            }
        }
    }
    // Capture BGRA8 for diagnostic pixel witnesses only, never publication.
    if(diagnostic&&gR->warpCapture.state()==LatewarpCapture::State::empty&&warpSdrFormat(td.Format))
        captureWarpCandidate(tex.Get(),LatewarpCapture::Seam::finalBlit,n!=1);
}
void frameWarpAfterCompose() noexcept;
void afterDraw(bool issued) noexcept {
    if (gFw && gFw->composePending) { gFw->composePending = false; if (issued) frameWarpAfterCompose(); }
    observeHistoricalComposeJoin(issued);
    if (gR->warpComposePending&&issued) {
        gR->warpComposePending=false;
        // Exact known compose role, full viewport, no depth attachment.
        ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11DepthStencilView> dsv;
        gR->ctx->OMGetRenderTargets(1,rtv.GetAddressOf(),dsv.GetAddressOf());
        D3D11_VIEWPORT vp{};UINT count=1;gR->ctx->RSGetViewports(&count,&vp);
        if(rtv&&!dsv&&count==1&&vp.TopLeftX==0.f&&vp.TopLeftY==0.f) {
            D3D11_RENDER_TARGET_VIEW_DESC rd{};rtv->GetDesc(&rd);
            ComPtr<ID3D11Resource> resource;ComPtr<ID3D11Texture2D> tex;
            rtv->GetResource(resource.GetAddressOf());
            if(rd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&rd.Texture2D.MipSlice==0&&
               resource&&SUCCEEDED(resource.As(&tex))) {
                D3D11_TEXTURE2D_DESC d{};realDesc(tex.Get(),&d);
                if(vp.Width==float(d.Width)&&vp.Height==float(d.Height))
                    captureWarpCandidate(tex.Get(),LatewarpCapture::Seam::compose);
            }
        }
    }
    gR->warpComposePending=false;
    if (gHdrCap.stamp.pending) {
        if(issued)hdrAfterCompose();else gHdrCap.invalidate();
    }
    if (gR->cbMask[0] | gR->cbMask[1]) restoreConstants();
    if (!gR->swappedMask) return;
    for (UINT i = 0; i < 16; ++i) {
        if (!(gR->swappedMask & (1u << i))) continue;
        oPSSetShaderResourcesNoHook(i, gR->swappedOriginal[i]);
        gR->swappedOriginal[i]->Release(); gR->swappedOriginal[i] = nullptr;
    }
    gR->swappedMask = 0;
}
// Scene-pass probe only: whether the bound depth-stencil state tests depth.
// Every draw keeps the viewport chosen by submitViewports (Pass 203 removed the
// unshifting of depth-disabled draws: it brought back the bottom bar).
bool depthTestedOrWritten() noexcept {
    ComPtr<ID3D11DepthStencilState> state; UINT ref = 0;
    gR->ctx->OMGetDepthStencilState(state.GetAddressOf(), &ref);
    if (!state) return true; // default state: depth test and write enabled
    D3D11_DEPTH_STENCIL_DESC d{}; state->GetDesc(&d);
    return d.DepthEnable != FALSE;
}
// Probe cost is paid only during the first armed frames, then never again.
inline void probeBeforeDraw() noexcept {
    if (gProbeOpen.load(std::memory_order_relaxed) && gR->vpJittered && gR->controller.mode() == Mode::armed && !depthTestedOrWritten()) probeScenePass();
}
void bisectReport() noexcept;
bool bisectSkip(const void* ps, bool compute) noexcept;
bool diagSkip() noexcept {
    if (!gDiagKeys || gR->fullPhase || !gR->sceneStarted || gR->currentRole != roleNone || !gR->currentPS) return false;
    return bisectSkip(gR->currentPS, false);
}
bool gBisectCompute{};
bool bisectSkip(const void* ps, bool compute) noexcept {
    auto& b = gBisect;
    auto it = b.index.find(ps);
    if (it == b.index.end()) {
        if (b.active || b.list.size() >= 4096) return false;
        if (!compute) {
            // Pass 230: the lighting passes that show the ghosts (Pass 221
            // result) stay drawn, so the bisection finds the pass producing them.
            uint32_t id = 0;
            { std::lock_guard<std::mutex> lock(gPsIdMutex); auto jt = gPsId.find(ps); if (jt != gPsId.end()) id = jt->second; }
            if (id == 0xcef26076u || id == 0xed344c53u || id == 0xb096b322u) return false;
        }
        try { b.index.emplace(ps, b.list.size()); b.list.push_back(ps); } catch (...) {}
        return false;
    }
    if (!b.active || b.hi <= b.lo) return false;
    const size_t mid = b.hi - b.lo == 1 ? b.hi : (b.lo + b.hi) / 2;
    const bool skip = it->second >= b.lo && it->second < mid;
    if (skip && b.hi - b.lo == 1 && !b.reported) { gBisectCompute = compute; bisectReport(); }
    return skip;
}
void bisectReport() noexcept {
    gBisect.reported = true;
    uint32_t id = 0;
    if (!gBisectCompute) { std::lock_guard<std::mutex> lock(gPsIdMutex); auto it = gPsId.find(gR->currentPS); if (it != gPsId.end()) id = it->second; }
    char line[640]; int n = std::snprintf(line, sizeof(line), "bisect_result index=%zu of=%zu %s=%08x target_scaled=%d target_full=%d target=%ux%u srvs=",
        gBisect.lo, gBisect.list.size(), gBisectCompute ? "cs" : "ps", id, gR->targetScaled ? 1 : 0, gR->targetFull ? 1 : 0, gR->targetW, gR->targetH);
    ID3D11ShaderResourceView* views[16]{};
    if (gBisectCompute) gR->ctx->CSGetShaderResources(0, 16, views); else gR->ctx->PSGetShaderResources(0, 16, views);
    for (UINT i = 0; i < 16; ++i) {
        if (!views[i]) continue;
        ComPtr<ID3D11Resource> r; views[i]->GetResource(r.GetAddressOf());
        ComPtr<ID3D11Texture2D> t; D3D11_TEXTURE2D_DESC d{}; UINT lw = 0, lh = 0; bool marked = false;
        if (n > 0 && n < int(sizeof(line)) - 48 && sizesOf(r.Get(), t, d, lw, lh, marked))
            n += std::snprintf(line + n, sizeof(line) - n, "t%u:%ux%u/f%d%s%s ", i, d.Width, d.Height, int(d.Format), marked ? "/shrunk" : "", hasMark(r.Get(), kFullSizeRead) ? "/full" : "");
        views[i]->Release();
    }
    if (n > 0 && n < int(sizeof(line)) - 3) { line[n++] = '\r'; line[n++] = '\n'; line[n] = 0; }
    logRaw(line);
}
void bisectKeys() noexcept {
    auto& b = gBisect;
    const int vk[3]{VK_F11, VK_F9, VK_F10};
    for (int k = 0; k < 3; ++k) {
        const bool down = (GetAsyncKeyState(vk[k]) & 0x8000) != 0;
        const bool pressed = down && !b.keys[k]; b.keys[k] = down;
        if (!pressed) continue;
        if (k == 0) { b.active = true; b.reported = false; b.lo = 0; b.hi = b.list.size(); }
        else if (b.active && b.hi - b.lo > 1) { const size_t mid = (b.lo + b.hi) / 2; if (k == 1) b.hi = mid; else b.lo = mid; }
        char line[96]; std::snprintf(line, sizeof(line), "bisect_step key=%s lo=%zu hi=%zu of=%zu\r\n", k == 0 ? "F11" : k == 1 ? "F9" : "F10", b.lo, b.hi, b.list.size()); logRaw(line);
    }
}
int bisectStepsLeft() noexcept {
    if (!gBisect.active) return -1;
    size_t n = gBisect.hi - gBisect.lo; int steps = 0;
    while (n > 1) { n = (n + 1) / 2; ++steps; }
    return steps > 9 ? 9 : steps;
}
// ---- Pass 227: capture of the lighting draws (ghost shadows, DLSS Quality).
// For each shader of kCaptureIds, at its first scene draws (state as drawn,
// after the runtime's swaps): call and counts, viewport, scissor, targets,
// every bound view (real and game size, format), every constant buffer of
// both stages (offsets from the D3D11.1 getters, contents), and the PS and VS
// bytecode in hex. One time per shader; a few short lines for later draws.
void logHex(const char* head, const unsigned char* p, size_t n) noexcept {
    static const char* const kHex = "0123456789abcdef";
    char line[2200];
    for (size_t off = 0; off < n; off += 1024) {
        const size_t m = n - off < 1024 ? n - off : 1024;
        int k = std::snprintf(line, sizeof(line), "%s off=%zu hex=", head, off);
        if (k < 0) return;
        for (size_t i = 0; i < m; ++i) { line[k++] = kHex[p[off + i] >> 4]; line[k++] = kHex[p[off + i] & 15]; }
        line[k++] = '\r'; line[k++] = '\n'; line[k] = 0;
        logRaw(line);
    }
}
void logShaderCode(const char* stage, const void* shader) noexcept {
    std::vector<unsigned char> code; uint32_t id = 0;
    try {
        std::lock_guard<std::mutex> lock(gPsIdMutex);
        auto it = gShaderCode.find(shader);
        if (it == gShaderCode.end()) return;
        code = it->second.code; id = it->second.id;
    } catch (...) { return; }
    char head[96]; std::snprintf(head, sizeof(head), "capture_code stage=%s id=%08x bytes=%zu", stage, id, code.size());
    logHex(head, code.data(), code.size());
}
void logViews(ID3D11View* const* views, UINT n, const char* kind) noexcept {
    for (UINT i = 0; i < n; ++i) {
        if (!views[i]) continue;
        ComPtr<ID3D11Resource> r; views[i]->GetResource(r.GetAddressOf());
        D3D11_RESOURCE_DIMENSION dim{}; r->GetType(&dim);
        char line[256];
        if (dim == D3D11_RESOURCE_DIMENSION_TEXTURE2D) {
            ComPtr<ID3D11Texture2D> t; r.As(&t); D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d);
            uint32_t logical = 0; UINT size = sizeof(logical);
            if (FAILED(t->GetPrivateData(kRenderScaled, &size, &logical)) || size != sizeof(logical)) logical = (d.Width & 0xffff) | (d.Height << 16);
            std::snprintf(line, sizeof(line), "capture_view %s slot=%u tex=%ux%u game=%ux%u fmt=%d mips=%u array=%u bind=0x%x res=%p\r\n", kind, i,
                d.Width, d.Height, logical & 0xffff, logical >> 16, int(d.Format), d.MipLevels, d.ArraySize, d.BindFlags, static_cast<void*>(r.Get()));
        } else if (dim == D3D11_RESOURCE_DIMENSION_BUFFER) {
            D3D11_BUFFER_DESC d{}; static_cast<ID3D11Buffer*>(r.Get())->GetDesc(&d);
            std::snprintf(line, sizeof(line), "capture_view %s slot=%u buffer=%u stride=%u misc=0x%x bind=0x%x\r\n", kind, i, d.ByteWidth, d.StructureByteStride, d.MiscFlags, d.BindFlags);
        } else {
            std::snprintf(line, sizeof(line), "capture_view %s slot=%u dim=%d\r\n", kind, i, int(dim));
        }
        logRaw(line);
    }
}
void logConstants(int stage) noexcept {
    ID3D11Buffer* cbs[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{};
    UINT first[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{}, num[D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT]{};
    ComPtr<ID3D11DeviceContext1> c1; gR->ctx.As(&c1);
    const UINT n = D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT;
    if (c1) { if (stage) c1->VSGetConstantBuffers1(0, n, cbs, first, num); else c1->PSGetConstantBuffers1(0, n, cbs, first, num); }
    else if (stage) gR->ctx->VSGetConstantBuffers(0, n, cbs); else gR->ctx->PSGetConstantBuffers(0, n, cbs);
    for (UINT i = 0; i < n; ++i) {
        if (!cbs[i]) continue;
        D3D11_BUFFER_DESC d{}; cbs[i]->GetDesc(&d);
        const bool patched = (gR->cbMask[stage] >> i) & 1u;
        bool mirrored = false; { auto it = gCb.find(patched ? gR->cbOriginal[stage][i] : cbs[i]); mirrored = it != gCb.end(); }
        char line[200]; std::snprintf(line, sizeof(line), "capture_cb stage=%s slot=%u bytes=%u usage=%d cpu=0x%x first=%u num=%u patched=%d mirrored=%d\r\n",
            stage ? "vs" : "ps", i, d.ByteWidth, int(d.Usage), d.CPUAccessFlags, first[i], num[i], patched ? 1 : 0, mirrored ? 1 : 0);
        logRaw(line);
        D3D11_BUFFER_DESC sd{}; sd.ByteWidth = d.ByteWidth; sd.Usage = D3D11_USAGE_STAGING; sd.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Buffer> staging;
        if (d.ByteWidth <= 65536 && SUCCEEDED(gR->device->CreateBuffer(&sd, nullptr, staging.GetAddressOf()))) {
            gR->ctx->CopyResource(staging.Get(), cbs[i]);
            D3D11_MAPPED_SUBRESOURCE m{};
            if (SUCCEEDED(gR->ctx->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &m))) {
                size_t from = size_t(first[i]) * 16, len = num[i] ? size_t(num[i]) * 16 : d.ByteWidth;
                if (from > d.ByteWidth) from = d.ByteWidth;
                if (from + len > d.ByteWidth) len = d.ByteWidth - from;
                if (len > 8192) len = 8192;
                char head[96]; std::snprintf(head, sizeof(head), "capture_cbdata stage=%s slot=%u", stage ? "vs" : "ps", i);
                logHex(head, static_cast<const unsigned char*>(m.pData) + from, len);
                gR->ctx->Unmap(staging.Get(), 0);
            }
        }
        cbs[i]->Release();
    }
}
void captureDraw(const char* call, UINT count, UINT instances, UINT start) noexcept {
    // Pass 237: the Pass 227 capture is done; it ran a locked lookup on every
    // scene draw. Kept for -Diag sessions only.
    if (!gDiagKeys || !gCfg.quality || !gR->sceneStarted || gR->fullPhase || !gR->currentPS) return;
    uint32_t id = 0;
    { std::lock_guard<std::mutex> lock(gPsIdMutex); auto it = gPsId.find(gR->currentPS); if (it != gPsId.end()) id = it->second; }
    if (!captureId(id)) return;
    static std::unordered_map<uint32_t, unsigned> seen;
    unsigned& k = seen[id];
    if (k >= 6) return;
    ++k;
    Inside inside;
    D3D11_VIEWPORT vp[2]{}; UINT nvp = 2; gR->ctx->RSGetViewports(&nvp, vp);
    D3D11_RECT sc[2]{}; UINT nsc = 2; gR->ctx->RSGetScissorRects(&nsc, sc);
    ComPtr<ID3D11RasterizerState> rs; gR->ctx->RSGetState(rs.GetAddressOf());
    D3D11_RASTERIZER_DESC rd{}; if (rs) rs->GetDesc(&rd); else rd.ScissorEnable = FALSE;
    char line[400];
    std::snprintf(line, sizeof(line), "capture_draw ps=%08x n=%u call=%s count=%u instances=%u start=%u frame=%llu vp=%.1f,%.1f,%.1fx%.1f scissor_on=%d sc=%ld,%ld,%ld,%ld game_sc=%ld,%ld,%ld,%ld scaled_target=%d target=%ux%u cb_patched=0x%x/0x%x\r\n",
        id, k, call, count, instances, start, (unsigned long long)gR->frameNo, nvp ? vp[0].TopLeftX : 0.f, nvp ? vp[0].TopLeftY : 0.f, nvp ? vp[0].Width : 0.f, nvp ? vp[0].Height : 0.f,
        rd.ScissorEnable ? 1 : 0, nsc ? long(sc[0].left) : 0L, nsc ? long(sc[0].top) : 0L, nsc ? long(sc[0].right) : 0L, nsc ? long(sc[0].bottom) : 0L,
        gR->scissorCount ? long(gR->scissors[0].left) : 0L, gR->scissorCount ? long(gR->scissors[0].top) : 0L, gR->scissorCount ? long(gR->scissors[0].right) : 0L, gR->scissorCount ? long(gR->scissors[0].bottom) : 0L,
        gR->targetScaled ? 1 : 0, gR->targetW, gR->targetH, gR->cbMask[0], gR->cbMask[1]);
    logRaw(line);
    if (k > 1) return;
    ID3D11ShaderResourceView* srv[16]{}; gR->ctx->PSGetShaderResources(0, 16, srv);
    logViews(reinterpret_cast<ID3D11View* const*>(srv), 16, "ps_srv");
    for (auto* v : srv) if (v) v->Release();
    ID3D11ShaderResourceView* vsrv[8]{}; gR->ctx->VSGetShaderResources(0, 8, vsrv);
    logViews(reinterpret_cast<ID3D11View* const*>(vsrv), 8, "vs_srv");
    for (auto* v : vsrv) if (v) v->Release();
    ID3D11RenderTargetView* rtv[8]{}; ID3D11DepthStencilView* dsv = nullptr; gR->ctx->OMGetRenderTargets(8, rtv, &dsv);
    logViews(reinterpret_cast<ID3D11View* const*>(rtv), 8, "rtv");
    if (dsv) { ID3D11View* dv = dsv; logViews(&dv, 1, "dsv"); dsv->Release(); }
    for (auto* v : rtv) if (v) v->Release();
    logConstants(0); logConstants(1);
    logShaderCode("ps", gR->currentPS);
    ComPtr<ID3D11VertexShader> vs; gR->ctx->VSGetShader(vs.GetAddressOf(), nullptr, nullptr);
    if (vs) logShaderCode("vs", vs.Get());
}
void STDMETHODCALLTYPE hkDraw(ID3D11DeviceContext* c, UINT a, UINT b) {
    if (tVt && tVtCtx == c) vtDraw(c);
    if (!onRender(c)) { oDraw(c, a, b); return; }
    CpuHook cpu(cpuDraw);
    gR->fsDraw = a <= 6;
    gR->hdrQuadDraw=a==4&&b==0;
    // Pass 251: fullscreen-like draws (a few vertices), distinct pixel shaders in order.
    if (a <= 6 && gR->currentPS && gR->framePsCount < 24) {
        bool known = false;
        for (UINT i = 0; i < gR->framePsCount; ++i) if (gR->framePs[i] == gR->currentPS) { known = true; break; }
        if (!known) gR->framePs[gR->framePsCount++] = gR->currentPS;
    }
    beforeDraw();
    probeBeforeDraw();
    captureDraw("draw", a, 1, b);
    bool issued=false;
    if (!diagSkip()) { if(a){issued=true;observeWarpCamera(FC4_CALLER());observeWarpConsumer(c,false,FC4_CALLER());observeWarpTail();}else gR->warpComposePending=false; CpuOrig o; oDraw(c, a, b); }else gR->warpComposePending=false;
    afterDraw(issued);
}
void STDMETHODCALLTYPE hkDrawIndexed(ID3D11DeviceContext* c, UINT a, UINT b, INT v) {
    if (tVt && tVtCtx == c) vtDraw(c);
    if (!onRender(c)) { oDrawIndexed(c, a, b, v); return; }
    CpuHook cpu(cpuDraw);
    gR->fsDraw = a <= 6;
    gR->hdrQuadDraw=false;
    beforeDraw();
    probeBeforeDraw();
    captureDraw("indexed", a, 1, b);
    bool issued=false;
    if (!diagSkip()) { if(a){issued=true;observeWarpCamera(FC4_CALLER());observeWarpConsumer(c,false,FC4_CALLER());observeWarpTail();}else gR->warpComposePending=false; CpuOrig o; oDrawIndexed(c, a, b, v); }else gR->warpComposePending=false;
    afterDraw(issued);
}
void STDMETHODCALLTYPE hkDrawInstanced(ID3D11DeviceContext* c, UINT a, UINT b, UINT d, UINT e) {
    if (tVt && tVtCtx == c) vtDraw(c);
    if (!onRender(c)) { oDrawInstanced(c, a, b, d, e); return; }
    CpuHook cpu(cpuDraw);
    gR->fsDraw = a <= 6 && b <= 1;
    gR->hdrQuadDraw=false;
    beforeDraw();
    probeBeforeDraw();
    captureDraw("instanced", a, b, d);
    bool issued=false;
    if (!diagSkip()) { if(a&&b){issued=true;observeWarpCamera(FC4_CALLER());observeWarpConsumer(c,false,FC4_CALLER());observeWarpTail();}else gR->warpComposePending=false; CpuOrig o; oDrawInstanced(c, a, b, d, e); }else gR->warpComposePending=false;
    afterDraw(issued);
}
void STDMETHODCALLTYPE hkDrawIndexedInstanced(ID3D11DeviceContext* c, UINT a, UINT b, UINT d, INT v, UINT e) {
    if (tVt && tVtCtx == c) vtDraw(c);
    if (!onRender(c)) { oDrawIndexedInstanced(c, a, b, d, v, e); return; }
    CpuHook cpu(cpuDraw);
    gR->fsDraw = a <= 6 && b <= 1;
    gR->hdrQuadDraw=false;
    beforeDraw();
    probeBeforeDraw();
    captureDraw("indexed_instanced", a, b, d);
    bool issued=false;
    if (!diagSkip()) { if(a&&b){issued=true;observeWarpCamera(FC4_CALLER());observeWarpConsumer(c,false,FC4_CALLER());observeWarpTail();}else gR->warpComposePending=false; CpuOrig o; oDrawIndexedInstanced(c, a, b, d, v, e); }else gR->warpComposePending=false;
    afterDraw(issued);
}

// ---------------------------------------------------------------- swapchain
bool chainDevice(IDXGISwapChain* chain, ComPtr<ID3D11Device>& out) noexcept {
    return chain && SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(out.GetAddressOf()))) && out;
}

// Bind the runtime to the first presenting chain's device, on this thread.
bool bind(IDXGISwapChain* chain) noexcept {
    ComPtr<ID3D11Device> d;
    if (!chainDevice(chain, d)) return false;
    auto* r = new (std::nothrow) Render();
    if (!r) return false;
    r->device = d; d->GetImmediateContext(r->ctx.GetAddressOf());
    if (!r->ctx) { delete r; return false; }
    r->ctx.As(&r->ctx1); // optional: exact constant-buffer range check
    r->controller = Controller(gCfg.controller);
    r->decision = r->controller.decision();
    QueryPerformanceFrequency(&r->frequency); QueryPerformanceCounter(&r->lastPresent);
    r->lastChain = chain; r->lastChainOurs = true;
    gR = r;
    gOwner.store(GetCurrentThreadId(), std::memory_order_release);
    return true;
}

void die(const char* reason) noexcept {
    if (gR) {
        gHdrCap.invalidate();gHdrCapture=false;
        if (gCfg.subres) subresRestore(); // selected Present, restore owned engine setting before disabling hooks
        gR->decision = {};
        refreshViewports(); // leave the game's own viewport in place
        gR->depthSrv.Reset();
        gR->warpCapture.release();gR->warpHistoricalJoin.clear();gR->warpCamera.invalidate();gR->warpHud.invalidate();gR->warpComposePending=false;
        logLine(reason);
    }
    gDead.store(true);
}

// ---- GPU timing (one armed frame in 240), `gpu_ms` lines.
void gpuMark(int i) noexcept {
    if (!gR->gpuSampling || !gR->gpuTs[i]) return;
    gR->ctx->End(gR->gpuTs[i].Get());
    if (i == 2) gR->gpuAnchor = true;
}
void gpuOnPresent() noexcept {
    auto* c = gR->ctx.Get();
    if (!gR->gpuDisjoint) {
        D3D11_QUERY_DESC qd{D3D11_QUERY_TIMESTAMP_DISJOINT, 0};
        if (FAILED(gR->device->CreateQuery(&qd, gR->gpuDisjoint.GetAddressOf()))) return;
        qd.Query = D3D11_QUERY_TIMESTAMP;
        for (auto& q : gR->gpuTs) if (FAILED(gR->device->CreateQuery(&qd, q.GetAddressOf()))) { gR->gpuDisjoint.Reset(); return; }
    }
    if (gR->gpuSampling) {
        c->End(gR->gpuTs[3].Get()); c->End(gR->gpuDisjoint.Get());
        gR->gpuSampling = false; gR->gpuPending = true;
        gR->gpuFillsCompute = gR->fillsCompute; gR->gpuFillsPost = gR->fillsPost; gR->gpuFillsSmall = gR->fillsSmall;
        gR->gpuStencilCopies = gR->stencilCopies; gR->gpuStencilSkipped = gR->stencilSkipped;
        // Pass 238: CPU side of the same frame, known at once.
        if (gR->frequency.QuadPart) {
            const double f = 1000.0 / double(gR->frequency.QuadPart);
            char line[512]; int k = std::snprintf(line, sizeof(line), "cpu_split wall=%.2f", double(qpcNow() - gCpu.start.QuadPart) * f);
            double mod = 0, hooks = 0;
            for (int i = 0; i < cpuCount && k > 0 && k < int(sizeof(line)) - 64; ++i) {
                const double t = double(gCpu.total[i]) * f, o = double(gCpu.orig[i]) * f;
                hooks += t; mod += t - o;
                k += std::snprintf(line + k, sizeof(line) - size_t(k), " %s=%.2f/%.2f/%u", kCpuNames[i], t, o, gCpu.calls[i]);
            }
            if (k > 0 && k < int(sizeof(line)) - 64)
                std::snprintf(line + k, sizeof(line) - size_t(k), " hooks=%.2f mod=%.2f ngx=%.2f cb_shadows=%zu cb_scanned=%u cb_skipped=%u cb_track=%s cb_cold=%u cb_cold_skips=%u cb_pinned=%u\r\n",
                    hooks, mod, double(gCpu.ngx) * f, gCbShadow.size(), gCbScanned, gCbSkipped, cbTrackState(), gCbCold, gCbColdSkips, gCbPinned);
            logRaw(line);
        }
        return;
    }
    if (gR->gpuPending) {
        D3D11_QUERY_DATA_TIMESTAMP_DISJOINT dj{};
        if (c->GetData(gR->gpuDisjoint.Get(), &dj, sizeof(dj), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
        // Pass 237: segment timestamps, read where the last call stopped.
        while (!dj.Disjoint && gR->segRead < gR->segN) {
            if (c->GetData(gR->segQ[gR->segRead].Get(), &gR->segT[gR->segRead], sizeof(UINT64), D3D11_ASYNC_GETDATA_DONOTFLUSH) != S_OK) return;
            ++gR->segRead;
        }
        UINT64 t[4]{};
        bool ok = !dj.Disjoint && dj.Frequency;
        for (int i = 0; i < 4 && ok; ++i) {
            if ((i == 1 || i == 2) && !gR->gpuAnchor) continue;
            ok = c->GetData(gR->gpuTs[i].Get(), &t[i], sizeof(t[i]), D3D11_ASYNC_GETDATA_DONOTFLUSH) == S_OK;
        }
        if (!ok && !dj.Disjoint) return; // not ready yet
        gR->gpuPending = false;
        if (ok) {
            const double f = 1000.0 / double(dj.Frequency);
            char line[192];
            if (gR->gpuAnchor) std::snprintf(line, sizeof(line), "gpu_ms frame=%.2f scene=%.2f dlss=%.2f after=%.2f fills_compute=%u fills_post=%u fills_small=%u\r\n",
                (t[3] - t[0]) * f, (t[1] - t[0]) * f, (t[2] - t[1]) * f, (t[3] - t[2]) * f, gR->gpuFillsCompute, gR->gpuFillsPost, gR->gpuFillsSmall);
            else std::snprintf(line, sizeof(line), "gpu_ms frame=%.2f no_dlss\r\n", (t[3] - t[0]) * f);
            logRaw(line);
            if (gR->segN) {
                double ms[segCount]{}; unsigned marks[segCount]{};
                for (unsigned i = 0; i < gR->segN; ++i) {
                    const UINT64 end = i + 1 < gR->segN ? gR->segT[i + 1] : t[3];
                    if (end >= gR->segT[i] && gR->segCat[i] < segCount) { ms[gR->segCat[i]] += double(end - gR->segT[i]) * f; ++marks[gR->segCat[i]]; }
                }
                char split[640]; int k = std::snprintf(split, sizeof(split), "gpu_split frame=%.2f", (t[3] - t[0]) * f);
                for (int i = 0; i < segCount && k > 0 && k < int(sizeof(split)) - 40; ++i)
                    k += std::snprintf(split + k, sizeof(split) - size_t(k), " %s=%.2f/%u", kSegNames[i], ms[i], marks[i]);
                if (k > 0 && k < int(sizeof(split)) - 80)
                    std::snprintf(split + k, sizeof(split) - size_t(k), " marks=%u overflow=%d stencil_copies=%u stencil_skipped=%u\r\n",
                        gR->segN, gR->segOverflow ? 1 : 0, gR->gpuStencilCopies, gR->gpuStencilSkipped);
                logRaw(split);
            }
        }
        return;
    }
    if (gR->controller.mode() == Mode::armed && gR->frameNo % 240 == 0) {
        c->Begin(gR->gpuDisjoint.Get()); c->End(gR->gpuTs[0].Get());
        gR->gpuSampling = true; gR->gpuAnchor = false;
        gR->segN = gR->segRead = 0; gR->segOverflow = false;
        gR->segCur = 0xff; segSet(segNone); // the kind changes at the first target binding
        gCpu = CpuStats{}; QueryPerformanceCounter(&gCpu.start);
    }
}
void finalPost(IDXGISwapChain* chain, ID3D11Device* d, ID3D11DeviceContext* c) noexcept;
uint64_t meterDraws{};
std::atomic<bool> gMeterReset{false}; // Pass 284: the drawing device changed (mode Désactivé)
void drawMeter(IDXGISwapChain* chain,ID3D11Device* d,ID3D11DeviceContext* c,int tag) noexcept {
    static fc4native::FpsOverlay* overlayPtr=new (std::nothrow) fc4native::FpsOverlay();
    if(gMeterReset.exchange(false)){delete overlayPtr;overlayPtr=new (std::nothrow) fc4native::FpsOverlay();}
    if(!overlayPtr)return;
    fc4native::FpsOverlay& overlay=*overlayPtr;
    static int previous{};
    const int counter=gCounterMode.load(std::memory_order_relaxed);
    if(counter!=previous){overlay.resetTiming();previous=counter;}
    if(!counter)return;
    Inside inside;
    overlay.showFrameTime(counter==3);
    overlay.showLatencyOnly(counter==2);
    overlay.presented();
    overlay.setTag(tag);
    overlay.setLatency(gLatencyMs);
    overlay.setShownPerReal(gFrameGenShown.load(std::memory_order_relaxed)); // Pass 297
    const HRESULT hr=overlay.draw(d,c,chain);
    if(hr==S_OK){++meterDraws;return;}
    // Pass 282: the counter did not show in mode Désactivé (2026-12-15): say why, once.
    static int skips{};
    if(skips<3){
        ++skips;DXGI_SWAP_CHAIN_DESC sd{};chain->GetDesc(&sd);
        char line[160];std::snprintf(line,sizeof(line),"meter_skip hr=0x%08lx fmt=%d size=%ux%u lite=%d\r\n",
            static_cast<unsigned long>(hr),int(sd.BufferDesc.Format),sd.BufferDesc.Width,sd.BufferDesc.Height,int(gLite.load()));
        logRaw(line);
    }
}

// Pass 279 (owner, 2026-12-15): a small dot at the centre of the final image,
// for players who turn the game's crosshair off. Only while the game draws
// its 3D picture (a DLSS/DLAA frame published in the last 30 presents: not in
// the menus, map or loading screens) and not while the right mouse button
// is held (aiming). Two ClearView rectangles each: no shader, no state change.
std::atomic<unsigned> gAimDot{0};
unsigned gAimDotSince = 1000;
uint64_t gAimDotDraws = 0;
// Pass 284 (owner, trial 2026-12-15 19:02): the game moves the Windows cursor
// in play too, so the "menu cursor" rule of Pass 283 hid the dot whenever the
// mouse moved. The owner prefers the dot always on (or off in the menu): no
// cursor rule any more, only the right mouse button (aiming) hides it.
bool dotFormat(DXGI_FORMAT f) noexcept {
    return f == DXGI_FORMAT_B8G8R8A8_UNORM || f == DXGI_FORMAT_R8G8B8A8_UNORM || f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ||
        f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB || f == DXGI_FORMAT_R10G10B10A2_UNORM;
}
void drawAimDot(IDXGISwapChain* chain, ID3D11Device* d, ID3D11DeviceContext* c, bool inPlay) noexcept {
    gAimDotSince = inPlay ? 0 : gAimDotSince < 1000 ? gAimDotSince + 1 : 1000;
    const unsigned size = gAimDot.load(std::memory_order_relaxed);
    if (!size || gAimDotSince > 30 || (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) return;
    Inside inside;
    ComPtr<ID3D11DeviceContext1> c1;
    if (FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))) return;
    ComPtr<ID3D11Texture2D> back;
    if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return;
    D3D11_TEXTURE2D_DESC td{}; realDesc(back.Get(), &td);
    if (td.SampleDesc.Count != 1 || td.ArraySize != 1 || td.Width < 64 || td.Height < 64 || !dotFormat(td.Format)) return;
    ComPtr<ID3D11RenderTargetView> rtv;
    if (FAILED(d->CreateRenderTargetView(back.Get(), nullptr, rtv.GetAddressOf()))) return;
    const LONG cx = LONG(td.Width / 2), cy = LONG(td.Height / 2), h = LONG(size / 2);
    // Rounded from 5 pixels: a plus of two rectangles; the dark ring is one pixel wider.
    const LONG k = size >= 5 ? 1 : 0;
    const D3D11_RECT dark[2]{{cx - h - 1, cy - h - 1 + k, cx + h + 2, cy + h + 2 - k}, {cx - h - 1 + k, cy - h - 1, cx + h + 2 - k, cy + h + 2}};
    const D3D11_RECT light[2]{{cx - h, cy - h + k, cx + h + 1, cy + h + 1 - k}, {cx - h + k, cy - h, cx + h + 1 - k, cy + h + 1}};
    const float black[4]{0.04f, 0.04f, 0.04f, 1.f}, white[4]{0.92f, 0.92f, 0.92f, 1.f};
    c1->ClearView(rtv.Get(), black, dark, 2);
    c1->ClearView(rtv.Get(), white, light, 2);
    if (++gAimDotDraws == 1) {
        char line[96]; std::snprintf(line, sizeof(line), "aim_dot first size=%u at=%ldx%ld\r\n", size, cx, cy); logRaw(line);
    }
}

void frameWarpPresent(IDXGISwapChain* chain) noexcept;
void frameWarpSummary() noexcept;
void frameGenCollect() noexcept;
void frameGenSummary() noexcept;
void onPresent(IDXGISwapChain* chain) noexcept {
    if (!gR) {
        if (!bind(chain)) return;
        logLine("bound");
    }
    if (!owner()) return;
    if (chain != gR->lastChain) {
        gHdrCap.invalidate();gHdrCapture=false;
        ComPtr<ID3D11Device> d;
        gR->warpCapture.invalidate();gR->warpHistoricalJoin.clear();gR->warpCamera.invalidate();gR->warpHud.invalidate();gR->warpComposePending=false;
        gR->lastChain = chain;
        gR->lastChainOurs = chainDevice(chain, d) && d.Get() == gR->device.Get();
        // Another device (overlay, helper window): ignored, never terminal.
        // The context hooks already filter on the bound immediate context.
        if (!gR->lastChainOurs && d && !gR->foreignPresentLogged) { gR->foreignPresentLogged = true; logLine("present_from_other_device_ignored"); }
    }
    if (!gR->lastChainOurs) { ++gR->st.foreignPresents; return; }
    if(!gDx12.load(std::memory_order_relaxed)||!gHdrOn.load(std::memory_order_relaxed)){
        gHdrCap.invalidate();gHdrCapture=false;
    }
    bool gap=false;
    LARGE_INTEGER now{}; QueryPerformanceCounter(&now);
    if (gR->frequency.QuadPart) {
        const float ms = float(double(now.QuadPart - gR->lastPresent.QuadPart) * 1000.0 / double(gR->frequency.QuadPart));
        gap=historyGap(ms);
        if (ms > 0.f && ms < 1000.f) {
            gR->frameMs = ms; gR->msSum += ms; ++gR->msCount;
            if (ms > gR->msMax) gR->msMax = ms;
        }
    }
    gR->lastPresent = now;
    // A menu/load stall may preserve all texture identities. Invalidate
    // both a pending engine fallback and the following armed evaluation.
    if (gap) gR->decision.reset=true;
    if (gCfg.subres && gR->subresLarge && !gR->subresRan) subresRun("present"); // Pass 271
    finishWarpCandidate(chain); // before overlays, state reset and Present
    frameWarpPresent(chain);    // Pass 289: before the final grade, aim dot and counter
    frameGenCollect();          // Pass 293: this frame's inputs for DLSS Frame Generation
    FrameReport report{};
    // Pass 271: with the engine's SubResolution the frame's structure is the enlarge, not the anchor shader.
    report.motionSeen = gR->motionSeen; report.anchorSeen = gCfg.subres ? gR->subresEnlarged : gR->anchorSeen;
    report.published = gR->published; report.backendFailed = gR->backendFailed;
    if (report.published) gLastPublishTick.store(GetTickCount64(), std::memory_order_relaxed); // Pass 286: "in play" for the menu scanner
    gR->st.deviceRemoved = gR->device->GetDeviceRemovedReason();
    report.deviceLost = gR->st.deviceRemoved != S_OK;
    const Mode before = gR->controller.mode();
    gR->decision = gR->controller.onPresent(report);
    // Pass 261: the first two misses of every run (and one frame_ok per armed
    // stretch), not only the first 12 of the session; with the deferred-context
    // and command-list counts of the frame.
    const unsigned cmdLists = gCmdLists.exchange(0, std::memory_order_relaxed);
    unsigned defRole[roleCount];
    for (int r = 0; r < roleCount; ++r) defRole[r] = gDefRole[r].exchange(0, std::memory_order_relaxed);
    gR->missRun = before == Mode::armed && !report.published ? gR->missRun + 1 : 0;
    if (before == Mode::armed && ((!report.published && gR->missRun <= 2 && gR->missLogs < 300) ||
        (report.published && gR->okLogs < 60 && gR->controller.stats().consecutive == 30))) {
        (report.published ? gR->okLogs : gR->missLogs)++;
        char line[640]; int n = std::snprintf(line, sizeof(line),
            "%s draws=%u motion=%d anchor=%d motion_bound=%d anchor_bound=%d cmdlists=%u def_motion=%u def_anchor=%u def_compose=%u ms=%.1f live_shrunk=%u fs_after=%u reads_scene=%u reads_shaped=%u checks=%u cands=%u pre=%u anchor_rts=%u target_ambiguous=%d learned=%u fs_ps=",
            report.published ? "frame_ok" : "frame_miss", gR->frameDraws, int(report.motionSeen), int(report.anchorSeen),
            int(gR->roleMotionBound), int(gR->roleAnchorBound), cmdLists, defRole[roleMotion], defRole[roleAnchor], defRole[roleCompose],
            double(gR->frameMs), gLiveShrunk.load(std::memory_order_relaxed), gR->fsAfterMotion, gR->readsScene, gR->readsShaped,
            gR->adoptChecks, gR->missCandidateCount, gR->preReaderCount, gR->anchorRtCount, int(gR->sigAmbiguous), gLearned.n);
        { std::lock_guard<std::mutex> lock(gPsIdMutex);
          for (UINT i = 0; i < gR->framePsCount && n > 0 && n < int(sizeof(line)) - 12; ++i) {
              auto it = gPsId.find(gR->framePs[i]);
              n += std::snprintf(line + n, sizeof(line) - n, "%s%08x", i ? "," : "", it != gPsId.end() ? it->second : 0u);
          } }
        if (n > 0 && n < int(sizeof(line)) - 2) { line[n++] = '\r'; line[n++] = '\n'; line[n] = 0; logRaw(line); }
    }
    gR->warpHistoricalJoin.clear();gR->warpBoundaryRefused=false;
    gR->framePsCount = gR->frameDraws = 0; gR->roleMotionBound = gR->roleAnchorBound = false;
    // Pass 252: learn the scene readers that come before the listed anchor; keep an adopted anchor that published.
    if (report.published && gR->anchorByHash)
        for (UINT i = 0; i < gR->frameReaderCount && gR->preReaderCount < 32; ++i)
            if (!inList(gR->preReaders, gR->preReaderCount, gR->frameReaders[i])) gR->preReaders[gR->preReaderCount++] = gR->frameReaders[i];
    // Pass 267: a reader of the normal chain drew into the listed anchor's target: the target alone proves nothing.
    if (report.published && gR->anchorByHash && gR->frameReaderSig && !gR->sigAmbiguous) {
        gR->sigAmbiguous = true; logRaw("anchor_target_ambiguous\r\n");
    }
    if (gR->adoptedThisFrame && gR->listedAfterAdopt) {
        if (gR->adoptedBySig && !gR->sigAmbiguous) { gR->sigAmbiguous = true; logRaw("anchor_target_ambiguous\r\n"); }
        unadopt(gR->adoptedThisFrame);
    }
    else if (report.published && gR->adoptedThisFrame && gR->adoptedCount < 16 && !inList(gR->adopted, gR->adoptedCount, gR->adoptedThisFrame)) {
        gR->adopted[gR->adoptedCount++] = gR->adoptedThisFrame;
        if (gR->adoptedKeep) learnAnchor(gR->adoptedThisFrame); // Pass 267: kept for the next launches
    }
    if (report.motionSeen && !report.anchorSeen) // Pass 264: candidates of a frame without anchor
        for (UINT i = 0; i < gR->frameReaderCount && gR->missCandidateCount < 16; ++i)
            if (!inList(gR->missCandidates, gR->missCandidateCount, gR->frameReaders[i]) && !inList(gR->preReaders, gR->preReaderCount, gR->frameReaders[i])) {
                gR->missCandidates[gR->missCandidateCount++] = gR->frameReaders[i];
                uint32_t id = 0;
                { std::lock_guard<std::mutex> lock(gPsIdMutex); auto it = gPsId.find(gR->frameReaders[i]); if (it != gPsId.end()) id = it->second; }
                char line[64]; std::snprintf(line, sizeof(line), "anchor_miss_candidate ps=%08x\r\n", id); logRaw(line);
            }
    gR->listedAfterAdopt = false;
    gR->lastMissed = before == Mode::armed && !report.published;
    if (report.motionSeen) {
        if (gR->hashDrawnThisFrame) {
            if (gR->noHashFrames >= kStructuralAfter && gR->hashResumeLogs < 8) {
                ++gR->hashResumeLogs;
                char line[64]; std::snprintf(line, sizeof(line), "anchor_hash_resumed after=%u\r\n", gR->noHashFrames); logRaw(line);
            }
            gR->noHashFrames = 0;
        } else if (gR->noHashFrames < 100000) ++gR->noHashFrames;
    }
    gR->hashDrawnThisFrame = false;
    gR->frameReaderCount = 0; gR->adoptedThisFrame = nullptr; gR->anchorByHash = false; gR->adoptChecks = 0;
    gR->fsAfterMotion = gR->readsScene = gR->readsShaped = 0; gR->frameReaderSig = gR->adoptedBySig = gR->adoptedKeep = false;
    endFullPhase(gR->ctx.Get()); ++gR->frameNo;
    gpuOnPresent();
    gR->fillsCompute = gR->fillsPost = gR->fillsSmall = 0; gR->stencilCopies = gR->stencilSkipped = 0;
    // Twins are refilled at their first use in the next frame: their pending
    // stencil copies go. The stand-in keeps its own until its depth changes.
    {
        auto& v = gR->stencilPending; size_t k = 0;
        for (size_t i = 0; i < v.size(); ++i) if (v[i].res == gR->fullDepth.Get()) v[k++] = std::move(v[i]); else ++gR->stencilSkipped;
        v.resize(k);
    }
    gR->motionSeen = gR->anchorSeen = gR->published = gR->backendFailed = gR->jitteredThisFrame = gR->postAnchor = gR->sceneStarted = false;
    gR->publishedScene = nullptr;
    gR->depthSrv.Reset();
    gR->subresPrepared = gR->subresEnlarged = gR->subresRan = false; gR->subresLargeDraws = 0; // Pass 271
    gR->subresSmall.Reset(); gR->subresLarge.Reset();
    // A permanently failed engine publication program must not leave the
    // game's reduced resolution enabled through endless fallback/relearn.
    if (gCfg.subres && gR->subresFailed) {
        gR->controller.backendBroken();
        gR->decision=gR->controller.decision();
    }
    if (gR->decision.wantBackend && gBackend && gR->width && gR->height) {
        ++gR->st.prepares;
        HRESULT hr;
        { Inside inside; hr = gBackend->prepare(gR->ctx.Get(), gR->width, gR->height, outputWidth(), outputHeight()); }
        // Compile the prepare shader and size private targets here, at the
        // Present boundary, instead of in the middle of the first armed frame.
        if (SUCCEEDED(hr)) { Inside inside; hr = ensureProgram(); if (SUCCEEDED(hr)) hr = ensureSized(); }
        gR->st.lastBackend = hr;
        if (SUCCEEDED(hr)) { gR->prepareFailures = 0; gR->controller.setBackendReady(true); }
        else if (++gR->prepareFailures >= 2) gR->controller.backendBroken();
        else gR->controller.restart();
        gR->decision = gR->controller.decision();
    }
    // Menu: a new DLSS preset re-creates the NGX feature at this Present boundary.
    if (gRecreateFeature.exchange(false) && gBackend && gR->width && gR->height && gR->controller.mode() == Mode::armed) {
        HRESULT hr;
        { Inside inside; hr = gBackend->prepare(gR->ctx.Get(), gR->width, gR->height, outputWidth(), outputHeight()); }
        gR->st.lastBackend = hr;
        logLine(SUCCEEDED(hr) ? "menu_feature_recreated" : "menu_feature_recreate_failed");
        if (FAILED(hr)) { gR->controller.setBackendReady(false); gR->controller.restart(); gR->decision = gR->controller.decision(); }
    }
    if (gap) gR->decision.reset=true;
    if (gR->controller.mode() == Mode::dead) { die(report.deviceLost ? "device_removed" : "backend_broken"); return; }
    if (gCfg.subres) subresApply(); // never reassert SubResolution after terminal failure
    if (gProbeOpen.load(std::memory_order_relaxed) && gR->controller.mode() == Mode::armed &&
        (++gProbeFrames >= kProbeFrames || gProbeLogged >= 96)) { closeProbe(); logLine("scene_probe_closed"); }
    if (gDiagKeys) bisectKeys();
    // Pass 269: not with HDR, whose pass finds the interface where the final image differs from the composed scene.
    if (gPostFinal.load(std::memory_order_relaxed) && !gHdrCapture) finalPost(chain, gR->device.Get(), gR->ctx.Get());
    drawAimDot(chain, gR->device.Get(), gR->ctx.Get(), report.published);
    drawMeter(chain,gR->device.Get(),gR->ctx.Get(),gDiagKeys ? bisectStepsLeft() : gFrameWarp.load(std::memory_order_relaxed) ? gFrameWarpTag.load(std::memory_order_relaxed) : -1);
    if (gR->controller.mode() != before) logLine(modeName(gR->controller.mode()));
    else if (gCfg.logInterval && gR->controller.stats().presents % gCfg.logInterval == 0) logLine("tick");
    if (gCfg.logInterval && gR->controller.stats().presents % (gCfg.logInterval * 20) == 0) { // Pass 255 summary, every ~20 s
        char line[224]; std::snprintf(line, sizeof(line), "vt_bias bias=%.1f shaders=%u vs_shaders=%u buffers=%u draws_immediate=%llu draws_deferred=%llu contexts=%u patches=%llu full=%d\r\n",
            double(gVtBias.load()), gVtShaders.load(), gVtVsShaders.load(), gVtBuffers.load(), (unsigned long long)gVtDrawsImmediate.load(),
            (unsigned long long)gVtDrawsDeferred.load(), gVtContexts.load(), (unsigned long long)gVtPatches.load(), gVtFull.load() ? 1 : 0);
        logRaw(line);
        frameWarpSummary(); // Pass 289
        frameGenSummary();  // Pass 293
        if (gCfg.subres) { // Pass 271
            std::snprintf(line, sizeof(line), "subres_summary runs=%llu enlarged=%llu prepared=%llu scene=%ux%u display=%ux%u failed=%d late_jitter_end=%llu\r\n",
                (unsigned long long)gR->subresRuns, (unsigned long long)gR->subresEnlargedFrames, (unsigned long long)gR->subresPreparedFrames,
                gR->width, gR->height, gDisplayW.load(), gDisplayH.load(), gR->subresFailed ? 1 : 0, (unsigned long long)gR->subresLateJitterEnds);
            logRaw(line);
        }
        if (gVignetteShaders.load()) { // Pass 272
            std::snprintf(line, sizeof(line), "vignette_off on=%d shaders=%u patches=%llu\r\n", gVignetteOff.load() ? 1 : 0, gVignetteShaders.load(), (unsigned long long)gVignettePatches.load());
            logRaw(line);
        }
        if (gDofShaders.load()) {
            std::snprintf(line, sizeof(line), "dof_off on=%d shaders=%u patches=%llu\r\n", gDofOff.load() ? 1 : 0, gDofShaders.load(), (unsigned long long)gDofPatches.load());
            logRaw(line);
        }
        if (gFovShaders.load()) {
            std::snprintf(line, sizeof(line), "fov_camera deg=%.2f reads=%llu shaders=%u display=%ux%u\r\n", double(gCameraFovDeg.load()), (unsigned long long)gFovReads.load(),
                gFovShaders.load(), gDisplayW.load(), gDisplayH.load());
            logRaw(line);
        }
    }
    refreshViewports();
}

// ---------------------------------------------------------------- NVIDIA Reflex (low latency, optional boost)
// Public NVAPI entry points (github.com/NVIDIA/nvapi, MIT): nvapi64.dll ships
// with the NVIDIA driver; functions are resolved through nvapi_QueryInterface.
// The game has no Reflex markers of its own: the proxy sleeps right after each
// Present, the closest point to the start of the next frame's simulation, and
// marks present start/end and simulation start for the driver.
namespace reflex {
struct SleepParams { uint32_t version; uint8_t lowLatency, boost; uint32_t minimumIntervalUs; uint8_t useMarkers, useMinQueue, rsvd[30]; };
struct MarkerParams { uint32_t version; uint64_t frameId; int32_t marker; uint64_t rsvd0; uint8_t rsvd[56]; };
static_assert(sizeof(SleepParams) == 44, "NV_SET_SLEEP_MODE_PARAMS_V1 layout");
static_assert(sizeof(MarkerParams) == 88, "NV_LATENCY_MARKER_PARAMS_V1 layout");
using QueryFn = void* (__cdecl*)(uint32_t);
using InitFn = int (__cdecl*)();
using SetSleepFn = int (__cdecl*)(IUnknown*, SleepParams*);
using SleepFn = int (__cdecl*)(IUnknown*);
using MarkerFn = int (__cdecl*)(IUnknown*, MarkerParams*);
// NV_LATENCY_RESULT_PARAMS_V1: the driver's report of the last 64 frames (times in microseconds).
struct FrameReport { uint64_t frameId, inputSample, simStart, simEnd, submitStart, submitEnd, presentStart, presentEnd,
    driverStart, driverEnd, queueStart, queueEnd, gpuStart, gpuEnd; uint32_t gpuActiveUs, gpuFrameUs; uint8_t rsvd[120]; };
struct LatencyResult { uint32_t version; uint32_t pad; FrameReport frames[64]; uint8_t rsvd[32]; };
static_assert(sizeof(FrameReport) == 240, "NV_LATENCY_RESULT_PARAMS frame report layout");
static_assert(sizeof(LatencyResult) == 15400, "NV_LATENCY_RESULT_PARAMS_V1 layout");
using GetLatencyFn = int (__cdecl*)(IUnknown*, LatencyResult*);
SetSleepFn setSleep{}; SleepFn sleep{}; MarkerFn marker{}; GetLatencyFn getLatency{};
ComPtr<ID3D11Device> device; uint64_t frame{1}; bool tried{}, active{};
// Menu: a new Reflex level is sent to the driver at the next Present.
void follow() noexcept {
    const int level = gReflexLevel.load(std::memory_order_relaxed);
    if (!active || !setSleep || !gDriverLevel.needed(level,frame)) return;
    SleepParams p{}; p.version = uint32_t(sizeof(p)) | (1u << 16);
    p.lowLatency = level >= 1 ? 1 : 0; p.boost = level >= 2 ? 1 : 0;
    const int r = setSleep(device.Get(), &p);
    gDriverLevel.result(level,frame,r==0);
    if(r==0)gLatencyMs=0.;
    char line[80]; std::snprintf(line, sizeof(line), "menu_reflex level=%d status=%d\r\n", level, r); logRaw(line);
}
enum : int32_t { simulationStart = 0, simulationEnd = 1, submitStart = 2, submitEnd = 3, presentStart = 4, presentEnd = 5 };
void mark(int32_t type) noexcept {
    if (!marker) return;
    MarkerParams p{}; p.version = uint32_t(sizeof(p)) | (1u << 16); p.frameId = frame; p.marker = type;
    marker(device.Get(), &p);
}
void start(IDXGISwapChain* chain) noexcept {
    tried = true;
    if (FAILED(chain->GetDevice(IID_PPV_ARGS(device.GetAddressOf())))) { logRaw("reflex_unavailable no_device\r\n"); return; }
    wchar_t path[MAX_PATH]{}; const UINT n = GetSystemDirectoryW(path, MAX_PATH);
    if (!n || n > MAX_PATH - 16) return;
    std::wcscat(path, L"\\nvapi64.dll");
    HMODULE m = LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    auto query = m ? reinterpret_cast<QueryFn>(GetProcAddress(m, "nvapi_QueryInterface")) : nullptr;
    auto init = query ? reinterpret_cast<InitFn>(query(0x0150e828)) : nullptr;
    if (!init || init() != 0) { logRaw("reflex_unavailable nvapi\r\n"); device.Reset(); return; }
    setSleep = reinterpret_cast<SetSleepFn>(query(0xac1ca9e0));
    sleep = reinterpret_cast<SleepFn>(query(0x852cd1d2));
    marker = reinterpret_cast<MarkerFn>(query(0xd9984c05));
    getLatency = reinterpret_cast<GetLatencyFn>(query(0x1a587f9c));
    if (!setSleep || !sleep) { logRaw("reflex_unavailable entry_points\r\n"); device.Reset(); return; }
    SleepParams p{}; p.version = uint32_t(sizeof(p)) | (1u << 16);
    const int level = gReflexLevel.load(std::memory_order_relaxed);
    p.lowLatency = level >= 1 ? 1 : 0; p.boost = level >= 2 ? 1 : 0;
    const int r = setSleep(device.Get(), &p);
    gDriverLevel.result(level,frame,r==0);
    if(r==0)gLatencyMs=0.;
    active = true; // entry points available. follow() retries a rejected initial choice.
    char line[96]; std::snprintf(line, sizeof(line), "reflex_%s low_latency=%d boost=%d status=%d\r\n", r==0 ? (p.lowLatency ? "on" : "off_measuring") : "refused", int(p.lowLatency), int(p.boost), r);
    logRaw(line);

}
// Every 30 frames: average latency of the frames the driver reports with
// both a simulation start marker and the end of their GPU work.
void sampleLatency() noexcept {
    if (!getLatency || frame % 30) return;
    static LatencyResult res; std::memset(&res, 0, sizeof(res));
    res.version = uint32_t(sizeof(res)) | (1u << 16);
    const int status = getLatency(device.Get(), &res);
    static int told = 0;
    if (told < 3) {
        ++told; unsigned ids = 0; const FrameReport* last = nullptr;
        for (const auto& f : res.frames) if (f.frameId) { ++ids; last = &f; }
        char line[256]; std::snprintf(line, sizeof(line), "reflex_latency_probe status=%d frames=%u id=%llu sim=%llu present=%llu gpu_start=%llu gpu_end=%llu\r\n", status, ids,
            last ? (unsigned long long)last->frameId : 0ull, last ? (unsigned long long)last->simStart : 0ull, last ? (unsigned long long)last->presentStart : 0ull,
            last ? (unsigned long long)last->gpuStart : 0ull, last ? (unsigned long long)last->gpuEnd : 0ull);
        logRaw(line);
    }
    gLatencyMs=0.; // an empty or stale sample must not survive in the overlay
    if (status != 0) return;
    uint64_t newest=0;
    double sum = 0; unsigned n = 0;
    for (const auto& f : res.frames) if (gDriverLevel.current(f.frameId,frame) && f.simStart &&
        f.gpuEnd > f.simStart && f.gpuEnd - f.simStart < 1000000) {
        sum += double(f.gpuEnd - f.simStart); ++n;
        if(f.frameId>newest)newest=f.frameId;
    }
    if(!n || newest<=gDriverLevel.lastReport)return;
    gDriverLevel.lastReport=newest;
    gLatencyMs=sum/n/1000.0;
    if(gLite.load()&&gCfg.logPath[0]&&frame%120==0){
        char sample[160];
        std::snprintf(sample,sizeof(sample),"native_marker mode=native pc_latency_ms=%.1f reflex_applied=%d reports=%u\r\n",
                      gLatencyMs,gDriverLevel.applied,n);
        logRaw(sample);
    }
    // Pass 237, every 240 frames: is the frame limited by the CPU or the GPU?
    // cpu = render thread from the end of the Reflex sleep to Present (game
    // and mod work, waits for the game's other threads included); gpu_active =
    // time the GPU was busy on the frame; gpu_frame = GPU start to start.
    if (frame % 240) return;
    double cpu = 0, active = 0, gframe = 0, present = 0; unsigned m = 0;
    for (const auto& f : res.frames) {
        if (!gDriverLevel.current(f.frameId,frame) || !f.simStart || f.presentStart <= f.simStart || f.presentStart - f.simStart > 1000000 || !f.gpuActiveUs) continue;
        cpu += double(f.presentStart - f.simStart); active += f.gpuActiveUs; gframe += f.gpuFrameUs;
        if (f.presentEnd > f.presentStart && f.presentEnd - f.presentStart < 1000000) present += double(f.presentEnd - f.presentStart);
        ++m;
    }
    if (!m) return;
    char line[200]; std::snprintf(line, sizeof(line), "frame_split cpu_ms=%.2f present_ms=%.2f gpu_active_ms=%.2f gpu_frame_ms=%.2f latency_ms=%.1f frames=%u\r\n",
        cpu / m / 1000.0, present / m / 1000.0, active / m / 1000.0, gframe / m / 1000.0, gLatencyMs, m);
    logRaw(line);
}
// Pass 293: Streamline's Reflex takes over (frame generation): our low
// latency mode off on the game's device, no more markers or sleeps from us.
void standDown() noexcept {
    if (!active) { tried = true; return; }
    if (setSleep) { SleepParams p{}; p.version = uint32_t(sizeof(p)) | (1u << 16); setSleep(device.Get(), &p); }
    active = false; tried = true; gLatencyMs = 0.;
    logRaw("reflex_handover to=streamline\r\n");
}
bool begin(IDXGISwapChain* chain) noexcept {
    if(!tried)start(chain);
    if(!active)return false;
    if(gDriverLevel.applied>=0){mark(submitEnd);mark(presentStart);}
    return true;
}
void finish(HRESULT hr) noexcept {
    if(gDriverLevel.applied>=0)mark(presentEnd);
    ++frame;
    if(hr!=S_OK){
        // Occlusion, device loss or rejected presentation. Drop the window
        // of latency samples, including the first frame after recovery.
        gDriverLevel.since=frame+1;gLatencyMs=0.;return;
    }
    if(gDriverLevel.applied>=0)sampleLatency();
    follow();
    if(gDriverLevel.applied<0)return;
    if(gDriverLevel.applied>0 && sleep(device.Get())!=0){
        gDriverLevel.since=frame+1;gLatencyMs=0.;return;
    }
    // FC4 has no native simulation markers. This is a PC latency estimate.
    mark(simulationStart);mark(simulationEnd);mark(submitStart);
}
} // namespace reflex

// Pass 262: our sharpening / vibrance on the back buffer (game picture and
// interface), before the counter is drawn. Runs in the full runtime when the
// menu asks for the final image, and always in the light install (mode
// "Desactive", where no DLSS/DLAA output exists).
void finalPost(IDXGISwapChain* chain, ID3D11Device* d, ID3D11DeviceContext* c) noexcept {
    const float sharpen = gPostSharpen.load(std::memory_order_relaxed), vibrance = gPostVibrance.load(std::memory_order_relaxed);
    if (!gradeActive()) return; // Pass 283: the sparks pass runs on the DLSS output only
    if (!gFinalPost) gFinalPost = new (std::nothrow) fc4native::FinalPost();
    if (!gFinalPost) return;
    Inside inside;
    const HRESULT hr = gFinalPost->apply(d, c, chain, sharpen, vibrance, gPostContrast.load(std::memory_order_relaxed),
        gPostSaturation.load(std::memory_order_relaxed), gPostExposure.load(std::memory_order_relaxed));
    if (gFinalLogs < 4 && (hr != S_FALSE || !gFinalLogs)) {
        ++gFinalLogs;
        char line[160]; std::snprintf(line, sizeof(line), "post_final hr=0x%08lx sharpen=%.2f vibrance=%.2f display=%ux%u lite=%d\r\n", (unsigned long)hr, double(sharpen),
            double(vibrance), gDisplayW.load(), gDisplayH.load(), gLite.load() ? 1 : 0);
        logRaw(line);
    }
}
// ---- Pass 269: compose copies for the HDR pass (copies only, mid-frame)
DXGI_FORMAT noSrgb(DXGI_FORMAT f) noexcept {
    return f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB ? DXGI_FORMAT_B8G8R8A8_UNORM : f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB ? DXGI_FORMAT_R8G8B8A8_UNORM : f;
}
// ---------------------------------------------------------------- Pass 289: live Frame Warp
// A camera upload (928/960-byte constant buffer, CPU copy of the whole upload).
void cameraNoteUpload(ID3D11Resource* r, const void* data, UINT width) noexcept {
    if (!data || !fc4fw::cameraUploadBytes(width) || !cameraWatching()) return;
    fc4fw::Camera cam{};
    if (!fc4fw::decodeCamera(static_cast<const float*>(data), width / 4, cam)) return;
    for (auto& u : gCam.uploads) if (u.buffer == r) { u.cam = cam; return; }
    gCam.uploads[gCam.uploadNext++ % 4] = {r, cam};
}
// The frame's camera: the upload bound at VS b0 when the main depth is in use.
void cameraBind() noexcept {
    if (gCam.camCheckFrame != gR->frameNo) { gCam.camCheckFrame = gR->frameNo; gCam.camChecks = 0; }
    if (++gCam.camChecks > 64) return;
    ID3D11Buffer* cb = nullptr;
    gR->ctx->VSGetConstantBuffers(0, 1, &cb);
    if (!cb) return;
    for (const auto& u : gCam.uploads)
        if (u.buffer == cb) {
            gCam.frameCam = u.cam; gCam.camFrame = gR->frameNo;
            gCameraTick.store(GetTickCount64(), std::memory_order_relaxed);
            gCameraEver.store(true, std::memory_order_relaxed);
            break;
        }
    cb->Release();
}
void frameWarpAfterCompose() noexcept {
    auto& fw = *gFw;
    Inside inside;
    if (FAILED(fw.pass.initialize(gR->device.Get()))) { fw.dead = true; logRaw("framewarp_off why=shader_compile\r\n"); return; }
    ComPtr<ID3D11RenderTargetView> rtv; ComPtr<ID3D11DepthStencilView> dsv;
    gR->ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), dsv.GetAddressOf());
    if (!rtv || dsv) return;
    D3D11_RENDER_TARGET_VIEW_DESC rd{}; rtv->GetDesc(&rd);
    ComPtr<ID3D11Resource> res; ComPtr<ID3D11Texture2D> tex;
    rtv->GetResource(res.GetAddressOf());
    if (rd.ViewDimension != D3D11_RTV_DIMENSION_TEXTURE2D || rd.Texture2D.MipSlice || !res || FAILED(res.As(&tex))) return;
    D3D11_TEXTURE2D_DESC d{}; realDesc(tex.Get(), &d);
    if (fw.pass.captureHudless(gR->ctx.Get(), tex.Get(), d)) fw.hudlessFrame = gR->frameNo;
}
// At Present, before the final grade / aim dot / counter: warp the frame to
// the mouse turn the game consumed after this frame's input sample.
// Pass 298 (trial 16:45: still jerky): what the predictor saw and decided,
// frame by frame, while the mouse or the camera moves. Two bursts of 240
// lines: once k is first measured, and again a minute later. Angles in mrad.
void frameWarpTrace(FrameWarpLive& fw) noexcept {
    const auto& tr = fw.predictor.trace();
    const auto& st = fw.predictor.state();
    if (tr.cal && fw.calibrationLogs < 30) {
        ++fw.calibrationLogs;
        char line[128]; std::snprintf(line, sizeof(line), "framewarp_calibration n=%u k=%.6g verdict=%c k_now=%.6g trusted=%d\r\n",
            fw.calibrationLogs, tr.calK, tr.cal, st.kYaw, st.trusted ? 1 : 0);
        logRaw(line);
    }
    if (fw.traceBursts < 2 && !fw.traceLeft && st.calibrations >= 1 && (fw.traceNext == ~0ull || fw.frames >= fw.traceNext)) {
        fw.traceLeft = 240; ++fw.traceBursts; fw.traceNext = fw.frames + 3600;
        char line[96]; std::snprintf(line, sizeof(line), "framewarp_trace_start burst=%u frame=%llu\r\n", fw.traceBursts, (unsigned long long)fw.frames); logRaw(line);
    }
    if (!fw.traceLeft || (tr.c0 == 0 && std::abs(tr.dyaw) < 1e-4 && tr.out == 0)) return;
    --fw.traceLeft;
    char line[160]; std::snprintf(line, sizeof(line), "fwt f=%llu c=%.0f,%.0f turn=%.2f yaw=%.1f pitch=%.1f pend=%.2f out=%.2f %c%c\r\n",
        (unsigned long long)fw.frames, tr.c0, tr.c1, tr.dyaw * 1000, tr.yaw * 1000, tr.pitch * 1000, tr.pend * 1000, tr.out * 1000,
        tr.flag, st.trusted ? 'T' : '-');
    logRaw(line);
}
void frameWarpPresent(IDXGISwapChain* chain) noexcept {
    if (!gFrameWarp.load(std::memory_order_relaxed) || !chain || !gBackend) return;
    if (!gFw) {
        gFw = new (std::nothrow) FrameWarpLive();
        if (!gFw) return;
        logRaw("framewarp_on\r\n");
    }
    auto& fw = *gFw;
    if (fw.dead) return;
    if (!fw.inputsTried) {
        fw.inputsTried = true;
        Inside inside;
        fw.inputs = fc4fw::installInputObservers();
        char line[96]; std::snprintf(line, sizeof(line), "framewarp_inputs hooks=%s\r\n", fw.inputs); logRaw(line);
    }
    ++fw.frames;
    {
        const bool down = (GetAsyncKeyState(VK_F7) & 0x8000) != 0;
        if (down && !fw.f7Down) {
            static const int kNext[4] = {1, 2, 3, 0};
            fw.variant = kNext[fw.variant]; fw.variantShown = true;
            char line[64]; std::snprintf(line, sizeof(line), "framewarp_variant v=%d frame=%llu\r\n", fw.variant, (unsigned long long)fw.frames); logRaw(line);
        }
        fw.f7Down = down;
        gFrameWarpTag.store(fw.variantShown ? fw.variant : -1, std::memory_order_relaxed);
    }
    const bool cam = gCam.camFrame == gR->frameNo;
    fw.predictor.present(fc4fw::inputTotals(), cam ? &gCam.frameCam.view : nullptr);
    frameWarpTrace(fw);
    double dyaw = 0, dpitch = 0;
    const char* other = nullptr;
    if (gCfg.subres) other = "moteur_route";
    else if (gHdrCapture) other = "hdr_output";
    else if (!gR->published) { ++fw.noFrame; return; }
    else if (!cam) { ++fw.noCamera; return; }
    else if (fw.hudlessFrame != gR->frameNo) { ++fw.noHudless; return; }
    else if (!fw.predictor.late(dyaw, dpitch)) { ++fw.untrusted; return; }
    else if (std::abs(dyaw) < 2e-5 && std::abs(dpitch) < 2e-5) { ++fw.still; return; } // nothing to show: no GPU work
    {
        static const double kGain[4] = {0.0, 1.0, -1.0, 0.5};
        dyaw *= kGain[fw.variant]; dpitch *= kGain[fw.variant];
    }
    ComPtr<ID3D11Texture2D> back;
    D3D11_TEXTURE2D_DESC bd{};
    if (!other) {
        if (FAILED(chain->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf()))) || !back) other = "back_buffer";
        else {
            realDesc(back.Get(), &bd);
            const auto hd = fw.pass.hudlessDesc();
            if (fc4fw::eightBitTypeless(bd.Format) == DXGI_FORMAT_UNKNOWN || bd.SampleDesc.Count != 1 || bd.ArraySize != 1) other = "back_buffer_format";
            else if (hd.Width != bd.Width || hd.Height != bd.Height) other = "hudless_size";
            else if (!gR->depth) other = "no_depth";
        }
    }
    if (other) {
        ++fw.other; fw.lastOther = other;
        if (fw.refusalLogs < 4) { ++fw.refusalLogs; char line[96]; std::snprintf(line, sizeof(line), "framewarp_refused why=%s\r\n", other); logRaw(line); }
        return;
    }
    Inside inside;
    auto* c = gR->ctx.Get();
    if (fw.depthFor != gR->depth.Get()) {
        fw.depthSrv.Reset(); fw.depthFor = nullptr;
        if (SUCCEEDED(gR->device->CreateShaderResourceView(gR->depth.Get(), nullptr, fw.depthSrv.GetAddressOf()))) fw.depthFor = gR->depth.Get();
    }
    D3D11_TEXTURE2D_DESC dd{}; realDesc(gR->depth.Get(), &dd);
    if (!fw.depthSrv || FAILED(fw.pass.ensureSurfaces(bd.Width, bd.Height))) { fw.dead = true; logRaw("framewarp_off why=surfaces\r\n"); return; }
    WarpLiveBoundary b{};
    b.frame = unsigned(gR->frameNo + 1);
    // The live route's own contract (Pass 289): private surfaces, isolated
    // state (scratch context state), HUD from the compose difference, late
    // turn from consumed mouse counts. Each fact is checked above.
    b.querySafe = b.isolatedState = b.privateResources = b.independentLatePose = true;
    b.hudSemantics = b.guideAbi = b.previousWorkRetired = true;
    b.live = true;
    if (!gBackend->prepareLatewarp(c, bd.Width, bd.Height, b)) {
        if (++fw.prepareFailures == 30) { fw.dead = true; logRaw("framewarp_off why=backend_unavailable (nvngx_latewarp.dll, see ngx_latewarp lines)\r\n"); }
        ++fw.other; fw.lastOther = "backend_prepare";
        return;
    }
    fw.prepareFailures = 0;
    ComPtr<ID3D11DeviceContext1> c1;
    if (FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))) { fw.dead = true; return; }
    const fc4fw::Mat4 target = fc4fw::rotateView(gCam.frameCam.view, fw.predictor.up(), dyaw, dpitch);
    fc4fw::Mat4 view = gCam.frameCam.view, proj = gCam.frameCam.proj, targetView = target, targetProj = gCam.frameCam.proj;
    bool ok = false;
    {
        ComPtr<ID3DDeviceContextState> old;
        c1->SwapDeviceContextState(fw.pass.scratch(), old.GetAddressOf());
        c1->ClearState();
        if (SUCCEEDED(fw.pass.split(c, back.Get(), bd, fw.depthSrv.Get(), dd.Width, dd.Height))) {
            fc4warp::Inputs<ID3D11Texture2D> in{};
            in.scene = fw.pass.scene(); in.ui = fw.pass.ui(); in.depth = fw.pass.depth(); in.motion = fw.pass.motion(); in.output = fw.pass.output();
            in.targetView = targetView.data(); in.targetProjection = targetProj.data();
            in.renderedView = view.data(); in.renderedProjection = proj.data();
            in.width = bd.Width; in.height = bd.Height; in.frame = b.frame;
            in.depthConvention = fc4warp::DepthConvention::reverseZ;
            ok = gBackend->evaluateLatewarp(c, in, b) && SUCCEEDED(fw.pass.publish(c, back.Get(), bd));
        }
        c1->ClearState();
        c1->SwapDeviceContextState(old.Get(), nullptr);
    }
    if (!ok) {
        ++fw.failures;
        if (fw.failures >= 8) { fw.dead = true; logRaw("framewarp_off why=evaluate_failed\r\n"); }
        return;
    }
    ++fw.warped; fw.sumYaw += std::abs(dyaw); fw.sumPitch += std::abs(dpitch);
    if (fw.warped == 1) logRaw("framewarp_first_warp\r\n");
}
// ---------------------------------------------------------------- Pass 293: DLSS Frame Generation
// At Present (onPresent, before frameNo advances): depth and motion as given
// to DLSS (render size), the camera of this frame and of the previous one,
// the jitter sent to DLSS and the compose output (scene without interface).
void frameGenCollect() noexcept {
    gFg.valid = false;
    if (!gFrameGenObserve.load(std::memory_order_relaxed)) { gFg.prevFrame = ~0ull; return; }
    if (!gFw) { gFw = new (std::nothrow) FrameWarpLive(); if (!gFw) return; }
    auto& fw = *gFw;
    const char* why = nullptr;
    if (gCfg.subres) why = "moteur_route";
    else if (!gR->published) why = "no_scene";
    else if (gFg.evalFrame != gR->frameNo) why = "no_dlss_frame";
    else if (gCam.camFrame != gR->frameNo) why = "no_camera";
    else if (!gR->depth || !gR->motion) why = "no_depth";
    if (why) {
        gFg.prevFrame = ~0ull;
        if (std::strcmp(why, "no_scene") && gFg.refusals < 6) { ++gFg.refusals; char line[80]; std::snprintf(line, sizeof(line), "framegen_input_refused why=%s\r\n", why); logRaw(line); }
        return;
    }
    const bool reset = gFg.reset || gFg.prevFrame + 1 != gR->frameNo;
    auto& k = gFg.src.constants;
    if (!fc4fg::slCamera(gCam.frameCam, reset ? gCam.frameCam : gFg.prevCam, k.camera)) {
        gFg.prevFrame = ~0ull;
        if (gFg.refusals < 6) { ++gFg.refusals; logRaw("framegen_input_refused why=camera\r\n"); }
        return;
    }
    k.jitterX = gFg.jitterX; k.jitterY = gFg.jitterY; k.reset = reset;
    gFg.src.depth = gR->depth.Get(); gFg.src.motion = gR->motion.Get();
    gFg.src.renderWidth = gR->width; gFg.src.renderHeight = gR->height;
    // The grade on the final image would make every pixel differ from the
    // compose output: no image without interface then (the HUD is generated too).
    gFg.src.hudless = fw.hudlessFrame == gR->frameNo && !(gPostFinal.load(std::memory_order_relaxed) && gradeActive()) ? fw.pass.hudless() : nullptr;
    gFg.prevCam = gCam.frameCam; gFg.prevFrame = gR->frameNo;
    gFg.frame = gR->frameNo; gFg.valid = true;
}
// After our Present: follow the presenter's state (log on change).
void frameGenAfterPresent() noexcept {
    if (!gPresenter) return;
    const bool ready = gPresenter->frameGenReady();
    const int wanted = gFrameGenWanted.load(std::memory_order_relaxed);
    gFrameGenObserve = ready && wanted > 0;
    const auto st = gPresenter->frameGenStats();
    // Pass 297 (owner, 2026-12-16): the counter shows the images on screen,
    // not only the rendered ones: shown / real over the last 32 real frames.
    {
        static unsigned long long real0 = 0, shown0 = 0;
        if (!ready || !st.generating) { gFrameGenShown.store(1.f, std::memory_order_relaxed); real0 = st.realFrames; shown0 = st.shownFrames; }
        else if (st.realFrames < real0 || st.shownFrames < shown0) { real0 = st.realFrames; shown0 = st.shownFrames; }
        else if (st.realFrames - real0 >= 32) {
            gFrameGenShown.store(float(double(st.shownFrames - shown0) / double(st.realFrames - real0)), std::memory_order_relaxed);
            real0 = st.realFrames; shown0 = st.shownFrames;
        }
    }
    if (st.state != gFg.lastState || wanted != gFg.lastWanted) {
        gFg.lastState = st.state; gFg.lastWanted = wanted;
        char line[160]; std::snprintf(line, sizeof(line), "framegen state=%s wanted=x%d max=x%d init=%d\r\n", st.state, wanted + 1, st.maxGenerated + 1, st.initResult);
        logRaw(line);
    }
}
void frameGenSummary() noexcept {
    if (!gFrameGenDir[0] || !gPresenter) return;
    const auto st = gPresenter->frameGenStats();
    static unsigned long long lastReal = 0, lastShown = 0, lastGen = 0;
    const unsigned long long real = st.realFrames - lastReal, shown = st.shownFrames - lastShown, gen = st.generatedRealFrames - lastGen;
    lastReal = st.realFrames; lastShown = st.shownFrames; lastGen = st.generatedRealFrames;
    char line[256]; std::snprintf(line, sizeof(line), "framegen_summary state=%s wanted=x%d generating=x%d real=%llu with_generation=%llu shown=%llu shown_per_real=%.2f status=0x%x vram_mb=%llu hudless=%d\r\n",
        st.state, gFrameGenWanted.load() + 1, st.generating + 1, real, gen, shown, real ? double(shown) / double(real) : 0.0, st.lastStatus,
        st.vramEstimate >> 20, gFg.src.hudless ? 1 : 0);
    logRaw(line);
}
void frameWarpSummary() noexcept {
    if (!gFw) return;
    auto& fw = *gFw;
    const auto& st = fw.predictor.state();
    unsigned long long di = 0, raw = 0; fc4fw::inputCalls(di, raw);
    char line[720]; std::snprintf(line, sizeof(line),
        "framewarp_summary on=%d dead=%d frames=%llu warped=%llu still=%llu untrusted=%llu no_camera=%llu no_hudless=%llu no_frame=%llu other=%llu last_other=%s failures=%llu "
        "source=%s lag=%d up=%d r2=%.3f k_yaw=%.3g k_pitch=%.3g mismatch=%.2f trusted=%d anchored=%d calibrations=%u rejected=%u dropped=%u corrections=%llu avg_turn_mrad=%.2f/%.2f di_calls=%llu raw_calls=%llu inputs=%s ui_grow=%d\r\n",
        gFrameWarp.load() ? 1 : 0, fw.dead ? 1 : 0, (unsigned long long)fw.frames, (unsigned long long)fw.warped, (unsigned long long)fw.still,
        (unsigned long long)fw.untrusted, (unsigned long long)fw.noCamera, (unsigned long long)fw.noHudless, (unsigned long long)fw.noFrame,
        (unsigned long long)fw.other, fw.lastOther, (unsigned long long)fw.failures,
        st.source == 0 ? "directinput" : st.source == 1 ? "raw_input" : "none", st.lag, st.up, st.r2, st.kYaw, st.kPitch, st.mismatch, st.trusted ? 1 : 0,
        st.anchored ? 1 : 0, st.calibrations, st.rejected, st.dropped, st.corrections,
        fw.warped ? 1000.0 * fw.sumYaw / double(fw.warped) : 0.0, fw.warped ? 1000.0 * fw.sumPitch / double(fw.warped) : 0.0, di, raw, fw.inputs,
        fc4fw::kUiGrow);
    logRaw(line);
}

bool hdrCopy(int i, ID3D11Resource* src, DXGI_FORMAT view) noexcept {
    if(i<0||i>=4)return false;
    auto& c = gHdrCap;c.fresh[i]=false;
    ComPtr<ID3D11Texture2D> t;
    if (!src || FAILED(src->QueryInterface(IID_PPV_ARGS(t.GetAddressOf())))) return false;
    ComPtr<ID3D11Device> actual;t->GetDevice(actual.GetAddressOf());
    if(actual.Get()!=gR->device.Get())return false;
    D3D11_TEXTURE2D_DESC d{}; realDesc(t.Get(), &d);
    if (d.SampleDesc.Count != 1 || d.SampleDesc.Quality || d.ArraySize!=1 || !d.MipLevels || !d.Width || !d.Height) return false;
    if (view == DXGI_FORMAT_UNKNOWN) view = d.Format;
    if (!c.tex[i] || c.desc[i].Width != d.Width || c.desc[i].Height != d.Height || c.desc[i].Format != d.Format || c.viewFormat[i] != view) {
        c.srv[i].Reset(); c.tex[i].Reset(); c.desc[i] = {};
        D3D11_TEXTURE2D_DESC n{}; n.Width = d.Width; n.Height = d.Height; n.MipLevels = n.ArraySize = n.SampleDesc.Count = 1;
        n.Format = d.Format; n.Usage = D3D11_USAGE_DEFAULT; n.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        D3D11_SHADER_RESOURCE_VIEW_DESC v{}; v.Format = view; v.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; v.Texture2D.MipLevels = 1;
        const bool ok = SUCCEEDED(gR->device->CreateTexture2D(&n, nullptr, c.tex[i].GetAddressOf())) &&
            SUCCEEDED(gR->device->CreateShaderResourceView(c.tex[i].Get(), &v, c.srv[i].GetAddressOf()));
        if (c.logs < 12) {
            ++c.logs;
            char line[160]; std::snprintf(line, sizeof(line), "hdr_capture slot=%d size=%ux%u format=%d view=%d mips=%u ok=%d\r\n", i, d.Width, d.Height,
                int(d.Format), int(view), d.MipLevels, ok ? 1 : 0);
            logRaw(line);
        }
        if (!ok) { c.srv[i].Reset(); c.tex[i].Reset(); return false; }
        c.desc[i] = d; c.viewFormat[i] = view;
    }
    oCopySubresourceRegion(gR->ctx.Get(), c.tex[i].Get(), 0, 0, 0, 0, src, 0, nullptr);
    c.fresh[i] = true;
    return true;
}
void hdrBeforeCompose() noexcept { // after the runtime's view swaps: t0 is what the compose pass reads
    Inside inside;
    if(gHdrCap.composeFrame!=gR->frameNo){gHdrCap.composeFrame=gR->frameNo;gHdrCap.frameComposes=0;}
    if(++gHdrCap.frameComposes>gHdrCap.composesMax)gHdrCap.composesMax=gHdrCap.frameComposes;
    // Pass 277: a later draw of a compose-role shader in the same frame
    // (another view, a menu layer) used to restart the capture and could
    // leave no complete pair at Present. Keep the frame's first complete one.
    if(gHdrCap.stamp.matches(gR->lastChain,gR->frameNo)){++gHdrCap.keptFirst;return;}
    // Never pair inputs from different compose draws, even within one frame.
    gHdrCap.invalidate();
    if(!gR->lastChainOurs||!gR->lastChain)return;
    gHdrCap.stamp.begin(gR->lastChain,gR->frameNo);
    ID3D11ShaderResourceView* v[3]{}; gR->ctx->PSGetShaderResources(0, 3, v);
    for (int k = 0; k < 3; k += 2) {
        if (!v[k]) continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; v[k]->GetDesc(&vd);
        if (vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || vd.Texture2D.MostDetailedMip != 0) continue;
        ComPtr<ID3D11Resource> r; v[k]->GetResource(r.GetAddressOf());
        hdrCopy(k ? 1 : 0, r.Get(), vd.Format);
    }
    for (auto* x : v) if (x) x->Release();
}
void hdrAfterCompose() noexcept {
    Inside inside;
    ComPtr<ID3D11RenderTargetView> rtv; gR->ctx->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
    if (!rtv) {gHdrCap.invalidate();return;}
    D3D11_RENDER_TARGET_VIEW_DESC rd{}; rtv->GetDesc(&rd);
    ComPtr<ID3D11Resource> r; rtv->GetResource(r.GetAddressOf());
    const bool copied=gHdrCap.fresh[0]&&rd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&rd.Texture2D.MipSlice==0&&
        hdrCopy(2,r.Get(),noSrgb(rd.Format))&&SUCCEEDED(r.As(&gHdrCap.composeOutput));
    if(!gHdrCap.stamp.finish(gR->lastChain,gR->frameNo,copied))gHdrCap.invalidate();
}
void frameGenAfterPresent() noexcept;
// Our Direct3D 12 chain instead of the game's Present. false: present the game's chain.
bool presentOurs(IDXGISwapChain* chain, ID3D11Device* d, ID3D11DeviceContext* c, UINT sync, UINT flags, HRESULT& hr,
                 bool sourceFrameValid=false,std::uint64_t sourceFrame=0) noexcept {
    if (!gDx12.load(std::memory_order_relaxed)) {if(gPresenter)gPresenter->suspend();return false;}
    if ((flags & DXGI_PRESENT_TEST) || !chain || !d || !c) return false;
    if (!gPresenter) gPresenter = new (std::nothrow) fc4native::Dx12Presenter();
    if (!gPresenter) return false;
    fc4native::DisplayOptions o{}; o.hdr = gHdrOn.load(std::memory_order_relaxed); o.paperNits = gHdrPaper.load(std::memory_order_relaxed);
    // Pass 293: Streamline loads at the presenter's first frame when the menu asked for frame generation at launch.
    o.frameGenDir = gFrameGenDir[0] ? gFrameGenDir : nullptr;
    o.frameGen = gFrameGenWanted.load(std::memory_order_relaxed);
    o.reflexLevel = gReflexLevel.load(std::memory_order_relaxed);
    const fc4native::FrameGenSource* fgSource = sourceFrameValid && gFg.valid && gFg.frame == sourceFrame ? &gFg.src : nullptr;
    auto& cap = gHdrCap;
    fc4native::HdrSources s{};
    const bool have = o.hdr&&sourceFrameValid&&!gDead.load(std::memory_order_relaxed)&&
        cap.stamp.matches(chain,sourceFrame)&&cap.fresh[0]&&cap.fresh[2]&&cap.srv[0]&&cap.srv[2];
    if(o.hdr&&sourceFrameValid){
        if(have)++cap.joinOk;
        else if(cap.stamp.pending)++cap.joinPending;
        else if(!cap.stamp.complete)++cap.joinNone;
        else if(!cap.stamp.matches(chain,sourceFrame))++cap.joinFrame;
        else if(!cap.fresh[0]||!cap.srv[0])++cap.joinScene;
        else ++cap.joinOutput;
    }
    const unsigned reference=have&&cap.fresh[3]&&cap.srv[3]?3u:2u;
    if (have) { s.scene = cap.srv[0].Get(); s.sdr = cap.srv[reference].Get(); if (cap.fresh[1]) s.bloom = cap.srv[1].Get(); }
    // Read existing HDR capture metadata only; no additional copy/readback,
    // no guessed alpha or assumed scRGB source. Log accepted and refused joins.
    if(gCfg.latewarpCapture&&gR&&o.hdr&&sourceFrameValid&&gR->warpHdrRouteLogs<8&&
       (gHdrCapture||gR->warpHdrProbeFrame==sourceFrame)){
        ++gR->warpHdrRouteLogs;
        char line[416];std::snprintf(line,sizeof(line),
            "latewarp_hdr_route frame=%llu source_join=%d scene=%ux%u scene_view=%d sdr=%ux%u sdr_view=%d bloom=%d final_blit_ref=%d independent_hud=0 sc_rgb_input_proven=0 diagnostic_only\r\n",
            static_cast<unsigned long long>(sourceFrame),have?1:0,
            have?cap.desc[0].Width:0u,have?cap.desc[0].Height:0u,have?int(cap.viewFormat[0]):0,
            have?cap.desc[reference].Width:0u,have?cap.desc[reference].Height:0u,have?int(cap.viewFormat[reference]):0,
            have&&cap.fresh[1]?1:0,have&&reference==3?1:0);
        logRaw(line);
    }
    cap.invalidate(); // cached SRVs remain owned through the synchronous presenter call
    HRESULT r;
    { Inside inside; r = gPresenter->present(chain, d, c, sync, flags, o, have ? &s : nullptr, fgSource); }
    gFg.valid = false;
    frameGenAfterPresent();
    const bool used = r != S_FALSE;
    gHdrCapture = r==S_OK && gPresenter->hdrActive() && o.hdr && !gLite.load(std::memory_order_relaxed);
    char line[512];
    if (!used) {
        const char* why = gPresenter->reason();
        if (why && why[0] && why != gDx12Why) { gDx12Why = why; std::snprintf(line, sizeof(line), "dx12_not_used why=%s hr=0x%08lx initial_swap_chain_hr=0x%08lx\r\n", why, (unsigned long)gPresenter->failureResult(), (unsigned long)gPresenter->initialSwapChainResult()); logRaw(line); }
        return false;
    }
    if (FAILED(r) && gDx12Fails < 4) { ++gDx12Fails; std::snprintf(line, sizeof(line), "dx12_present_failed hr=0x%08lx\r\n", (unsigned long)r); logRaw(line); }
    if (gDx12Presents++ % 1200 == 0) {
        const auto st = gPresenter->stats();
        std::snprintf(line, sizeof(line), "dx12 frames=%llu size=%ux%u format=%d tearing=%d display_hdr=%d hdr=%d paper=%.0f peak=%.0f max_lum=%.0f hdr_frames=%llu expanded=%llu sources=%d present_ms=%.2f lite=%d composition=%d samples=%u wait_cpu_ms=%.3f swap_cpu_ms=%.3f max_cpu_ms=%.3f\r\n",
            st.frames, st.width, st.height, st.format, st.tearing ? 1 : 0, st.displayHdr ? 1 : 0, o.hdr ? 1 : 0, double(st.paperNits), double(st.peakNits),
            double(st.maxLuminance), st.hdrFrames, st.expandedFrames, have ? 1 : 0, st.copyMs, gLite.load() ? 1 : 0,st.composition?1:0,st.samples,st.waitMs,st.swapMs,st.maxMs);
        logRaw(line);
        // Pass 277: expansion needs a complete compose pair AND peak > paper x 1.05.
        std::snprintf(line,sizeof(line),"hdr_join ok=%llu pending=%llu none=%llu frame=%llu scene=%llu output=%llu kept_first=%llu composes_max=%u headroom=%d\r\n",
            (unsigned long long)cap.joinOk,(unsigned long long)cap.joinPending,(unsigned long long)cap.joinNone,(unsigned long long)cap.joinFrame,
            (unsigned long long)cap.joinScene,(unsigned long long)cap.joinOutput,(unsigned long long)cap.keptFirst,cap.composesMax,
            st.peakNits>st.paperNits*1.05f?1:0);
        logRaw(line);
    }
    hr = r;
    return true;
}
// Measured at the return of Present, before driver sleep. The next
// interval therefore includes any sleep. This is not scanout latency.
PresentWindow presentWindow;
void recordPacing(HRESULT hr,bool alternate,bool native) noexcept {
    if(!gCfg.logPath[0]||gLogFailed)return;
    if(hr!=S_OK||(!native&&(!gR||!gR->controller.stats().consecutive))){
        presentWindow.clear();return;
    }
    const bool hdr=alternate&&gPresenter&&gPresenter->hdrActive();
    const unsigned path=native?0u:gCfg.subres?1u:gCfg.quality?2u:3u;
    const unsigned output=alternate?(hdr?2u:1u):0u;
    const auto selected=gCfg.hybrid;
    const bool nr=selected==HybridAdmission::pre||selected==HybridAdmission::post;
    // The menu snapshot separates measurement windows. This is a launch
    // label and mix request, not evidence that a given NR image was valid.
    const unsigned guard=nr?nrGuardSnapshot():0;
    const char* backend=native?"none":selected==HybridAdmission::srOnly?"sr12":
        !nr?"direct":!(guard&7u)?"bypass":selected==HybridAdmission::pre?"pre":"post";
    const auto key=(uint64_t(guard)<<49)|uint64_t(path|(output<<2)|(unsigned(gDriverLevel.applied+1)<<4))|
                   (uint64_t(gDisplayW.load())<<8)|(uint64_t(gDisplayH.load())<<32);
    static const auto hz=[](){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);return f.QuadPart;}();
    LARGE_INTEGER now{};PresentSummary sample{};
    if(!QueryPerformanceCounter(&now)){presentWindow.clear();return;}
    if(!presentWindow.add(now.QuadPart,hz,key,sample))return;
    char line[288];
    const char* paths[]{"native","motor","scaled","dlaa"};
    const char* outputs[]{"game","dx12_sdr","dx12_hdr"};
    std::snprintf(line,sizeof(line),
        "pacing path=%s backend=%s mix=%u output=%s applied=%d frames=120 fps=%.2f p50_ms=%.3f p95_ms=%.3f p99_ms=%.3f max_ms=%.3f\r\n",
        paths[path],backend,(guard&7u)*25u,outputs[output],gDriverLevel.applied,1000./sample.avgMs,
        sample.p50,sample.p95,sample.p99,sample.maxMs);
    logRaw(line);
}
// Mode Désactivé: which chain gets the counter, the dot and the final pass.
// Pass 283 bound ONE chain (the best visible one of the first device) and the
// trial of 2026-12-15 19:12 showed it was the wrong one: in play it presented
// at ~1100 fps with ~0.6 ms of GPU per frame (an empty picture), and the game's
// own picture never went through it (no other chain of that device ever won the
// binding, and chains of another device were never even looked at).
// Pass 284: every chain is tagged with an id (private data, no COM reference)
// and keeps its own present rate. We draw on each chain of the drawing device
// that presents at a game rate (smoothed interval >= 2 ms, i.e. <= 500 fps;
// a chain's first 8 presents are drawn) and skip the fast empty ones. If only a chain of another
// device presents at a game rate for 2 s, the drawing device follows it.
// Every chain is logged once (lite_chain_seen) and the rates every ~10 s.
struct LiteChain { unsigned id{}; const void* dev{}; LONGLONG last{}; double ema{}; unsigned presents{}, drawn{}, fastSkips{}; UINT w{}, h{}; };
constexpr unsigned kLiteChains = 8;
LiteChain liteChains[kLiteChains];
unsigned liteNextId{};
unsigned liteSeenLogs{}, liteRateLogs{}, liteSwitches{};
unsigned litePrimary{};             // chain whose presents feed pacing and Reflex markers
LONGLONG liteLastDraw{}, liteLastRates{}, liteFreq{};
SRWLOCK liteLock = SRWLOCK_INIT;    // our draws on the immediate context, one chain at a time
constexpr GUID liteTag{0xabe7dd32,0xa177,0x46fe,{0x95,0xdb,0xb3,0xa1,0xf1,0x69,0xd1,0x21}};
constexpr double kLiteFastMs = 2.0;
constexpr unsigned kLiteWarm = 8;
int liteVisible(HWND w) noexcept {return w&&IsWindow(w)&&IsWindowVisible(w)&&!IsIconic(w)?1:0;}
LiteChain* liteSlot(IDXGISwapChain* chain,bool create) noexcept {
    unsigned id{};UINT bytes=sizeof(id);
    if(chain->GetPrivateData(liteTag,&bytes,&id)==S_OK&&bytes==sizeof(id)&&id)
        for(auto& e:liteChains)if(e.id==id)return &e;
    if(!create)return nullptr;
    // New chain (or one whose slot was recycled): oldest slot.
    LiteChain* slot=&liteChains[0];
    for(auto& e:liteChains){if(!e.id){slot=&e;break;}if(e.last<slot->last)slot=&e;}
    id=++liteNextId?liteNextId:++liteNextId;
    if(FAILED(chain->SetPrivateData(liteTag,sizeof(id),&id)))return nullptr;
    ComPtr<ID3D11Device> d;DXGI_SWAP_CHAIN_DESC desc{};
    const bool haveDev=chainDevice(chain,d);
    (void)chain->GetDesc(&desc);
    *slot=LiteChain{};slot->id=id;slot->dev=haveDev?d.Get():nullptr;
    slot->w=desc.BufferDesc.Width;slot->h=desc.BufferDesc.Height;
    if(liteSeenLogs<24){
        ++liteSeenLogs;char line[224];
        std::snprintf(line,sizeof(line),"lite_chain_seen id=%u same_device=%d size=%ux%u fmt=%d visible=%d foreground=%d windowed=%d swap=%d buffers=%u\r\n",
            id,int(haveDev&&d.Get()==gLiteDevice.Get()),desc.BufferDesc.Width,desc.BufferDesc.Height,int(desc.BufferDesc.Format),
            liteVisible(desc.OutputWindow),int(desc.OutputWindow&&GetForegroundWindow()==desc.OutputWindow),int(desc.Windowed),int(desc.SwapEffect),desc.BufferCount);
        logRaw(line);
    }
    return slot;
}
void liteRates(LONGLONG now) noexcept {
    if(liteRateLogs>=60||now-liteLastRates<liteFreq*10)return;
    liteLastRates=now;++liteRateLogs;
    char line[512];int k=std::snprintf(line,sizeof(line),"lite_chains primary=%u",litePrimary);
    for(const auto& e:liteChains){
        if(!e.id||k<=0||k>=int(sizeof(line))-80)continue;
        k+=std::snprintf(line+k,sizeof(line)-size_t(k)," %u:fps=%.0f:dev=%d:size=%ux%u:drawn=%u:fast=%u",e.id,e.ema>0.?1000./e.ema:0.,
            int(e.dev==gLiteDevice.Get()),e.w,e.h,e.drawn,e.fastSkips);
    }
    if(k>0&&k<int(sizeof(line))-3){std::snprintf(line+k,sizeof(line)-size_t(k),"\r\n");logRaw(line);}
}
// Called under liteLock. True: draw on this chain with gLiteDevice.
bool liteDraws(IDXGISwapChain* chain,bool& primary) noexcept {
    primary=false;
    if(!chain||!gLiteDevice||gDead.load())return false;
    LiteChain* e=liteSlot(chain,true);
    if(!e)return false;
    LARGE_INTEGER now{};QueryPerformanceCounter(&now);
    if(!liteFreq){LARGE_INTEGER f{};QueryPerformanceFrequency(&f);liteFreq=f.QuadPart?f.QuadPart:1;}
    if(e->presents){
        const double dt=double(now.QuadPart-e->last)*1000./double(liteFreq);
        e->ema=e->presents<2?dt:e->ema*0.9+dt*0.1;
    }
    e->last=now.QuadPart;
    if(e->presents<0xffffffffu)++e->presents;
    liteRates(now.QuadPart);
    // A new chain is drawn on until its rate is known.
    const bool gameRate=e->presents<=kLiteWarm||e->ema>=kLiteFastMs;
    if(!gameRate){++e->fastSkips;return false;}
    if(e->dev!=gLiteDevice.Get()){
        // Another device presents at a game rate while ours has drawn nothing for 2 s.
        if(e->presents<120||now.QuadPart-liteLastDraw<liteFreq*2)return false;
        ComPtr<ID3D11Device> d;
        if(!chainDevice(chain,d)||d.Get()!=e->dev)return false;
        gLiteDevice=d;presentWindow.clear();
        if(gFinalPost){gFinalPost->release();delete gFinalPost;gFinalPost=nullptr;}
        gMeterReset.store(true);
        if(liteSwitches<8){
            ++liteSwitches;char line[128];
            std::snprintf(line,sizeof(line),"lite_device_switch id=%u size=%ux%u fps=%.0f\r\n",e->id,e->w,e->h,1000./e->ema);
            logRaw(line);
        }
    }
    // Pacing and Reflex follow one chain; another takes over after 0.5 s of silence.
    LiteChain* p=nullptr;
    for(auto& c:liteChains)if(c.id&&c.id==litePrimary)p=&c;
    if(!p||p->dev!=gLiteDevice.Get()||now.QuadPart-p->last>liteFreq/2){
        if(litePrimary!=e->id){
            litePrimary=e->id;presentWindow.clear();
            DXGI_SWAP_CHAIN_DESC desc{};
            if(SUCCEEDED(chain->GetDesc(&desc))&&desc.BufferDesc.Width&&desc.BufferDesc.Height){
                gDisplayW=desc.BufferDesc.Width;gDisplayH=desc.BufferDesc.Height;
            }
            char line[96];std::snprintf(line,sizeof(line),"lite_chain primary=%u fps=%.0f\r\n",e->id,1000./e->ema);
            if(liteRateLogs<60)logRaw(line);
        }
    }
    primary=litePrimary==e->id;
    ++e->drawn;liteLastDraw=now.QuadPart;
    return true;
}
bool liteOwns(IDXGISwapChain* chain) noexcept {
    if(!chain||!gLiteDevice)return false;
    AcquireSRWLockExclusive(&liteLock);
    const LiteChain* e=liteSlot(chain,false);
    const bool own=e&&e->dev==gLiteDevice.Get();
    ReleaseSRWLockExclusive(&liteLock);
    return own;
}
// Pass 290: 240 fps cap in menus and loading screens (menu_pacing.hpp).
// Called on the render thread just before the real Present of the main chain.
fc4pace::MenuCap gMenuCap;
// Pass 295: a menu is on screen (the cap is on). The main menu draws a 3D
// scene through DLSS, so a published frame alone does not mean play.
std::atomic<bool> gMenuShown{false};
LARGE_INTEGER gPaceFreq{}, gPaceRelease{};
HANDLE gPaceTimer{};
unsigned gPaceLogged{};
void menuPace() noexcept {
    LARGE_INTEGER now{};
    if (!gPaceFreq.QuadPart && !QueryPerformanceFrequency(&gPaceFreq)) return;
    if (!QueryPerformanceCounter(&now)) return;
    if (gPaceRelease.QuadPart) {
        const double work = double(now.QuadPart - gPaceRelease.QuadPart) * 1000.0 / double(gPaceFreq.QuadPart);
        const unsigned before = gMenuCap.entries();
        const double wait = gMenuCap.wait(work);
        if (gMenuCap.entries() != before && gPaceLogged < 8) {
            ++gPaceLogged;
            char line[80]; std::snprintf(line, sizeof(line), "menu_cap on n=%u work_ms=%.2f\r\n", gMenuCap.entries(), work); logRaw(line);
        }
        if (wait > 0.05) {
            if (!gPaceTimer) gPaceTimer = CreateWaitableTimerExW(nullptr, nullptr, 0x00000002 /*HIGH_RESOLUTION*/, TIMER_ALL_ACCESS);
            LARGE_INTEGER due{}; due.QuadPart = -LONGLONG(wait * 10000.0); // 100 ns units, relative
            if (gPaceTimer && SetWaitableTimer(gPaceTimer, &due, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(gPaceTimer, 20);
            else if (wait >= 1.0) Sleep(DWORD(wait));
        }
    }
    gMenuShown.store(gMenuCap.capped(), std::memory_order_relaxed);
    QueryPerformanceCounter(&gPaceRelease);
}
HRESULT STDMETHODCALLTYPE hkPresent(IDXGISwapChain* chain, UINT sync, UINT flags) {
    // Pass 293: Streamline's own swap chains (generated frames come from its threads).
    if (fc4native::Dx12Presenter::ownsChain(chain)) { Inside inside; return oPresent(chain, sync, flags); }
    const bool outer = !tInside;
    if(flags&DXGI_PRESENT_TEST){Inside inside;return oPresent(chain,sync,flags);}
    if (gLite.load(std::memory_order_relaxed)) {
        Inside inside;
        if(!outer)return oPresent(chain,sync,flags);
        AcquireSRWLockExclusive(&liteLock);
        struct Unlock{~Unlock(){ReleaseSRWLockExclusive(&liteLock);}} unlock;
        bool primary=false;
        if(!liteDraws(chain,primary))return oPresent(chain,sync,flags);
        ComPtr<ID3D11DeviceContext> c;
        gLiteDevice->GetImmediateContext(c.GetAddressOf());
        if(!c)return oPresent(chain,sync,flags);
        finalPost(chain,gLiteDevice.Get(),c.Get());
        const bool tracking=primary&&needNativeMarkers(gReflexLevel.load(),gDriverLevel.applied,gCounterMode.load());
        if(primary&&!tracking){gLatencyMs=0.;gDriverLevel.since=reflex::frame+1;}
        drawAimDot(chain,gLiteDevice.Get(),c.Get(),true); // Pass 282: mode Désactivé too
        drawMeter(chain,gLiteDevice.Get(),c.Get(),-1);
        // Reflex stays on the device it started on.
        if(primary)menuPace(); // Pass 290
        const bool marks=tracking&&(!reflex::tried||reflex::device.Get()==gLiteDevice.Get())&&reflex::begin(chain);
        HRESULT hr;
        const bool ours=primary&&presentOurs(chain,gLiteDevice.Get(),c.Get(),sync,flags,hr);
        if(!ours)hr=oPresent(chain,sync,flags);
        if(primary)recordPacing(hr,ours,true);
        if(marks)reflex::finish(hr);
        return hr;
    }
    // onPresent advances frameNo before the alternate presenter. Preserve
    // the identity of the frame that is actually being presented.
    const bool sourceFrameValid=outer&&!(flags&DXGI_PRESENT_TEST)&&gR&&owner()&&
        !gDead.load(std::memory_order_relaxed)&&gR->lastChain==chain&&gR->lastChainOurs;
    const std::uint64_t sourceFrame=sourceFrameValid?gR->frameNo:0;
    if (!tInside && !gDead.load(std::memory_order_relaxed) && !(flags & DXGI_PRESENT_TEST)) onPresent(chain);
    // Reflex markers are also sent with Reflex off, to measure PC latency for comparison.
    const bool lowLatency = outer && owner() && gR && gR->lastChain==chain && gR->lastChainOurs && !gDead.load(std::memory_order_relaxed);
    Inside inside; // DXGI composition, overlays and Auto HDR run inside: never observed
    if (lowLatency) menuPace(); // Pass 290: menus only, never gameplay
    // Pass 293: once frame generation runs, Streamline's Reflex (on the D3D12
    // presenter) replaces ours: never two sleeps per frame.
    const bool streamlineReflex = gPresenter && gPresenter->frameGenReady();
    if (streamlineReflex) reflex::standDown();
    const bool marks = lowLatency && !streamlineReflex && reflex::begin(chain);
    // Pass 269: our Direct3D 12 chain (menu "affichage DX12") for the bound device's chain.
    HRESULT hr;
    const bool ours = lowLatency &&
        presentOurs(chain, gR->device.Get(), gR->ctx.Get(), sync, flags, hr,sourceFrameValid,sourceFrame);
    if (!ours) hr = oPresent(chain, sync, flags);
    // Never carry a source pair across a real Present, even when DX12
    // was disabled, initialization failed, or the native chain was used.
    if(outer&&!(flags&DXGI_PRESENT_TEST)&&owner()){
        gHdrCap.invalidate();if(!ours)gHdrCapture=false;
    }
    if(lowLatency)recordPacing(hr,ours,false);
    if(marks)reflex::finish(hr);
    return hr;
}

void noteDisplay(IDXGISwapChain* chain) noexcept;
HRESULT STDMETHODCALLTYPE hkResizeBuffers(IDXGISwapChain* chain, UINT n, UINT w, UINT h, DXGI_FORMAT f, UINT flags) {
    if (fc4native::Dx12Presenter::ownsChain(chain)) { Inside inside; return oResizeBuffers(chain, n, w, h, f, flags); } // Pass 293
    if (gLite.load()) {
        const bool own=!tInside&&liteOwns(chain);
        if(own)presentWindow.clear();
        if(own&&gFinalPost)gFinalPost->release();
        Inside inside;
        const HRESULT hr = oResizeBuffers(chain, n, w, h, f, flags);
        if (own&&SUCCEEDED(hr)) noteDisplay(chain);
        return hr;
    }
    if (!tInside && !gDead.load() && owner() && chain == gR->lastChain && gR->lastChainOurs) {
        presentWindow.clear();
        if(gFinalPost)gFinalPost->release();
        gHdrCap.invalidate();
        gR->decision = {};
        refreshViewports();
        forgetScene(); // releases every private reference before the buffers go away
        logLine("resize");
    }
    Inside inside;
    const HRESULT hr = oResizeBuffers(chain, n, w, h, f, flags);
    if (SUCCEEDED(hr)) noteDisplay(chain);
    return hr;
}

bool hookChainOnce(IDXGISwapChain* chain) noexcept {
    if (!chain) return false;
    bool expected = false;
    if (!gChainHooked.compare_exchange_strong(expected, true)) return true;
    void** vt = *reinterpret_cast<void***>(chain);
    // IDXGISwapChain: 8 Present, 13 ResizeBuffers.
    if (MH_CreateHook(vt[8], reinterpret_cast<void*>(&hkPresent), reinterpret_cast<void**>(&oPresent)) != MH_OK ||
        MH_CreateHook(vt[13], reinterpret_cast<void*>(&hkResizeBuffers), reinterpret_cast<void**>(&oResizeBuffers)) != MH_OK ||
        MH_EnableHook(vt[8]) != MH_OK || MH_EnableHook(vt[13]) != MH_OK) {
        gDead.store(true);
        return false;
    }
    return true;
}

void noteDisplay(IDXGISwapChain* chain) noexcept {
    DXGI_SWAP_CHAIN_DESC d{};
    if (!chain || FAILED(chain->GetDesc(&d)) || !d.BufferDesc.Width || !d.BufferDesc.Height) return;
    gDisplayW = d.BufferDesc.Width; gDisplayH = d.BufferDesc.Height;
}
HRESULT STDMETHODCALLTYPE hkCreateSwapChain(IDXGIFactory* f, IUnknown* dev, DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** out) {
    const HRESULT hr = oCreateSwapChain(f, dev, desc, out);
    if (SUCCEEDED(hr) && out && *out) noteDisplay(*out);
    if (SUCCEEDED(hr) && out && *out && !gDead.load()) hookChainOnce(*out);
    return hr;
}

} // namespace

HRESULT install(ID3D11Device* device, IDXGISwapChain* chain, Backend* backend, const RuntimeConfig& cfg) noexcept {
    bool expected = false;
    if (!device || !backend || !gInstalled.compare_exchange_strong(expected, true)) return E_INVALIDARG;
    gCfg = cfg; gBackend = backend; gDiagKeys = cfg.diag && cfg.quality;
    gReflexLevel = cfg.reflex; gCounterMode = cfg.fpsOverlay ? cfg.counter : 0;
    if (chain) noteDisplay(chain);
    const char* ids[roleCount]{cfg.shaders.motion, cfg.shaders.anchor, cfg.shaders.compose};
    for (int r = 0; r < roleCount; ++r) if (!hexToBytes(ids[r], gRoleHash[r])) { gDead = true; return E_INVALIDARG; }
    if (BCryptOpenAlgorithmProvider(&gSha, BCRYPT_SHA256_ALGORITHM, nullptr, 0) != 0) { gDead = true; return E_FAIL; }
    ComPtr<ID3D11DeviceContext> ctx; device->GetImmediateContext(ctx.GetAddressOf());
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter; ComPtr<IDXGIFactory> factory;
    if (!ctx || FAILED(device->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) { gDead = true; return E_FAIL; }
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) { gDead = true; return E_FAIL; }
    void** dv = *reinterpret_cast<void***>(device);
    void** cv = *reinterpret_cast<void***>(ctx.Get());
    void** fv = *reinterpret_cast<void***>(factory.Get());
    struct H { void* target; void* detour; void** original; };
    // ID3D11Device: 12 CreateVertexShader, 15 CreatePixelShader. ID3D11DeviceContext: 9 PSSetShader,
    // 12 DrawIndexed, 13 Draw, 20 DrawIndexedInstanced, 21 DrawInstanced,
    // 33 OMSetRenderTargets, 34 OMSetRenderTargetsAndUnorderedAccessViews,
    // 44 RSSetViewports, 110 ClearState, 46 CopySubresourceRegion, 47 CopyResource,
    // 57 ResolveSubresource, 68 CSSetUnorderedAccessViews, 41 Dispatch,
    // 8 PSSetShaderResources; ID3D11Device 5 CreateTexture2D, 7
    // CreateShaderResourceView. IDXGIFactory: 10 CreateSwapChain.
    for (int i = 0; i < 111; ++i) gImmediateVt[i] = cv[i]; // Pass 256: compared with deferred contexts' methods
    const H hooks[]{
        {dv[15], reinterpret_cast<void*>(&hkCreatePixelShader), reinterpret_cast<void**>(&oCreatePixelShader)},
        {dv[12], reinterpret_cast<void*>(&hkCreateVertexShader), reinterpret_cast<void**>(&oCreateVertexShader)},
        {cv[9], reinterpret_cast<void*>(&hkPSSetShader), reinterpret_cast<void**>(&oPSSetShader)},
        {cv[12], reinterpret_cast<void*>(&hkDrawIndexed), reinterpret_cast<void**>(&oDrawIndexed)},
        {cv[13], reinterpret_cast<void*>(&hkDraw), reinterpret_cast<void**>(&oDraw)},
        {cv[20], reinterpret_cast<void*>(&hkDrawIndexedInstanced), reinterpret_cast<void**>(&oDrawIndexedInstanced)},
        {cv[21], reinterpret_cast<void*>(&hkDrawInstanced), reinterpret_cast<void**>(&oDrawInstanced)},
        {cv[33], reinterpret_cast<void*>(&hkOMSetRenderTargets), reinterpret_cast<void**>(&oOMSetRenderTargets)},
        {cv[34], reinterpret_cast<void*>(&hkOMSetRenderTargetsAndUAVs), reinterpret_cast<void**>(&oOMSetRenderTargetsAndUAVs)},
        {cv[44], reinterpret_cast<void*>(&hkRSSetViewports), reinterpret_cast<void**>(&oRSSetViewports)},
        {cv[45], reinterpret_cast<void*>(&hkRSSetScissorRects), reinterpret_cast<void**>(&oRSSetScissorRects)},
        {cv[110], reinterpret_cast<void*>(&hkClearState), reinterpret_cast<void**>(&oClearState)},
        {cv[58], reinterpret_cast<void*>(&hkExecuteCommandList), reinterpret_cast<void**>(&oExecuteCommandList)},
        {cv[7], reinterpret_cast<void*>(&hkVSSetConstantBuffers), reinterpret_cast<void**>(&oVSSetConstantBuffers)},
        {cv[16], reinterpret_cast<void*>(&hkPSSetConstantBuffers), reinterpret_cast<void**>(&oPSSetConstantBuffers)},
        {dv[5], reinterpret_cast<void*>(&hkCreateTexture2D), reinterpret_cast<void**>(&oCreateTexture2D)},
        {cv[46], reinterpret_cast<void*>(&hkCopySubresourceRegion), reinterpret_cast<void**>(&oCopySubresourceRegion)},
        {cv[47], reinterpret_cast<void*>(&hkCopyResource), reinterpret_cast<void**>(&oCopyResource)},
        {cv[50], reinterpret_cast<void*>(&hkClearRenderTargetView), reinterpret_cast<void**>(&oClearRenderTargetView)},
        {cv[53], reinterpret_cast<void*>(&hkClearDepthStencilView), reinterpret_cast<void**>(&oClearDepthStencilView)},
        {cv[57], reinterpret_cast<void*>(&hkResolveSubresource), reinterpret_cast<void**>(&oResolveSubresource)},
        {cv[68], reinterpret_cast<void*>(&hkCSSetUnorderedAccessViews), reinterpret_cast<void**>(&oCSSetUnorderedAccessViews)},
        {cv[41], reinterpret_cast<void*>(&hkDispatch), reinterpret_cast<void**>(&oDispatch)},
        {cv[8], reinterpret_cast<void*>(&hkPSSetShaderResources), reinterpret_cast<void**>(&oPSSetShaderResources)},
        {cv[14], reinterpret_cast<void*>(&hkMap), reinterpret_cast<void**>(&oMap)},
        {cv[15], reinterpret_cast<void*>(&hkUnmap), reinterpret_cast<void**>(&oUnmap)},
        {cv[48], reinterpret_cast<void*>(&hkUpdateSubresource), reinterpret_cast<void**>(&oUpdateSubresource)},
        {dv[7], reinterpret_cast<void*>(&hkCreateShaderResourceView), reinterpret_cast<void**>(&oCreateShaderResourceView)},
        {dv[23], reinterpret_cast<void*>(&hkCreateSamplerState), reinterpret_cast<void**>(&oCreateSamplerState)},
        {dv[27], reinterpret_cast<void*>(&hkCreateDeferredContext), reinterpret_cast<void**>(&oCreateDeferredContext)},
        {fv[10], reinterpret_cast<void*>(&hkCreateSwapChain), reinterpret_cast<void**>(&oCreateSwapChain)},
        // Optional trailing hooks: keep ordinary DLSS's original hook set.
        {cv[27], reinterpret_cast<void*>(&hkWarpBegin), reinterpret_cast<void**>(&oWarpBegin)},
        {cv[28], reinterpret_cast<void*>(&hkWarpEnd), reinterpret_cast<void**>(&oWarpEnd)},
    };
    // Quality's HDR reference also requires a real query/predication witness.
    const bool observeQueries=cfg.latewarpCapture||cfg.quality;
    const unsigned hookCount=unsigned(sizeof(hooks)/sizeof(hooks[0]))-(observeQueries?0u:2u);
    if(observeQueries)gWarpQueryContext=ctx;
    // DLSS Quality only: ID3D11Texture2D::GetDesc (vtable 10), located on a
    // throwaway texture of this device.
    void* texGetDesc = nullptr;
    if (cfg.quality) {
        D3D11_TEXTURE2D_DESC td{}; td.Width = td.Height = 4; td.MipLevels = td.ArraySize = 1; td.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        td.SampleDesc.Count = 1; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> probe;
        if (FAILED(device->CreateTexture2D(&td, nullptr, probe.GetAddressOf()))) { gDead = true; return E_FAIL; }
        texGetDesc = (*reinterpret_cast<void***>(probe.Get()))[10];
        if (MH_CreateHook(texGetDesc, reinterpret_cast<void*>(&hkTexGetDesc), reinterpret_cast<void**>(&oTexGetDesc)) != MH_OK ||
            MH_QueueEnableHook(texGetDesc) != MH_OK) { gDead = true; return E_FAIL; }
    }
    unsigned created = 0;
    auto rollback = [&]() noexcept { for (unsigned i = 0; i < created; ++i) MH_RemoveHook(hooks[i].target); gDead = true; return E_FAIL; };
    for (unsigned i=0;i<hookCount;++i) { const auto& h=hooks[i];if (MH_CreateHook(h.target, h.detour, h.original) != MH_OK) return rollback(); ++created; }
    for (unsigned i=0;i<hookCount;++i) if (MH_QueueEnableHook(hooks[i].target) != MH_OK) return rollback();
    if (MH_ApplyQueued() != MH_OK) return rollback();
    if (cfg.quality) (void)fromAoLibrary(nullptr); // Pass 233: hook HBAO+ RenderAO now if its DLL is loaded
    if (chain && !hookChainOnce(chain)) return E_FAIL;
    return S_OK;
}

bool installed() noexcept { return gInstalled.load() && !gDead.load(); }

HRESULT installFinalOnly(ID3D11Device* device, IDXGISwapChain* chain) noexcept {
    bool expected = false;
    if (!device || !gInstalled.compare_exchange_strong(expected, true)) return E_INVALIDARG;
    gLite = true; gLiteDevice = device;
    const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", gCfg.logPath, 260);
    if (!n || n >= 260 || gCfg.logPath[1] != L':') gCfg.logPath[0] = 0;
    if (chain) noteDisplay(chain);
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter; ComPtr<IDXGIFactory> factory;
    if (FAILED(device->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) ||
        FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) { gDead = true; return E_FAIL; }
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) { gDead = true; return E_FAIL; }
    void** fv = *reinterpret_cast<void***>(factory.Get());
    if (MH_CreateHook(fv[10], reinterpret_cast<void*>(&hkCreateSwapChain), reinterpret_cast<void**>(&oCreateSwapChain)) != MH_OK ||
        MH_EnableHook(fv[10]) != MH_OK) { gDead = true; return E_FAIL; }
    if (chain && !hookChainOnce(chain)) return E_FAIL;
    logRaw("final_only_installed\r\n");
    return S_OK;
}

void setReflexLevel(int level) noexcept { gReflexLevel = level < 0 ? 0 : level > 2 ? 2 : level; }
void setCounterMode(int mode) noexcept { gCounterMode = mode < 0 ? 0 : mode > 3 ? 3 : mode; }
void setAimDot(unsigned pixels) noexcept { gAimDot = pixels > 9 ? 9 : pixels; }
void requestFeatureRecreate() noexcept { gRecreateFeature = true; }
void setDepthOfFieldOff(bool off) noexcept { gDofOff = off; }
void setFrameWarp(bool on) noexcept { gFrameWarp = on; }
// Pass 293: DLSS Frame Generation.
void setFrameGen(int generated) noexcept { gFrameGenWanted = generated < 0 ? 0 : generated > 3 ? 3 : generated; }
void frameGenLog(const char* line) noexcept { char b[600]; std::snprintf(b, sizeof(b), "%s\r\n", line); logRaw(b); }
void setFrameGenLaunch(const wchar_t* dir) noexcept {
    gFrameGenDir[0] = 0;
    if (!dir || !dir[0] || std::wcslen(dir) >= MAX_PATH) return;
    wcscpy_s(gFrameGenDir, dir);
    fc4native::FrameGen::setLog(&frameGenLog);
}
float cameraFovDegrees() noexcept { gFovTracking.store(true, std::memory_order_relaxed); return gCameraFovDeg.load(std::memory_order_relaxed); }
void stopFovTracking() noexcept { gFovTracking.store(false, std::memory_order_relaxed); }
// Pass 299: play also needs the game camera (see CameraWatch): the main menu
// publishes DLSS frames without the menu frame cap. Should the camera never be
// found (another game build), published frames alone count again after 3
// minutes of them. Called by the menu scanner thread only.
bool inPlay(unsigned withinMs) noexcept {
    if (gMenuShown.load(std::memory_order_relaxed)) return false;
    const ULONGLONG now = GetTickCount64(), last = gLastPublishTick.load(std::memory_order_relaxed);
    if (!last || now - last > withinMs) return false;
    static ULONGLONG publishedSince = 0, lastCall = 0;
    static bool fallback = false;
    if (!gCameraEver.load(std::memory_order_relaxed) && !fallback) {
        if (lastCall && now - lastCall < 5000) publishedSince += now - lastCall;
        lastCall = now;
        if (publishedSince < 180000) return false;
        fallback = true;
        logRaw("menu_play_rule camera=never fallback=published_frames\r\n");
    }
    if (fallback) return true;
    const ULONGLONG cam = gCameraTick.load(std::memory_order_relaxed);
    return cam && now - cam <= withinMs;
}
bool cameraEverSeen() noexcept { return gCameraEver.load(std::memory_order_relaxed); }
float displayAspect() noexcept {
    const UINT w = gDisplayW.load(std::memory_order_relaxed), h = gDisplayH.load(std::memory_order_relaxed);
    return w && h ? float(w) / float(h) : 0.f;
}
void setPostTargetFinal(bool final) noexcept { gPostFinal = final; }
void setDisplay(bool dx12, bool hdr, float paperNits) noexcept {
    gDx12 = dx12; gHdrOn = hdr; gHdrPaper = paperNits < 0.f ? 0.f : paperNits > 1000.f ? 1000.f : paperNits;
}
void setPostEffects(float sharpen, float vibrance) noexcept {
    gPostSharpen = sharpen < 0.f ? 0.f : sharpen > 1.f ? 1.f : sharpen;
    gPostVibrance = vibrance < 0.f ? 0.f : vibrance > 1.f ? 1.f : vibrance;
}
void setImageGrade(float contrast, float saturation, float exposureEv) noexcept {
    auto clampTo = [](float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; };
    gPostContrast = clampTo(contrast, -0.5f, 0.5f);
    gPostSaturation = clampTo(saturation, -0.5f, 0.5f);
    gPostExposure = clampTo(exposureEv, -2.f, 2.f);
}
void setVignetteOff(bool off) noexcept { gVignetteOff = off; }
void setSparks(float amount) noexcept { gPostSparks = amount < 0.f ? 0.f : amount > 1.f ? 1.f : amount; }
void setTerrainMipBias(float levels) noexcept { gVtBias = levels < -4.f ? -4.f : levels > 0.f ? 0.f : levels; }

RuntimeStats stats() noexcept {
    RuntimeStats s{};
    if (!gR) {s.meterDraws=meterDraws;return s;}
    s = gR->st;
    s.meterDraws=meterDraws;
    s.controller = gR->controller.stats();
    s.mode = gDead.load() ? Mode::dead : gR->controller.mode();
    s.width = gR->width; s.height = gR->height; s.bound = true;
    return s;
}

} // namespace fc4direct
