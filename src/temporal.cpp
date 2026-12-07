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
// Keep all intermediate camera matrices in double precision. Inverting
// a rotated, translated view into FP32 before multiplying can introduce
// false motion even when the current and previous views are identical.
struct WideMatrix {double v[4][4]{};};
bool widen(const M& a,WideMatrix& out) noexcept {
    WideMatrix tmp{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        tmp.v[i][j]=get(a,i,j);if(!ok(tmp.v[i][j]))return false;
    }
    out=tmp;return true;
}
bool narrow(const WideMatrix& a,M& out) noexcept {
    M tmp{};
    for(unsigned i=0;i<4;++i){
        for(unsigned j=0;j<4;++j)if(!ok(a.v[i][j]))return false;
        row(tmp,i,a.v[i]);
    }
    out=tmp;return true;
}
bool multiplyWide(const WideMatrix& a,const WideMatrix& b,WideMatrix& out) noexcept {
    WideMatrix tmp{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        for(unsigned k=0;k<4;++k)tmp.v[i][j]+=a.v[i][k]*b.v[k][j];
        if(!ok(tmp.v[i][j]))return false;
    }
    out=tmp;return true;
}
bool invertWide(const WideMatrix& a,WideMatrix& out) noexcept {
    double v[4][8]{};double norm=0;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        v[i][j]=a.v[i][j];if(!ok(v[i][j]))return false;
        norm=std::max(norm,std::abs(v[i][j]));v[i][j+4]=(i==j);
    }
    if(norm==0)return false;
    for(unsigned i=0;i<4;++i){
        unsigned p=i;for(unsigned k=i+1;k<4;++k)if(std::abs(v[k][i])>std::abs(v[p][i]))p=k;
        if(std::abs(v[p][i])<=norm*1e-12)return false;
        for(unsigned j=0;j<8;++j)std::swap(v[i][j],v[p][j]);
        const double d=v[i][i];for(auto& x:v[i])x/=d;
        for(unsigned k=0;k<4;++k)if(k!=i){
            const double f=v[k][i];for(unsigned j=0;j<8;++j)v[k][j]-=f*v[i][j];
        }
    }
    WideMatrix tmp{};
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        tmp.v[i][j]=v[i][j+4];if(!ok(tmp.v[i][j]))return false;
    }
    out=tmp;return true;
}
double radical(uint64_t x,unsigned base) noexcept {double sum=0,f=1.;while(x){f/=base;sum+=f*(x%base);x/=base;}return sum;}
}
bool invertMatrix(const M& a,M& out) noexcept {
    WideMatrix input{},inverse{};
    return widen(a,input)&&invertWide(input,inverse)&&narrow(inverse,out);
}
bool cameraMatrices(const CameraTransforms& c,sl::Constants& out) noexcept {
    WideMatrix p{},v{},priorP{},priorV{},clipToView{},viewToWorld{},relativeView{},previousViewFromClip{},toPrev{},toCurrent{};
    if(!widen(c.viewToClip,p)||!widen(c.worldToView,v)||!widen(c.previousViewToClip,priorP)||
       !widen(c.previousWorldToView,priorV)||!invertWide(p,clipToView)||!invertWide(v,viewToWorld)||
       !multiplyWide(viewToWorld,priorV,relativeView)||!multiplyWide(clipToView,relativeView,previousViewFromClip)||
       !multiplyWide(previousViewFromClip,priorP,toPrev))return false;
    M inverseProjection{},previous{},current{};
    // Preserve the original inverse and residual checks on the actual FP32
    // matrices delivered to the SDK, not just on the wide intermediates.
    if(!narrow(clipToView,inverseProjection)||!narrow(toPrev,previous)||
       !widen(previous,toPrev)||!invertWide(toPrev,toCurrent)||!narrow(toCurrent,current)||
       !widen(current,toCurrent))return false;
    WideMatrix check{};
    if(!multiplyWide(toPrev,toCurrent,check))return false;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)
        if(std::abs(check.v[i][j]-double(i==j))>1e-3)return false;
    out.cameraViewToClip=c.viewToClip;out.clipToCameraView=inverseProjection;
    out.clipToPrevClip=previous;out.prevClipToClip=current;return true;
}
bool motionScale(MotionUnits units,uint32_t rw,uint32_t rh,uint32_t ow,uint32_t oh,bool previousMinusCurrent,bool yDown,sl::float2& out) noexcept {
    if(!rw||!rh||!ow||!oh)return false;float x=1,y=1;
    switch(units){case MotionUnits::normalized:break;case MotionUnits::render_pixels:x=1.f/rw;y=1.f/rh;break;case MotionUnits::output_pixels:x=1.f/ow;y=1.f/oh;break;case MotionUnits::ndc:x=y=.5f;break;default:return false;}
    // Target contract: current -> previous displacement, normalized screen coordinates with Y down.
    if(!previousMinusCurrent){x=-x;y=-y;}if(!yDown)y=-y;out={x,y};return true;
}
namespace {
bool centeredPerspective(const M& m) noexcept {
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j)if(!ok(get(m,i,j)))return false;
    if(m[0].x<=0||m[1].y<=0||std::abs(m[2].w)!=1||m[3].z==0)return false;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        if((i==0&&j==0)||(i==1&&j==1)||(i==2&&(j==2||j==3))||(i==3&&j==2))continue;
        if(get(m,i,j)!=0)return false;
    }
    return true;
}
bool boundedJitter(sl::float2 j) noexcept {
    return std::isfinite(j.x)&&std::isfinite(j.y)&&std::abs(j.x)<=.5f&&std::abs(j.y)<=.5f;
}
}
bool applyCombinedProjectionJitter(const M& base,uint32_t w,uint32_t h,sl::float2 j,M& out) noexcept {
    if(!w||!h||w>16384||h>16384||!boundedJitter(j))return false;
    for(unsigned i=0;i<4;++i)for(unsigned k=0;k<4;++k)
        if(!ok(get(base,i,k)))return false;
    // Perspective W must vary with position. Reject constant-W matrices.
    if(base[0].w==0&&base[1].w==0&&base[2].w==0)return false;
    // Right multiply by a homogeneous clip-space translation:
    // X' = X + W * dx, Y' = Y + W * dy, Z' = Z, W' = W.
    // This applies the exact same pixel shift after perspective division,
    // without decomposing the view rotation or touching depth coefficients.
    const double dx=2.*j.x/w,dy=-2.*j.y/h;
    M proposed=base;
    for(unsigned i=0;i<4;++i){
        const double x=double(base[i].x)+double(base[i].w)*dx;
        const double y=double(base[i].y)+double(base[i].w)*dy;
        if(!ok(x)||!ok(y))return false;
        proposed[i].x=float(x);proposed[i].y=float(y);
    }
    out=proposed;return true;
}
bool applyProjectionJitter(const M& base,uint32_t w,uint32_t h,sl::float2 j,M& out) noexcept {
    if(!centeredPerspective(base))return false;
    return applyCombinedProjectionJitter(base,w,h,j,out);
}
bool measureCombinedProjectionJitter(const M& base,const M& raster,uint32_t w,uint32_t h,sl::float2& out) noexcept {
    if(!w||!h||w>16384||h>16384||
       (base[0].w==0&&base[1].w==0&&base[2].w==0))return false;
    double norm=0,dx=0,dy=0,maxW=0;
    for(unsigned i=0;i<4;++i){
        const auto a=base[i],b=raster[i];
        for(unsigned j=0;j<4;++j)if(!ok(get(base,i,j))||!ok(get(raster,i,j)))return false;
        if(a.z!=b.z||a.w!=b.w)return false;
        if(a.w==0&&(a.x!=b.x||a.y!=b.y))return false;
        const double q=a.w;
        norm+=q*q;maxW=std::max(maxW,std::abs(q));
        dx+=q*(double(b.x)-a.x);dy+=q*(double(b.y)-a.y);
    }
    if(!std::isfinite(norm)||norm<=0||maxW<=0)return false;
    dx/=norm;dy/=norm;
    const double px=dx*w*.5,py=-dy*h*.5;
    if(!std::isfinite(px)||!std::isfinite(py)||std::abs(px)>.5000001||std::abs(py)>.5000001)return false;
    // Check every row, not just the least-squares average. This rejects
    // nonuniform projection changes masquerading as a small displacement.
    for(unsigned i=0;i<4;++i){
        const auto a=base[i],b=raster[i];
        if(std::abs(double(b.x)-a.x-dx*a.w)*w*.5>maxW*.001||
           std::abs(double(b.y)-a.y-dy*a.w)*h*.5>maxW*.001)return false;
    }
    out={float(std::clamp(px,-.5,.5)),float(std::clamp(py,-.5,.5))};return true;
}
bool measureProjectionJitter(const M& base,const M& raster,uint32_t w,uint32_t h,sl::float2& out) noexcept {
    if(!w||!h||w>16384||h>16384||!centeredPerspective(base))return false;
    // Require exact agreement in all non-jitter entries. A FOV, depth or
    // off-axis change cannot be silently interpreted as jitter.
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<4;++j){
        if(i==2&&j<2)continue;
        if(get(base,i,j)!=get(raster,i,j))return false;
    }
    sl::float2 measured{float(double(base[2].w)*raster[2].x*w*.5),float(-double(base[2].w)*raster[2].y*h*.5)};
    // Permit rounding at the +/- half pixel bound only, not an extra offset.
    if(!std::isfinite(measured.x)||!std::isfinite(measured.y)||std::abs(measured.x)>.5000001f||std::abs(measured.y)>.5000001f)return false;
    measured.x=std::clamp(measured.x,-.5f,.5f);measured.y=std::clamp(measured.y,-.5f,.5f);
    out=measured;return true;
}
sl::float2 referenceJitter(uint32_t frame,uint32_t phases) noexcept {if(!phases)return {sl::INVALID_FLOAT,sl::INVALID_FLOAT};uint64_t i=uint64_t(frame%phases)+1;return {float(radical(i,2)-.5),float(radical(i,3)-.5)};}
bool nativeDlaaJitter(uint64_t interval,uint32_t w,uint32_t h,sl::float2& out) noexcept {
    if(!interval||!w||!h||w>16384||h>16384)return false;
    out=referenceJitter(static_cast<uint32_t>((interval-1)%8),8);
    return true;
}
}
