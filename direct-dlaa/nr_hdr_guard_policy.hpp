#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <atomic>
#include <cstdint>
namespace fc4direct {
// Provisional HDR safety envelope, NOT a vendor encoding or temporal filter.
// Protect already bright pixels, preserve signed values and alpha, limit
// each channel relative to its own reference (no false chroma in black).
struct NrGuardParameters {float strength,limit,fadeStart,fadeEnd;};
constexpr std::uint32_t nrGuardPack(int strength,int limit,int highlights) noexcept {
    return strength>=0&&strength<=4&&limit>=0&&limit<=3&&highlights>=0&&highlights<=2?
        std::uint32_t(strength|(limit<<3)|(highlights<<5)):41u;
}
inline std::atomic<std::uint32_t> nrGuardPreference{41u};
inline void setNrGuardPreferences(int strength,int limit,int highlights) noexcept {
    nrGuardPreference.store(nrGuardPack(strength,limit,highlights),std::memory_order_relaxed);
}
inline std::uint32_t nrGuardSnapshot() noexcept {return nrGuardPreference.load(std::memory_order_relaxed);}
constexpr NrGuardParameters nrGuardParameters(std::uint32_t packed=41u) noexcept {
    constexpr float limits[]{.05f,.10f,.20f,.40f};
    constexpr float starts[]{.25f,.5f,.75f},ends[]{.75f,1.f,1.5f};
    const unsigned strength=packed&7u,limit=(packed>>3)&3u,highlight=(packed>>5)&3u;
    if(strength>4||highlight>2||packed>127)return {.25f,.1f,.5f,1.f};
    return {float(strength)*.25f,limits[limit],starts[highlight],ends[highlight]};
}
static_assert(sizeof(NrGuardParameters)==16,"four D3D12 root constants");
inline std::array<float,4> guardedNrPixel(std::array<float,4> ref,std::array<float,4> raw,NrGuardParameters p=nrGuardParameters(),float adjacentPeak=0.f) noexcept {
    for(unsigned k=0;k<3;++k)if(!std::isfinite(ref[k])||!std::isfinite(raw[k])||raw[k]==-65504.f)return ref;
    const float peak=(std::max)({std::abs(ref[0]),std::abs(ref[1]),std::abs(ref[2]),adjacentPeak});
    const float fade=std::clamp((p.fadeEnd-peak)/(p.fadeEnd-p.fadeStart),0.f,1.f);
    const float weight=p.strength*fade*fade*(3.f-2.f*fade);
    for(unsigned k=0;k<3;++k){
        const float limit=p.limit*std::abs(ref[k]);
        ref[k]+=weight*std::clamp(raw[k]-ref[k],-limit,limit);
    }
    return ref;
}
inline constexpr char guardedNrShader[]=R"(
Texture2D<float4> Reference : register(t0);
Texture2D<float4> Candidate : register(t1);
RWTexture2D<float4> Result : register(u0);
cbuffer Guard : register(b0) {float Strength;float Limit;float FadeStart;float FadeEnd;};
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID) {
    uint w,h;Result.GetDimensions(w,h);
    if(id.x>=w||id.y>=h)return;
    float4 r=Reference.Load(int3(id.xy,0)), n=Candidate.Load(int3(id.xy,0));
    if(!all(isfinite(r.rgb))||!all(isfinite(n.rgb))||any(n.rgb==-65504.0)) {Result[id.xy]=r;return;}
    float peak=max(abs(r.r),max(abs(r.g),abs(r.b)));
    // Also protect the dark side of a one-pixel bright edge. Use only
    // current reference samples, never feed the NR output back into itself.
    if(peak>=FadeEnd){Result[id.xy]=r;return;}
    int2 p=int2(id.xy);
    float3 edge=max(abs(Reference.Load(int3(p+int2(1,0),0)).rgb),
                    abs(Reference.Load(int3(p-int2(1,0),0)).rgb));
    edge=max(edge,abs(Reference.Load(int3(p+int2(0,1),0)).rgb));
    edge=max(edge,abs(Reference.Load(int3(p-int2(0,1),0)).rgb));
    peak=max(peak,max(edge.r,max(edge.g,edge.b)));
    float fade=saturate((FadeEnd-peak)/(FadeEnd-FadeStart));
    float weight=Strength*fade*fade*(3.0-2.0*fade);
    float3 limit=Limit*abs(r.rgb);
    Result[id.xy]=float4(r.rgb+weight*clamp(n.rgb-r.rgb,-limit,limit),r.a);
}
)";
}
