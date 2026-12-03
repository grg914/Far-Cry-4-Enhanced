#pragma once
#include <atomic>
#include <cstdint>
namespace fc4 {
// Explicit one-time transfer, only by the current owner, after its last
// startup operation. Caller guarantees the destination waits for the handoff
// and that the handle outlives both threads. No concurrent SDK operations.
class StartupThreadOwner {
    std::atomic<uint32_t> id_{0};
    bool transferred_{}; // only read/written by the owning thread
public:
    bool initialize(uint32_t id) noexcept {
        uint32_t empty=0;
        return id&&id_.compare_exchange_strong(empty,id,std::memory_order_release,std::memory_order_relaxed);
    }
    bool owns(uint32_t caller)const noexcept {
        return caller&&id_.load(std::memory_order_acquire)==caller;
    }
    bool transfer(uint32_t caller,uint32_t target,bool quiescent,bool eligible) noexcept {
        if(!owns(caller)||!target||target==caller||!quiescent||!eligible||transferred_)return false;
        transferred_=true;
        // Publish all previous startup/session writes to the new owner.
        id_.store(target,std::memory_order_release);
        return true;
    }
};
}
