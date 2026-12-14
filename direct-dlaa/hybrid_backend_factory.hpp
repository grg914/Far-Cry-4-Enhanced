#pragma once
#include "direct_dlaa_runtime.hpp"
namespace fc4direct {
// Only the explicitly compiled private candidate exports these factories.
// Process lifetime ownership, as with the existing direct backend.
Backend* createHybridPreBackend(bool ldr) noexcept;
Backend* createHybridPostBackend(bool ldr) noexcept;
Backend* createHybridSrBackend(bool ldr) noexcept;
// Explicit standalone probe only, after all private work has retired.
bool finishHybridQualification(Backend*,ID3D11DeviceContext*) noexcept;
}
