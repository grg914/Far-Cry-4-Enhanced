#include "render_geometry.hpp"
#include <limits>
using namespace fc4;
int main(){
    if(!compatibleRenderGeometry(2560,1440,3840,2160))return 1;
    if(!compatibleRenderGeometry(1707,960,2560,1440))return 2;
    if(compatibleRenderGeometry(1440,1080,3840,2160))return 3;
    if(compatibleRenderGeometry(3840,2160,3840,2160))return 4;
    if(compatibleRenderGeometry(0,1440,3840,2160))return 5;
    if(!compatibleCameraGeometry(16.f/9,1.4f,3840,2160))return 6;
    if(compatibleCameraGeometry(4.f/3,1.4f,3840,2160))return 7;
    if(compatibleCameraGeometry(16.f/9,100.f,3840,2160))return 8;
    if(compatibleCameraGeometry(std::numeric_limits<float>::infinity(),1.f,3840,2160))return 9;
    if(compatibleCameraGeometry(16.f/9,1.f,0,2160))return 10;
    if(!compatibleModeGeometry(3840,2160,3840,2160,true))return 11;
    if(compatibleModeGeometry(2560,1440,3840,2160,true)||compatibleModeGeometry(3840,2160,3840,2160,false)||compatibleModeGeometry(0,0,0,0,true))return 12;
    float bias=0;
    if(!sceneMipBiasCandidate(0,2560,1440,3840,2160,false,bias)||std::abs(bias+1.5849625f)>0.00001f)return 13;
    if(!sceneMipBiasCandidate(0.25f,1920,1080,3840,2160,false,bias)||bias!=-1.75f)return 14;
    if(!sceneMipBiasCandidate(0,3840,2160,3840,2160,true,bias)||bias!=-1.f)return 15;
    if(sceneMipBiasCandidate(0,0,1440,3840,2160,false,bias)||bias!=0)return 16;
    if(sceneMipBiasCandidate(std::numeric_limits<float>::infinity(),2560,1440,3840,2160,false,bias))return 17;
    if(sceneMipBiasCandidate(-16.f,2560,1440,3840,2160,false,bias))return 18;
    if(sceneMipBiasCandidate(0,2560,1440,3840,2160,true,bias))return 19;
    return 0;
}
