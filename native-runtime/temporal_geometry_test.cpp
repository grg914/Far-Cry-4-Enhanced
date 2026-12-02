#include "temporal_geometry.hpp"
using namespace fc4native;
int main(){
    constexpr Image small{{2560,1440},1},large{{3840,2160},1},bad{{2560,1080},1},msaa{{2560,1440},4};
    if(temporalGeometry(small,small,small,small,large)!=Geometry::smallerCandidate)return 1;
    if(temporalGeometry(large,large,large,large,large)!=Geometry::nativeSize)return 2;
    if(temporalGeometry(small,small,small,large,large)!=Geometry::inconsistent)return 3;
    if(temporalGeometry(small,small,small,small,{})!=Geometry::missing)return 4;
    if(temporalGeometry(msaa,small,small,small,large)!=Geometry::multisampled)return 5;
    if(temporalGeometry(bad,bad,bad,bad,large)!=Geometry::other)return 6;
    return 0;
}
