#pragma once
#include <string_view>
#include <array>
#include <cstdint>
namespace fc4 {
struct TemporalSlots { int motion, motionHistory, color, colorHistory, accumulation, constants; };
const TemporalSlots* findTemporalShader(std::string_view sha256) noexcept;
// Exact diagnostic-only partial pass, no history inputs. Never a full DLSS candidate.
const TemporalSlots* findPartialTemporalShader(std::string_view sha256) noexcept;
struct ObservedTexture { std::uint32_t width{},height{},samples{},format{}; bool present{}; };
struct TemporalObservation {
    std::array<ObservedTexture,5> textures{}; // same order as TemporalSlots SRVs
    std::uint32_t constantBytes{};
};
enum class ObservationStatus { UnknownShader, MissingResource, IncompatibleResource, CandidateOnly };
ObservationStatus assessTemporalObservation(const TemporalSlots*,const TemporalObservation&) noexcept;
// Static identification alone can NEVER enable a rendering replacement.
constexpr bool temporalActivationAllowed() noexcept { return false; }
}
