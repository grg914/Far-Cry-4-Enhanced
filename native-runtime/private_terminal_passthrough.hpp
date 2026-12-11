#pragma once
#include <atomic>
namespace fc4native {
// These faults cannot recover during a selected private trial. An ordinary
// outstanding query or a transient raster miss is NOT a permanent fault.
constexpr bool prototypeTerminalRequired(bool failedInterval,bool geometryFault,bool ownerConflict,bool resizeSuspended,unsigned queryLossMask) noexcept {
    return failedInterval||geometryFault||ownerConflict||resizeSuspended||queryLossMask!=0;
}
// Sticky terminal state, published only by the render owner AFTER the
// existing failed-interval cancellation and history acknowledgement.
// No waiting, COM releases, unhooking or SDK calls in this latch.
// Entrants after publication forward directly; already entered work
// is not cancelled. Reset requires externally serialized lifecycle teardown.
class PrivateTerminalPassthrough {
    std::atomic<bool> stopped_{false};
public:
    bool bypass() const noexcept {return stopped_.load(std::memory_order_acquire);}
    bool latchAfterBoundary(bool prototype,bool terminal,bool ownerBoundary) noexcept {
        return prototype&&terminal&&ownerBoundary&&!stopped_.exchange(true,std::memory_order_acq_rel);
    }
    void resetQuiescent() noexcept {stopped_.store(false,std::memory_order_release);}
};
}
