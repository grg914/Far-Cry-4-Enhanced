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
// Discovery tolerance only: one pixel of integer rounding per axis
// around the nominal 2/3 Quality scale. This is NOT an SDK optimal
// setting; the live session must still match the actual SDK extent exactly.
constexpr bool qualityRenderGeometry(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh) noexcept {
    if(w<64||h<64||ow>16384||oh>16384||!compatibleRenderGeometry(w,h,ow,oh))return false;
    const auto x=uint64_t(w)*3,y=uint64_t(h)*3,ox=uint64_t(ow)*2,oy=uint64_t(oh)*2;
    return (x>ox?x-ox:ox-x)<=3&&(y>oy?y-oy:oy-y)<=3;
}
// Native-resolution DLAA is explicit; the original SR predicate stays strict.
constexpr bool compatibleModeGeometry(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,bool dlaa) noexcept {
    return dlaa ? (w&&h&&w==ow&&h==oh) : compatibleRenderGeometry(w,h,ow,oh);
}
// Fixed optimal extent and sane reported SDK min/max bounds. No dynamic
// resolution, crop, upscale of a mismatched native allocation or band fix.
constexpr bool compatibleOptimalGeometry(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,
    uint32_t minw,uint32_t minh,uint32_t maxw,uint32_t maxh,bool dlaa) noexcept {
    return ow<=16384&&oh<=16384&&compatibleModeGeometry(w,h,ow,oh,dlaa)&&
        minw&&minh&&minw<=w&&minh<=h&&maxw>=w&&maxh>=h&&maxw<=16384&&maxh<=16384;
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
// Selective policy for independently identified material texture samplers.
// A shader's name, anisotropy or mip count alone is not semantic proof.
// On failure the caller keeps its original sampler unchanged.
enum class TextureSamplingDomain { unknown, sceneMaterial, alphaCoverage, postProcess, shadow, userInterface };
inline bool materialMipBiasCandidate(float nativeBias,uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,bool dlaa,
    TextureSamplingDomain domain,bool semanticSlotVerified,bool anisotropic,uint32_t mipLevels,bool reconstructionArmed,float& out) noexcept {
    out=nativeBias;
    if(domain!=TextureSamplingDomain::sceneMaterial||!semanticSlotVerified||!anisotropic||mipLevels<2||!reconstructionArmed)return false;
    float adjusted=0;
    if(!sceneMipBiasCandidate(nativeBias,w,h,ow,oh,dlaa,adjusted))return false;
    out=adjusted;return true;
}
// Exact unpadded texel bytes of createRenderTargets' four allocations:
// RGBA16F scene (8), R32 depth (4), RG16F motion (4), RGBA16F output (8).
// Excludes driver padding, SDK working sets, snapshots and native resources.
inline bool renderTargetPayloadBytes(uint32_t w,uint32_t h,uint32_t ow,uint32_t oh,bool dlaa,uint64_t& out) noexcept {
    out=0;
    if(ow>16384||oh>16384||!compatibleModeGeometry(w,h,ow,oh,dlaa))return false;
    out=uint64_t(w)*h*16+uint64_t(ow)*oh*8;return true;
}
enum class BudgetPressure { unknown, within_budget, insufficient_headroom, at_or_over_budget };
// Advisory snapshot only. "within" is not proof an allocation will succeed.
constexpr BudgetPressure assessMemoryBudget(uint64_t budget,uint64_t usage,uint64_t additional,uint64_t reserve) noexcept {
    if(!budget)return BudgetPressure::unknown;
    if(usage>=budget)return BudgetPressure::at_or_over_budget;
    const auto headroom=budget-usage;
    if(additional>headroom||reserve>headroom-additional)return BudgetPressure::insufficient_headroom;
    return BudgetPressure::within_budget;
}
inline bool compatibleCameraGeometry(float aspect,float verticalFov,uint32_t w,uint32_t h) noexcept {
    if(!w||!h||!std::isfinite(aspect)||!std::isfinite(verticalFov)||aspect<=0||
       verticalFov<=0||verticalFov>=3.14159265358979323846f)return false;
    const double expected=double(w)/h;
    return std::abs(double(aspect)-expected)<=expected*0.01;
}
}
