#pragma once
#include "dunia_constants.hpp"
#include "temporal.hpp"
namespace fc4 {
// Only an independently verified convention is accepted. No auto-detection.
enum class MatrixStorage {unknown,rowMajor,columnMajor};
enum class JitterUnits {unknown,pixels,uv,ndc};
struct DuniaConvention {
    MatrixStorage storage{};
    JitterUnits jitterUnits{};
    unsigned jitterX{},jitterY{1};
    bool jitterYDown{},jitterSignMatches{},unjitteredMatrix{},verified{};
};
// Comparison against independently supplied camera transforms. Only updates
// matrix and jitter fields on success; other SL constants remain host-owned.
bool convertDuniaTemporal(const DuniaTemporalRaw&,const DuniaConvention&,const CameraTransforms&,
    uint32_t width,uint32_t height,sl::Constants&) noexcept;
}
