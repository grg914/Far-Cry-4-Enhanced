#pragma once
namespace fc4native {
// Count only successful non-test Present calls. One attempt, never retry I/O
// every frame. A deadline also emits useful evidence if nothing matches.
class ReportSchedule {
    unsigned deadline_{},presented_{};
    bool attempted_{};
public:
    bool arm(unsigned deadline) noexcept {
        if(deadline_||!deadline||deadline>36000)return false;
        deadline_=deadline;return true;
    }
    bool tick(unsigned observations,bool capturePending) noexcept {
        if(!deadline_||attempted_)return false;
        ++presented_;
        if(presented_<deadline_&&(observations<32||capturePending))return false;
        attempted_=true;return true;
    }
    bool pending() const noexcept{return deadline_&&!attempted_;}
};
}
