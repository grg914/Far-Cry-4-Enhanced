#pragma once
#include <cstdint>
namespace fc4 {
enum class TxaaRole { unused, depth_candidate, motion_candidate, color_candidate, reprojected_candidate };
struct TxaaMode { bool known{}; uint32_t samples{}; TxaaRole t0{},t1{},t2{}; bool differenceDiagnostic{}; };
// Valid only for SHA256 6294d652...d83ee. Never establishes DLSS semantics.
TxaaMode txaaMode(uint32_t mode,bool exactBuild) noexcept;
struct ObservedView { uint32_t width{},height{},samples{}; bool present{}; };
enum class TxaaEvidence { unknown_build_or_mode, missing_or_incompatible_views, matching_candidates };
TxaaEvidence checkTxaaViews(uint32_t mode,bool exactBuild,const ObservedView& target,const ObservedView& t0,const ObservedView& t1,const ObservedView& t2) noexcept;
}
