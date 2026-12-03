#pragma once
#include <cmath>
#include <cstdint>
namespace fc4 {
// Full-frame reconstruction only. No cropped/letterboxed viewport is claimed.
// A 1% relative tolerance allows small integer rounding/alignment differences.
// This is a project safety policy, not a claim about NVIDIA SDK requirements.
constexpr bool compatibleRenderGeometry(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh) noexcept {
    if(!w||!h||!ow||!oh||w>=ow||h>=oh)return false;
    const auto a=uint64_t(w)*oh,b=uint64_t(h)*ow;
    const auto difference=a>b?a-b:b-a;
    return difference<=b/100;
}
// Native-resolution DLAA is explicit; the original SR predicate stays strict.
constexpr bool compatibleModeGeometry(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,bool dlaa) noexcept {
    return dlaa ? (w&&h&&w==ow&&h==oh) : compatibleRenderGeometry(w,h,ow,oh);
}
inline bool compatibleCameraGeometry(float aspect,float verticalFov,uint32_t w,uint32_t h) noexcept {
    if(!w||!h||!std::isfinite(aspect)||!std::isfinite(verticalFov)||aspect<=0||
       verticalFov<=0||verticalFov>=3.14159265358979323846f)return false;
    const double expected=double(w)/h;
    return std::abs(double(aspect)-expected)<=expected*0.01;
}
}
