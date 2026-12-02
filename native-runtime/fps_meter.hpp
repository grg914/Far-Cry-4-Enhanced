#pragma once
#include <cstdint>
namespace fc4native {
// Counts successful presents, not simulation frames or GPU execution.
class FpsMeter {
    std::int64_t start_{},last_{};
    unsigned frames_{};
    double fps_{};
public:
    void reset() noexcept {*this={};}
    bool tick(std::int64_t now,std::int64_t frequency) noexcept {
        if(frequency<=0||now<=0){reset();return false;}
        if(!last_||now<=last_||now-last_>frequency*2){reset();start_=last_=now;return false;}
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
