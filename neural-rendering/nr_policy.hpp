#pragma once
// Internal NR1 policy, NOT the NVIDIA SDK ABI. No graphics headers or handles.
// Controlled host only. The real adapter must establish all evidence from
// actual resources and GPU ordering, not infer it from these metadata fields.
#include <cstdint>

namespace fc4nr {
struct Extent {
    std::uint32_t width{}, height{};
    constexpr bool valid() const noexcept { return width != 0 && height != 0; }
    constexpr bool operator==(Extent b) const noexcept {
        return width == b.width && height == b.height;
    }
};
struct Stamp {
    std::uint64_t epoch{}, frame{};
    constexpr bool operator==(Stamp b) const noexcept {
        return epoch == b.epoch && frame == b.frame;
    }
};
// Canonical allocation identities, not SRV/view addresses. Adapter identity
// represents the verified LUID in a future host. No raw game pointers here.
struct Surface {
    std::uint64_t allocation{}, adapter{};
    Extent extent{};
    Stamp stamp{};
};
enum class Placement { postSR, preSR };
struct Config { bool requested{}; Placement placement{Placement::postSR}; };
struct Frame {
    Stamp stamp{};
    Extent renderExtent{}, outputExtent{};
    Surface reference{}, candidate{};
    bool srSucceeded{}, hudFree{}, queriesSafe{}, ownershipSafe{}, inputsOrdered{};
    bool reset{};
    bool preparedScene{}; // pre-SR color/depth/motion prepared, before SR evaluation
};
struct Capability {
    bool authorizedApi{}, supportedDevice{}, compatibleSession{};
    constexpr bool ready() const noexcept {
        return authorizedApi && supportedDevice && compatibleSession;
    }
};
enum class Status { failed, pending, complete };
struct Result {
    Status status{Status::failed};
    Surface output{};
    // Completion means safe GPU consumption ordered on the publisher queue;
    // it must not be inferred just from a successful SDK return code.
    bool fullyWritten{}, ordered{};
};
class Backend {
public:
    virtual ~Backend() = default;
    virtual Capability capability() noexcept = 0;
    // The adapter must use private resources; never mutate reference or SR
    // history. No unbounded waits. Any in-flight output after a failure must
    // be quarantined by the adapter until safe teardown.
    virtual Result evaluate(const Frame&, bool resetHistory) noexcept = 0;
};
enum class Reason {
    disabled, session_disabled, no_backend, unavailable, unsafe_frame,
    stale_frame, evaluation_failed, output_unproven, accepted
};
struct Decision {
    Reason reason{Reason::disabled};
    // This is a selection, not a GPU publication or an ownership transfer.
    bool useCandidate{};
    bool resetHistory{};
};
class Controller final {
public:
    explicit constexpr Controller(Config config = {}) noexcept : config_(config) {}
    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;
    // Render-thread only, one controller per session. No retry after a backend
    // failure, no auto rearm. The host must retire the controller at teardown.
    Decision select(const Frame& f, Backend* backend) noexcept {
        if (!config_.requested) return {Reason::disabled};
        if (terminal_) return {Reason::session_disabled};
        if (!backend) return stop(Reason::no_backend);
        if (seen_ && (f.stamp.epoch < last_.epoch ||
            (f.stamp.epoch == last_.epoch && f.stamp.frame <= last_.frame))) {
            history_ = false;
            return {Reason::stale_frame};
        }
        if (!valid(f)) {
            history_ = false;
            return {Reason::unsafe_frame};
        }
        // Pin the backend identity for this controller; no silent session switch.
        if (backend_ && (backend_ != backend || f.reference.adapter != adapter_))
            return stop(Reason::unavailable);
        if (!backend_) {
            if (!backend->capability().ready()) return stop(Reason::unavailable);
            backend_ = backend;
        }
        // Subtraction is safe after strict monotonicity for the same epoch.
        const bool consecutive = seen_ && f.stamp.epoch == last_.epoch &&
            f.stamp.frame - last_.frame == 1;
        const bool reset = f.reset || !history_ || !consecutive ||
            !(f.renderExtent == render_) || !(f.outputExtent == output_);
        seen_ = true;
        last_ = f.stamp;
        render_ = f.renderExtent;
        output_ = f.outputExtent;
        adapter_ = f.reference.adapter;
        const auto r = backend->evaluate(f, reset);
        if (r.status != Status::complete) return stop(Reason::evaluation_failed, reset);
        if (!r.fullyWritten || !r.ordered || !same(r.output, f.candidate))
            return stop(Reason::output_unproven, reset);
        history_ = true;
        return {Reason::accepted, true, reset};
    }
private:
    static constexpr bool same(Surface a, Surface b) noexcept {
        return a.allocation == b.allocation && a.adapter == b.adapter &&
            a.extent == b.extent && a.stamp == b.stamp;
    }
    constexpr bool valid(const Frame& f) const noexcept {
        const bool pre = config_.placement == Placement::preSR;
        if (!pre && config_.placement != Placement::postSR) return false;
        const Extent processing = pre ? f.renderExtent : f.outputExtent;
        return (pre ? f.preparedScene && !f.srSucceeded : f.srSucceeded) &&
            f.renderExtent.width <= f.outputExtent.width && f.renderExtent.height <= f.outputExtent.height &&
            f.hudFree && f.queriesSafe && f.ownershipSafe &&
            f.inputsOrdered && f.stamp.epoch != 0 && f.renderExtent.valid() &&
            f.outputExtent.valid() && f.reference.allocation != 0 &&
            f.candidate.allocation != 0 && f.reference.allocation != f.candidate.allocation &&
            f.reference.adapter != 0 && f.reference.adapter == f.candidate.adapter &&
            f.reference.extent == processing && f.candidate.extent == processing &&
            f.reference.stamp == f.stamp && f.candidate.stamp == f.stamp;
    }
    Decision stop(Reason why, bool reset = false) noexcept {
        terminal_ = true;
        history_ = false;
        return {why, false, reset};
    }
    Config config_{};
    Backend* backend_{}; // non-owning identity only; must outlive controller
    bool terminal_{}, seen_{}, history_{};
    Stamp last_{};
    Extent render_{}, output_{};
    std::uint64_t adapter_{};
};
} // namespace fc4nr
