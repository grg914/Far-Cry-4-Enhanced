#pragma once
#include <cstdint>
#include <array>
#include <cstddef>
namespace fc4native {
// Bounded first-N intervals for an explicitly armed diagnostic capture.
// Unlike the overlay meter, retain long stalls instead of treating them as resets.
class PresentIntervals {
    std::array<std::int64_t,4096> ticks_{};
    std::int64_t last_{},frequency_{};
    std::size_t count_{};
    std::uint32_t dropped_{},breaks_{};
    static void increment(std::uint32_t& n) noexcept {if(n!=0xffffffffu)++n;}
public:
    void reset() noexcept {last_=frequency_=0;count_=0;dropped_=breaks_=0;}
    void discontinuity() noexcept {if(last_)increment(breaks_);last_=0;}
    void tick(std::int64_t now,std::int64_t frequency) noexcept {
        if(now<=0||frequency<=0||(frequency_&&frequency!=frequency_)){
            discontinuity();return;
        }
        frequency_=frequency;
        if(last_&&now<=last_)discontinuity();
        if(last_){
            if(count_<ticks_.size())ticks_[count_++]=now-last_;
            else increment(dropped_);
        }
        last_=now;
    }
    std::size_t count()const noexcept{return count_;}
    std::uint32_t dropped()const noexcept{return dropped_;}
    std::uint32_t breaks()const noexcept{return breaks_;}
    std::int64_t frequency()const noexcept{return frequency_;}
    std::int64_t at(std::size_t i)const noexcept{return i<count_?ticks_[i]:0;}
};
// Counts successful presents, not simulation frames or GPU execution.
class FpsMeter {
    std::int64_t start_{},last_{},frequency_{};
    unsigned frames_{};
    double fps_{};
public:
    void reset() noexcept {*this={};}
    bool tick(std::int64_t now,std::int64_t frequency) noexcept {
        if(frequency<=0||now<=0){reset();return false;}
        const auto delta=last_&&now>last_?now-last_:0;
        // Avoid overflowing 2*frequency and never mix clock timebases.
        if(!last_||now<=last_||frequency_!=frequency||
           (delta>frequency&&delta-frequency>frequency)){
            reset();start_=last_=now;frequency_=frequency;return false;
        }
        last_=now;++frames_;
        const auto elapsed=now-start_;
        if(elapsed<frequency/2)return false;
        fps_=double(frames_)*double(frequency)/double(elapsed);
        frames_=0;start_=now;return true;
    }
    double fps() const noexcept{return fps_;}
    double ms() const noexcept{return fps_>0?1000./fps_:0.;}
};
}
