#include "hdr.hpp"
#include <algorithm>
#include <cmath>
namespace fc4::hdr {
bool valid(Settings s) noexcept {return std::isfinite(s.peak)&&std::isfinite(s.paperWhite)&&std::isfinite(s.uiWhite)&&s.peak>=400&&s.peak<=2000&&s.paperWhite>=100&&s.paperWhite<=300&&s.uiWhite>=80&&s.uiWhite<=300;}
namespace {float safe(float v){return std::isfinite(v)?std::max(0.f,v):0.f;} float unit(float v){return std::min(1.f,safe(v));}}
Rgb sceneToScRgb(Rgb c,Settings s) noexcept {
    if(!valid(s))return {};
    c={safe(c.r),safe(c.g),safe(c.b)};
    const float m=std::max({c.r,c.g,c.b});if(m==0)return {};
    const float head=s.peak/s.paperWhite-1.f;
    // Smooth shoulder starting at reference white; preserve channel ratios.
    float mapped=m<=1.f?m:1.f+head*(1.f-1.f/(1.f+(m-1.f)/head));
    const float nits=mapped*s.paperWhite/80.f;
    return {c.r/m*nits,c.g/m*nits,c.b/m*nits};
}
Rgb compositeUi(Rgb c,Rgb u,float a,Settings s) noexcept {
    if(!valid(s))return {}; a=unit(a);const float w=s.uiWhite/80.f;
    return {safe(c.r)*(1-a)+unit(u.r)*w*a,safe(c.g)*(1-a)+unit(u.g)*w*a,safe(c.b)*(1-a)+unit(u.b)*w*a};
}
bool canActivate(Settings s,Evidence e) noexcept {return valid(s)&&e.preTonemap&&e.linearRec709&&e.referenceWhiteCalibrated&&e.uiSeparate&&e.swapchainReady&&e.displayHdr&&e.shaderBound;}
}
