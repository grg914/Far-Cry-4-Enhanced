#pragma once
// Shared source for the direct DLAA runtime and its WARP integration fixture.
// The incoming object branch is explicitly opt-in; zero is classified before
// viewport compensation. Invalid native vectors are suppressed, not reclassified.
#include <d3d11.h>
namespace fc4direct {
struct alignas(16) MotionHybridParams {
    float jitterX{}, jitterY{};
    UINT width{}, height{};
    UINT useNativeMotion{}, correctObjectJitter{}, writeValidity{}, nativeZeroValid{};
};
static_assert(sizeof(MotionHybridParams)==32,"motion hybrid parameter layout");
inline constexpr char kPrepareShader[] = R"(
Texture2D<float> Depth : register(t0);
Texture2D<float2> NativeMotion : register(t1);
cbuffer Params : register(b0) {
    float2 Jitter;
    uint2 Extent;
    uint UseNativeMotion;
    uint CorrectObjectJitter;
    uint WriteValidity;
    uint NativeZeroValid;
};
cbuffer Engine : register(b1) { float4 EngineWords[4]; };
RWTexture2D<float2> Motion : register(u0);
RWTexture2D<float> DepthOut : register(u1);
RWTexture2D<uint> MotionValidity : register(u2);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= Extent)) return;
    float z = Depth.Load(int3(id.xy, 0));
    bool validDepth = !(isnan(z) || isinf(z));
    DepthOut[id.xy] = validDepth ? saturate(z) : 0;
    float2 motion = 0;
    uint provenance = 0; // 0 invalid camera/depth, 1 camera-only, 2 native-zero/camera, 3 accepted native, 4 invalid native
    bool cameraFallback = true;
    if (UseNativeMotion != 0) {
        float2 objectMotion = NativeMotion.Load(int3(id.xy, 0));
        if (!all(isfinite(objectMotion))) {
            motion = 0; cameraFallback = false; provenance = 4;
        } else if (NativeZeroValid != 0 || any(objectMotion != 0)) {
            // Classify raw zero before compensation; accept only on opt-in.
            if (CorrectObjectJitter != 0)
                objectMotion += Jitter / float2(Extent);
            bool validObject = all(isfinite(objectMotion)) && all(abs(objectMotion) <= 4.0);
            motion = validObject ? objectMotion : float2(0, 0);
            cameraFallback = false; provenance = validObject ? 3 : 4;
        } else {
            provenance = 2; // both raw components are zero, including signed zero
        }
    } else {
        provenance = 1; // no native surface for this frame
    }
    if (cameraFallback) {
        float4x4 M = transpose(float4x4(EngineWords[0], EngineWords[1], EngineWords[2], EngineWords[3]));
        float2 uv = (float2(id.xy) + 0.5 - Jitter) / float2(Extent);
        float4 prev = mul(float4(2 * uv.x - 1, 1 - 2 * uv.y, z, 1), M);
        if (validDepth && !any(isnan(prev) || isinf(prev)) && prev.w > 1e-8) {
            float2 ndc = prev.xy / prev.w;
            float2 cameraMotion = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) - uv;
            if (!any(isnan(cameraMotion) || isinf(cameraMotion)) && all(abs(cameraMotion) <= 4.0)) {
                motion = cameraMotion;
                provenance = UseNativeMotion != 0 ? 2 : 1;
            } else {
                motion = 0; provenance = 0;
            }
        } else {
            motion = 0; provenance = 0;
        }
    }
    Motion[id.xy] = motion;
    if (WriteValidity != 0) MotionValidity[id.xy] = provenance;
}
)";
}
