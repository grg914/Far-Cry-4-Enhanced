#include "latewarp_camera_policy.hpp"
#include <cstdio>
#include <limits>
using namespace fc4direct;
WarpCameraWords fixture() {
    WarpCameraWords w{};
    for(unsigned i=0;i<4;++i){w[104+i*5]=1;w[140+i*5]=1;}
    // Centered RH reverse-Z projection, aspect 16:9. Both rotation
    // projections are identity view times the projection.
    w[120]=1;w[125]=16.f/9;w[130]=.001f;w[131]=.1f;w[134]=-1;
    for(unsigned i=0;i<16;++i)w[176+i]=w[192+i]=w[120+i];
    w[208]=64;w[209]=36;return w;
}
int main(){
    auto a=fixture(),b=a;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::same)return 1;
    // Column-major inverse pair, independently translated.
    b[143]=2;b[107]=-2;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::viewChanged)return 2;
    b=a;b[140]=2;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::invalid)return 3;
    b=a;b[208]=63;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::invalid)return 4;
    b=a;b[176]=std::numeric_limits<float>::quiet_NaN();
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::invalid)return 5;
    b=a;b[176]=b[120]=2;b[181]=b[125]=2*16.f/9;b[192]=2;b[197]=2*16.f/9;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::otherChanged)return 6;
    std::puts("Latewarp camera candidate policy: exact layout, view change, projection change and refusal passed.");return 0;
}
