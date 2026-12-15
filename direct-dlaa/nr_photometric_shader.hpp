#pragma once
namespace fc4direct {
// Independent, fixed-white experiment inspired by the public community
// encode/resolve architecture, NOT the OptiScaler tone mapper or vendor ABI.
// A shared shoulder scales positive scene RGB, preserving linear chroma;
// sRGB encodes the bounded proxy. Quantize identically at encode and resolve
// so an identity model answer produces exactly the original FP16 scene.
inline constexpr char nrPhotometricShader[]=R"(
Texture2D<float4> Reference:register(t0);
Texture2D<float4> Candidate:register(t1);
Texture2D<float4> WhiteMeter:register(t2);
RWTexture2D<float4> Result:register(u0);
cbuffer Guard:register(b0){float Strength;float Limit;float FadeStart;float FadeEnd;float FixedWhite;float DetailTransfer;float ColorTransfer;float PreviousWhiteValid;};
static const float3 Luma=float3(.2126,.7152,.0722);
groupshared float2 MeterSum[64];
float peak3(float3 v){return max(v.r,max(v.g,v.b));}
float shoulderScale(float3 v){
    float peak=peak3(v);
    return peak<=0.75 ? 1.0 : (1.0-0.25/(1.0+4.0*(peak-0.75)))/peak;
}
float3 encodeSrgb(float3 v){
    v=saturate(v);
    return float3(v.r<=0.0031308?12.92*v.r:1.055*pow(v.r,1.0/2.4)-0.055,
                  v.g<=0.0031308?12.92*v.g:1.055*pow(v.g,1.0/2.4)-0.055,
                  v.b<=0.0031308?12.92*v.b:1.055*pow(v.b,1.0/2.4)-0.055);
}
float3 decodeSrgb(float3 v){
    return float3(v.r<=0.04045?v.r/12.92:pow((v.r+0.055)/1.055,2.4),
                  v.g<=0.04045?v.g/12.92:pow((v.g+0.055)/1.055,2.4),
                  v.b<=0.04045?v.b/12.92:pow((v.b+0.055)/1.055,2.4));
}
float3 proxy(float3 positive){
    return f16tof32(f32tof16(saturate(encodeSrgb(positive*shoulderScale(positive)))));
}
// Meter a bounded stratified sample of the scene. One group, no CPU
// readback and no dependence on presentation or Reflex. Fixed mode is
// exactly reproducible; auto adapts using only the previous retired meter.
[numthreads(64,1,1)]
void meter(uint lane:SV_GroupIndex){
    uint w,h;Reference.GetDimensions(w,h);
    float2 sum=0;
    if(FixedWhite<=0){
        [loop] for(uint i=lane;i<1024;i+=64){
            uint2 q=uint2(i%32,i/32);
            uint2 at=min(uint2(w-1,h-1),((2*q+1)*uint2(w,h))/64);
            float3 v=Reference.Load(int3(at,0)).rgb;
            if(all(isfinite(v))){
                float l=dot(max(v,0),Luma);
                if(l>=1.0/1024.0)sum+=float2(clamp(log2(l),-10.0,10.0),1);
            }
        }
    }
    MeterSum[lane]=sum;GroupMemoryBarrierWithGroupSync();
    [unroll] for(uint step=32;step>0;step>>=1){
        if(lane<step)MeterSum[lane]+=MeterSum[lane+step];
        GroupMemoryBarrierWithGroupSync();
    }
    if(lane==0){
        float white=FixedWhite>0?FixedWhite:MeterSum[0].y>0?
            clamp(exp2(MeterSum[0].x/MeterSum[0].y)*(0.82/0.18),.25,8.0):1.0;
        if(FixedWhite<=0&&PreviousWhiteValid>0.5){
            float prior=WhiteMeter.Load(int3(0,0,0)).r;
            if(isfinite(prior)&&prior>=.25&&prior<=8.0){
                // Empty/dark metering must not pull exposure to an arbitrary
                // default. Limit both the fractional step and stops/frame.
                if(MeterSum[0].y==0)white=prior;
                else white=clamp(exp2(log2(prior)+clamp((log2(white)-log2(prior))*.125,-.08,.08)),.25,8.0);
            }
        }
        Result[uint2(0,0)]=float4(white,0,0,1);
    }
}
float whitePoint(){
    float w=WhiteMeter.Load(int3(0,0,0)).r;
    return isfinite(w)&&w>=.25&&w<=8.0?w:1.0;
}
[numthreads(8,8,1)]
void encode(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);if(id.x>=w||id.y>=h)return;
    float3 v=Reference.Load(int3(id.xy,0)).rgb;
    if(!all(isfinite(v)))v=0;
    Result[id.xy]=float4(proxy(max(v,0.0)/whitePoint()),1.0);
}
[numthreads(8,8,1)]
void clampPass(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);if(id.x>=w||id.y>=h)return;
    float3 r=Reference.Load(int3(id.xy,0)).rgb,n=Candidate.Load(int3(id.xy,0)).rgb;
    Result[id.xy]=float4(all(isfinite(n))&&all(n>=0)&&all(n<=1)?n:r,1.0);
}
[numthreads(8,8,1)]
void resolve(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);if(id.x>=w||id.y>=h)return;
    float4 r=Reference.Load(int3(id.xy,0));
    float3 n=Candidate.Load(int3(id.xy,0)).rgb;
    // Preserve negative HDR samples, invalid output, original alpha,
    // and exact identity; no replacement of scene exposure/white point.
    // Pass 282: negative strength = comparison, original on the right half.
    if(Strength==0||(Strength<0&&id.x>=w/2)||(DetailTransfer==0&&ColorTransfer==0)||!all(isfinite(r.rgb))||any(r.rgb<0)||
       !all(isfinite(n))||any(n<0)||any(n>1)){
        Result[id.xy]=r;return;
    }
    float white=whitePoint();float3 normalized=r.rgb/white;
    float3 p=proxy(normalized);
    if(all(n==p)){Result[id.xy]=r;return;}
    float3 pl=decodeSrgb(p),nl=decodeSrgb(n);
    float peak=max(peak3(pl),peak3(nl));
    float fade=saturate((FadeEnd-peak)/(FadeEnd-FadeStart));
    float weight=abs(Strength)*fade*fade*(3.0-2.0*fade);
    float3 delta=(nl-pl)*(white/shoulderScale(normalized));
    // Independent luminance and chroma components. A zero chroma
    // contribution preserves original RGB ratios. Default 1/1 is the
    // exact original vector (avoid cancellation for legacy identity).
    if(DetailTransfer!=1.0||ColorTransfer!=1.0){
        float l=dot(r.rgb,Luma);
        float3 lumDelta=r.rgb*(dot(delta,Luma)/max(l,1.0/512.0));
        delta=DetailTransfer*lumDelta+ColorTransfer*(delta-lumDelta);
    }
    // Bound a single RGB edit vector relative to scene brightness, not
    // independently to tiny/zero channels. Preserve nonnegative colour.
    float bound=Limit*max(peak3(r.rgb),1.0/512.0);
    float gain=min(1.0,bound/max(peak3(abs(delta)),1e-8));
    [unroll] for(uint k=0;k<3;++k)
        if(delta[k]<0)gain=min(gain,r[k]/(-delta[k]));
    Result[id.xy]=float4(max(r.rgb+weight*gain*delta,0.0),r.a);
}
)";
}
