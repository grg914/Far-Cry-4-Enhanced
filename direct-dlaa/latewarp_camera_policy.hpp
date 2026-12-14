#pragma once
#include "../native-runtime/fc4_camera_fields.hpp"
#include <array>
#include <cstdint>
#include <cmath>
namespace fc4direct {
using WarpCameraWords=std::array<float,232>;
// Exact historical consumers observed on the same main depth in v0.51
// and v0.53. A matching identity is not proof of a late pose.
inline constexpr unsigned char kWarpCameraConsumerHashes[2][32]={
    {0x79,0xdf,0x77,0xa9,0x6a,0xb8,0x0b,0x1a,0xf5,0xb9,0xdf,0x89,0xc9,0x60,0x79,0xa8,0x04,0x7d,0xea,0x9b,0x46,0xcc,0x7d,0xd6,0xe3,0x08,0x48,0xf2,0x55,0x39,0x65,0x86},
    {0x19,0x68,0x45,0x74,0x3e,0xaf,0x42,0xc2,0x13,0xbb,0x78,0x11,0xb9,0x7f,0x8a,0x67,0xc6,0xac,0x94,0x38,0xb6,0xb3,0xd6,0x8e,0xd3,0x58,0x07,0x79,0x28,0x04,0xeb,0xe0}
};
inline unsigned warpCameraConsumerRole(const unsigned char* digest)noexcept {
    if(!digest)return 0;
    for(unsigned i=0;i<2;++i){
        bool match=true;
        for(unsigned j=0;j<32;++j)if(digest[j]!=kWarpCameraConsumerHashes[i][j]){match=false;break;}
        if(match)return 1u<<i;
    }
    return 0;
}
// Four contiguous row-vector matrices, matching the reverse-Z synthetic
// qualification. Never reinterpret column-major Dunia uploads as SDK data.
struct QualifiedWarpMatrices {
    alignas(16) std::array<float,16> targetView{},targetProjection{},renderedView{},renderedProjection{};
};
// Check the actual matrices again at dispatch. A finite buffer and a
// fresh pose stamp alone cannot rule out transpose, stale jitter or scale.
inline bool validWarpMatrices(const QualifiedWarpMatrices& m,unsigned w,unsigned h) noexcept {
    const auto& p=m.targetProjection;
    if(!w||!h||w>16384||h>16384||p!=m.renderedProjection)return false;
    for(float x:p)if(!std::isfinite(x))return false;
    if(!(p[0]>0&&p[5]>0&&p[10]>0&&p[11]==-1.f&&p[14]>0)||
       std::abs(double(p[5])/p[0]-double(w)/h)>1e-4)return false;
    for(unsigned i=0;i<16;++i)if(i!=0&&i!=5&&i!=10&&i!=11&&i!=14&&p[i]!=0)return false;
    for(auto* view:{&m.renderedView,&m.targetView}){
        const auto& v=*view;
        for(float x:v)if(!std::isfinite(x))return false;
        if(v[3]!=0||v[7]!=0||v[11]!=0||v[15]!=1)return false;
        for(unsigned i=0;i<3;++i)for(unsigned j=i;j<3;++j){
            double dot=0;
            for(unsigned k=0;k<3;++k)dot+=double(v[4*i+k])*v[4*j+k];
            if(std::abs(dot-(i==j?1.:0.))>2e-4)return false;
        }
        const double det=v[0]*(v[5]*v[10]-v[6]*v[9])-v[1]*(v[4]*v[10]-v[6]*v[8])+
                         v[2]*(v[4]*v[9]-v[5]*v[8]);
        if(det<=0.)return false;
    }
    return true;
}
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
// A valid rigid matrix can still belong to a different camera or FOV.
// Match the two current column-major Dunia fields to the exact row-major
// SDK inputs. Never substitute the previous, jittered raster projection.
inline bool warpMatricesMatchSources(const QualifiedWarpMatrices& m,const WarpCameraWords& rendered,
                                     const WarpCameraWords& late,unsigned w,unsigned h) noexcept {
    if(!validWarpMatrices(m,w,h)||!warpCameraCandidate(rendered,w,h)||!warpCameraCandidate(late,w,h))return false;
    for(unsigned i=0;i<16;++i){
        const unsigned j=(i%4)*4+i/4;
        if(m.renderedView[i]!=rendered[140+j]||m.targetView[i]!=late[140+j]||
           m.renderedProjection[i]!=rendered[120+j]||m.targetProjection[i]!=late[120+j])return false;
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
