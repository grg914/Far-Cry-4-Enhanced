#pragma once
#include "latewarp_hud_composite.hpp"
#include <array>
namespace fc4direct {
// External viewmodel layer, NOT NVIDIA NoWarpMask ABI. The layer is a
// separate same-frame image with independently established pixel ownership,
// occlusion and coverage; never infer it from scene depth or shader name.
// HDR surfaces already use identical display-linear scRGB units.
struct FixedWarpLayer {
    ID3D11Texture2D* texture{};
    std::uint64_t frame{};
    bool premultiplied{},coverageVerified{};
};
class LatewarpFixedLayers final {
    using Ptr=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
public:
    // Restore original viewmodel first, then native HUD order. Refuse an
    // unproven/missing required viewmodel rather than silently warp it.
    bool submit(ID3D11DeviceContext* c,ID3D11Texture2D* warped,std::uint64_t frame,
                bool scRgb,bool viewmodelRequired,const FixedWarpLayer& weapon,
                const std::array<FixedWarpLayer,4>& hud,unsigned count,Ptr& out) noexcept {
        if(out||!c||!warped||!frame||count>hud.size()||
           (viewmodelRequired&&!weapon.texture))return false;
        auto valid=[&](const FixedWarpLayer& l){return l.texture&&l.texture!=warped&&
            l.frame==frame&&l.coverageVerified;};
        if(weapon.texture&&!valid(weapon))return false;
        for(unsigned i=0;i<count;++i){
            if(!valid(hud[i])||hud[i].texture==weapon.texture)return false;
            for(unsigned j=0;j<i;++j)if(hud[i].texture==hud[j].texture)return false;
        }
        // No-layer use is intentionally not a qualification mechanism.
        if(!weapon.texture&&!count)return false;
        Ptr result=warped;
        auto blend=[&](const FixedWarpLayer& l){
            Ptr next;
            const bool ok=scRgb?composite_.submitScRgb(c,result.Get(),l.texture,l.premultiplied,next):
                composite_.submit(c,result.Get(),l.texture,l.premultiplied,next);
            if(ok&&next){result=next;return true;}return false;
        };
        if(weapon.texture&&!blend(weapon))return false;
        for(unsigned i=0;i<count;++i)if(!blend(hud[i]))return false;
        out=result;return true;
    }
private:
    LatewarpHudComposite composite_;
};
}
