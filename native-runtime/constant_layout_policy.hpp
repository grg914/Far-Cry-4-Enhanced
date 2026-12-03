#pragma once
#include <string_view>
namespace fc4native {
// Only the exact audited 112-byte partial shader observed with 128-byte
// backing allocation in v0.46. The last 16 bytes are never exported.
inline constexpr std::string_view paddedTemporalDigest="91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20";
constexpr bool supportedConstantAllocation(unsigned bytes,std::string_view sha) noexcept {
    return bytes==112||(bytes==128&&sha==paddedTemporalDigest);
}
}
