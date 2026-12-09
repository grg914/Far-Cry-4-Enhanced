#include "temporal_geometry.hpp"
// Reproduce the Windows SDK function-like max macro even on Linux.
#include <cstdint>
#include <limits>
#define max(a,b) (((a)>(b))?(a):(b))
#include "callback_timing.hpp"
#undef max
using namespace fc4native;
int main(){
    constexpr Image small{{2560,1440},1},large{{3840,2160},1},bad{{2560,1080},1},msaa{{2560,1440},4};
    if(temporalGeometry(small,small,small,small,large)!=Geometry::smallerCandidate)return 1;
    if(temporalGeometry(large,large,large,large,large)!=Geometry::nativeSize)return 2;
    if(temporalGeometry(small,small,small,large,large)!=Geometry::inconsistent)return 3;
    if(temporalGeometry(small,small,small,small,{})!=Geometry::missing)return 4;
    if(temporalGeometry(msaa,small,small,small,large)!=Geometry::multisampled)return 5;
    if(temporalGeometry(bad,bad,bad,bad,large)!=Geometry::other)return 6;
    CallbackTiming timing;
    for(unsigned i=1;i<=512;++i){
        if(timing.begin()!=(i%128==0))return 7;
        if(i==128)timing.finish(true,12,true);
        if(i==256)timing.finish(true,30,false);
        if(i==384)timing.finish(false,0,true);
        if(i==512)timing.finish(true,2,true);
    }
    if(timing.calls!=512||timing.samples!=3||timing.rejected!=1||timing.invalid!=1||timing.ticks!=44||timing.peak!=30)return 8;
    timing.ticks=std::numeric_limits<std::uint64_t>::max();
    timing.finish(true,1,true);
    if(timing.invalid!=2||timing.samples!=3)return 9;
    return 0;
}
