#pragma once
// Direct DLAA route: portable decision logic (no D3D, no Windows headers).
//
// Principle: the mod DRIVES the frame instead of proving what the engine did.
// Jitter is only an armed-mode rasterizer offset on the main scene depth.
// A frame that cannot be published is still presented (sub-pixel shift, one
// frame) and the next one requests a history reset. Repeated misses fall back
// to native rendering with no jitter and retry later. Only device loss or a
// broken backend is terminal.
#include <cstdint>
#include <cmath>
#include <algorithm>
#include <array>

namespace fc4direct {
// Conservative discontinuity heuristic, not proof of a camera cut.
constexpr bool historyGap(float ms) noexcept {return !(ms>0.f && ms<250.f);}


// Non-overlapping windows of successful Present completion intervals.
// Drop mixed windows, keep slow frames (including loading stalls). No
// per-frame allocation, disk write, GPU timestamp or GPU wait.
struct PresentSummary {double avgMs{},p50{},p95{},p99{},maxMs{};};
struct PresentWindow {
    std::array<double,120> ms{};
    std::int64_t last{};
    unsigned count{};
    std::uint64_t key{};
    void clear() noexcept {last=0;count=0;}
    bool add(std::int64_t now,std::int64_t hz,std::uint64_t path,PresentSummary& out) noexcept {
        if(now<=0||hz<=0){clear();return false;}
        if(!last||now<=last||key!=path){count=0;key=path;last=now;return false;}
        ms[count++]=1000.*double(now-last)/double(hz);
        last=now;
        if(count<ms.size())return false;
        count=0;
        std::sort(ms.begin(),ms.end());
        double sum=0;for(double v:ms)sum+=v;
        // Median of middle pair, P95/P99 by nearest rank.
        out={sum/ms.size(),.5*(ms[59]+ms[60]),ms[113],ms[118],ms[119]};
        return true;
    }
};

constexpr bool needNativeMarkers(int requested,int applied,int counter) noexcept {
    // Continue until an Off request is accepted. FPS alone needs no NVAPI.
    return requested>0 || applied>0 || counter==2 || counter==3;
}
// Rate-limit rejected choices and retain the last accepted driver level.
struct ReflexApplication {
    int applied{-1}, rejected{-1};
    uint64_t retryFrame{}, since{}, lastReport{};
    bool needed(int level,uint64_t frame) const noexcept {
        return level!=applied && (level!=rejected || frame>=retryFrame);
    }
    void result(int level,uint64_t frame,bool ok) noexcept {
        if(!ok){rejected=level;retryFrame=frame+120;return;}
        applied=level;rejected=-1;since=frame;lastReport=0;
    }
    bool current(uint64_t id,uint64_t frame) const noexcept {
        return applied>=0 && id && id>=since && id<frame && frame-id<=64;
    }
};

struct Jitter { float x{}, y{}; };

// Radical inverse, base 2/3 Halton sequence in [0,1).
inline float halton(uint32_t index, uint32_t base) noexcept {
    float f = 1.f, r = 0.f;
    while (index) { f /= float(base); r += f * float(index % base); index /= base; }
    return r;
}
// Pixel offset in [-0.5,0.5), +X right, +Y down (viewport/screen space).
inline Jitter haltonJitter(uint64_t frame, uint32_t phases) noexcept {
    if (!phases) phases = 8;
    const uint32_t i = uint32_t(frame % phases) + 1;
    return { halton(i, 2) - .5f, halton(i, 3) - .5f };
}

struct Viewport { float x{}, y{}, w{}, h{}, minZ{}, maxZ{1}; };
// Only the full-extent main scene viewport is shifted. Partial viewports
// (shadow atlases, reflections, UI) are never touched.
inline bool fullExtentViewport(const Viewport& v, uint32_t w, uint32_t h) noexcept {
    return w && h && v.x == 0.f && v.y == 0.f && v.w == float(w) && v.h == float(h);
}
// Native engine route: quarter-size post effects need aligned extents.
// Match FarCry4-DLSS's multiple-of-four rule, not the legacy shrink rule.
inline uint32_t engineRenderSize(uint32_t display, float scale) noexcept {
    if (!display || display > 16384u || !std::isfinite(scale) || scale <= 0.f || scale > 1.f) return 0;
    const auto n = uint32_t(float(display) * scale + 2.f) & ~3u;
    return n && n <= display ? n : 0;
}
// Ownership of the engine's exact SubResolution setting triplet. Only the
// currently installed values on the same settings object may be restored.
// A game-side replacement/change invalidates the old claim; never restore
// a stale baseline to a different object or overwrite an external edit.
struct SubresValues {
    int32_t enabled{}, width{}, height{};
    constexpr bool operator==(SubresValues v) const noexcept {
        return enabled==v.enabled && width==v.width && height==v.height;
    }
};
struct SubresLease {
    uintptr_t object{};
    SubresValues original{}, installed{};
    constexpr bool apply(uintptr_t identity, SubresValues current, SubresValues desired) noexcept {
        if (!identity || (object && (object!=identity || !(current==installed)))) *this={};
        if (!identity || current==desired) return false;
        if (!object) { object=identity; original=current; }
        installed=desired;
        return true;
    }
    constexpr bool restore(uintptr_t identity, SubresValues current, SubresValues& target) noexcept {
        const bool owned=object && object==identity && current==installed;
        if (owned) target=original;
        *this={};
        return owned;
    }
};
struct RasterRect { int32_t left{}, top{}, right{}, bottom{}; };
inline bool fullOutputRaster(const Viewport& v, uint32_t w, uint32_t h,
    bool scissorEnabled, const RasterRect& scissor) noexcept {
    return fullExtentViewport(v, w, h) &&
        (!scissorEnabled || (scissor.left <= 0 && scissor.top <= 0 &&
            scissor.right >= int32_t(w) && scissor.bottom >= int32_t(h)));
}
inline bool sameSizedResources(uint32_t rw, uint32_t rh, uint32_t ow, uint32_t oh,
    uint32_t cachedRw, uint32_t cachedRh, uint32_t cachedOw, uint32_t cachedOh) noexcept {
    return rw && rh && ow >= rw && oh >= rh && rw == cachedRw && rh == cachedRh &&
        ow == cachedOw && oh == cachedOh;
}
// Classification used before ending scene jitter. Avoid Windows RPC macro names.
enum class SubresPicture : uint8_t { unrelated, renderPicture, outputPicture };
constexpr SubresPicture subresPicture(uint32_t w,uint32_t h,uint32_t rw,uint32_t rh,
    uint32_t ow,uint32_t oh,uint32_t targets,bool haveRenderPicture) noexcept {
    if(!w||!h||!rw||!rh||rw>=ow||rh>=oh||!targets)return SubresPicture::unrelated;
    if(w==rw&&h==rh)return SubresPicture::renderPicture;
    if(haveRenderPicture&&targets==1&&w==ow&&h==oh)return SubresPicture::outputPicture;
    return SubresPicture::unrelated;
}
inline Viewport shiftedViewport(const Viewport& v, Jitter j) noexcept {
    Viewport out = v; out.x += j.x; out.y += j.y; return out;
}

enum class Mode : uint8_t { learning, armed, fallback, dead };

inline const char* modeName(Mode m) noexcept {
    switch (m) {
    case Mode::learning: return "learning";
    case Mode::armed: return "armed";
    case Mode::fallback: return "fallback";
    default: return "dead";
    }
}

struct Config {
    uint32_t learnFrames = 3;      // consecutive frames with motion pass + anchor before arming
    uint32_t maxMisses = 8;        // consecutive unpublished armed frames before fallback (Pass 251: was 3; each shot gives 3 such frames, shown as is, no fallback)
    uint32_t cooldown = 30;        // presents spent in native fallback before re-learning (Pass 251: was 120, ~1.5 s without DLAA/DLSS after each shot)
    uint32_t maxBackendFailures = 3; // evaluation failures (total) before the route is dead
    uint32_t phases = 8;           // Halton phases; 8 is NVIDIA's base count for DLAA
};

// What happened during the frame that ends at this Present.
struct FrameReport {
    bool motionSeen{};    // engine motion pass observed (depth + reprojection matrix captured)
    bool anchorSeen{};    // HDR scene anchor draw observed
    bool published{};     // DLAA output copied back into the engine scene texture
    bool backendFailed{}; // backend evaluation returned an error
    bool deviceLost{};    // GetDeviceRemovedReason != S_OK
};

// Decision for the NEXT frame.
struct Decision {
    Mode mode{Mode::learning};
    bool jitter{};       // apply viewport jitter to the main scene depth
    Jitter offset{};     // offset in pixels, valid when jitter
    bool reset{true};    // request a history reset on the next evaluation
    bool wantBackend{};  // learning has converged: runtime should prepare the backend
};

struct Stats {
    uint64_t presents{}, published{}, consecutive{}, maxConsecutive{};
    uint64_t misses{}, fallbacks{}, backendFailures{}, resets{};
};

class Controller {
public:
    explicit Controller(Config c = {}) noexcept : cfg_(c) {}
    const Config& config() const noexcept { return cfg_; }
    Mode mode() const noexcept { return mode_; }
    const Stats& stats() const noexcept { return stats_; }
    const Decision& decision() const noexcept { return next_; }

