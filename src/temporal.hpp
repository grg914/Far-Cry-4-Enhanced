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
// Native-resolution DLAA policy: deterministic 8-phase Halton sequence,
// indexed by the actual nonzero 64-bit geometry interval. Not a proof of
// raster application. Output is unchanged for invalid input.
bool nativeDlaaJitter(uint64_t interval,uint32_t width,uint32_t height,sl::float2&) noexcept;
// Build/measure centered perspective raster jitter, row-vector, pixel Y down.
// Caller must independently verify baseline and actual raster producer.
// Transactional: output unchanged on failure. No engine state changes.
bool applyProjectionJitter(const sl::float4x4&,uint32_t,uint32_t,sl::float2,sl::float4x4&) noexcept;
// Apply the same clip-space shift directly to a row-vector combined
// perspective matrix (e.g. rotation * projection). The caller must verify
// the baseline is unjittered and the exact raster consumer. This is not a
// shader hook, a matrix classifier, or proof of motion consistency.
// Preserves all Z/W coefficients; transactional and safe for aliasing.
bool applyCombinedProjectionJitter(const sl::float4x4&,uint32_t,uint32_t,sl::float2,sl::float4x4&) noexcept;
// Independently measure a uniform homogeneous shift from a known baseline,
// including an explicitly asymmetric projection or rotation-projection.
// This does not infer the baseline, authorize an off-axis camera, or certify
// actual shader use. Z/W and zero-W rows must be identical.
bool measureCombinedProjectionJitter(const sl::float4x4&,const sl::float4x4&,uint32_t,uint32_t,sl::float2&) noexcept;
bool measureProjectionJitter(const sl::float4x4&,const sl::float4x4&,uint32_t,uint32_t,sl::float2&) noexcept;
}
