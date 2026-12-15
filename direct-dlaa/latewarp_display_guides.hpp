#pragma once
#include "hybrid_guide_policy.hpp"
#include "latewarp_compute_scope.hpp"
#include <d3dcompiler.h>
#include <cstdint>
namespace fc4direct {
// Read-only same-frame guide preparation. Reuse the existing postGuideShader
// with identical texel-center mapping. R32 device depth remains reverse-Z;
// signed RG16 normalized UV displacement remains unchanged. No interpolation,
// motion synthesis, dilation, exposure or SDK ABI inference.
// Caller provides private snapshots, verified same-frame provenance,
// actual physical descriptors and a safe owner-thread compute boundary.
struct LatewarpDisplayGuidePair {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> depth,motion;
    std::uint64_t frame{};
};
class LatewarpDisplayGuides final {
    using Texture=ID3D11Texture2D;
    using MicrosoftPtr=Microsoft::WRL::ComPtr<Texture>;
public:
    bool submit(ID3D11DeviceContext* c,Texture* depth,Texture* motion,unsigned ow,unsigned oh,
                std::uint64_t frame,LatewarpDisplayGuidePair& out) noexcept {
        if(out.depth||out.motion||out.frame||!c||!depth||!motion||depth==motion||!frame||
           !ow||!oh||ow>16384||oh>16384||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK||!belongs(depth,d.Get())||!belongs(motion,d.Get()))return false;
        D3D11_TEXTURE2D_DESC a{},b{};depth->GetDesc(&a);motion->GetDesc(&b);
        if(!valid(a,DXGI_FORMAT_R32_FLOAT)||!valid(b,DXGI_FORMAT_R16G16_FLOAT)||
           a.Width!=b.Width||a.Height!=b.Height||a.Width>ow||a.Height>oh)return false;
        // Preserve both axes; permit only integer rounding typical of the
        // existing render geometries, never a crop or a stretched viewport.
        const auto x=std::uint64_t(a.Width)*oh,y=std::uint64_t(a.Height)*ow;
        if((x>y?x-y:y-x)>y/100)return false;
        // Native DLAA: no dispatch, allocation or redundant copy.
        if(a.Width==ow&&a.Height==oh){out.depth=depth;out.motion=motion;out.frame=frame;return true;}
        if(!prepare(d.Get()))return false;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> sr[2];
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> ur[2];
        MicrosoftPtr dst[2];
        Texture* src[]{depth,motion};
        const DXGI_FORMAT formats[]{a.Format,b.Format};
        for(unsigned i=0;i<2;++i){
            UINT support=0;if(FAILED(d->CheckFormatSupport(formats[i],&support))||
                !(support&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW))return false;
            D3D11_TEXTURE2D_DESC td{};td.Width=ow;td.Height=oh;td.Format=formats[i];
            td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Usage=D3D11_USAGE_DEFAULT;
            td.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
            if(FAILED(d->CreateShaderResourceView(src[i],nullptr,sr[i].GetAddressOf()))||
               FAILED(d->CreateTexture2D(&td,nullptr,dst[i].GetAddressOf()))||
               FAILED(d->CreateUnorderedAccessView(dst[i].Get(),nullptr,ur[i].GetAddressOf())))return false;
        }
        LatewarpComputeScope<2> scope(c);
        if(scope.n>256||scope.conflicts(depth,motion))return false;
        ID3D11ShaderResourceView* reads[]{sr[0].Get(),sr[1].Get()};
        ID3D11UnorderedAccessView* writes[]{ur[0].Get(),ur[1].Get()};
        scope.changed=true;c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);
        for(unsigned i=0;i<2;++i){
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> actualRead;
            Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> actualWrite;
            c->CSGetShaderResources(i,1,actualRead.GetAddressOf());c->CSGetUnorderedAccessViews(i,1,actualWrite.GetAddressOf());
            if(actualRead.Get()!=reads[i]||actualWrite.Get()!=writes[i])return false;
        }
        c->CSSetShader(shader_.Get(),nullptr,0);c->Dispatch((ow+7)/8,(oh+7)/8,1);
        if(d->GetDeviceRemovedReason()!=S_OK)return false;
        out.depth=dst[0];out.motion=dst[1];out.frame=frame;return true;
    }
private:
    static bool belongs(Texture* t,ID3D11Device* d)noexcept {
        Microsoft::WRL::ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());return owner.Get()==d;
    }
    static bool valid(const D3D11_TEXTURE2D_DESC& a,DXGI_FORMAT f)noexcept {
        return a.Width&&a.Height&&a.Width<=16384&&a.Height<=16384&&a.MipLevels==1&&a.ArraySize==1&&
            a.SampleDesc.Count==1&&!a.SampleDesc.Quality&&a.Format==f&&a.Usage==D3D11_USAGE_DEFAULT&&
            (a.BindFlags&D3D11_BIND_SHADER_RESOURCE);
    }
    bool prepare(ID3D11Device* d)noexcept {
        if(device_.Get()!=d){shader_.Reset();device_=d;}
        if(shader_)return true;
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(postGuideShader,sizeof(postGuideShader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code)return false;
        return SUCCEEDED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader_.GetAddressOf()));
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device_;Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_;
};
}
