#pragma once
#include "latewarp_compute_scope.hpp"
#include <d3dcompiler.h>
namespace fc4direct {
// Experimental affine HDR transport. Only already-linear scRGB, with a
// proven bounded range [-2,14], may use it. No tone mapping or gamut change.
// A failed domain check poisons the pixel; qualification must reject it.
// Never use this pass on a live game surface without range/ABI qualification.
inline constexpr char warpHdrRangeShader[]=R"(
Texture2D<float4> Source : register(t0);
RWTexture2D<float4> Result : register(u0);
[numthreads(8,8,1)]
void main(uint3 id:SV_DispatchThreadID){
    uint w,h;Result.GetDimensions(w,h);
    if(id.x>=w||id.y>=h)return;
    float4 c=Source.Load(int3(id.xy,0));
#if ENCODE
    bool valid=all(isfinite(c))&&all(c.rgb>=-2.0)&&all(c.rgb<=14.0)&&c.a==1.0;
    float3 rgb=(c.rgb+2.0)/16.0;
#else
    bool valid=all(isfinite(c))&&all(c.rgb>=0.0)&&all(c.rgb<=1.0)&&c.a>=0.0&&c.a<=1.0;
    float3 rgb=c.rgb*16.0-2.0;
#endif
    Result[id.xy]=valid?float4(rgb,c.a):float4(asfloat(0x7fc00000),asfloat(0x7fc00000),asfloat(0x7fc00000),asfloat(0x7fc00000));
}
)";
class LatewarpHdrRange final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    bool submit(ID3D11DeviceContext* c,Texture* src,bool encode,Ptr& out) noexcept {
        if(out||!c||!src||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d,owner;c->GetDevice(d.GetAddressOf());src->GetDevice(owner.GetAddressOf());
        if(!d||d.Get()!=owner.Get()||d->GetDeviceRemovedReason()!=S_OK)return false;
        D3D11_TEXTURE2D_DESC a{};src->GetDesc(&a);
        if(!a.Width||!a.Height||a.Width>16384||a.Height>16384||a.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
           a.MipLevels!=1||a.ArraySize!=1||a.SampleDesc.Count!=1||a.SampleDesc.Quality||
           a.Usage!=D3D11_USAGE_DEFAULT||!(a.BindFlags&D3D11_BIND_SHADER_RESOURCE))return false;
        UINT support=0;if(FAILED(d->CheckFormatSupport(a.Format,&support))||!(support&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW))return false;
        if(device_.Get()!=d.Get()){for(auto& v:shader_)v.Reset();device_=d;}
        auto& shader=shader_[encode?1:0];
        if(!shader){
            const D3D_SHADER_MACRO defs[]={{"ENCODE",encode?"1":"0"},{nullptr,nullptr}};
            Microsoft::WRL::ComPtr<ID3DBlob> code;
            if(FAILED(D3DCompile(warpHdrRangeShader,sizeof(warpHdrRangeShader)-1,nullptr,defs,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code||
               FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf())))return false;
        }
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> read;
        if(FAILED(d->CreateShaderResourceView(src,nullptr,read.GetAddressOf())))return false;
        D3D11_TEXTURE2D_DESC dst{};dst.Width=a.Width;dst.Height=a.Height;dst.Format=a.Format;
        dst.MipLevels=dst.ArraySize=dst.SampleDesc.Count=1;dst.Usage=D3D11_USAGE_DEFAULT;
        dst.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        Ptr result;Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> write;
        if(FAILED(d->CreateTexture2D(&dst,nullptr,result.GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(result.Get(),nullptr,write.GetAddressOf())))return false;
        LatewarpComputeScope<1> scope(c);
        if(scope.n>256||scope.conflicts(src,src))return false;
        auto* srv=read.Get();auto* uav=write.Get();
        scope.changed=true;c->CSSetShaderResources(0,1,&srv);c->CSSetUnorderedAccessViews(0,1,&uav,nullptr);
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> actual;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> actualWrite;
        c->CSGetShaderResources(0,1,actual.GetAddressOf());c->CSGetUnorderedAccessViews(0,1,actualWrite.GetAddressOf());
        if(actual.Get()!=srv||actualWrite.Get()!=uav)return false;
        c->CSSetShader(shader.Get(),nullptr,0);c->Dispatch((a.Width+7)/8,(a.Height+7)/8,1);
        if(d->GetDeviceRemovedReason()!=S_OK)return false;
        out=result;return true;
    }
private:
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_[2];
};
}
