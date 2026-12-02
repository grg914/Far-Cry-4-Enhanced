#pragma once
#include "resolution.hpp"
namespace fc4native {
struct Image {Extent extent{};std::uint32_t samples{};};
enum class Geometry { missing, multisampled, inconsistent, nativeSize, smallerCandidate, other };
constexpr bool same(Extent a,Extent b) noexcept {return a.width==b.width&&a.height==b.height;}
constexpr bool known(Image a) noexcept {return a.extent.width&&a.extent.height&&a.samples;}
// Four observed input textures and a contemporaneous backbuffer. Geometry is
// not proof of color/depth semantics or readiness for a DLSS evaluation.
constexpr Geometry temporalGeometry(Image motion,Image history,Image scene,Image previous,Image back) noexcept {
    if(!known(motion)||!known(history)||!known(scene)||!known(previous)||!known(back))return Geometry::missing;
    if(motion.samples!=1||history.samples!=1||scene.samples!=1||previous.samples!=1||back.samples!=1)return Geometry::multisampled;
    if(!same(motion.extent,scene.extent)||!same(history.extent,scene.extent)||!same(previous.extent,scene.extent))return Geometry::inconsistent;
    auto e=compare(scene.extent,back.extent);
    if(e==ResolutionEvidence::same)return Geometry::nativeSize;
    if(e==ResolutionEvidence::smallerSameAspect)return Geometry::smallerCandidate;
    return Geometry::other;
}
}
