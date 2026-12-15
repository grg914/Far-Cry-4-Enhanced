#pragma once
namespace fc4direct {
// Reduced Post-SR model: filter the model base, never replace the full
// resolution SR picture. Only expand the paired HDR edit, keeping alpha
// and original SR detail. No vendor spatial/deferred ABI assumed.
inline constexpr char nrReducedShader[]=R"(
Texture2D<float4> Full:register(t0);
Texture2D<float4> SmallBase:register(t1);
Texture2D<float4> SmallAnswer:register(t2);
RWTexture2D<float4> Result:register(u0);
cbuffer Guard:register(b0){float Strength;float Limit;float FadeStart;float FadeEnd;float RasterX;float RasterY;float Reserved0;float Reserved1;};
float peak3(float3 v){return max(v.r,max(v.g,v.b));}
[numthreads(8,8,1)]
void downsample(uint3 id:SV_DispatchThreadID){
    uint sw,sh,w,h;Full.GetDimensions(sw,sh);Result.GetDimensions(w,h);
    if(id.x>=w||id.y>=h)return;
    float2 lo=float2(id.xy)*float2(sw,sh)/float2(w,h);
    float2 hi=float2(id.xy+1)*float2(sw,sh)/float2(w,h);
    int2 start=int2(floor(lo));
    float4 sum=0;float area=0;
    [unroll] for(int y=0;y<3;++y) [unroll] for(int x=0;x<3;++x){
        int2 p=start+int2(x,y);
        float2 overlap=max(0.0,min(hi,float2(p+1))-max(lo,float2(p)));
        float weight=overlap.x*overlap.y;
        if(weight>0&&p.x<int(sw)&&p.y<int(sh)){
            sum+=weight*Full.Load(int3(p,0));area+=weight;
        }
    }
    Result[id.xy]=sum/max(area,1e-6);
}
void resolveResidual(uint3 id,float2 raster){
    uint w,h,sw,sh;Result.GetDimensions(w,h);SmallBase.GetDimensions(sw,sh);
    if(id.x>=w||id.y>=h)return;
    float4 r=Full.Load(int3(id.xy,0));
    if(Strength==0||!all(isfinite(r.rgb))||any(r.rgb<0)){Result[id.xy]=r;return;}
    float2 p=(float2(id.xy)+.5)*float2(sw,sh)/float2(w,h)-.5+raster;
    int2 base=int2(floor(p));float2 f=frac(p);
    float3 delta=0;float peak=peak3(r.rgb);
    [unroll] for(int y=0;y<2;++y) [unroll] for(int x=0;x<2;++x){
        int2 q=clamp(base+int2(x,y),int2(0,0),int2(sw-1,sh-1));
        float3 a=SmallBase.Load(int3(q,0)).rgb,b=SmallAnswer.Load(int3(q,0)).rgb;
        if(all(isfinite(a))&&all(isfinite(b))&&all(a>=0)&&all(b>=0)){
            float weight=(x?f.x:1-f.x)*(y?f.y:1-f.y);
            // Attenuate across brightness edges, without renormalizing
            // attenuated weights (would undo the protection).
            float ratio=(peak+1.0/512)/(peak3(a)+1.0/512);
            weight*=saturate(1.0-abs(log2(ratio))*.5);
            delta+=weight*(b-a);
        }
    }
    if(all(delta==0)){Result[id.xy]=r;return;}
    float bound=Limit*max(peak,1.0/512);
    float gain=min(1.0,bound/max(peak3(abs(delta)),1e-8));
    [unroll] for(uint k=0;k<3;++k)if(delta[k]<0)gain=min(gain,r[k]/(-delta[k]));
    Result[id.xy]=float4(max(r.rgb+gain*delta,0),r.a);
}
[numthreads(8,8,1)]
void residual(uint3 id:SV_DispatchThreadID){resolveResidual(id,float2(0,0));}
[numthreads(8,8,1)]
void deferred(uint3 id:SV_DispatchThreadID){resolveResidual(id,float2(RasterX,RasterY));}
)";
}
