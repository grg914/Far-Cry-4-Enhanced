#pragma once
namespace fc4native {
// Count only successful non-test Present calls. One attempt, never retry I/O
// every frame. A deadline also emits useful evidence if nothing matches.
class ReportSchedule {
    unsigned deadline_{},presented_{};
    bool attempted_{},deadlineOnly_{};
public:
    bool arm(unsigned deadline,bool deadlineOnly=false) noexcept {
        if(deadline_||!deadline||deadline>36000)return false;
        deadline_=deadline;deadlineOnly_=deadlineOnly;return true;
    }
    bool tick(unsigned observations,bool capturePending) noexcept {
        if(!deadline_||attempted_)return false;
        ++presented_;
        if(presented_<deadline_&&(deadlineOnly_||observations<32||capturePending))return false;
        attempted_=true;return true;
    }
    bool pending() const noexcept{return deadline_&&!attempted_;}
};
}
