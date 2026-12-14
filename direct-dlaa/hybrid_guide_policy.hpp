#pragma once
#include <cstdint>
namespace fc4direct {
// Same texel-center mapping for depth and motion. No cross-edge linear
// interpolation, no invented motion or depth. Not an SR disocclusion model.
constexpr std::uint32_t guideSource(std::uint32_t x,std::uint32_t src,std::uint32_t dst) noexcept {
    return src&&dst&&x<dst?static_cast<std::uint32_t>(((2ull*x+1)*src)/(2ull*dst)):0;
}
// UV motion does not change on resize; its conversion to pixels does.
constexpr float guideScale(float scale,unsigned src,unsigned dst) noexcept {
    return src?scale*static_cast<float>(dst)/static_cast<float>(src):0.f;
}
constexpr char qualityPreset(wchar_t raw) noexcept {
    return raw==L'k'||raw==L'K'?'K':raw==L'l'||raw==L'L'?'L':raw==L'm'||raw==L'M'?'M':raw==0?'K':0;
}
// Identical shader source for the D3D12 candidate and SDK-free WARP test.
// Texture extent is queried on GPU. 16384 maximum keeps integer math safe.
inline constexpr char postGuideShader[]=R"hlsl(
Texture2D<float> sourceDepth : register(t0);
Texture2D<float2> sourceMotion : register(t1);
RWTexture2D<float> targetDepth : register(u0);
RWTexture2D<float2> targetMotion : register(u1);
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID) {
    uint sw,sh,dw,dh; sourceDepth.GetDimensions(sw,sh); targetDepth.GetDimensions(dw,dh);
    if(id.x>=dw||id.y>=dh)return;
    uint2 p=((2*id.xy+1)*uint2(sw,sh))/(2*uint2(dw,dh));
    targetDepth[id.xy]=sourceDepth.Load(int3(p,0));
    targetMotion[id.xy]=sourceMotion.Load(int3(p,0));
}
)hlsl";
}
