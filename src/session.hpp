#pragma once
#include "adapter.hpp"
#include "reflex_session.hpp"
#include <memory>
namespace fc4 {
// Single render-thread owner. Caller owns trusted SDK module, device, swapchain and plugin paths.
// No injection, dynamic loading or game-specific assumptions in this class.
struct SessionApi { Api core; PFun_slGetFeatureFunction* feature{}; };
enum class Phase { idle, initialized, device_bound, presentation_bound, prepared, resize_pending, failed, stopped };
struct Presentation { void* nativeInterface{}; bool upgraded{}; }; // caller owns COM reference
struct FrameHooks {
    void* user{};
    bool (*save)(void*) noexcept{};
    void (*restore)(void*) noexcept{};
    bool (*publish)(void*) noexcept{}; // only after success, output must be isolated until this point
    void (*native)(void*) noexcept{}; // original native path, including any required upscaling
};
// Shared frame contract for the existing Streamline and private NGX backends.
// No runtime initialization, swapchain operations or game hooks here.
class FrameSession {
public:
    virtual ~FrameSession()=default;
    virtual bool preparedSettings(sl::DLSSOptimalSettings&) const noexcept=0;
    virtual bool nativeResolutionMode() const noexcept=0;
    virtual bool historyResetRequired() const noexcept=0;
    virtual bool setFrameDelta(uint32_t,float) noexcept{return true;}
    virtual Reply render(const Frame&,const FrameHooks&)=0;
    virtual void invalidateHistory() noexcept=0;
    virtual bool currentEvaluatedFrame(uint32_t) const noexcept=0;
};
class Session final : public FrameSession {
    SessionApi api_; Config cfg_; Phase phase_{Phase::idle}; bool initialized_{}; bool historyResetRequired_{true};
    std::unique_ptr<Adapter> adapter_;
    ReflexSession reflex_;
    bool submitted_{}; uint32_t lastSubmitted_{};
    Reply reject(sl::Result r,const char* stage) noexcept;
public:
    Session(SessionApi api,Config cfg):api_(api),cfg_(cfg){}
    Session(const Session&)=delete; Session& operator=(const Session&)=delete;
    // Explicit shutdown is required on owning thread before unloading SDK or releasing device.
    Reply start(const wchar_t** paths,uint32_t count,uint32_t appId,const char* projectId,bool beforeGraphics,const char* engineVersion=nullptr);
    Reply bindDevice(void* device,const sl::AdapterInfo& info);
    // Early SDK init can use a zero/zero output extent. Set actual dimensions
    // once after device bind and before presentation upgrade. No SDK call here.
    Reply setInitialOutput(uint32_t width,uint32_t height) noexcept;
    Reply bindPresentation(Presentation& swapchain,bool beforeFirstUse);
    // Query without setting viewport options or evaluating any frame.
    Reply queryOptimal(bool hdr,bool autoExposure,float preExposure,sl::DLSSOptimalSettings&);
    Reply prepare(bool hdr,bool autoExposure,float preExposure);
    // Caller must stop submitting frames and finish outstanding GPU work.
    // Begin releases old feature resources before the host resizes its own chain.
    Reply beginResize(bool graphicsQuiescent);
    Reply finishResize(uint32_t width,uint32_t height,bool hdr,bool autoExposure,float preExposure);
    // Mode changes use the same quiescent two-stage lifecycle, including at identical output size.
    Reply finishResizeMode(uint32_t width,uint32_t height,QualityMode,bool hdr,bool autoExposure,float preExposure);
    bool preparedSettings(sl::DLSSOptimalSettings&) const noexcept override;
    // Candidate only; host must identify scene samplers and preserve native fallback.
    bool preparedSceneMipBias(float nativeBias,float& out) const noexcept;
    bool nativeResolutionMode() const noexcept override {return cfg_.mode==QualityMode::dlaa;}
    Reply render(const Frame&,const FrameHooks&) override;
    // Caller must first finish GPU work and stop submissions. On cleanup
    // failure, rendering stays disabled and remaining cleanup is retryable.
    Reply shutdown();
    void invalidateHistory() noexcept override {historyResetRequired_=true;}
    bool historyResetRequired() const noexcept override {return historyResetRequired_;}
    // The selected presentation is no longer usable. Fail closed without
    // SDK calls or early resource release. Only orderly shutdown remains.
    void invalidatePresentation() noexcept {
        if(phase_==Phase::presentation_bound||phase_==Phase::prepared||phase_==Phase::resize_pending){
            historyResetRequired_=true;reflex_.invalidate();phase_=Phase::failed;
        }
    }
    // A deferred publication is valid only for the most recent successful evaluation.
    bool currentEvaluatedFrame(uint32_t index) const noexcept override {
        return phase_==Phase::prepared&&submitted_&&lastSubmitted_==index&&!historyResetRequired_;
    }
    ReflexSession& reflex() noexcept{return reflex_;}
    Phase phase() const noexcept{return phase_;}
};
}
