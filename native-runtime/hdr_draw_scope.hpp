#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>

namespace fc4native {
// Narrow immediate-context fullscreen scope. Capture is read-only and can
// fail before any mutation. Host must prove an inactive query/SO boundary,
// serialize use, and suppress any game hooks for the private draw.
class HdrDrawScope {
    using Context = ID3D11DeviceContext1;
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Context* c_;
    bool active_{};
    Ptr<ID3D11VertexShader> vs_;
    Ptr<ID3D11PixelShader> ps_;
    Ptr<ID3D11InputLayout> layout_;
    D3D11_PRIMITIVE_TOPOLOGY topology_{};
    Ptr<ID3D11RasterizerState> rs_;
    D3D11_VIEWPORT vp_[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT vpCount_{D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE};
    Ptr<ID3D11BlendState> blend_;
    FLOAT factor_[4]{};
    UINT sampleMask_{};
    Ptr<ID3D11DepthStencilState> depth_;
    UINT stencilRef_{};
    ID3D11RenderTargetView* rt_[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    UINT rtCount_{};
    Ptr<ID3D11DepthStencilView> dsv_;
    ID3D11ShaderResourceView* inputs_[2]{};
    Ptr<ID3D11SamplerState> sampler_;
    Ptr<ID3D11Buffer> cb_;
    UINT first_{}, count_{};
    Ptr<ID3D11Predicate> predicate_;
    BOOL predicateValue_{};

    template<class T, size_t N> static bool releaseAny(T* (&v)[N]) noexcept {
        bool any=false;
        for(auto*& p:v) if(p){any=true;p->Release();p=nullptr;}
        return any;
    }
    template<class Get> static bool outputReadAlias(Get get, IUnknown* outIdentity) noexcept {
        ID3D11ShaderResourceView* views[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
        get(views);
        bool alias=false;
        for(auto* v:views) if(v){
            Ptr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
            // Canonical IUnknown identity, not a raw pointer across interfaces.
            Ptr<IUnknown> a;
            if(!r||FAILED(r.As(&a))||a.Get()==outIdentity)
                alias=true;
            v->Release();
        }
        return alias;
    }
public:
    explicit HdrDrawScope(Context* c) noexcept:c_(c){}
    HdrDrawScope(const HdrDrawScope&)=delete;
    HdrDrawScope& operator=(const HdrDrawScope&)=delete;
    bool capture(ID3D11Resource* out, UINT uavCount, bool cbOffsets) noexcept {
        if(!c_||!out||active_|| (uavCount!=8&&uavCount!=64))return false;
        // A private draw may not implicitly unbind unrelated SRVs. Checking
        // all stages also covers high slots beyond the two used by HDR.
        Ptr<IUnknown> outIdentity;
        if(FAILED(out->QueryInterface(IID_PPV_ARGS(outIdentity.GetAddressOf()))))return false;
        constexpr UINT n=D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;
        if(outputReadAlias([&](auto v){c_->VSGetShaderResources(0,n,v);},outIdentity.Get())||
           outputReadAlias([&](auto v){c_->PSGetShaderResources(0,n,v);},outIdentity.Get())||
           outputReadAlias([&](auto v){c_->GSGetShaderResources(0,n,v);},outIdentity.Get())||
           outputReadAlias([&](auto v){c_->HSGetShaderResources(0,n,v);},outIdentity.Get())||
           outputReadAlias([&](auto v){c_->DSGetShaderResources(0,n,v);},outIdentity.Get())||
           outputReadAlias([&](auto v){c_->CSGetShaderResources(0,n,v);},outIdentity.Get()))return false;
        ID3D11UnorderedAccessView* uav[64]{};
        c_->CSGetUnorderedAccessViews(0,uavCount,uav);
        if(releaseAny(uav))return false;
        c_->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,0,uavCount,uav);
        if(releaseAny(uav))return false;
        ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
        c_->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
        if(releaseAny(so))return false;
        // Refuse tessellation/geometry and dynamic linkage, rather than
        // disabling a complex pipeline or losing its class-instance state.
        Ptr<ID3D11GeometryShader> gs;Ptr<ID3D11HullShader> hs;Ptr<ID3D11DomainShader> ds;
        c_->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        c_->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c_->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        if(gs||hs||ds)return false;
        ID3D11ClassInstance* classes[256]{};UINT num=256;
        c_->VSGetShader(vs_.GetAddressOf(),classes,&num);
        if(releaseAny(classes)||num)return false;
        num=256;
        c_->PSGetShader(ps_.GetAddressOf(),classes,&num);
        if(releaseAny(classes)||num)return false;
        c_->PSGetConstantBuffers1(0,1,cb_.GetAddressOf(),&first_,&count_);
        if(cb_&&(!cbOffsets&&(first_!=0||count_!=4096)))return false;
        if(cb_&&(first_%16||count_%16||count_>4096))return false;
        c_->IAGetInputLayout(layout_.GetAddressOf());
        c_->IAGetPrimitiveTopology(&topology_);
        c_->RSGetState(rs_.GetAddressOf());c_->RSGetViewports(&vpCount_,vp_);
        c_->OMGetBlendState(blend_.GetAddressOf(),factor_,&sampleMask_);
        c_->OMGetDepthStencilState(depth_.GetAddressOf(),&stencilRef_);
        c_->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,rt_,dsv_.GetAddressOf());
        for(UINT i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i)if(rt_[i])rtCount_=i+1;
        c_->PSGetShaderResources(0,2,inputs_);
        c_->PSGetSamplers(0,1,sampler_.GetAddressOf());
        c_->GetPredication(predicate_.GetAddressOf(),&predicateValue_);
        return true;
    }
    void begin() noexcept {
        active_=true;
        c_->SetPredication(nullptr,FALSE);
        c_->OMSetRenderTargets(0,nullptr,nullptr);
    }
    ~HdrDrawScope(){
        if(active_){
            ID3D11ShaderResourceView* empty[2]{};
            c_->PSSetShaderResources(0,2,empty);
            c_->OMSetRenderTargets(rtCount_,rt_,dsv_.Get());
            c_->PSSetShaderResources(0,2,inputs_);
            auto* sm=sampler_.Get();c_->PSSetSamplers(0,1,&sm);
            auto* b=cb_.Get();
            if(b&&(first_!=0||count_!=4096))c_->PSSetConstantBuffers1(0,1,&b,&first_,&count_);
            else c_->PSSetConstantBuffers(0,1,&b);
            c_->VSSetShader(vs_.Get(),nullptr,0);c_->PSSetShader(ps_.Get(),nullptr,0);
            c_->IASetInputLayout(layout_.Get());c_->IASetPrimitiveTopology(topology_);
            c_->RSSetState(rs_.Get());c_->RSSetViewports(vpCount_,vp_);
            c_->OMSetBlendState(blend_.Get(),factor_,sampleMask_);
            c_->OMSetDepthStencilState(depth_.Get(),stencilRef_);
            c_->SetPredication(predicate_.Get(),predicateValue_);
        }
        releaseAny(rt_);releaseAny(inputs_);
    }
};
}
