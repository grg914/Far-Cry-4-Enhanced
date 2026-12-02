#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace fc4 {
constexpr std::size_t duniaTemporalBytes=112;
struct DuniaTemporalRaw {
    std::array<float,16> currentToPrev{};
    std::array<float,4> jitter{},sceneSize{},temporal{};
};
// Decode the reflected 28 binary32 words, not their engine semantics.
bool decodeDuniaTemporal(const void*,std::size_t,DuniaTemporalRaw&) noexcept;
}
