#pragma once
#include <cstdint>
namespace fc4native {
// Owner-thread, monotonic milliseconds. A positive sample is a fresh
// camera/compose/blit witness on the frozen chain, not merely a Present.
// These conservative experimental thresholds are not a loading oracle.
class DeferredNativeActivation {
    std::uint64_t start_{},last_{};
    unsigned samples_{},finalSamples_{};
    bool consumed_{};
public:
    static constexpr std::uint64_t stableMilliseconds=30000;
    static constexpr std::uint64_t maxGapMilliseconds=250;
    static constexpr unsigned minSamples=120;
    static constexpr unsigned minFinalSamples=8;
    static constexpr unsigned maxShaderCreatesPerInterval=8;
    void interrupt() noexcept {start_=last_=0;samples_=finalSamples_=0;}
    // A missing exact visual witness is not a positive sample. Only the
    // caller's independently safe selected ordinary boundary may use this.
    // Keep the prior window only within the existing 250 ms witness gap;
    // require a fresh consecutive suffix before any SDK claim. Busy/burst,
    // clock anomalies and unsafe boundaries still discard the entire window.
    bool missSafeWitness(std::uint64_t now,unsigned creates,bool busy) noexcept {
        if(consumed_)return false;
        if(!samples_||busy||creates>maxShaderCreatesPerInterval||now<=last_||now-last_>maxGapMilliseconds)interrupt();
        else finalSamples_=0;
        return false;
    }
    bool sample(std::uint64_t now,bool valid,unsigned creates,bool busy) noexcept {
        if(consumed_)return false;
        if(!valid||busy||creates>maxShaderCreatesPerInterval){interrupt();return false;}
        if(samples_&&(now<=last_||now-last_>maxGapMilliseconds))interrupt();
        if(!samples_)start_=now;
        last_=now;
        if(samples_<minSamples)++samples_;
        if(finalSamples_<minFinalSamples)++finalSamples_;
        if(samples_<minSamples||finalSamples_<minFinalSamples||now-start_<stableMilliseconds)return false;
        consumed_=true;return true;
    }
    // Only before the external one-shot claim: a changed boundary means
    // no SDK call occurred, so reacquire a full fresh stable window.
    void restartUnclaimed() noexcept {consumed_=false;interrupt();}
    bool consumed() const noexcept{return consumed_;}
};
}
