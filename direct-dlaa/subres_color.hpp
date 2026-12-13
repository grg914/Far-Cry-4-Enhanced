#pragma once
// Shared actual engine route LDR input/output shaders, including WARP regression.
namespace fc4direct {
constexpr char kSubresInShader[] = R"(
Texture2D<float4> Src : register(t0);
RWTexture2D<float4> Dst : register(u0);
cbuffer P : register(b0) { uint W, H, Pad0, Pad1; };
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= W || id.y >= H) return;
    Dst[id.xy] = float4(saturate(Src[id.xy].rgb), 1);
}
)";
constexpr char kSubresOutShader[] = R"(
Texture2D<float4> Src : register(t0);
Texture2D<float4> Game : register(t1);
RWTexture2D<unorm float4> Dst : register(u0);
cbuffer P : register(b0) { uint W, H, KeepAlpha, Encode; };
float3 toSrgb(float3 c) { return c <= 0.0031308 ? c * 12.92 : 1.055 * pow(c, 1 / 2.4) - 0.055; }
float3 toLinear(float3 c) { return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
[numthreads(8, 8, 1)]
void main(uint3 id : SV_DispatchThreadID) {
    if (id.x >= W || id.y >= H) return;
    float3 c = saturate(Src[id.xy].rgb);
    // The game wrote its small picture and its enlarged one through views of
    // different kinds (sRGB / not): the bytes it would have stored.
    if (Encode == 1) c = toSrgb(c); else if (Encode == 2) c = toLinear(c);
    Dst[id.xy] = float4(c, KeepAlpha ? Game[id.xy].a : 1);
}
)";
}
