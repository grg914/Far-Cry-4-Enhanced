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
RWTexture2D<float4> Result:register(u0);
cbuffer Guard:register(b0){float Strength;float Limit;float FadeStart;float FadeEnd;};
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
[numthreads(8,8,1)]
void encode(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);if(id.x>=w||id.y>=h)return;
    float3 v=Reference.Load(int3(id.xy,0)).rgb;
    if(!all(isfinite(v)))v=0;
    Result[id.xy]=float4(proxy(max(v,0.0)),1.0);
}
[numthreads(8,8,1)]
void resolve(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);if(id.x>=w||id.y>=h)return;
    float4 r=Reference.Load(int3(id.xy,0));
    float3 n=Candidate.Load(int3(id.xy,0)).rgb;
    // Preserve negative HDR samples, invalid output, original alpha,
    // and exact identity; no replacement of scene exposure/white point.
    if(Strength==0||!all(isfinite(r.rgb))||any(r.rgb<0)||
       !all(isfinite(n))||any(n<0)||any(n>1)){
        Result[id.xy]=r;return;
    }
    float3 p=proxy(r.rgb);
    if(all(n==p)){Result[id.xy]=r;return;}
    float3 pl=decodeSrgb(p),nl=decodeSrgb(n);
    float peak=max(peak3(pl),peak3(nl));
    float fade=saturate((FadeEnd-peak)/(FadeEnd-FadeStart));
    float weight=Strength*fade*fade*(3.0-2.0*fade);
    float3 delta=(nl-pl)/shoulderScale(r.rgb);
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
