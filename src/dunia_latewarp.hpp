#pragma once
#include "dunia_conversion.hpp"
#include "../direct-dlaa/latewarp_camera_policy.hpp"
namespace fc4 {
// Pack the audited, unjittered current transforms of two snapshots. The
// native prior frame is not the rendered member of the Latewarp pair.
// This function cannot establish camera provenance or authorize evaluation.
inline bool packDuniaLatewarp(const fc4direct::WarpCameraWords& rendered,
    const fc4direct::WarpCameraWords& target,unsigned width,unsigned height,
    fc4direct::QualifiedWarpMatrices& out) noexcept {
    CameraTransforms pair{};
    if(!deriveDuniaLatewarpPair(rendered,target,width,height,pair))return false;
    fc4direct::QualifiedWarpMatrices next{};
    const auto pack=[](const sl::float4x4& m,std::array<float,16>& values){
        for(unsigned row=0;row<4;++row){
            const auto& v=m[row];
            values[row*4]=v.x;values[row*4+1]=v.y;values[row*4+2]=v.z;values[row*4+3]=v.w;
        }
    };
    pack(pair.worldToView,next.targetView);
    pack(pair.viewToClip,next.targetProjection);
    pack(pair.previousWorldToView,next.renderedView);
    pack(pair.previousViewToClip,next.renderedProjection);
    if(!fc4direct::warpMatricesMatchSources(next,rendered,target,width,height))return false;
    out=next;return true;
}
}
