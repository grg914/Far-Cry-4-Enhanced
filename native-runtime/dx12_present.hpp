#pragma once
// Pass 269: "affichage DX12" of the Enhanced menu. The game keeps rendering
// with Direct3D 11; at Present its finished picture goes through a texture
// shared with a Direct3D 12 device, which shows it in its own flip-model swap
// chain on the game's window (the game's own chain is then never presented).
// Needed for HDR output here and, later, for DLSS frame generation, which
// exists for Direct3D 12 only. Idea from the FarCry4-DLSS mod (MIT,
// github.com/s1910238061/FarCry4-DLSS); our own code.
//
// HDR: the chain becomes FP16 scRGB (Windows HDR on). The picture is the
// game's SDR picture made linear at the chosen paper white; where the frame's
// tone-mapping input is known (compose pass of the full runtime), scene pixels
// above the knee get back the range the game's curve squeezed, up to the
// display's peak. The interface (everything that differs from the composed
// scene) stays at paper white.
#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>
#include "frame_gen.hpp"

namespace fc4native {

struct DisplayOptions {
    bool hdr{};            // FP16 scRGB output when Windows HDR is on for the game's display
    float paperNits{};     // white of the SDR picture; 0 = Windows "SDR content brightness"
    float peakNits{};      // brightest highlight; 0 = the display's reported maximum
    bool assumeHdrDisplay{}; // tests only: run the HDR path on an SDR display
    // Pass 293: DLSS Frame Generation (Streamline DLSS-G). frameGenDir set at
    // the first frame loads Streamline before the D3D12 device; frameGen is
    // the generated frames wanted now (0 off, 1 x2, 2 x3, 3 x4), SDR only.
    const wchar_t* frameGenDir{};
    int frameGen{};
    int reflexLevel{};       // menu Reflex, used by Streamline's Reflex once frame generation is loaded
};
// Pass 293: this frame's inputs for frame generation, on the game's device.
// The textures stay owned by the runtime; they are copied during present().
struct FrameGenSource {
    ID3D11Texture2D* depth{};   // R32_FLOAT, render size
    ID3D11Texture2D* motion{};  // R16G16_FLOAT, render size
    ID3D11Texture2D* hudless{}; // 8-bit, output size, the chain's channel order; optional
    unsigned renderWidth{}, renderHeight{};
    FrameGenConstants constants{};
};

// The full runtime's compose pass (tone mapping) inputs and output, copied
// this frame. All optional: without them the picture is SDR in HDR.
// Frame-local provenance for the source producer. No COM ownership or
// capability claim; the render-thread owner retains the actual textures.
// Frame zero is valid, but an empty/pending/failed stamp is never usable.
struct HdrSourceStamp {
    const void* chain{};
    std::uint64_t frame{};
    bool pending{},complete{};
    void clear() noexcept {*this={};}
    void begin(const void* owner,std::uint64_t id) noexcept {
        clear();if(owner){chain=owner;frame=id;pending=true;}
    }
    bool finish(const void* owner,std::uint64_t id,bool issuedAndCopied) noexcept {
        if(!pending||!issuedAndCopied||!owner||owner!=chain||id!=frame){clear();return false;}
        pending=false;complete=true;return true;
    }
    bool matches(const void* owner,std::uint64_t id)const noexcept {
        return complete&&!pending&&owner&&owner==chain&&id==frame;
    }
};
// Only a same-frame exact compose -> Final Blit join can replace a small
// SDR reference. This is still the existing approximate HUD discriminator,
// not a separated alpha layer or a color-space/Frame Warp qualification.
inline bool hdrFinalReferenceCandidate(const HdrSourceStamp& stamp,
    const void* chain,std::uint64_t frame,const void* compose,const void* source,
    const void* destination,const void* backbuffer,unsigned sw,unsigned sh,
    unsigned dw,unsigned dh,bool exactJoin,bool overwriteState) noexcept {
    return stamp.matches(chain,frame)&&compose&&compose==source&&destination&&
        destination==backbuffer&&source!=destination&&sw&&sh&&dw&&dh&&
        sw<=dw&&sh<=dh&&(sw<dw||sh<dh)&&exactJoin&&overwriteState;
}
struct HdrSources {
    ID3D11ShaderResourceView* scene{}; // linear HDR scene the game tone-maps (compose t0)
    ID3D11ShaderResourceView* bloom{}; // bloom added before tone mapping (compose t2)
    ID3D11ShaderResourceView* sdr{};   // compose output, before the interface (compose RT0)
};

// Only a failed HWND creation with no returned chain may select the
// composition fallback. No release or alteration of the game's chain.
inline bool dx12CompositionFallback(HRESULT hr,bool returnedChain) noexcept {
    // The 2026-12-13 trial refused the HWND chain (the game's own chain owns
    // the window); the exact code was not logged. Accept the refusal codes
    // DXGI documents for a window already in use or a flip chain it will not
    // create there; never a device loss or a bad descriptor.
    return !returnedChain&&(hr==E_ACCESSDENIED||hr==DXGI_ERROR_ACCESS_DENIED||
        hr==DXGI_ERROR_INVALID_CALL||hr==DXGI_ERROR_UNSUPPORTED);
}
// DXGI status codes (e.g. OCCLUDED) are not successful visible frames.
inline bool dx12FramePresented(HRESULT hr) noexcept { return hr == S_OK; }
constexpr bool presenterFenceReached(std::uint64_t done,std::uint64_t target) noexcept {
    return done != UINT64_MAX && done >= target;
}
struct PresenterStats {
    unsigned long long frames{}, hdrFrames{}, expandedFrames{};
    unsigned width{}, height{};
    int format{};          // DXGI_FORMAT of our chain
    bool tearing{}, displayHdr{}, composition{};
    float paperNits{}, peakNits{}, maxLuminance{};
    // Successful frames only, interval since stats(). Not input-to-photon latency.
    double waitMs{}, swapMs{}, maxMs{};
    unsigned samples{};
    double copyMs{};       // CPU time spent in present(), averaged since the last stats() call
};

class Dx12Presenter {
    struct Impl;
    Impl* impl_{};
public:
    Dx12Presenter() = default;
    Dx12Presenter(const Dx12Presenter&) = delete;
    Dx12Presenter& operator=(const Dx12Presenter&) = delete;
    ~Dx12Presenter();
    // On the game's render thread, instead of the game's Present. Returns
    // S_FALSE when our chain is not used (not possible, failed earlier): the
    // caller presents the game's chain itself. Any other value is the result
    // of our Present. The decision to start is taken once.
    HRESULT present(IDXGISwapChain* game, ID3D11Device* device, ID3D11DeviceContext* context, UINT sync, UINT flags,
                    const DisplayOptions& options, const HdrSources* sources, const FrameGenSource* frameGen = nullptr) noexcept;
    // Pass 293: Streamline's swap chains (stand-in and real one): the Present
    // hook must let them through untouched (Streamline presents generated
    // frames from its own threads).
    static bool ownsChain(const void* chain) noexcept;
    bool frameGenReady() const noexcept;
    FrameGenStats frameGenStats() const noexcept;
#ifdef FC4_TEST_HWND_DENIED
    bool readHdrSample(float& red) noexcept;
#endif
    bool running() const noexcept;
    // Pass 305: started and stopped for good (never used again this launch).
    bool gaveUp() const noexcept;
    bool hdrActive() const noexcept;
    // Hide our child/detach our visual and pause FG when alternate output is off.
    void suspend() noexcept;
    // Why the presenter is not running ("" while it runs or before the first frame).
    const char* reason() const noexcept;
    HRESULT failureResult() const noexcept;
    HRESULT initialSwapChainResult() const noexcept;
    PresenterStats stats() noexcept;
};

// Gain the HDR pass applies to a scene pixel of luminance y (game's scene
// units) so the game's curve value T(y) becomes H(y): equal below the knee,
// then a smooth shoulder that keeps the curve's slope and approaches
// maxRatio (= peak / paper white). Exposed for tests; the shader does the same.
float hdrCurve(float y) noexcept;                       // the game's tone curve T
float hdrShoulder(float y, float knee, float maxRatio) noexcept; // H
float hdrGain(float y, float knee, float maxRatio) noexcept;     // H / T
}
