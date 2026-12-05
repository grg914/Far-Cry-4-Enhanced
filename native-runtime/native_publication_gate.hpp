#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <utility>
namespace fc4native {
// Selected render-owner only. The prior successful native publication is a
// necessary runtime corroboration of an explicitly pre-selected chain, NOT
// selection before use, complete write provenance or actual raster proof.
class NativePublicationGate {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    Identity source_;
    UINT64 ordinal_{};
    UINT inspected_{};
    bool ready_{},seenCompose_{},matched_{},ambiguous_{};
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    static bool extent(ID3D11Texture2D* t,D3D11_TEXTURE2D_DESC& d) noexcept {
        if(!t)return false;t->GetDesc(&d);
        return d.Width&&d.Height&&d.MipLevels==1&&d.ArraySize==1&&d.SampleDesc.Count==1&&
            !d.SampleDesc.Quality&&d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags;
    }
    static Identity viewIdentity(ID3D11View* view,DXGI_FORMAT fmt,const D3D11_TEXTURE2D_DESC& wanted,bool nonBackbuffer) noexcept {
        if(!view)return {};
        Ptr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        Ptr<ID3D11Texture2D> t;D3D11_TEXTURE2D_DESC d{};
        if(!r||FAILED(r.As(&t))||!extent(t.Get(),d)||d.Width!=wanted.Width||d.Height!=wanted.Height||
            (d.Format!=fmt&&!(fmt==DXGI_FORMAT_B8G8R8A8_UNORM&&d.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS)&&
            !(fmt==DXGI_FORMAT_R8_UNORM&&d.Format==DXGI_FORMAT_R8_TYPELESS)))return {};
        if(nonBackbuffer){
            Ptr<IDXGIResource> dx;DXGI_USAGE usage{};
            if(FAILED(r.As(&dx))||FAILED(dx->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return {};
        }
        Identity id;if(FAILED(r.As(&id)))return {};return id;
    }
    static Identity rtv(ID3D11RenderTargetView* v,DXGI_FORMAT fmt,const D3D11_TEXTURE2D_DESC& d,bool nonBackbuffer) noexcept {
        if(!v)return {};
        D3D11_RENDER_TARGET_VIEW_DESC desc{};v->GetDesc(&desc);
        if(desc.Format!=fmt||desc.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||desc.Texture2D.MipSlice)return {};
        return viewIdentity(v,fmt,d,nonBackbuffer);
    }
    static Identity srv(ID3D11ShaderResourceView* v,const D3D11_TEXTURE2D_DESC& d) noexcept {
        if(!v)return {};
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};v->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||desc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           desc.Texture2D.MostDetailedMip||desc.Texture2D.MipLevels!=1)return {};
        return viewIdentity(v,desc.Format,d,true);
    }
    static bool bindings(ID3D11DeviceContext* c,std::array<Ptr<ID3D11RenderTargetView>,8>& views,UINT wanted) noexcept {
        if(!c)return false;
        Ptr<ID3D11Predicate> pred;c->GetPredication(pred.GetAddressOf(),nullptr);
        if(pred)return false;
        ID3D11RenderTargetView* raw[8]{};Ptr<ID3D11DepthStencilView> depth;
        c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
        bool valid=!depth;
        for(UINT i=0;i<8;++i){views[i].Attach(raw[i]);valid=valid&&(bool(views[i])==(i<wanted));}
        return valid;
    }
public:
    bool ready() const noexcept{return ready_;}
    bool inspect() noexcept {
        if(inspected_>=16384){ambiguous_=true;ready_=false;source_.Reset();return false;}
        ++inspected_;return true;
    }
    // Both calls receive the exact selected chain's current backbuffer,
    // borrowed for this call only. Never retain a backbuffer reference.
    bool compose(ID3D11DeviceContext* c,ID3D11Texture2D* back,UINT64 ordinal) noexcept {
        source_.Reset();ordinal_=0;
        if(seenCompose_){ambiguous_=true;ready_=false;return false;}
        seenCompose_=true;
        D3D11_TEXTURE2D_DESC d{};Identity backId;
        std::array<Ptr<ID3D11RenderTargetView>,8> views;
        if(!ordinal||!extent(back,d)||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
           FAILED(back->QueryInterface(IID_PPV_ARGS(backId.GetAddressOf())))||!bindings(c,views,2))return false;
        auto color=rtv(views[0].Get(),d.Format,d,true);
        auto luma=rtv(views[1].Get(),DXGI_FORMAT_R8_UNORM,d,true);
        if(!color||!luma||color.Get()==backId.Get()||luma.Get()==backId.Get()||color.Get()==luma.Get())return false;
        source_=std::move(color);ordinal_=ordinal;return true;
    }
    bool blit(ID3D11DeviceContext* c,ID3D11Texture2D* back,UINT64 ordinal) noexcept {
        auto source=std::move(source_);const auto prior=ordinal_;ordinal_=0;
        if(!source||!prior||ordinal<=prior||ordinal-prior!=1||ambiguous_)return false;
        D3D11_TEXTURE2D_DESC d{};Identity backId;
        std::array<Ptr<ID3D11RenderTargetView>,8> views;
        if(!extent(back,d)||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
           FAILED(back->QueryInterface(IID_PPV_ARGS(backId.GetAddressOf())))||!bindings(c,views,1))return false;
        Ptr<ID3D11ShaderResourceView> input;c->PSGetShaderResources(0,1,input.GetAddressOf());
        auto from=srv(input.Get(),d);auto to=rtv(views[0].Get(),d.Format,d,false);
        matched_=from&&to&&from.Get()==source.Get()&&to.Get()==backId.Get()&&from.Get()!=to.Get();
        return matched_;
    }
    void present(bool selectedOrdinarySuccess) noexcept {
        ready_=selectedOrdinarySuccess&&matched_&&!ambiguous_;
        source_.Reset();ordinal_=0;inspected_=0;seenCompose_=matched_=ambiguous_=false;
    }
};
}
