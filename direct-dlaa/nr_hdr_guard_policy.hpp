#pragma once
#include <algorithm>
#include <cmath>
#include <array>
#include <atomic>
#include <cstdint>
namespace fc4direct {
// Provisional HDR safety envelope, NOT a vendor encoding or temporal filter.
// Protect already bright pixels, preserve signed values and alpha, limit
// a common RGB correction vector by the strictest relative channel bound.
// Protect unexpected candidate highlights too. This is not HDR ABI proof.
struct NrGuardParameters {float strength,limit,fadeStart,fadeEnd;};
constexpr std::uint32_t nrGuardPack(int strength,int limit,int highlights) noexcept {
    return strength>=0&&strength<=5&&limit>=0&&limit<=6&&highlights>=0&&highlights<=3?
        std::uint32_t(strength|((limit&3)<<3)|(highlights<<5)|((limit&4)<<5)):41u; // bit 7 extends legacy limit without remapping
}
inline std::atomic<std::uint32_t> nrGuardPreference{41u};
inline void setNrGuardPreferences(int strength,int limit,int highlights) noexcept {
    nrGuardPreference.store(nrGuardPack(strength,limit,highlights),std::memory_order_relaxed);
}
inline std::uint32_t nrGuardSnapshot() noexcept {return nrGuardPreference.load(std::memory_order_relaxed);}
constexpr NrGuardParameters nrGuardParameters(std::uint32_t packed=41u) noexcept {
    constexpr float limits[]{.05f,.10f,.20f,.40f,.60f,.80f,1.f};
    // Pass 281: highlight 3 = no protection (FP16 max), for display-referred input.
    constexpr float starts[]{.25f,.5f,.75f,60000.f},ends[]{.75f,1.f,1.5f,65504.f};
    const unsigned strength=packed&7u,limit=((packed>>3)&3u)|((packed>>5)&4u),highlight=(packed>>5)&3u;
    if(strength>5||highlight>3||limit>6||packed>255)return {.25f,.1f,.5f,1.f};
    // Pass 282: strength 5 = 100 % on the left half only (A/B comparison): negative.
    return {strength==5?-1.f:float(strength)*.25f,limits[limit],starts[highlight],ends[highlight]};
}
static_assert(sizeof(NrGuardParameters)==16,"four D3D12 root constants");
inline std::array<float,4> guardedNrPixel(std::array<float,4> ref,std::array<float,4> raw,NrGuardParameters p=nrGuardParameters(),float adjacentPeak=0.f) noexcept {
    for(unsigned k=0;k<3;++k)if(!std::isfinite(ref[k])||!std::isfinite(raw[k])||raw[k]==-65504.f)return ref;
    const float peak=(std::max)({std::abs(ref[0]),std::abs(ref[1]),std::abs(ref[2]),
        std::abs(raw[0]),std::abs(raw[1]),std::abs(raw[2]),adjacentPeak});
    if(peak>=p.fadeEnd||p.strength==0.f)return ref; // split (negative) is a GPU-only view
    if(p.strength<0.f)p.strength=-p.strength;
    const float fade=std::clamp((p.fadeEnd-peak)/(p.fadeEnd-p.fadeStart),0.f,1.f);
    const float weight=p.strength*fade*fade*(3.f-2.f*fade);
    std::array<float,3> delta{};float gain=1.f;
    for(unsigned k=0;k<3;++k){
        delta[k]=raw[k]-ref[k];
        const float limit=p.limit*std::abs(ref[k]);
        const float magnitude=std::abs(delta[k]);
        if(magnitude>limit)gain=(std::min)(gain,limit/magnitude);
    }
    for(unsigned k=0;k<3;++k)ref[k]+=weight*gain*delta[k];
    return ref;
}
inline constexpr char guardedNrShader[]=R"(
Texture2D<float4> Reference : register(t0);
Texture2D<float4> Candidate : register(t1);
RWTexture2D<float4> Result : register(u0);
cbuffer Guard : register(b0) {float Strength;float Limit;float FadeStart;float FadeEnd;};
// Each 8x8 group reads its 64 centres and a one-pixel border once.
// All lanes participate in the barrier, including partial edge groups.
groupshared float Peaks[100];
float peakOf(float3 v) {
    return all(isfinite(v)) ? max(abs(v.r),max(abs(v.g),abs(v.b))) : FadeEnd;
}
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID,uint3 local:SV_GroupThreadID,uint lane:SV_GroupIndex) {
    uint w,h;Result.GetDimensions(w,h);
    float4 r=Reference.Load(int3(id.xy,0));
    uint center=11+local.y*10+local.x;
    Peaks[center]=peakOf(r.rgb);
    if(lane<36){
        // Top and bottom include corners. Left and right exclude them.
        uint x=lane<20 ? lane%10 : ((lane-20)%2)*9;
        uint y=lane<20 ? (lane/10)*9 : 1+(lane-20)/2;
        int2 q=int2(id.xy-local.xy)+int2(x,y)-1;
        Peaks[y*10+x]=peakOf(Reference.Load(int3(q,0)).rgb);
    }
    GroupMemoryBarrierWithGroupSync();
    if(id.x>=w||id.y>=h)return;
    float peak=Peaks[center];
    [unroll] for(uint j=0;j<3;++j){
        uint base=center-11+j*10;
        peak=max(peak,max(Peaks[base],max(Peaks[base+1],Peaks[base+2])));
    }
    if(peak>=FadeEnd||Strength==0||(Strength<0&&id.x>=w/2)){Result[id.xy]=r;return;}
    float4 n=Candidate.Load(int3(id.xy,0));
    if(!all(isfinite(n.rgb))||any(n.rgb==-65504.0)){Result[id.xy]=r;return;}
    peak=max(peak,peakOf(n.rgb));
    if(peak>=FadeEnd){Result[id.xy]=r;return;}
    float fade=saturate((FadeEnd-peak)/(FadeEnd-FadeStart));
    float weight=abs(Strength)*fade*fade*(3.0-2.0*fade);
    float3 limit=Limit*abs(r.rgb),delta=n.rgb-r.rgb;
    float3 magnitude=abs(delta);
    float gain=1.0;
    [unroll] for(uint k=0;k<3;++k)
        if(magnitude[k]>limit[k])gain=min(gain,limit[k]/magnitude[k]);
    Result[id.xy]=float4(r.rgb+weight*gain*delta,r.a);
}
)";
}
