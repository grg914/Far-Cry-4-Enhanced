#pragma once
#include <cstdint>
namespace fc4native {
struct Extent {std::uint32_t width{},height{};};
enum class ResolutionEvidence { missing, same, smallerSameAspect, smallerDifferentAspect, other };
// Geometry only: does not prove the input is the scene or that the game exposes a scaling control.
constexpr ResolutionEvidence compare(Extent scene,Extent output) noexcept {
    if(!scene.width||!scene.height||!output.width||!output.height)return ResolutionEvidence::missing;
    if(scene.width==output.width&&scene.height==output.height)return ResolutionEvidence::same;
    if(scene.width<output.width&&scene.height<output.height){
        const auto a=std::uint64_t(scene.width)*output.height,b=std::uint64_t(scene.height)*output.width;
        return a==b?ResolutionEvidence::smallerSameAspect:ResolutionEvidence::smallerDifferentAspect;
    }
    return ResolutionEvidence::other;
}
}
