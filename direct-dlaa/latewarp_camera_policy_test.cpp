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
    QualifiedWarpMatrices m{};
    for(unsigned i=0;i<4;++i)m.renderedView[i*5]=m.targetView[i*5]=1.f;
    m.targetView[12]=-7.f;
    m.renderedProjection={1,0,0,0,0,16.f/9,0,0,0,0,.001f,-1,0,0,.1f,0};
    m.targetProjection=m.renderedProjection;
    if(!validWarpMatrices(m,64,36)||validWarpMatrices(m,36,64))return 10;
    for(unsigned i=0;i<16;++i){
        auto bad=m;bad.targetView[i]=std::numeric_limits<float>::infinity();
        if(validWarpMatrices(bad,64,36))return 11;
        bad=m;bad.renderedProjection[i]+=1.f;
        if(validWarpMatrices(bad,64,36))return 12;
    }
    auto invalid=m;
    invalid.renderedView[0]=-1;if(validWarpMatrices(invalid,64,36))return 13;
    invalid=m;invalid.targetView[3]=1;if(validWarpMatrices(invalid,64,36))return 14;
    invalid=m;invalid.targetProjection[8]=invalid.renderedProjection[8]=.001f;
    if(validWarpMatrices(invalid,64,36))return 15;
    auto a=fixture(),b=a;
    if(compareWarpCamera(a,b,64,36)!=WarpCameraResult::same)return 1;
    if(warpMatricesMatchSources(m,a,b,64,36))return 16;
    b[143]=-7;b[107]=7;
    if(!warpMatricesMatchSources(m,a,b,64,36)||warpMatricesMatchSources(m,b,a,64,36))return 17;
    b=a;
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
    NativeLatePoseStamp rendered{1,2,3,4,10,100,9,false,true,false};
    NativeLatePoseStamp late{1,2,3,4,11,101,10,true,true,false};
    if(!nativeLatePoseFresh(rendered,late,10,102))return 7;
    for(unsigned mode=0;mode<11;++mode){
        auto bad=late;
        switch(mode){
        case 0:bad.camera++;break;case 1:bad.world++;break;case 2:bad.owner++;break;
        case 3:bad.projection++;break;case 4:bad.renderFrame++;break;
        case 5:bad.sequence=100;break;case 6:bad.sequence=102;break;
        case 7:bad.inputConsumed=9;break;case 8:bad.independentProducer=false;break;
        case 9:bad.firstPerson=false;break;case 10:bad.transition=true;break;
        }
        if(nativeLatePoseFresh(rendered,bad,10,102))return 8;
    }
    late.renderFrame=10;if(!nativeLatePoseFresh(rendered,late,10,102))return 9;
    std::puts("Latewarp camera candidate policy: exact layout, view change, projection change and refusal passed.");return 0;
}
