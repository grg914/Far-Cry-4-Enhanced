#pragma once
#ifdef _WIN32
#include "../src/session.hpp"
#include <d3d11.h>
#include <memory>
namespace fc4 {
struct NgxNativeOptions {
    UINT width{},height{};
    bool depthInverted{},motionJittered{},motionDilated{};
    // Output extent above; SDK chooses actual input extent. Quality is
    // controlled host only, never auto-enabled by the native DLAA route.
    QualityMode mode{QualityMode::dlaa};
    bool privateTrialStatus{}; // explicit private host opt-in only
    // Optional previously observed engine extent. Reject mismatch before
    // allocating parameters or creating an SDK feature.
    UINT expectedRenderWidth{},expectedRenderHeight{};
};
// Explicit private SDK session; no swapchain upgrade, game injection or
// inferred scene semantics. Caller owns the exclusive graphics boundary.
class NgxFrameSession final : public FrameSession {
    struct Private;
    std::unique_ptr<Private> impl_;
public:
    NgxFrameSession();
    ~NgxFrameSession() override;
    NgxFrameSession(const NgxFrameSession&)=delete;
    NgxFrameSession& operator=(const NgxFrameSession&)=delete;
    // Trusted private runtime/data directories, legitimate project GUID.
    // Once a start attempt reserves the backend, stop is required even
    // after failure. Stop only after GPU completion on this render owner.
    HRESULT start(ID3D11DeviceContext*,const wchar_t* directory,const wchar_t* data,
        const char* project,const NgxNativeOptions&,bool exclusiveSdk,bool graphicsQuiescent) noexcept;
    HRESULT frameDelta(uint32_t frame,float milliseconds) noexcept;
    bool setFrameDelta(uint32_t frame,float milliseconds) noexcept override{return frameDelta(frame,milliseconds)==S_OK;}
    bool historyResetRequired() const noexcept override;
    HRESULT stop(bool graphicsQuiescent) noexcept;
    bool preparedSettings(sl::DLSSOptimalSettings&) const noexcept override;
    bool nativeResolutionMode() const noexcept override;
    Reply render(const Frame&,const FrameHooks&) override;
    void invalidateHistory() noexcept override;
    bool currentEvaluatedFrame(uint32_t) const noexcept override;
};
}
#endif