    // Backend readiness is owned by the runtime (NGX feature created for the
    // current extent). Losing it (resize) returns to learning.
    void setBackendReady(bool ready) noexcept {
        backendReady_ = ready;
        if (!ready && mode_ == Mode::armed) enter(Mode::learning);
        decide();
    }
    void backendBroken() noexcept { enter(Mode::dead); decide(); }
    // Swapchain resize or loss of the main depth identity.
    void restart() noexcept {
        if (mode_ != Mode::dead) enter(Mode::learning);
        backendReady_ = false;
        decide();
    }

    const Decision& onPresent(const FrameReport& r) noexcept {
        ++stats_.presents;
        if (r.deviceLost) { enter(Mode::dead); return decide(true); }
        if (mode_ == Mode::dead) return decide(true);
        if (r.published) {
            ++stats_.published; ++stats_.consecutive;
            if (stats_.consecutive > stats_.maxConsecutive) stats_.maxConsecutive = stats_.consecutive;
        } else {
            stats_.consecutive = 0;
        }
        if (r.backendFailed && ++stats_.backendFailures >= cfg_.maxBackendFailures) {
            enter(Mode::dead); return decide(true);
        }
        switch (mode_) {
        case Mode::learning:
            learnStreak_ = (r.motionSeen && r.anchorSeen) ? learnStreak_ + 1 : 0;
            if (learnStreak_ >= cfg_.learnFrames && backendReady_) { enter(Mode::armed); resetNext_ = true; }
            break;
        case Mode::armed:
            if (r.published) { misses_ = 0; resetNext_ = false; }
            else {
                ++stats_.misses; ++misses_; resetNext_ = true;
                if (misses_ >= cfg_.maxMisses) { ++stats_.fallbacks; enter(Mode::fallback); }
            }
            break;
        case Mode::fallback:
            if (cooldown_ > 0) --cooldown_;
            if (cooldown_ == 0) enter(Mode::learning);
            break;
        default: break;
        }
        return decide(true);
    }

private:
    void enter(Mode m) noexcept {
        if (mode_ == Mode::dead) return;
        mode_ = m;
        learnStreak_ = 0; misses_ = 0; resetNext_ = true;
        if (m == Mode::fallback) cooldown_ = cfg_.cooldown ? cfg_.cooldown : 1;
    }
    // frame=true only at a Present boundary: that is the only place where the
    // Halton index and the reset counter advance. Other callers (backend
    // readiness, restart) re-evaluate the decision without consuming a phase.
    const Decision& decide(bool frame = false) noexcept {
        next_ = {};
        next_.mode = mode_;
        next_.jitter = mode_ == Mode::armed;
        next_.reset = resetNext_;
        if (next_.jitter) next_.offset = haltonJitter(frame ? jitterFrame_++ : (jitterFrame_ ? jitterFrame_ - 1 : 0), cfg_.phases);
        if (frame && next_.reset && next_.jitter) ++stats_.resets;
        next_.wantBackend = mode_ == Mode::learning && !backendReady_ && learnStreak_ >= cfg_.learnFrames;
        return next_;
    }
    Config cfg_;
    Mode mode_{Mode::learning};
    Decision next_{};
    Stats stats_{};
    uint32_t learnStreak_{}, misses_{}, cooldown_{};
    uint64_t jitterFrame_{};
    bool backendReady_{}, resetNext_{true};
};

} // namespace fc4direct
