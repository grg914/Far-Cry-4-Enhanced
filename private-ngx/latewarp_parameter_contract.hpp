#pragma once
#include <array>
#include <cstdio>
#include <cstdint>
#include <cstring>
namespace fc4warp {
// Extracted from the exact native D3D11 standalone RTX candidate. This
// recipe is only proven for that isolated full-size, LH forward-Z, transparent
// UI case. Changing the flags or formats is NOT covered by that evidence.
enum class DepthConvention {forwardZ,reverseZ};
enum class FeatureState {empty,allocated,ready,terminal};
// Native warp-only startup never creates SR, and cannot transition into
// another session or retry a partially initialized process.
enum class SessionState {fresh,sr,warpOnly,terminal};
enum class SessionAction {refuse,start,reuse};
inline constexpr SessionAction sessionAction(SessionState state,bool nativeWithoutSr,bool exactOwner) noexcept {
    if(state==SessionState::fresh)return SessionAction::start;
    if(!exactOwner||state==SessionState::terminal)return SessionAction::refuse;
    return ((state==SessionState::warpOnly)==nativeWithoutSr)?SessionAction::reuse:SessionAction::refuse;
}
enum class ExtentAction {refuse,reuse,create,retireThenCreate};
inline constexpr bool validExtent(unsigned w,unsigned h) noexcept {
    return w&&h&&w<=16384&&h<=16384;
}
// Retirement is an external proof, not a wait performed by this policy.
inline constexpr ExtentAction extentAction(FeatureState state,unsigned oldW,unsigned oldH,
    unsigned w,unsigned h,bool retired) noexcept {
    if(!retired||!validExtent(w,h))return ExtentAction::refuse;
    if(state==FeatureState::empty)return ExtentAction::create;
    if(state!=FeatureState::ready)return ExtentAction::refuse;
    return oldW==w&&oldH==h?ExtentAction::reuse:ExtentAction::retireThenCreate;
}
inline constexpr bool newerFrame(unsigned previous,unsigned candidate) noexcept {
    return candidate&&candidate>previous;
}
template<class Resource> struct Inputs {
    Resource* scene{},*ui{},*depth{},*motion{},*output{};
    void* targetView{},*targetProjection{},*renderedView{},*renderedProjection{};
    unsigned width{},height{},frame{};
    DepthConvention depthConvention{DepthConvention::forwardZ};
};
template<class Sink,class Resource> bool writeEvaluation(Sink& p,const Inputs<Resource>& in) noexcept {
    if(!in.scene||!in.ui||!in.depth||!in.motion||!in.output||!in.targetView||!in.targetProjection||
       !in.renderedView||!in.renderedProjection||!in.width||!in.height||in.width>16384||in.height>16384||!in.frame)return false;
    if(in.depthConvention!=DepthConvention::forwardZ&&in.depthConvention!=DepthConvention::reverseZ)return false;
    const std::array<Resource*,5> resources{in.scene,in.ui,in.depth,in.motion,in.output};
    for(unsigned i=0;i<resources.size();++i)for(unsigned j=0;j<i;++j)if(resources[i]==resources[j])return false;
    const char* names[]{"Latewarp.HudlessColor","Latewarp.UIColorAlpha","Depth","MotionVectors","Output"};
    for(unsigned i=0;i<resources.size();++i)p.resource(names[i],resources[i]);
    p.resource("Latewarp.Backbuffer",in.scene);
    p.resource("Latewarp.NoWarpMask",static_cast<Resource*>(nullptr));
    for(const char* key:{"Latewarp.Backbuffer","Latewarp.HudlessColor","Latewarp.UIColorAlpha",
        "Latewarp.Depth","Latewarp.MV","Latewarp.Output","Latewarp.NoWarpMask"}) {
        char name[128];
        for(const char* suffix:{"Subrect.Base.X","Subrect.Base.Y","Subrect.Width","Subrect.Height"}) {
            const int n=std::snprintf(name,sizeof(name),"%s.%s",key,suffix);
            if(n<0||size_t(n)>=sizeof(name))return false;
            const unsigned value=std::strcmp(suffix,"Subrect.Width")==0?in.width:
                std::strcmp(suffix,"Subrect.Height")==0?in.height:0u;
            p.ui(name,value);
        }
    }
    p.pointer("Latewarp.MatrixBuffer",nullptr);
    p.pointer("Latewarp.WorldToViewMatrix",in.targetView);
    p.pointer("Latewarp.ViewToClipMatrix",in.targetProjection);
    p.pointer("Latewarp.PrevRenderedWorldToViewMatrix",in.renderedView);
    p.pointer("Latewarp.PrevRenderedViewToClipMatrix",in.renderedProjection);
    p.ui("Latewarp.DepthInverted",in.depthConvention==DepthConvention::reverseZ?1u:0u);
    p.ui("Latewarp.EvalFlags",0u);
    p.ui("Latewarp.UsePremultiplyUIAlpha",0u);
    p.ui("Latewarp.IsRenderedFrame",0u);
    p.ui("Latewarp.FrameID",in.frame);
    return true;
}
template<class Sink> bool writeCreation(Sink& p,unsigned width,unsigned height) noexcept {
    if(!validExtent(width,height))return false;
    p.ui("Latewarp.Output.Width",width);p.ui("Latewarp.Output.Height",height);return true;
}
}
