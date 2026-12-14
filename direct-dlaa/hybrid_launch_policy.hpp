#pragma once
namespace fc4direct {
enum class HybridRequest { off, pre, post, invalid };
enum class HybridAdmission { off, refused, pre, post };
constexpr HybridAdmission admitHybrid(HybridRequest r,bool compiled,bool consent,
    bool quality,bool jitter,bool diagnostic) noexcept {
    if(r==HybridRequest::off)return HybridAdmission::off;
    if(!compiled||!consent||!quality||!jitter||diagnostic)return HybridAdmission::refused;
    return r==HybridRequest::pre?HybridAdmission::pre:r==HybridRequest::post?HybridAdmission::post:HybridAdmission::refused;
}
}
