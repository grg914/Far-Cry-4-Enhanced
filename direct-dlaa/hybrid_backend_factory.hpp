#pragma once
#include "direct_dlaa_runtime.hpp"
namespace fc4direct {
// Only the explicitly compiled private candidate exports these factories.
// Process lifetime ownership, as with the existing direct backend.
Backend* createHybridPreBackend(bool ldr,bool photometric=false,unsigned modelPreset=0,bool deferred=false,unsigned passes=1) noexcept;
Backend* createHybridPostBackend(bool ldr,bool photometric=false,bool reduced=false,unsigned modelPreset=0,unsigned passes=1) noexcept;
Backend* createHybridSrBackend(bool ldr) noexcept;
// Standalone qualification only; never selected by the game proxy.
Backend* createHybridNrTemporalQualification(bool post,bool continuous,bool photometric=false,unsigned modelPreset=0,unsigned passes=1,bool deferred=false) noexcept;
// Explicit standalone probe only, after all private work has retired.
bool finishHybridQualification(Backend*,ID3D11DeviceContext*) noexcept;
}
