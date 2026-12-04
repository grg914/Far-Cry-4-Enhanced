#pragma once
#include <array>
#include <cstdint>
namespace fc4native {
// Local submission-only telemetry. No SDK calls, fabricated simulation,
// sleep, latency report or authority to enable Reflex. Serial owner only.
enum class SubmissionMarker { SubmitStart, SubmitEnd, PresentStart, PresentEnd };
class SubmissionMarkers {
    uint32_t last_{},frame_{};
    unsigned stage_{};
    bool seen_{},active_{},complete_{};
    std::array<uint64_t,4> ticks_{};
public:
    void invalidate() noexcept {active_=complete_=false;stage_=0;ticks_={};}
    bool begin(uint32_t frame,bool verified) noexcept {
        if(active_||!verified||(seen_&&frame<=last_)){invalidate();return false;}
        invalidate();seen_=active_=true;last_=frame_=frame;return true;
    }
    template<class Sink> bool marker(uint32_t frame,SubmissionMarker mark,uint64_t tick,bool verified,Sink&& sink) {
        if(!active_||!verified||frame!=frame_||stage_>=4||
           unsigned(mark)!=stage_||(stage_&&tick<ticks_[stage_-1])){
            invalidate();return false;
        }
        if(!sink(frame,mark,tick)){invalidate();return false;}
        ticks_[stage_++]=tick;
        if(stage_==4){active_=false;complete_=true;}
        return true;
    }
    bool completed(uint32_t frame,std::array<uint64_t,4>& out) const noexcept {
        out={};if(!complete_||frame!=frame_)return false;out=ticks_;return true;
    }
};
}
