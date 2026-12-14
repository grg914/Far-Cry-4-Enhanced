#pragma once
// Same-frame, read-only capture for future Frame Warp. No inferred UI alpha,
// no generated camera or NGX call. A candidate is not a HUD-less proof.
#include "latewarp_display_guides.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <array>
namespace fc4direct {
inline constexpr GUID kWarpTailShaderTag={0x1d4967a3,0x052b,0x40ae,{0x97,0xb1,0x6d,0x0f,0x43,0xe2,0x9c,0x14}};
class LatewarpCapture final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    using DescReader=void(*)(Texture*,D3D11_TEXTURE2D_DESC*) noexcept;
    enum class State {empty,candidate,ambiguous,paired};
    enum class Seam {compose,engineEnlarge};
    void invalidate() noexcept {identity_.Reset();owner_.Reset();state_=State::empty;tailDraws_=0;opaque_=sourceReady_=premultiplied_=published_=false;shaderHash_.fill(0);}
    void release() noexcept {invalidate();before_.Reset();after_.Reset();depth_.Reset();motion_.Reset();hudSource_.Reset();}
    State state()const noexcept{return state_;}
    bool pairedFrame(std::uint64_t frame)const noexcept{return frame&&state_==State::paired&&frame_==frame;}
    bool exactTarget(ID3D11DeviceContext* c,Texture* target,std::uint64_t frame)const noexcept {
        return pairedFrame(frame)&&!published_&&c&&owner_.Get()==c&&thread_==GetCurrentThreadId()&&
            target&&identity_.Get()==target;
    }
    // Called ONLY after qualified same-frame output/HUD validation and
    // isolated query-safe state. Never copies a stale or aliased surface.
    // No runtime caller currently establishes those qualifications.
    bool publishQualified(ID3D11DeviceContext* c,Texture* target,Texture* output,
                          std::uint64_t frame,DescReader describe) noexcept {
        if(!exactTarget(c,target,frame)||!output||!describe||output==target||
           output==before_.Get()||output==after_.Get()||output==depth_.Get()||
           output==motion_.Get()||output==hudSource_.Get()||!hudSourceCandidate())return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK||!belongs(output,d.Get()))return false;
        Microsoft::WRL::ComPtr<ID3D11Predicate> pred;BOOL value=FALSE;c->GetPredication(pred.GetAddressOf(),&value);
        if(pred)return false;
        D3D11_TEXTURE2D_DESC a{},b{};describe(target,&a);output->GetDesc(&b);
        if(!valid(a)||!valid(b)||a.Width!=b.Width||a.Height!=b.Height||
           a.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||a.Format!=b.Format||
           !(b.BindFlags&D3D11_BIND_UNORDERED_ACCESS))return false;
        // Require a clean OM at this final private boundary; never unbind
        // game targets as a side effect of the publication primitive.
        ID3D11RenderTargetView* views[8]{};Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
        c->OMGetRenderTargets(8,views,depth.GetAddressOf());bool bound=bool(depth);
        for(auto* v:views)if(v){bound=true;v->Release();}
        if(bound)return false;
        c->CopyResource(target,output);published_=true;
        return d->GetDeviceRemovedReason()==S_OK;
    }
    Texture* before()const noexcept{return state_==State::paired?before_.Get():nullptr;}
    Texture* after()const noexcept{return state_==State::paired?after_.Get():nullptr;}
    Texture* depth()const noexcept{return state_==State::paired?depth_.Get():nullptr;}
    Texture* motion()const noexcept{return state_==State::paired?motion_.Get():nullptr;}
    // This join is usable only while the original paired capture is current.
    // Caller must retire any submitted work before the capture is reused.
    bool prepareDisplayGuides(ID3D11DeviceContext* c,std::uint64_t frame,LatewarpDisplayGuides& pass,
                              LatewarpDisplayGuidePair& out)const noexcept {
        if(!pairedFrame(frame)||!before_)return false;
        D3D11_TEXTURE2D_DESC d{};before_->GetDesc(&d);
        return pass.submit(c,depth_.Get(),motion_.Get(),d.Width,d.Height,frame,out);
    }
    Seam seam()const noexcept{return seam_;}
    unsigned tailDraws()const noexcept{return tailDraws_;}
    bool tailOpaque()const noexcept{return opaque_;}
    // Raw input of a plausible single alpha-composite; not a semantic HUD proof.
    Texture* hudSourceCandidate()const noexcept {
        return state_==State::paired&&tailDraws_==1&&!opaque_&&sourceReady_?hudSource_.Get():nullptr;
    }
    bool premultiplied()const noexcept{return premultiplied_;}
    const std::array<unsigned char,32>& shaderHash()const noexcept{return shaderHash_;}
    void noteOpaque() noexcept {if(state_==State::candidate)opaque_=true;}
    void noteWrite(ID3D11Resource* r) noexcept {if(state_==State::candidate&&r==identity_.Get())opaque_=true;}
    void noteDraw(ID3D11DeviceContext* c,bool fullscreenLike,DescReader describe) noexcept {
        if(state_!=State::candidate||!c||!describe||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return;
        ID3D11RenderTargetView* views[8]{};
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> backView;
        c->OMGetRenderTargets(8,views,dsv.GetAddressOf());
        unsigned bound=0,slot=8;
        for(unsigned i=0;i<8;++i)if(views[i]){
            ++bound;Microsoft::WRL::ComPtr<ID3D11Resource> res;views[i]->GetResource(res.GetAddressOf());
            if(res.Get()==identity_.Get()){slot=i;backView=views[i];}views[i]->Release();
        }
        if(slot==8)return;
        if(tailDraws_!=0xffffffffu)++tailDraws_;
        if(tailDraws_!=1||opaque_||!fullscreenLike||bound!=1||slot!=0||dsv)return;
        D3D11_RENDER_TARGET_VIEW_DESC rv{};backView->GetDesc(&rv);
        if(rv.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||rv.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||rv.Texture2D.MipSlice)return;
        D3D11_TEXTURE2D_DESC dst{};describe(identity_.Get(),&dst);
        UINT n=0;c->RSGetViewports(&n,nullptr);if(n!=1)return;
        D3D11_VIEWPORT vp{};c->RSGetViewports(&n,&vp);
        if(vp.TopLeftX!=0.f||vp.TopLeftY!=0.f||vp.Width!=float(dst.Width)||vp.Height!=float(dst.Height))return;
        Microsoft::WRL::ComPtr<ID3D11BlendState> blend;FLOAT factors[4]{};UINT mask=0;
        c->OMGetBlendState(blend.GetAddressOf(),factors,&mask);if(!blend||!(mask&1u))return;
        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);const auto& b=bd.RenderTarget[0];
        if(bd.AlphaToCoverageEnable||!b.BlendEnable||b.BlendOp!=D3D11_BLEND_OP_ADD||
           (b.SrcBlend!=D3D11_BLEND_ONE&&b.SrcBlend!=D3D11_BLEND_SRC_ALPHA)||b.DestBlend!=D3D11_BLEND_INV_SRC_ALPHA||
           (b.RenderTargetWriteMask&7u)!=7u)return;
        ID3D11ShaderResourceView* inputs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
        c->PSGetShaderResources(0,D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT,inputs);
        unsigned count=0;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> source;
        for(unsigned i=0;i<D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;++i)if(inputs[i]){
            ++count;if(i==0)source=inputs[i];inputs[i]->Release();
        }
        if(count!=1||!source)return;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};source->GetDesc(&sv);
        if(sv.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)return;
        Microsoft::WRL::ComPtr<ID3D11Resource> res;Ptr tex;source->GetResource(res.GetAddressOf());
        if(!res||res.Get()==identity_.Get()||FAILED(res.As(&tex)))return;
        D3D11_TEXTURE2D_DESC src{};describe(tex.Get(),&src);
        Microsoft::WRL::ComPtr<ID3D11Device> dev;c->GetDevice(dev.GetAddressOf());
        if(!valid(src)||src.Format!=dst.Format||src.Width!=dst.Width||src.Height!=dst.Height||
           !dev||!belongs(tex.Get(),dev.Get())||!allocate(dev.Get(),src,hudSource_))return;
        c->CopyResource(hudSource_.Get(),tex.Get());sourceReady_=true;
        premultiplied_=b.SrcBlend==D3D11_BLEND_ONE;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        UINT bytes=UINT(shaderHash_.size());
        if(!ps||FAILED(ps->GetPrivateData(kWarpTailShaderTag,&bytes,shaderHash_.data()))||bytes!=shaderHash_.size())shaderHash_.fill(0);
    }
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
        identity_=scene;owner_=c;thread_=GetCurrentThreadId();frame_=frame;seam_=seam;state_=State::candidate;return true;
    }
    bool finish(ID3D11DeviceContext* c,Texture* backbuffer,std::uint64_t frame,DescReader describe) noexcept {
        if(state_!=State::candidate||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||!describe||!backbuffer||backbuffer!=identity_.Get()||frame!=frame_||owner_.Get()!=c||thread_!=GetCurrentThreadId()){
            invalidate();return false;
        }
        D3D11_TEXTURE2D_DESC a{},b{};describe(backbuffer,&a);after_->GetDesc(&b);
        if(!valid(a)||a.Width!=b.Width||a.Height!=b.Height||a.Format!=b.Format){invalidate();return false;}
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||!belongs(backbuffer,d.Get())||!belongs(after_.Get(),d.Get())){invalidate();return false;}
        c->CopyResource(after_.Get(),backbuffer);state_=State::paired;return true;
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
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;DWORD thread_{};
    Ptr identity_,before_,after_,depth_,motion_,hudSource_;unsigned tailDraws_{};bool opaque_{},sourceReady_{},premultiplied_{},published_{};std::array<unsigned char,32> shaderHash_{};std::uint64_t frame_{};Seam seam_{};State state_{};
};
}
