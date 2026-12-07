#pragma once
#include <cmath>
#include <initializer_list>
namespace fc4native {
struct FullCameraField {const char* name;unsigned offset,words;};
inline constexpr FullCameraField fullCameraFields[]{
    {"_InvViewMatrix",416,16},
    {"_ViewMatrix",560,16},
    {"_ViewProjectionMatrix",640,16},
    {"_CameraDirection_FOVDeg",48,4},
    {"_CameraDistances",64,4},
    {"_CameraNearPlaneSize",80,4},
    {"_CameraPositionFractions_ZOffsetWS",96,4},
    {"_CameraPositionFractions_ZOffsetWS_Previous",112,4},
    {"_CameraPosition_DistanceScale",128,4},
    {"_CameraPosition_DistanceScale_Previous",144,4},
    {"_DepthScale",224,4},
    {"_ViewportSize",832,4},
    {"_MotionVectorOffsets",848,2},
};
inline constexpr unsigned fullCameraFieldCount=13,fullCameraWordCount=86,fullCameraMask=(1u<<fullCameraFieldCount)-1;
// Measure the constant clip-space shift using the homogeneous W column.
inline bool nativeCameraPixelShift(const float* words,unsigned base,unsigned w,unsigned h,float& dx,float& dy) noexcept {
    if(!words||!w||!h||(base!=176&&base!=192))return false;
    double norm=0,x=0,y=0;
    for(unsigned i=0;i<3;++i){
        const double q=words[base+12+i];
        norm+=q*q;x+=double(words[base+i])*q;y+=double(words[base+4+i])*q;
    }
    if(!std::isfinite(norm)||std::abs(norm-1.)>1e-4)return false;
    const float px=float(x/norm*w*.5),py=float(-y/norm*h*.5);
    if(!std::isfinite(px)||!std::isfinite(py)||std::abs(px)>.5f||std::abs(py)>.5f)return false;
    dx=px;dy=py;return true;
}
// Compare only measured native jitter, not full camera identity. The
// downstream camera/motion decoder remains the independent full check.
inline bool nativeCameraShiftsAgree(const float* a,const float* b,unsigned w,unsigned h) noexcept {
    for(unsigned base:{176u,192u}){
        float ax{},ay{},bx{},by{};
        if(!nativeCameraPixelShift(a,base,w,h,ax,ay)||!nativeCameraPixelShift(b,base,w,h,bx,by)||
           std::abs(ax-bx)>.001f||std::abs(ay-by)>.001f)return false;
    }
    return true;
}
// FC4 candidate prefilter: only necessary conditions of the existing
// native camera decoder, not camera identity or proof of raster jitter.
// Reject malformed uploads before they can occupy the one-frame witness.
// Inspired by FC5's ValidateCameraJitter; FC4 offsets and limits differ.
inline bool nativeCameraWordsCandidate(const float* words,unsigned w,unsigned h) noexcept {
    if(!words||!w||!h||words[208]!=float(w)||words[209]!=float(h))return false;
    const auto finite=[&](unsigned first,unsigned end) noexcept {
        for(unsigned i=first;i<end;++i)if(!std::isfinite(words[i]))return false;
        return true;
    };
    if(!finite(32,35)||!finite(36,39)||!finite(88,136)||!finite(140,156)||!finite(176,208))return false;
    // Centered RH reverse-Z baseline projection (column-major).
    if(words[120]<=0.f||words[125]<=0.f||words[130]<=0.f||words[131]<=0.f||words[134]!=-1.f)return false;
    for(unsigned base:{176u,192u}){
        float dx{},dy{};
        if(!nativeCameraPixelShift(words,base,w,h,dx,dy))return false;
    }
    return true;
}
}
