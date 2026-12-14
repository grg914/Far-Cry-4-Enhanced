#pragma once
namespace fc4direct {
enum class HybridRequest { off, pre, post, invalid, srOnly };
enum class HybridAdmission { off, refused, pre, post, srOnly };
constexpr HybridRequest menuHybridRequest(int mode,int route,int nr) noexcept {
    if(mode!=1)return HybridRequest::off;
    if(route<0||route>2||nr<0||nr>2)return HybridRequest::invalid;
    return nr==1?HybridRequest::pre:nr==2?HybridRequest::post:route==2?HybridRequest::srOnly:HybridRequest::off;
}
constexpr HybridAdmission admitHybrid(HybridRequest r,bool compiled,bool consent,
    bool quality,bool jitter,bool diagnostic) noexcept {
    if(r==HybridRequest::off)return HybridAdmission::off;
    if(!compiled||!consent||!quality||!jitter||diagnostic)return HybridAdmission::refused;
    return r==HybridRequest::pre?HybridAdmission::pre:r==HybridRequest::post?HybridAdmission::post:r==HybridRequest::srOnly?HybridAdmission::srOnly:HybridAdmission::refused;
}
}
