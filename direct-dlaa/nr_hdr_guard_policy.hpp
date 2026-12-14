#pragma once
#include <algorithm>
#include <cmath>
#include <array>
namespace fc4direct {
// Provisional HDR safety envelope, NOT a vendor encoding or temporal filter.
// Protect already bright pixels, preserve signed values and alpha, limit
// each channel relative to its own reference (no false chroma in black).
inline std::array<float,4> guardedNrPixel(std::array<float,4> ref,std::array<float,4> raw) noexcept {
    for(unsigned k=0;k<3;++k)if(!std::isfinite(ref[k])||!std::isfinite(raw[k])||raw[k]==-65504.f)return ref;
    const float peak=std::max({std::abs(ref[0]),std::abs(ref[1]),std::abs(ref[2])});
    const float weight=.25f*std::clamp(2.f-2.f*peak,0.f,1.f);
    for(unsigned k=0;k<3;++k){
        const float limit=.10f*std::abs(ref[k]);
        ref[k]+=weight*std::clamp(raw[k]-ref[k],-limit,limit);
    }
    return ref;
}
inline constexpr char guardedNrShader[]=R"(
Texture2D<float4> Reference : register(t0);
Texture2D<float4> Candidate : register(t1);
RWTexture2D<float4> Result : register(u0);
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID) {
    uint w,h;Result.GetDimensions(w,h);
    if(id.x>=w||id.y>=h)return;
    float4 r=Reference.Load(int3(id.xy,0)), n=Candidate.Load(int3(id.xy,0));
    if(!all(isfinite(r.rgb))||!all(isfinite(n.rgb))||any(n.rgb==-65504.0)) {Result[id.xy]=r;return;}
    float peak=max(abs(r.r),max(abs(r.g),abs(r.b)));
    float weight=0.25*saturate(2.0-2.0*peak);
    float3 limit=0.10*abs(r.rgb);
    Result[id.xy]=float4(r.rgb+weight*clamp(n.rgb-r.rgb,-limit,limit),r.a);
}
)";
}
