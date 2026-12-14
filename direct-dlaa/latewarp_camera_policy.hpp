#pragma once
#include "../native-runtime/fc4_camera_fields.hpp"
#include <array>
#include <cstdint>
#include <cmath>
namespace fc4direct {
using WarpCameraWords=std::array<float,232>;
// Completed asynchronous readback; never consumed as a current-frame pose.
struct WarpCameraObservation {
    WarpCameraWords rendered{},target{};
    unsigned width{},height{};
};
// Metadata from an independently verified native producer, not the
// diagnostic constant-buffer observer. No camera pointer dereference.
struct NativeLatePoseStamp {
    std::uint64_t camera{},world{},owner{},projection{},renderFrame{},sequence{},inputConsumed{};
    bool independentProducer{},firstPerson{},transition{};
};
inline bool nativeLatePoseFresh(const NativeLatePoseStamp& rendered,const NativeLatePoseStamp& late,
                                std::uint64_t frame,std::uint64_t presentSequence) noexcept {
    if(!frame||!rendered.camera||!rendered.world||!rendered.owner||!rendered.projection||
       !rendered.sequence||!late.sequence||!rendered.inputConsumed||
       !late.independentProducer||!rendered.firstPerson||!late.firstPerson||
       rendered.transition||late.transition)return false;
    return rendered.camera==late.camera&&rendered.world==late.world&&rendered.owner==late.owner&&
        rendered.projection==late.projection&&rendered.renderFrame==frame&&
        (late.renderFrame==frame||(late.renderFrame>frame&&late.renderFrame-frame==1))&&
        rendered.sequence<late.sequence&&late.sequence<presentSequence&&
        late.inputConsumed>rendered.inputConsumed;
}
enum class WarpCameraResult { none, pending, invalid, same, viewChanged, otherChanged };
inline bool warpCameraCandidate(const WarpCameraWords& w,unsigned width,unsigned height) noexcept {
    if(!fc4native::nativeCameraWordsCandidate(w.data(),width,height))return false;
    // Exact reflected column-major view and inverse view matrices. Require
    // mutual inverse before treating bytes as a possible camera transform.
    for(unsigned row=0;row<4;++row)for(unsigned col=0;col<4;++col){
        double sum=0,scale=0;
        for(unsigned k=0;k<4;++k){
            const double product=double(w[104+k*4+row])*w[140+col*4+k];
            sum+=product;scale+=std::abs(product);
        }
        if(!std::isfinite(sum)||!std::isfinite(scale)||std::abs(sum-(row==col?1.:0.))>1e-4*(1.+scale))return false;
    }
    return true;
}
inline WarpCameraResult compareWarpCamera(const WarpCameraWords& rendered,const WarpCameraWords& late,
                                         unsigned width,unsigned height) noexcept {
    if(!warpCameraCandidate(rendered,width,height)||!warpCameraCandidate(late,width,height))return WarpCameraResult::invalid;
    // Projection and view are compared separately; changing projection,
    // jitter or unrelated material words alone is not a late orientation.
    for(unsigned i=120;i<136;++i)if(rendered[i]!=late[i])return WarpCameraResult::otherChanged;
    for(unsigned i=140;i<156;++i)if(rendered[i]!=late[i])return WarpCameraResult::viewChanged;
    for(unsigned i=176;i<208;++i)if(rendered[i]!=late[i])return WarpCameraResult::otherChanged;
    return WarpCameraResult::same;
}
}
