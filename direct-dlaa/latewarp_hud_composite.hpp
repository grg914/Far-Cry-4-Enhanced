#pragma once
#include "latewarp_compute_scope.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
namespace fc4direct {
// SDR UNORM and separately selected display-linear scRGB FP16.
// Caller supplies already-qualified same-frame private scene and UI.
// FP16 is NOT proof of scRGB: no color-space inference, alpha inference,
// tone mapping, paper-white scaling, scene warp, NGX or Present.
// A submitted result is not proof of GPU retirement; caller must synchronize
// before crossing queues or reading on the CPU. Not connected to Dunia yet.
inline constexpr char latewarpHudCompositeShader[]=R"(
Texture2D<float4> WarpedScene : register(t0);
Texture2D<float4> FixedUi : register(t1);
#if HDR_SCRGB
RWTexture2D<float4> Result : register(u0);
#else
RWTexture2D<unorm float4> Result : register(u0);
#endif
[numthreads(8,8,1)]
void main(uint3 tid:SV_DispatchThreadID) {
    uint w,h; Result.GetDimensions(w,h);
    if(tid.x>=w||tid.y>=h)return;
    float4 s=WarpedScene.Load(int3(tid.xy,0));
    float4 u=FixedUi.Load(int3(tid.xy,0));
#if PREMULTIPLIED
    float3 rgb=u.rgb+s.rgb*(1.0-u.a);
#else
    float3 rgb=u.rgb*u.a+s.rgb*(1.0-u.a);
#endif
#if HDR_SCRGB
    // Both inputs already use the same display-linear scRGB units.
    // Preserve signed gamut components and highlights above reference white.
    Result[tid.xy]=float4(rgb,1.0);
#else
    Result[tid.xy]=float4(saturate(rgb),1.0);
#endif
}
)";
class LatewarpHudComposite final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    // SDR SRVs decode RGBA or BGRA into logical RGBA; output is always
    // RGBA8 UNORM (no BGRA typed UAV assumption). No sRGB reinterpretation.
    // Return a newly allocated private output, never modify inputs.
    // Context/thread ownership and absence of pending queries are the caller's
    // responsibility. Never call from a game hook until the live contract is proven.
    bool submit(ID3D11DeviceContext* c,Texture* scene,Texture* ui,bool premultiplied,Ptr& out) noexcept {
        return submitImpl(c,scene,ui,premultiplied,false,out);
    }
    // Explicit private HDR contract: both surfaces already display-linear
    // scRGB (80 nits = 1), finite representable RGB, alpha in [0,1],
    // opaque scene; UI RGB is straight or premultiplied as specified.
    // Caller must establish these facts, not infer them from DXGI format.
    bool submitScRgb(ID3D11DeviceContext* c,Texture* scene,Texture* ui,bool premultiplied,Ptr& out) noexcept {
        return submitImpl(c,scene,ui,premultiplied,true,out);
    }
private:
    bool submitImpl(ID3D11DeviceContext* c,Texture* scene,Texture* ui,bool premultiplied,bool hdr,Ptr& out) noexcept {
        if(out||!c||!scene||!ui||scene==ui||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK)return false;
        D3D11_TEXTURE2D_DESC a{},b{};scene->GetDesc(&a);ui->GetDesc(&b);
        const auto format=hdr?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
        if(!valid(a,hdr)||!valid(b,hdr)||a.Width!=b.Width||a.Height!=b.Height||!belongs(scene,d.Get())||!belongs(ui,d.Get()))return false;
        UINT support=0;if(FAILED(d->CheckFormatSupport(format,&support))||!(support&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW))return false;
        const unsigned variant=(hdr?2u:0u)+(premultiplied?1u:0u);
        if(!prepare(d.Get(),variant))return false;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s[2];
        if(FAILED(d->CreateShaderResourceView(scene,nullptr,s[0].GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(ui,nullptr,s[1].GetAddressOf())))return false;
        D3D11_TEXTURE2D_DESC dst{};dst.Width=a.Width;dst.Height=a.Height;dst.Format=format;
        dst.MipLevels=dst.ArraySize=dst.SampleDesc.Count=1;dst.Usage=D3D11_USAGE_DEFAULT;
        dst.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        Ptr output;Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> u;
        if(FAILED(d->CreateTexture2D(&dst,nullptr,output.GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(output.Get(),nullptr,u.GetAddressOf())))return false;
        // Only CS shader/class instances, SRV0/1 and UAV0 are touched.
        // New output cannot alias existing views. Reject if D3D11 drops
        // either input because it was bound for writing, without dispatch.
        LatewarpComputeScope<1> scope(c);
        if(scope.n>256||scope.conflicts(scene,ui))return false;
        ID3D11ShaderResourceView* reads[]{s[0].Get(),s[1].Get()};
        ID3D11UnorderedAccessView* write=u.Get();
        scope.changed=true;c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,1,&write,nullptr);
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> actual[2];
        c->CSGetShaderResources(0,1,actual[0].GetAddressOf());c->CSGetShaderResources(1,1,actual[1].GetAddressOf());
        if(actual[0].Get()!=reads[0]||actual[1].Get()!=reads[1])return false;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> actualWrite;c->CSGetUnorderedAccessViews(0,1,actualWrite.GetAddressOf());
        if(actualWrite.Get()!=write)return false;
        c->CSSetShader(shader_[variant].Get(),nullptr,0);
        c->Dispatch((a.Width+7)/8,(a.Height+7)/8,1);
        if(d->GetDeviceRemovedReason()!=S_OK)return false;
        out=output;return true;
    }
    static bool valid(const D3D11_TEXTURE2D_DESC& a,bool hdr) noexcept {
        return a.Width&&a.Height&&a.Width<=16384&&a.Height<=16384&&a.MipLevels==1&&a.ArraySize==1&&
            a.SampleDesc.Count==1&&!a.SampleDesc.Quality&&(hdr?a.Format==DXGI_FORMAT_R16G16B16A16_FLOAT:
                (a.Format==DXGI_FORMAT_R8G8B8A8_UNORM||a.Format==DXGI_FORMAT_B8G8R8A8_UNORM))&&
            a.Usage==D3D11_USAGE_DEFAULT&&(a.BindFlags&D3D11_BIND_SHADER_RESOURCE);
    }
    static bool belongs(Texture* t,ID3D11Device* d) noexcept {
        Microsoft::WRL::ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());return owner.Get()==d;
    }
    bool prepare(ID3D11Device* d,unsigned variant) noexcept {
        if(device_.Get()!=d){for(auto& shader:shader_)shader.Reset();device_=d;}
        auto& s=shader_[variant];if(s)return true;
        const D3D_SHADER_MACRO defines[]={{"PREMULTIPLIED",(variant&1u)?"1":"0"},{"HDR_SCRGB",(variant&2u)?"1":"0"},{nullptr,nullptr}};
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(latewarpHudCompositeShader,sizeof(latewarpHudCompositeShader)-1,nullptr,defines,nullptr,"main","cs_5_0",
                            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code)return false;
        return SUCCEEDED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,s.GetAddressOf()));
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device_;Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_[4];
};
}
