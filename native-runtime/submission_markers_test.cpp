#include "submission_markers.hpp"
#include <vector>
using namespace fc4native;
#define CHECK(x) do {if(!(x))return __LINE__;} while(0)
int main(){
    SubmissionMarkers s;std::array<uint64_t,4> ticks{};
    std::vector<SubmissionMarker> calls;
    bool accept=true;
    auto sink=[&](uint32_t,SubmissionMarker m,uint64_t){calls.push_back(m);return accept;};
    CHECK(!s.begin(1,false));CHECK(s.begin(2,true));
    CHECK(!s.marker(2,SubmissionMarker::PresentStart,1,true,sink));CHECK(calls.empty());
    CHECK(!s.begin(2,true));CHECK(s.begin(3,true));
    for(unsigned i=0;i<4;++i)CHECK(s.marker(3,static_cast<SubmissionMarker>(i),100+i,true,sink));
    CHECK(s.completed(3,ticks)&&ticks[0]==100&&ticks[3]==103&&calls.size()==4);
    CHECK(!s.completed(4,ticks));CHECK(s.begin(4,true));CHECK(!s.completed(3,ticks));
    CHECK(!s.marker(5,SubmissionMarker::SubmitStart,200,true,sink));
    CHECK(s.begin(5,true));CHECK(s.marker(5,SubmissionMarker::SubmitStart,201,true,sink));
    CHECK(!s.marker(5,SubmissionMarker::SubmitEnd,200,true,sink));
    CHECK(s.begin(6,true));accept=false;
    CHECK(!s.marker(6,SubmissionMarker::SubmitStart,300,true,sink));CHECK(!s.completed(6,ticks));
    accept=true;CHECK(s.begin(7,true));
    CHECK(!s.marker(7,SubmissionMarker::SubmitStart,400,false,sink));CHECK(!s.completed(7,ticks));
    CHECK(s.begin(8,true));s.invalidate();CHECK(!s.completed(8,ticks));
    return 0;
}
