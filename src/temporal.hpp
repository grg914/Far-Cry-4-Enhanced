#pragma once
#include <sl.h>
#include <cstdint>
namespace fc4 {
// Explicit contract: row-vector transforms, row-major storage, unjittered matrices.
// All input data must come from an independently identified camera/velocity producer.
struct CameraTransforms {
    sl::float4x4 viewToClip, worldToView, previousViewToClip, previousWorldToView;
};
enum class MotionUnits { normalized, render_pixels, output_pixels, ndc };
bool invertMatrix(const sl::float4x4&,sl::float4x4&) noexcept;
bool cameraMatrices(const CameraTransforms&,sl::Constants&) noexcept;
bool motionScale(MotionUnits,uint32_t rw,uint32_t rh,uint32_t ow,uint32_t oh,bool previousMinusCurrent,bool yDown,sl::float2&) noexcept;
// Reference Halton (2,3) sequence, not Far Cry 4's observed jitter. Never feed this
// to DLSS unless these exact offsets are applied to the engine's projection.
sl::float2 referenceJitter(uint32_t frame,uint32_t phases) noexcept;
}
