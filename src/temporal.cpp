#include "temporal.hpp"
#include <cmath>
#include <algorithm>
#include <limits>
namespace fc4 {
namespace {
using M=sl::float4x4;
float get(const M& a,unsigned i,unsigned j) noexcept { auto r=a[i];switch(j){case 0:return r.x;case 1:return r.y;case 2:return r.z;default:return r.w;} }
void row(M& a,unsigned i,const double* r) noexcept {a[i]={float(r[0]),float(r[1]),float(r[2]),float(r[3])};}
bool ok(double x) noexcept {return std::isfinite(x)&&std::abs(x)<double(std::numeric_limits<float>::max());}
bool multiply(const M&a,const M&b,M&out) noexcept {M tmp{};for(unsigned i=0;i<4;++i){double r[4]{};for(unsigned j=0;j<4;++j){for(unsigned k=0;k<4;++k)r[j]+=double(get(a,i,k))*get(b,k,j);if(!ok(r[j]))return false;}row(tmp,i,r);}out=tmp;return true;}
double radical(uint64_t x,unsigned base) noexcept {double sum=0,f=1.;while(x){f/=base;sum+=f*(x%base);x/=base;}return sum;}
}
bool invertMatrix(const M& a,M& out) noexcept {
    double v[4][8]{};double norm=0;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){v[i][j]=get(a,i,j);if(!ok(v[i][j]))return false;norm=std::max(norm,std::abs(v[i][j]));v[i][j+4]=(i==j);}
    if(norm==0)return false;
    for(unsigned i=0;i<4;++i){unsigned p=i;for(unsigned k=i+1;k<4;++k)if(std::abs(v[k][i])>std::abs(v[p][i]))p=k;
      if(std::abs(v[p][i])<=norm*1e-12)return false;
      for(unsigned j=0;j<8;++j)std::swap(v[i][j],v[p][j]);double d=v[i][i];for(auto& x:v[i])x/=d;
      for(unsigned k=0;k<4;++k)if(k!=i){double f=v[k][i];for(unsigned j=0;j<8;++j)v[k][j]-=f*v[i][j];}}
    M tmp{};for(unsigned i=0;i<4;++i){for(unsigned j=4;j<8;++j)if(!ok(v[i][j]))return false;row(tmp,i,&v[i][4]);}out=tmp;return true;
}
bool cameraMatrices(const CameraTransforms& c,sl::Constants& out) noexcept {
    M clipToView{},viewToWorld{},prevVP{},worldFromClip{},toPrev{},toCurrent{},check{};
    if(!invertMatrix(c.viewToClip,clipToView)||!invertMatrix(c.worldToView,viewToWorld)||!multiply(c.previousWorldToView,c.previousViewToClip,prevVP)||!multiply(clipToView,viewToWorld,worldFromClip)||!multiply(worldFromClip,prevVP,toPrev)||!invertMatrix(toPrev,toCurrent)||!multiply(toPrev,toCurrent,check))return false;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)if(std::abs(get(check,i,j)-float(i==j))>1e-3)return false;
    out.cameraViewToClip=c.viewToClip;out.clipToCameraView=clipToView;out.clipToPrevClip=toPrev;out.prevClipToClip=toCurrent;return true;
}
bool motionScale(MotionUnits units,uint32_t rw,uint32_t rh,uint32_t ow,uint32_t oh,bool previousMinusCurrent,bool yDown,sl::float2& out) noexcept {
    if(!rw||!rh||!ow||!oh)return false;float x=1,y=1;
    switch(units){case MotionUnits::normalized:break;case MotionUnits::render_pixels:x=1.f/rw;y=1.f/rh;break;case MotionUnits::output_pixels:x=1.f/ow;y=1.f/oh;break;case MotionUnits::ndc:x=y=.5f;break;default:return false;}
    // Target contract: current -> previous displacement, normalized screen coordinates with Y down.
    if(!previousMinusCurrent){x=-x;y=-y;}if(!yDown)y=-y;out={x,y};return true;
}
sl::float2 referenceJitter(uint32_t frame,uint32_t phases) noexcept {if(!phases)return {sl::INVALID_FLOAT,sl::INVALID_FLOAT};uint64_t i=uint64_t(frame%phases)+1;return {float(radical(i,2)-.5),float(radical(i,3)-.5)};}
}
