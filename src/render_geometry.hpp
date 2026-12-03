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
// Candidate for verified scene-material samplers only. Start with epsilon=0
// in NVIDIA's DLSS bias recommendation; tune high-frequency materials separately.
// No sampler creation, state mutation, residency change or global driver override.
inline bool sceneMipBiasCandidate(float nativeBias,uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,bool dlaa,float& out) noexcept {
    out=0;
    if(!compatibleModeGeometry(w,h,ow,oh,dlaa)||!std::isfinite(nativeBias))return false;
    const double bias=double(nativeBias)+std::log2(double(w)/ow)-1.0;
    // D3D11 sampler range. Reject rather than silently clamp.
    if(!std::isfinite(bias)||bias<-16.0||bias>15.99)return false;
    out=static_cast<float>(bias);return true;
}
inline bool compatibleCameraGeometry(float aspect,float verticalFov,uint32_t w,uint32_t h) noexcept {
    if(!w||!h||!std::isfinite(aspect)||!std::isfinite(verticalFov)||aspect<=0||
       verticalFov<=0||verticalFov>=3.14159265358979323846f)return false;
    const double expected=double(w)/h;
    return std::abs(double(aspect)-expected)<=expected*0.01;
}
}
