// Reference shader. Not wired to Dunia 2. Input must be linear Rec.709 before SDR tonemap.
// Straight-alpha UI must be supplied separately and already linearized.
Texture2D<float4> Scene : register(t0);
Texture2D<float4> Ui : register(t1);
SamplerState LinearSampler : register(s0);
cbuffer HdrSettings : register(b0) { float PeakNits; float PaperWhite; float UiWhite; float ExposureEv; float BlackClipNits; float3 Padding; };
float3 Safe(float3 c) { return float3(isfinite(c.r)?max(0,c.r):0,isfinite(c.g)?max(0,c.g):0,isfinite(c.b)?max(0,c.b):0); }
float4 main(float4 pos:SV_Position,float2 uv:TEXCOORD0):SV_Target {
    float3 c=Safe(Scene.Sample(LinearSampler,uv).rgb);
    float m=max(c.r,max(c.g,c.b));
    float h=PeakNits/PaperWhite-1.0;
    float x=min(m,1e20)*exp2(ExposureEv);
    float floorLevel=BlackClipNits/PaperWhite;
    float shadow=x<=1.0?max(0.0,(x-floorLevel)/(1.0-floorLevel)):x;
    float mapped=shadow<=1.0?shadow:1.0+h*(1.0-1.0/(1.0+(shadow-1.0)/h));
    float3 sc= m>0 ? c/m*(mapped*PaperWhite/80.0) : 0;
    float4 ui=Ui.Sample(LinearSampler,uv);
    float a=isfinite(ui.a)?saturate(ui.a):0;
    return float4(lerp(sc,saturate(Safe(ui.rgb))*(UiWhite/80.0),a),1.0);
}
