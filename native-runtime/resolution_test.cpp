#include "resolution.hpp"
using namespace fc4native;
int main(){
    if(compare({0,1440},{3840,2160})!=ResolutionEvidence::missing)return 1;
    if(compare({3840,2160},{3840,2160})!=ResolutionEvidence::same)return 2;
    if(compare({2560,1440},{3840,2160})!=ResolutionEvidence::smallerSameAspect)return 3;
    if(compare({1920,1080},{3840,2160})!=ResolutionEvidence::smallerSameAspect)return 4;
    if(compare({1440,1080},{3840,2160})!=ResolutionEvidence::smallerDifferentAspect)return 5;
    if(compare({4096,2160},{3840,2160})!=ResolutionEvidence::other)return 6;
    return 0;
}
