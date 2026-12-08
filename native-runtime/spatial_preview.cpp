#include "spatial_preview.hpp"
#include "../src/render_geometry.hpp"
#include <d3dcompiler.h>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
constexpr char vertex[]=R"(
struct O{float4 p:SV_Position;float2 uv:TEXCOORD0;};
O main(uint i:SV_VertexID){O o;o.uv=float2((i<<1)&2,i&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}
)";
constexpr char pixel[]=R"(
Texture2D<float4> Scene:register(t0);
SamplerState LinearClamp:register(s0);
float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target{return Scene.SampleLevel(LinearClamp,uv,0);}
)";
bool describe(ID3D11Resource* r,D3D11_TEXTURE2D_DESC& d,ComPtr<IUnknown>& id) noexcept {
    ComPtr<ID3D11Texture2D> t;
    if(!r||FAILED(r->QueryInterface(IID_PPV_ARGS(t.GetAddressOf())))||FAILED(t.As(&id)))return false;
    t->GetDesc(&d);
    return d.Width&&d.Height&&d.ArraySize==1&&d.MipLevels==1&&d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&(d.Format==DXGI_FORMAT_B8G8R8A8_UNORM||d.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS);
}
bool target(ID3D11RenderTargetView* v,D3D11_TEXTURE2D_DESC& d,ComPtr<IUnknown>& id) noexcept {
    if(!v)return false;D3D11_RENDER_TARGET_VIEW_DESC vd{};v->GetDesc(&vd);
    if(vd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice||vd.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)return false;
    ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());return describe(r.Get(),d,id);
}
bool backbuffer(IDXGISwapChain* chain,D3D11_TEXTURE2D_DESC& d,ComPtr<IUnknown>& id) noexcept {
    ComPtr<ID3D11Texture2D> tex;
    return chain&&SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(tex.GetAddressOf())))&&describe(tex.Get(),d,id);
}
bool geometry(const D3D11_TEXTURE2D_DESC& a,const D3D11_TEXTURE2D_DESC& b) noexcept {
    return a.Width>=64&&a.Height>=64&&UINT64(a.Width)*3==UINT64(b.Width)*2&&UINT64(a.Height)*3==UINT64(b.Height)*2;
}
bool unpredicated(ID3D11DeviceContext* c) noexcept {
    ComPtr<ID3D11Predicate> p;BOOL v=FALSE;c->GetPredication(p.GetAddressOf(),&v);return !p;
}
struct Restore {
    ID3D11DeviceContext1* c;ComPtr<ID3DDeviceContextState> old;
    Restore(ID3D11DeviceContext1* ctx,ID3DDeviceContextState* state):c(ctx){c->SwapDeviceContextState(state,old.GetAddressOf());}
    ~Restore(){c->ClearState();c->SwapDeviceContextState(old.Get(),nullptr);}
};
}
HRESULT SpatialPreview::initialize(ID3D11Device* d) noexcept {
    if(device_&&device_.Get()!=d)return E_INVALIDARG;
    if(attempted_)return failed_?E_FAIL:S_OK;
    attempted_=failed_=true;ComPtr<ID3D11Device1> d1;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(d1.GetAddressOf()))))return E_NOINTERFACE;
    auto level=d->GetFeatureLevel();if(level<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    auto hr=d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,scratch_.GetAddressOf());
    if(FAILED(hr))return hr;
    ComPtr<ID3DBlob> v,p;
    if(FAILED(hr=D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,v.GetAddressOf(),nullptr))||
       FAILED(hr=D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,p.GetAddressOf(),nullptr))||
       FAILED(hr=d->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs_.GetAddressOf()))||
       FAILED(hr=d->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,ps_.GetAddressOf())))return hr;
    D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxAnisotropy=1;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxLOD=D3D11_FLOAT32_MAX;
    if(FAILED(hr=d->CreateSamplerState(&sd,sampler_.GetAddressOf())))return hr;
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
    if(FAILED(hr=d->CreateRasterizerState(&rd,raster_.GetAddressOf())))return hr;
    device_=d;failed_=false;return S_OK;
}
bool SpatialPreview::observeProducer(ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT64 ordinal) noexcept {
    return observeProducerImpl(c,chain,ordinal,false);
}
bool SpatialPreview::observeProducerImpl(ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT64 ordinal,bool privateQuality) noexcept {
    bump(0);source_.Reset();privateSource_.Reset();producerOrdinal_=0;
    if(used_||!c||!chain||!ordinal||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||!unpredicated(c))return false;
    ComPtr<ID3D11RenderTargetView> rt;c->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
    D3D11_TEXTURE2D_DESC a{},b{};ComPtr<IUnknown> source,back;
    if(!target(rt.Get(),a,source)||!backbuffer(chain,b,back)||source.Get()==back.Get()||
       !(privateQuality?fc4::qualityRenderGeometry(a.Width,a.Height,b.Width,b.Height):geometry(a,b))){bump(2);return false;}
    // Ensure the source isn't a different chain's backbuffer.
    ComPtr<IDXGIResource> dxgi;DXGI_USAGE usage=0;
    if(FAILED(source.As(&dxgi))||FAILED(dxgi->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER)){bump(2);return false;}
    source_=source;producerOrdinal_=ordinal;bump(1);return true;
}
bool SpatialPreview::observePrivateProducer(ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT64 ordinal,
    ID3D11ShaderResourceView* privateColor,bool publicationVerified) noexcept {
    // Consume any prior candidate even when the new explicit contract fails.
    source_.Reset();privateSource_.Reset();producerOrdinal_=0;
    if(!publicationVerified||!privateColor||!observeProducerImpl(c,chain,ordinal,true))return false;
    auto rejectPrivate=[&]() noexcept {source_.Reset();producerOrdinal_=0;return false;};
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};privateColor->GetDesc(&sv);
    if(sv.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
       sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)return rejectPrivate();
    ComPtr<ID3D11Resource> resource;privateColor->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Device> device,owner;c->GetDevice(device.GetAddressOf());privateColor->GetDevice(owner.GetAddressOf());
    D3D11_TEXTURE2D_DESC a{},b{};ComPtr<IUnknown> id,back;
    if(!device||device.Get()!=owner.Get()||!describe(resource.Get(),a,id)||!backbuffer(chain,b,back)||
       a.Width!=b.Width||a.Height!=b.Height||a.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
       a.Usage!=D3D11_USAGE_DEFAULT||a.CPUAccessFlags||a.MiscFlags||
       a.BindFlags!=(D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE)||
       id.Get()==source_.Get()||id.Get()==back.Get())return rejectPrivate();
    ComPtr<IDXGIResource> dxgi;DXGI_USAGE usage{};
    if(FAILED(id.As(&dxgi))||FAILED(dxgi->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return rejectPrivate();
    privateSource_=privateColor;return true;
}
HRESULT SpatialPreview::replace(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT64 ordinal) noexcept {
    bump(3);
    // Consume the producer on every attempted publication, including rejects.
    // A later call must never reuse evidence from a rejected consumer.
    auto sourceIdentity=source_;auto privateSource=std::move(privateSource_);const auto producerOrdinal=producerOrdinal_;
    source_.Reset();producerOrdinal_=0;
    if(device_&&device_.Get()!=d)return E_INVALIDARG;
    if(!d||!c||!chain||!sourceIdentity||used_||!ordinal||ordinal!=producerOrdinal+1||!unpredicated(c))return reject(4);
    ComPtr<ID3D11DeviceContext1> ctx;ComPtr<ID3D11Device> owner;
    c->GetDevice(owner.GetAddressOf());if(owner.Get()!=d||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||FAILED(c->QueryInterface(IID_PPV_ARGS(ctx.GetAddressOf()))))return reject(5);
    ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    ComPtr<ID3D11RenderTargetView> targets[8];for(UINT i=0;i<8;++i)targets[i].Attach(raw[i]);
    if(!targets[0])return reject(6);for(UINT i=1;i<8;++i)if(targets[i])return reject(6);
    if(depth){ComPtr<ID3D11DepthStencilState> state;UINT ref=0;c->OMGetDepthStencilState(state.GetAddressOf(),&ref);
        D3D11_DEPTH_STENCIL_DESC desc{};if(!state)return reject(6);state->GetDesc(&desc);
        if(desc.StencilEnable||(desc.DepthEnable&&(desc.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ZERO||desc.DepthFunc!=D3D11_COMPARISON_ALWAYS)))return reject(6);}
    // The original PS is a pure texture sample, but output-merger state
    // can still change its meaning. Never replace a blended/masked write
    // with the scratch context's default full-channel overwrite.
    ComPtr<ID3D11BlendState> blend;FLOAT factor[4]{};UINT mask=0;
    c->OMGetBlendState(blend.GetAddressOf(),factor,&mask);
    if(!(mask&1u))return reject(6); // verified single-sample target
    if(blend){
        D3D11_BLEND_DESC desc{};blend->GetDesc(&desc);
        if(desc.AlphaToCoverageEnable||desc.RenderTarget[0].BlendEnable||
           desc.RenderTarget[0].RenderTargetWriteMask!=D3D11_COLOR_WRITE_ENABLE_ALL)return reject(6);
        ComPtr<ID3D11BlendState1> blend1;
        if(SUCCEEDED(blend.As(&blend1))){
            D3D11_BLEND_DESC1 extended{};blend1->GetDesc1(&extended);
            if(extended.RenderTarget[0].LogicOpEnable)return reject(6);
        }
    }
    // Reject output-merger UAVs and stream-output state; don't replace draws
    // with side effects beyond the sole verified RTV.
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT-1]{};
    const UINT slots=d->GetFeatureLevel()>=D3D_FEATURE_LEVEL_11_1?D3D11_1_UAV_SLOT_COUNT:D3D11_PS_CS_UAV_REGISTER_COUNT;
    c->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,1,slots-1,uavs);
    bool sideEffects=false;for(auto* u:uavs)if(u){sideEffects=true;u->Release();}
    ID3D11Buffer* so[4]{};c->SOGetTargets(4,so);for(auto* v:so)if(v){sideEffects=true;v->Release();}
    if(sideEffects)return reject(7);
    ComPtr<ID3D11ShaderResourceView> srv;c->PSGetShaderResources(0,1,srv.GetAddressOf());
    if(!srv)return reject(8);D3D11_SHADER_RESOURCE_VIEW_DESC sv{};srv->GetDesc(&sv);
    if(sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1||sv.Format!=DXGI_FORMAT_B8G8R8A8_UNORM)return reject(8);
    ComPtr<ID3D11Resource> resource;srv->GetResource(resource.GetAddressOf());
    D3D11_TEXTURE2D_DESC a{},b{},actual{};ComPtr<IUnknown> in,out,back;
    if(!describe(resource.Get(),a,in)||!target(targets[0].Get(),b,out)||!backbuffer(chain,actual,back)||
       in.Get()!=sourceIdentity.Get()||out.Get()!=back.Get()||in.Get()==out.Get()||
       !(privateSource?fc4::qualityRenderGeometry(a.Width,a.Height,b.Width,b.Height):geometry(a,b)))return reject(9);
    if(privateSource){
        // Recheck the actual output-sized private source on the consumer.
        // The native t0 identity/adjacency join above remains mandatory.
        ComPtr<ID3D11Resource> r;privateSource->GetResource(r.GetAddressOf());
        D3D11_TEXTURE2D_DESC p{};ComPtr<IUnknown> id;
        ComPtr<ID3D11Device> owner;privateSource->GetDevice(owner.GetAddressOf());
        if(owner.Get()!=d||!describe(r.Get(),p,id)||p.Width!=b.Width||p.Height!=b.Height||
           id.Get()==in.Get()||id.Get()==out.Get())return reject(9);
    }
    auto hr=initialize(d);if(FAILED(hr)){bump(10);return hr;}
    // No changes until every prerequisite has passed. Restore all game state
    // before returning; the original HUD draws still execute afterwards.
    Restore restore(ctx.Get(),scratch_.Get());ctx->ClearState();
    D3D11_VIEWPORT vp{0,0,float(b.Width),float(b.Height),0,1};ctx->RSSetViewports(1,&vp);ctx->RSSetState(raster_.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs_.Get(),nullptr,0);ctx->PSSetShader(ps_.Get(),nullptr,0);
    auto* s=privateSource?privateSource.Get():srv.Get();ctx->PSSetShaderResources(0,1,&s);
    auto* sampler=sampler_.Get();ctx->PSSetSamplers(0,1,&sampler);
    auto* t=targets[0].Get();ctx->OMSetRenderTargets(1,&t,nullptr);
    ctx->Draw(3,0);used_=true;bump(11);return S_OK;
}
std::string SpatialPreview::stats()const {
    constexpr const char* names[]{"producer_seen","producer_accepted","producer_resource_rejected","blit_seen","provenance_rejected","context_rejected","output_depth_rejected","side_effects_rejected","srv_rejected","identity_geometry_rejected","init_failed","drawn"};
    std::string out="{";for(unsigned i=0;i<stats_.size();++i){if(i)out+=',';out+='"';out+=names[i];out+="\":"+std::to_string(stats_[i]);}return out+"}";
}
}
