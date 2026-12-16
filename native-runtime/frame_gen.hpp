#pragma once
// Pass 293: DLSS Frame Generation through NVIDIA Streamline (DLSS-G, Reflex,
// PCL), on the Direct3D 12 presenter of the menu "affichage DX12"
// (dx12_present.cpp). Streamline is loaded from a folder of the owner's own
// NVIDIA files (sl.interposer.dll and its plugins, nvngx_dlssg.dll), never
// shipped in this repository; every file must carry NVIDIA's signature.
//
// Order (all on the game's render thread): load() before the D3D12 device,
// wrap() right after it (Streamline stand-ins for the device and the DXGI
// factory: the queue and the swap chain are created through them), start()
// after the swap chain. Then per presented frame: prepare() records the
// frame's tags on the copy command list, beforePresent() / afterPresent()
// around the swap chain's Present, beginFrame() right after it (Reflex sleep
// and the next frame's token).
//
// Integration recipe and conventions from FarCry4-DLSS (MIT,
// github.com/s1910238061/FarCry4-DLSS, frame_generation.cpp, 0.2.2); own code.
// Compiled only with the public Streamline headers (FC4_FRAMEGEN); without
// them every call reports "not built" and the presenter runs as before.
#include "../direct-dlaa/framegen_math.hpp"
#include <d3d12.h>
#include <dxgi1_6.h>
#include <cstdint>

namespace fc4native {

struct FrameGenTags {
    ID3D12Resource* depth{};   // R32_FLOAT reverse-Z, render size
    ID3D12Resource* motion{};  // R16G16_FLOAT, UV displacement previous - current, render size
    ID3D12Resource* hudless{}; // output size, the chain's format; may be null
    unsigned renderWidth{}, renderHeight{}, outputWidth{}, outputHeight{};
    DXGI_FORMAT colorFormat{}, hudlessFormat{};
};
struct FrameGenConstants {
    fc4fg::SlCamera camera{};
    float jitterX{}, jitterY{}; // render pixels, as sent to DLSS
    bool reset{};
};
struct FrameGenStats {
    const char* state{"off"};   // off, not_built, files_missing, unsigned, crashed_last_time, load_failed, unsupported, wrap_failed, start_failed, ready
    int initResult{};           // sl::Result of slInit (0 ok)
    int maxGenerated{};         // DLSSGState::numFramesToGenerateMax
    int generating{};           // frames generated per real frame right now
    unsigned long long realFrames{}, shownFrames{}, generatedRealFrames{};
    unsigned lastStatus{};      // DLSSGState::status bits
    unsigned long long vramEstimate{};
};

class FrameGen {
public:
    using LogFn = void (*)(const char* line); // one line, no line break
    static void setLog(LogFn fn) noexcept;
    // dir: folder of sl.interposer.dll. False: frame generation stays off.
    bool load(const wchar_t* dir, IDXGIAdapter* adapter) noexcept;
    bool loaded() const noexcept;
    // Replaces device and factory by Streamline's stand-ins (the natives stay
    // referenced by the caller). False: keep the natives, no frame generation.
    bool wrap(ID3D12Device** device, IDXGIFactory2** factory) noexcept;
    // proxyChain: the swap chain created through the stand-in factory.
    // nativeChain receives the real one (not AddRef'd), for the Present hook.
    bool start(IDXGISwapChain* proxyChain, IDXGISwapChain** nativeChain) noexcept;
    bool ready() const noexcept;
    // wanted: generated frames asked by the menu (0 off). tags/constants
    // null: no 3D scene this frame (menu, load): generation pauses.
    // reflexLevel: menu Reflex (0 off, 1 on, 2 boost); generation needs at least 1.
    // Returns the frames that will be generated for this frame.
    int prepare(ID3D12GraphicsCommandList* list, int wanted, int reflexLevel,
                const FrameGenTags* tags, const FrameGenConstants* constants) noexcept;
    void beforePresent() noexcept;
    void afterPresent() noexcept;
    void beginFrame(int reflexLevel) noexcept;
    // Before a swap chain resize.
    void pause() noexcept;
    FrameGenStats stats() const noexcept;
};

}
