#include "hdr_pass.hpp"
#include "hdr_shader_source.hpp"
#include <d3dcompiler.h>
#include <cstring>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
constexpr char vertex[]=R"(
struct Output {float4 position:SV_Position;float2 uv:TEXCOORD0;};
Output main(uint id:SV_VertexID){
    Output o;float2 uv=float2((id<<1)&2,id&2);
    o.position=float4(uv*float2(2,-2)+float2(-1,1),0,1);o.uv=uv;return o;
}
)";
struct Tex {ComPtr<ID3D11Texture2D> resource;D3D11_TEXTURE2D_DESC desc{};};
template<class View> bool describe(View* v,ID3D11Device* expected,Tex& out) noexcept {
    if(!v)return false;
    ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
    if(!r||FAILED(r.As(&out.resource)))return false;
    out.resource->GetDesc(&out.desc);
    ComPtr<ID3D11Device> d;out.resource->GetDevice(d.GetAddressOf());
    return d.Get()==expected&&out.desc.Width&&out.desc.Height&&out.desc.ArraySize==1&&out.desc.SampleDesc.Count==1;
}
bool input(ID3D11ShaderResourceView* v,ID3D11Device* d,Tex& out,bool ui) noexcept {
    if(!describe(v,d,out))return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC x{};v->GetDesc(&x);
    if(x.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||x.Texture2D.MostDetailedMip!=0||x.Texture2D.MipLevels!=1)return false;
    return x.Format==DXGI_FORMAT_R16G16B16A16_FLOAT||x.Format==DXGI_FORMAT_R32G32B32A32_FLOAT||
        (ui&&x.Format==DXGI_FORMAT_R8G8B8A8_UNORM);
}
bool output(ID3D11RenderTargetView* v,ID3D11Device* d,Tex& out) noexcept {
    if(!describe(v,d,out))return false;
    D3D11_RENDER_TARGET_VIEW_DESC x{};v->GetDesc(&x);
    return x.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&x.Texture2D.MipSlice==0&&x.Format==DXGI_FORMAT_R16G16B16A16_FLOAT;
}
struct Restore {
    ID3D11DeviceContext1* context;
    ComPtr<ID3DDeviceContextState> previous;
    Restore(ID3D11DeviceContext1* c,ID3DDeviceContextState* scratch):context(c){c->SwapDeviceContextState(scratch,previous.GetAddressOf());}
    ~Restore(){context->ClearState();context->SwapDeviceContextState(previous.Get(),nullptr);}
};
}
HRESULT HdrPass::initialize(ID3D11DeviceContext* c) noexcept {
    if(context_||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    ComPtr<ID3D11DeviceContext1> ctx;if(FAILED(c->QueryInterface(IID_PPV_ARGS(ctx.GetAddressOf()))))return E_NOINTERFACE;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    ComPtr<ID3D11Device1> d1;if(FAILED(d.As(&d1)))return E_NOINTERFACE;
    auto level=d->GetFeatureLevel();if(level<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    ComPtr<ID3DDeviceContextState> state;
    HRESULT hr=d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,state.GetAddressOf());
    if(FAILED(hr))return hr;
    ComPtr<ID3DBlob> v,p;
    hr=D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,v.GetAddressOf(),nullptr);if(FAILED(hr))return hr;
    hr=D3DCompile(fc4HdrPixelSource,sizeof(fc4HdrPixelSource)-1,nullptr,nullptr,nullptr,"main","ps_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,p.GetAddressOf(),nullptr);if(FAILED(hr))return hr;
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    hr=d->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs.GetAddressOf());if(FAILED(hr))return hr;
    hr=d->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,ps.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxAnisotropy=1;sd.MaxLOD=D3D11_FLOAT32_MAX;
    ComPtr<ID3D11SamplerState> sampler;hr=d->CreateSamplerState(&sd,sampler.GetAddressOf());if(FAILED(hr))return hr;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=32;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;bd.Usage=D3D11_USAGE_DEFAULT;
    ComPtr<ID3D11Buffer> constants;hr=d->CreateBuffer(&bd,nullptr,constants.GetAddressOf());if(FAILED(hr))return hr;
    device_=d;context_=ctx;scratch_=state;vs_=vs;ps_=ps;sampler_=sampler;constants_=constants;owner_=GetCurrentThreadId();return S_OK;
}
HRESULT HdrPass::render(ID3D11ShaderResourceView* scene,ID3D11ShaderResourceView* ui,ID3D11RenderTargetView* dest,fc4::hdr::Settings settings) noexcept {
    if(!context_||GetCurrentThreadId()!=owner_||!fc4::hdr::valid(settings))return E_INVALIDARG;
    Tex a,b,o;
    if(!input(scene,device_.Get(),a,false)||!input(ui,device_.Get(),b,true)||!output(dest,device_.Get(),o))return E_INVALIDARG;
    if(a.resource.Get()==o.resource.Get()||b.resource.Get()==o.resource.Get())return E_INVALIDARG;
    if(a.desc.Width!=o.desc.Width||a.desc.Height!=o.desc.Height||b.desc.Width!=o.desc.Width||b.desc.Height!=o.desc.Height)return E_INVALIDARG;
    Restore restore(context_.Get(),scratch_.Get());
    context_->ClearState();
    const float data[]{settings.peak,settings.paperWhite,settings.uiWhite,settings.exposureEv,settings.blackClipNits,0,0,0};
    context_->UpdateSubresource(constants_.Get(),0,nullptr,data,0,0);
    D3D11_VIEWPORT vp{0,0,static_cast<float>(o.desc.Width),static_cast<float>(o.desc.Height),0,1};
    context_->RSSetViewports(1,&vp);
    context_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context_->VSSetShader(vs_.Get(),nullptr,0);context_->PSSetShader(ps_.Get(),nullptr,0);
    ID3D11ShaderResourceView* inputs[]{scene,ui};context_->PSSetShaderResources(0,2,inputs);
    auto sampler=sampler_.Get();context_->PSSetSamplers(0,1,&sampler);
    auto cb=constants_.Get();context_->PSSetConstantBuffers(0,1,&cb);
    context_->OMSetRenderTargets(1,&dest,nullptr);
    context_->Draw(3,0);
    return device_->GetDeviceRemovedReason();
}
}
