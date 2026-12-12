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
    std::uint64_t windowMilliseconds() const noexcept{return samples_?last_-start_:0;}
};

// Owner-only, diagnostic-only cumulative snapshots. Counters overlap: a
// missing/unsafe boundary can also have a burst or busy shader creation.
// At most 32 writes, >=5 seconds apart; no effect on admission.
struct DeferredActivationCensus {
    unsigned seq{},ms{},n{},ok{},unsafe{},miss{},burst{},busy{},dup{},maxCreate{},bestMs{},maxGap{};
private:
    bool started_{},hadWitness_{};
    std::uint64_t first_{},last_{},lastReport_{},lastWitness_{};
    static void increment(unsigned& x) noexcept {if(x<0xffffffffu)++x;}
    static unsigned bounded(std::uint64_t x) noexcept {return x>0xffffffffu?0xffffffffu:static_cast<unsigned>(x);}
    static void maximum(unsigned& x,unsigned y) noexcept {if(y>x)x=y;}
public:
    bool observe(std::uint64_t now,bool safe,bool witness,unsigned creates,bool inFlight,std::uint64_t window) noexcept {
        if(seq>=32)return false;
        if(!started_){started_=true;first_=last_=lastReport_=now;}
        else if(now==last_)increment(dup);
        last_=now;
        increment(n);
        if(!safe)increment(unsafe);
        else if(!witness)increment(miss);
        else if(!inFlight&&creates<=DeferredNativeActivation::maxShaderCreatesPerInterval)increment(ok);
        if(creates>DeferredNativeActivation::maxShaderCreatesPerInterval)increment(burst);
        if(inFlight)increment(busy);
        maximum(maxCreate,creates);maximum(bestMs,bounded(window));
        if(safe&&witness){
            if(hadWitness_&&now>=lastWitness_)maximum(maxGap,bounded(now-lastWitness_));
            lastWitness_=now;hadWitness_=true;
        }
        if(now<lastReport_||now-lastReport_<5000)return false;
        lastReport_=now;ms=bounded(now-first_);++seq;return true;
    }
};
}
