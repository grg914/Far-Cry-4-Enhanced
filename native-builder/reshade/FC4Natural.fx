#include "ReShade.fxh"
uniform float Strength = 0.12;
uniform float Saturation = 0.96;
float4 FC4NaturalPS(float4 pos : SV_Position, float2 uv : TEXCOORD) : SV_Target
{
    float3 c = tex2D(ReShade::BackBuffer, uv).rgb;
    float3 n = tex2D(ReShade::BackBuffer, uv + float2(0, BUFFER_RCP_HEIGHT)).rgb;
    float3 s = tex2D(ReShade::BackBuffer, uv - float2(0, BUFFER_RCP_HEIGHT)).rgb;
    float3 e = tex2D(ReShade::BackBuffer, uv + float2(BUFFER_RCP_WIDTH, 0)).rgb;
    float3 w = tex2D(ReShade::BackBuffer, uv - float2(BUFFER_RCP_WIDTH, 0)).rgb;
    c += clamp(c - (n+s+e+w)*0.25, -0.06, 0.06) * Strength;
    float l = dot(c, float3(0.2126,0.7152,0.0722));
    return float4(saturate(lerp(l.xxx,c,Saturation)),1.0);
}
technique FC4Natural { pass { VertexShader = PostProcessVS; PixelShader = FC4NaturalPS; } }
