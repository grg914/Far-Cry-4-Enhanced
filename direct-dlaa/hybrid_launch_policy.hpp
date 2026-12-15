#pragma once
namespace fc4direct {
enum class HybridRequest { off, pre, post, invalid, srOnly };
enum class HybridAdmission { off, refused, pre, post, srOnly };
// Pass 276: every DLSS mode (0 DLAA, 1 Quality, 2 Balanced, 3 Performance,
// 4 Ultra Performance) may carry NR or the D3D12 SR; 5 (game's own picture) never.
constexpr HybridRequest menuHybridRequest(int mode,int route,int nr) noexcept {
    if(mode<0||mode>4)return HybridRequest::off;
    if(route<0||route>2||nr<0||nr>2)return HybridRequest::invalid;
    return nr==1?HybridRequest::pre:nr==2?HybridRequest::post:route==2?HybridRequest::srOnly:HybridRequest::off;
}
constexpr HybridAdmission admitHybrid(HybridRequest r,bool compiled,bool consent,
    bool dlss,bool jitter,bool diagnostic) noexcept {
    if(r==HybridRequest::off)return HybridAdmission::off;
    if(!compiled||!consent||!dlss||!jitter||diagnostic)return HybridAdmission::refused;
    return r==HybridRequest::pre?HybridAdmission::pre:r==HybridRequest::post?HybridAdmission::post:r==HybridRequest::srOnly?HybridAdmission::srOnly:HybridAdmission::refused;
}
}
