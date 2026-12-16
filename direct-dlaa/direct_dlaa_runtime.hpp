#pragma once
// Direct DLAA route — Windows runtime.
//
// Hooks, each with a pointer-compare fast path:
//   IDXGISwapChain::Present / ResizeBuffers, IDXGIFactory::CreateSwapChain,
//   ID3D11Device::CreatePixelShader, ID3D11DeviceContext::PSSetShader,
//   OMSetRenderTargets(+AndUnorderedAccessViews), RSSetViewports, ClearState,
//   Draw / DrawIndexed / DrawInstanced / DrawIndexedInstanced.
// Every hook forwards straight to the original when the route is dead, when it
// runs on another thread or context, or while the mod itself (or DXGI inside
// Present) is executing. No locks are taken on the render thread.
//
// The runtime binds to the device of the first swapchain that presents, on
// the presenting thread. Probe devices created earlier are ignored.
#include "direct_dlaa_core.hpp"
#include "hybrid_launch_policy.hpp"
#include "latewarp_camera_policy.hpp"
#include <d3d11.h>
#include <dxgi.h>

namespace fc4warp {template<class Resource> struct Inputs;}
namespace fc4direct {

// Future live caller contract; no current producer establishes these facts.
// WarpCameraObservation is NOT a live input. Caller must retain resources
// and matrices for its downstream HUD/publication work; the private backend
// independently retains its SDK inputs and verifies its own event retirement.
// Isolate state and never publish failure.
struct WarpLiveBoundary {
    unsigned frame{};
    bool querySafe{},isolatedState{},privateResources{},independentLatePose{};
    bool hudSemantics{},guideAbi{},previousWorkRetired{};
    // Explicit future native-render route, never inferred from missing SR.
    // The normal SR route must already own an initialized NGX session.
    bool nativeWithoutSr{};
    // Explicit isolated hardware qualification may use the older
    // synchronous transport. Ordinary future calls use queue-only warp.
    bool synchronousQualification{};
    // Private synthetic FP16 capability test only. Never selected by a
    // game/menu HDR request; the live pass remains RGBA8-only.
    bool fp16Qualification{};
    // Explicit synthetic output-initialization check, never a live flag.
    bool poisonQualification{};
    // Pass 289: the live Frame Warp at Present (direct route). Its own
    // surfaces persist for the process; a still-running previous warp does
    // not block the next one (Submission::beginLive).
    bool live{};
    bool verified()const noexcept {
        return frame&&querySafe&&isolatedState&&privateResources&&independentLatePose&&
            hudSemantics&&guideAbi&&previousWorkRetired;
    }
};

struct BackendInputs {
    ID3D11Texture2D* color{};   // HDR scene, R16G16B16A16_FLOAT
    ID3D11Texture2D* depth{};   // R32_FLOAT device depth (reverse-Z), private copy
    ID3D11Texture2D* motion{};  // R16G16_FLOAT, UV displacement previous - current
    ID3D11Texture2D* output{};  // R16G16B16A16_FLOAT, SRV + UAV
    UINT width{}, height{};
    float jitterX{}, jitterY{};   // pixels, as sent to the backend
    float mvScaleX{}, mvScaleY{}; // UV -> pixels
    bool reset{};
    float frameTimeMs{};
    // Optional exact physical descriptor reader, supplied by the runtime.
    // GetDesc is virtualized for some Dunia textures; no logical sizes here.
    void (*physicalDesc)(ID3D11Texture2D*, D3D11_TEXTURE2D_DESC*) noexcept {};
    // Actual viewport translation in render pixels. Independent of any
    // sign calibration applied to the vendor jitter parameters.
    float rasterX{}, rasterY{};
};

// Evaluation backend. The private build wraps NGX DLAA/DLSS (preset K by default); tests use
// a mock. All calls happen on the render thread inside the mod's isolated
// device-context state, with every hook in pass-through.
class Backend {
public:
    virtual ~Backend() = default;
    // Create or re-create the feature for this extent. S_OK = ready.
    // width/height: render size; outputWidth/outputHeight: output size (equal for DLAA).
    virtual HRESULT prepare(ID3D11DeviceContext* context, UINT width, UINT height, UINT outputWidth, UINT outputHeight) noexcept = 0;
    virtual HRESULT evaluate(ID3D11DeviceContext* context, const BackendInputs& in) noexcept = 0;
    // Read-only diagnostic adapter; no SDK evaluation or new session.
    // Default mock/null backends remain unaffected.
    virtual bool inspectLatewarpCamera(const WarpCameraObservation&) noexcept {return false;}
    // Dormant same-session adapters (native D3D11 or hybrid D3D12).
    // Success means ordered private output, not CPU retirement or publication.
    virtual bool prepareLatewarp(ID3D11DeviceContext*,UINT,UINT,const WarpLiveBoundary&) noexcept {return false;}
    virtual bool evaluateLatewarp(ID3D11DeviceContext*,const fc4warp::Inputs<ID3D11Texture2D>&,
                                  const WarpLiveBoundary&) noexcept {return false;}
    virtual bool retireLatewarp(ID3D11DeviceContext*,bool) noexcept {return false;}
    // Drop extent-dependent state (swapchain resize). Never unloads the SDK.
    virtual void release(ID3D11DeviceContext* context) noexcept = 0;
};

struct ShaderIds {
    // Lowercase hex SHA-256 of the pixel shader bytecode.
    const char* motion{};   // engine motion pass: t0 depth, b0 reprojection matrix
    const char* anchor{};   // first HDR scene consumer (preferred anchor)
    const char* compose{};  // tonemap/compose pass (anchor if the first is absent)
};

// FC4 identities from the archived publication route analysis
// (native-runtime/frame_surface_probe.hpp).
inline constexpr ShaderIds fc4ShaderIds{
    "886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7",
    "e93204fe42471468c0f79dab72bf261e73881077fc5675d873de7d881e53572d",
    "130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5",
};

struct RuntimeConfig {
    Config controller{};
    ShaderIds shaders{fc4ShaderIds};
    float jitterSignX{1.f}, jitterSignY{1.f}; // sign of the offset sent to the backend
    wchar_t logPath[260]{};                   // optional; one line per logInterval presents
    UINT logInterval{60};
    bool mipBias{true};                       // DLSS upscaling: negative LOD bias log2(scale) on anisotropic samplers (Pass 236)
    bool af16{false};                         // Pass 250: material anisotropic samplers created at 16x (ChatGPT E01 rule)
    bool fpsOverlay{true};                    // small FPS / frame-time counter, top left
    int counter{3};                           // counter content: 1 FPS only, 2 latency only, 3 FPS + latency (menu)
    int reflex{0};                            // NVIDIA Reflex: 0 off, 1 low latency, 2 low latency + boost
    bool jitterScene{true};                   // Pass 205 default: jitter all full-extent passes until the anchor (false: only while main depth is bound)
    bool jitter{true};                        // false: DLAA evaluated with no viewport jitter (A/B trial)
    bool quality{false};                      // DLSS upscaling (Quality/Balanced/Performance): scene textures at `scale`, NGX upscales to the display size
    float scale{2.f / 3.f};
    // Pass 271: DLSS through the engine's own SubResolution (quality stays false):
    // the game renders its scene and post effects at `scale` itself, DLSS runs on
    // its final small picture and replaces the picture the game enlarged (HUD after).
    bool subres{false};
    HybridAdmission hybrid{}; // selected at startup, separate from menu preferences
    bool latewarpCapture{false}; // explicit read-only candidate capture, no warp evaluation
    uint64_t keepMask{0};                     // Pass 230 bisection: shrink candidates (creation index, depth excluded) kept at the game's size
    bool diag{false};                         // F9 cycles DLSS upscaling diagnostic variants (shown after the FPS counter)                   // render scale: 2/3 Quality, 0.58 Balanced, 0.5 Performance
};

struct RuntimeStats {
    uint64_t meterDraws{}; // successful overlay submissions, including native mode
    Stats controller{};
    Mode mode{Mode::learning};
    uint64_t evaluations{}, copies{}, motionCaptures{}, anchors{}, jitteredViewports{}, prepares{};
    uint64_t unjitteredFrames{}; // armed anchors refused: no viewport was shifted this frame
    uint64_t foreignPresents{};  // Present calls from another device, ignored
    uint64_t postPasses{};       // Pass 259: sharpening / vibrance passes run on the output
    HRESULT lastBackend{S_OK}, deviceRemoved{S_OK};
    UINT width{}, height{};
    bool bound{};
};

// Install the hooks once per process, using any device of the process to
// locate the D3D11/DXGI implementations. An optional swapchain is hooked
// immediately; later ones are hooked through the DXGI factory.
// The backend must outlive the process (it is never deleted).
HRESULT install(ID3D11Device* anyDevice, IDXGISwapChain* initialChain, Backend*, const RuntimeConfig&) noexcept;
bool installed() noexcept;
// Pass 262: mode "Desactive": hooks only Present, for the final-image
// grade, optional classic Reflex and overlay. No NGX, jitter or Frame Warp.
HRESULT installFinalOnly(ID3D11Device* device, IDXGISwapChain* initialChain) noexcept;
// Far Cry Enhanced menu, any thread; applied at the next Present.
void setReflexLevel(int level) noexcept;     // 0 off, 1 on, 2 on + boost
void setCounterMode(int mode) noexcept;      // 0 off, 1 FPS, 2 latency, 3 FPS + latency
// Pass 279: side in pixels of the dot drawn at the screen centre in play (0: none).
void setAimDot(unsigned pixels) noexcept;
void requestFeatureRecreate() noexcept;      // re-create the NGX feature (new preset in FC4_DIRECT_DLAA_PRESET)
// Pass 286: a DLSS/DLAA frame was published in the last `withinMs` ms (the
// 3D picture is on screen; read by the menu scanner). Mode Desactive: never.
// Pass 295: false while the menu frame cap is on (main menu, pause).
bool inPlay(unsigned withinMs) noexcept;
bool cameraEverSeen() noexcept; // Pass 299: the game camera was found at least once (menu scanner log)
// Pass 255: mip levels added to the game's _VTextureMipBias (ground/road virtual texture), 0 = game's.
void setTerrainMipBias(float levels) noexcept;
// Pass 259: our sharpening and vibrance on the DLSS/DLAA output (0..1, 0 = off).
void setPostEffects(float sharpen, float vibrance) noexcept;
// Pass 272: our grade in the same pass: contrast and saturation (0 = game's,
// -0.5..0.5) and exposure in EV (-2..2).
void setImageGrade(float contrast, float saturation, float exposureEv) noexcept;
// Pass 272: vignetting off (_VignetteNoiseParams.x of the compose pass set to 0).
void setVignetteOff(bool off) noexcept;
// Pass 283: sparks kept bright after DLSS (0 off .. 1 full), HDR scene only.
void setSparks(float amount) noexcept;
// Pass 262: true: on the final image (with the interface, at Present) instead of the DLSS/DLAA output.
void setPostTargetFinal(bool final) noexcept;
// Pass 269: our Direct3D 12 presentation ("affichage DX12", read at the first
// Present: decided once per launch) and HDR on it (live). paperNits 0 = Windows SDR white.
void setDisplay(bool dx12, bool hdr, float paperNits) noexcept;
// Pass 262: depth of field blur off (_BlurScale of the DOF shaders' cbuffer set to 0).
void setDepthOfFieldOff(bool off) noexcept;
// Pass 289: live Reflex 2 Frame Warp (menu row, Enhanced method). Applied at the next Present.
void setFrameWarp(bool on) noexcept;
// Pass 293: DLSS Frame Generation. setFrameGen: generated frames per real one
// (0 off, 1 x2, 2 x3, 3 x4), live once loaded. setFrameGenLaunch: folder of
// the owner's Streamline DLLs, loaded at the DX12 presenter's first frame
// (empty or null: not this launch). Call before the first Present.
void setFrameGen(int generated) noexcept;
void setFrameGenLaunch(const wchar_t* dir) noexcept;
// Pass 262: last camera angle the game sent to the GPU (degrees, 0 = unknown) and display width / height (0 = unknown).
float cameraFovDegrees() noexcept;   // also starts the reading
void stopFovTracking() noexcept;
float displayAspect() noexcept;
// Snapshot for tests and logs. Render thread only (or after rendering stopped).
RuntimeStats stats() noexcept;

} // namespace fc4direct
