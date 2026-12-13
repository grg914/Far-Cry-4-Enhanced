#pragma once
#include "direct_dlaa_runtime.hpp"
namespace fc4direct {
// Implemented by exactly one translation unit per proxy build:
// private-ngx/direct_ngx_backend.cpp (NGX, private SDK) or
// direct-dlaa/direct_null_backend.cpp (hosted CI; never arms).
Backend* createBackend(bool ldrScene = false) noexcept;
}
