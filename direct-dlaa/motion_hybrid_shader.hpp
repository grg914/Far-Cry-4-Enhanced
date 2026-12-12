#pragma once
// Shared source for the direct DLAA runtime and its WARP integration fixture.
// The incoming object branch is explicitly opt-in; zero is classified before
// viewport compensation. Invalid native vectors are suppressed, not reclassified.
#include <d3d11.h>
namespace fc4direct {
struct alignas(16) MotionHybridParams {
    float jitterX{}, jitterY{};
    UINT width{}, height{};
    UINT useNativeMotion{}, correctObjectJitter{}, padding[2]{};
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
    uint2 Padding;
};
// Engine motion-pass constants. The first 16 words are the native
// current-clip -> previous-clip matrix, stored column by column.
cbuffer Engine : register(b1) { float4 EngineWords[4]; };
RWTexture2D<float2> Motion : register(u0);
RWTexture2D<float> DepthOut : register(u1);
[numthreads(8, 8, 1)] void main(uint3 id : SV_DispatchThreadID) {
    if (any(id.xy >= Extent)) return;
    float z = Depth.Load(int3(id.xy, 0));
    bool validDepth = !(isnan(z) || isinf(z));
    DepthOut[id.xy] = validDepth ? saturate(z) : 0;
    float2 motion = 0;
    bool cameraFallback = true;
    if (UseNativeMotion != 0) {
        float2 objectMotion = NativeMotion.Load(int3(id.xy, 0));
        if (!all(isfinite(objectMotion))) {
            // A corrupt native vector is not the engine's zero sentinel.
            motion = 0;
            cameraFallback = false;
        } else if (any(objectMotion != 0)) {
            // Test the raw sentinel BEFORE adding the current viewport shift.
            // A valid object vector may become exactly zero after compensation.
            if (CorrectObjectJitter != 0)
                objectMotion += Jitter / float2(Extent);
            motion = all(isfinite(objectMotion)) && all(abs(objectMotion) <= 65504.0)
                ? objectMotion : float2(0, 0);
            cameraFallback = false;
        }
    }
    if (cameraFallback) {
        float4x4 M = transpose(float4x4(EngineWords[0], EngineWords[1], EngineWords[2], EngineWords[3]));
        // Unjittered position of the surface rasterized at this pixel.
        float2 uv = (float2(id.xy) + 0.5 - Jitter) / float2(Extent);
        float4 prev = mul(float4(2 * uv.x - 1, 1 - 2 * uv.y, z, 1), M);
        if (validDepth && !any(isnan(prev) || isinf(prev)) && prev.w > 1e-8) {
            float2 ndc = prev.xy / prev.w;
            motion = float2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5) - uv;
            if (any(isnan(motion) || isinf(motion)) || any(abs(motion) > 4.0)) motion = 0;
        }
    }
    Motion[id.xy] = motion;
}
)";
}
