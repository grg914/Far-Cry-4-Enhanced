#pragma once
#include <cstdint>
namespace fc4native {
// Owner-thread, monotonic milliseconds. A positive sample is a fresh
// camera/compose/blit witness on the frozen chain, not merely a Present.
// These conservative experimental thresholds are not a loading oracle.
class DeferredNativeActivation {
    std::uint64_t start_{},last_{};
    unsigned samples_{};
    bool consumed_{};
public:
    static constexpr std::uint64_t stableMilliseconds=30000;
    static constexpr std::uint64_t maxGapMilliseconds=250;
    static constexpr unsigned minSamples=120;
    static constexpr unsigned maxShaderCreatesPerInterval=8;
    void interrupt() noexcept {start_=last_=0;samples_=0;}
    bool sample(std::uint64_t now,bool valid,unsigned creates,bool busy) noexcept {
        if(consumed_)return false;
        if(!valid||busy||creates>maxShaderCreatesPerInterval){interrupt();return false;}
        if(samples_&&(now<=last_||now-last_>maxGapMilliseconds))interrupt();
        if(!samples_)start_=now;
        last_=now;
        if(samples_<minSamples)++samples_;
        if(samples_<minSamples||now-start_<stableMilliseconds)return false;
        consumed_=true;return true;
    }
    // Only before the external one-shot claim: a changed boundary means
    // no SDK call occurred, so reacquire a full fresh stable window.
    void restartUnclaimed() noexcept {consumed_=false;interrupt();}
    bool consumed() const noexcept{return consumed_;}
};
}
