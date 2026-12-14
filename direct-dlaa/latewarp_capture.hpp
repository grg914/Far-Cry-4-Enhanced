#pragma once
// Same-frame, read-only capture for future Frame Warp. No inferred UI alpha,
// no generated camera or NGX call. A candidate is not a HUD-less proof.
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
namespace fc4direct {
class LatewarpCapture final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    using DescReader=void(*)(Texture*,D3D11_TEXTURE2D_DESC*) noexcept;
    enum class State {empty,candidate,ambiguous,paired};
    enum class Seam {compose,engineEnlarge};
    void invalidate() noexcept {identity_.Reset();state_=State::empty;}
    void release() noexcept {invalidate();before_.Reset();after_.Reset();depth_.Reset();motion_.Reset();}
    State state()const noexcept{return state_;}
    Texture* before()const noexcept{return state_==State::paired?before_.Get():nullptr;}
    Texture* after()const noexcept{return state_==State::paired?after_.Get():nullptr;}
    Texture* depth()const noexcept{return state_==State::paired?depth_.Get():nullptr;}
    Texture* motion()const noexcept{return state_==State::paired?motion_.Get():nullptr;}
    Seam seam()const noexcept{return seam_;}
    bool capture(ID3D11DeviceContext* c,Texture* scene,Texture* backbuffer,Texture* depth,Texture* motion,
                 std::uint64_t frame,Seam seam,DescReader describe) noexcept {
        if(state_!=State::empty){identity_.Reset();state_=State::ambiguous;return false;}
        if(!c||!scene||scene!=backbuffer||!depth||!motion||!describe||scene==depth||scene==motion||depth==motion)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;
        c->GetDevice(d.GetAddressOf());
        if(!d||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
           !belongs(scene,d.Get())||!belongs(depth,d.Get())||!belongs(motion,d.Get()))return false;
        D3D11_TEXTURE2D_DESC a{},b{},m{};
        describe(scene,&a);describe(depth,&b);describe(motion,&m);
        if(!valid(a)||!valid(b)||!valid(m)||a.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||
           b.Format!=DXGI_FORMAT_R32_FLOAT||m.Format!=DXGI_FORMAT_R16G16_FLOAT||
           b.Width!=m.Width||b.Height!=m.Height||b.Width>a.Width||b.Height>a.Height)return false;
        if(!allocate(d.Get(),a,before_)||!allocate(d.Get(),a,after_)||
           !allocate(d.Get(),b,depth_)||!allocate(d.Get(),m,motion_))return false;
        c->CopyResource(before_.Get(),scene);
        c->CopyResource(depth_.Get(),depth);c->CopyResource(motion_.Get(),motion);
        identity_=scene;frame_=frame;seam_=seam;state_=State::candidate;return true;
    }
    bool finish(ID3D11DeviceContext* c,Texture* backbuffer,std::uint64_t frame,DescReader describe) noexcept {
        if(state_!=State::candidate||!c||!describe||!backbuffer||backbuffer!=identity_.Get()||frame!=frame_){
            invalidate();return false;
        }
        D3D11_TEXTURE2D_DESC a{},b{};describe(backbuffer,&a);after_->GetDesc(&b);
        if(!valid(a)||a.Width!=b.Width||a.Height!=b.Height||a.Format!=b.Format){invalidate();return false;}
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||!belongs(backbuffer,d.Get())||!belongs(after_.Get(),d.Get())){invalidate();return false;}
        c->CopyResource(after_.Get(),backbuffer);identity_.Reset();state_=State::paired;return true;
    }
private:
    static bool belongs(Texture* t,ID3D11Device* d) noexcept {
        Microsoft::WRL::ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());return owner.Get()==d;
    }
    static bool valid(const D3D11_TEXTURE2D_DESC& d) noexcept {
        return d.Width&&d.Height&&d.Width<=16384&&d.Height<=16384&&d.MipLevels==1&&d.ArraySize==1&&
            d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&d.Usage==D3D11_USAGE_DEFAULT;
    }
    static bool allocate(ID3D11Device* d,const D3D11_TEXTURE2D_DESC& source,Ptr& p) noexcept {
        if(p){D3D11_TEXTURE2D_DESC a{};p->GetDesc(&a);
            if(belongs(p.Get(),d)&&a.Width==source.Width&&a.Height==source.Height&&a.Format==source.Format)return true;
            p.Reset();}
        D3D11_TEXTURE2D_DESC a{};a.Width=source.Width;a.Height=source.Height;a.Format=source.Format;
        a.MipLevels=a.ArraySize=a.SampleDesc.Count=1;a.Usage=D3D11_USAGE_DEFAULT;a.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        return SUCCEEDED(d->CreateTexture2D(&a,nullptr,p.GetAddressOf()));
    }
    Ptr identity_,before_,after_,depth_,motion_;std::uint64_t frame_{};Seam seam_{};State state_{};
};
}
