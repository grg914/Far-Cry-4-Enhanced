#pragma once
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
namespace fc4direct {
// SDR UNORM only. The caller supplies already-qualified private scene and UI
// snapshots from the same frame. No alpha inference, scene warp, NGX or Present.
// A submitted result is not proof of GPU retirement; caller must synchronize
// before crossing queues or reading on the CPU. Not connected to Dunia yet.
inline constexpr char latewarpHudCompositeShader[]=R"(
Texture2D<float4> WarpedScene : register(t0);
Texture2D<float4> FixedUi : register(t1);
RWTexture2D<unorm float4> Result : register(u0);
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
    Result[tid.xy]=float4(saturate(rgb),1.0);
}
)";
class LatewarpHudComposite final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    // Return a newly allocated private output, never modify inputs.
    // Context/thread ownership and absence of pending queries are the caller's
    // responsibility. Never call from a game hook until the live contract is proven.
    bool submit(ID3D11DeviceContext* c,Texture* scene,Texture* ui,bool premultiplied,Ptr& out) noexcept {
        if(out||!c||!scene||!ui||scene==ui||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK)return false;
        D3D11_TEXTURE2D_DESC a{},b{};scene->GetDesc(&a);ui->GetDesc(&b);
        if(!valid(a)||!valid(b)||a.Width!=b.Width||a.Height!=b.Height||!belongs(scene,d.Get())||!belongs(ui,d.Get()))return false;
        UINT support=0;if(FAILED(d->CheckFormatSupport(a.Format,&support))||!(support&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW))return false;
        if(!prepare(d.Get(),premultiplied))return false;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> s[2];
        if(FAILED(d->CreateShaderResourceView(scene,nullptr,s[0].GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(ui,nullptr,s[1].GetAddressOf())))return false;
        D3D11_TEXTURE2D_DESC dst{};dst.Width=a.Width;dst.Height=a.Height;dst.Format=a.Format;
        dst.MipLevels=dst.ArraySize=dst.SampleDesc.Count=1;dst.Usage=D3D11_USAGE_DEFAULT;
        dst.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        Ptr output;Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> u;
        if(FAILED(d->CreateTexture2D(&dst,nullptr,output.GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(output.Get(),nullptr,u.GetAddressOf())))return false;
        // Only CS shader/class instances, SRV0/1 and UAV0 are touched.
        // New output cannot alias existing views. Reject if D3D11 drops
        // either input because it was bound for writing, without dispatch.
        Scope scope(c);
        if(scope.n>256)return false;
        if(scope.uav){
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;scope.uav->GetResource(resource.GetAddressOf());
            if(resource.Get()==scene||resource.Get()==ui)return false;
        }
        ID3D11ShaderResourceView* reads[]{s[0].Get(),s[1].Get()};
        ID3D11UnorderedAccessView* write=u.Get();
        scope.changed=true;c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,1,&write,nullptr);
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> actual[2];
        c->CSGetShaderResources(0,1,actual[0].GetAddressOf());c->CSGetShaderResources(1,1,actual[1].GetAddressOf());
        if(actual[0].Get()!=reads[0]||actual[1].Get()!=reads[1])return false;
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> actualWrite;c->CSGetUnorderedAccessViews(0,1,actualWrite.GetAddressOf());
        if(actualWrite.Get()!=write)return false;
        c->CSSetShader(shader_[premultiplied?1:0].Get(),nullptr,0);
        c->Dispatch((a.Width+7)/8,(a.Height+7)/8,1);
        if(d->GetDeviceRemovedReason()!=S_OK)return false;
        out=output;return true;
    }
private:
    struct Scope {
        explicit Scope(ID3D11DeviceContext* c) noexcept:c(c) {
            n=256;c->CSGetShader(shader.GetAddressOf(),classes,&n);
            c->CSGetShaderResources(0,2,srv);c->CSGetUnorderedAccessViews(0,1,&uav);
        }
        ~Scope() {
            if(changed){
            ID3D11ShaderResourceView* noSrv[2]{};ID3D11UnorderedAccessView* noUav=nullptr;
            c->CSSetShaderResources(0,2,noSrv);c->CSSetUnorderedAccessViews(0,1,&noUav,nullptr);
            c->CSSetShader(shader.Get(),classes,n);
            c->CSSetShaderResources(0,2,srv);
            const UINT keep=UINT(-1);c->CSSetUnorderedAccessViews(0,1,&uav,&keep);
            }
            for(UINT i=0;i<n&&i<256;++i)if(classes[i])classes[i]->Release();
            for(auto* p:srv)if(p)p->Release();
            if(uav)uav->Release();
        }
        Scope(const Scope&)=delete;Scope& operator=(const Scope&)=delete;
        ID3D11DeviceContext* c;Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader;
        ID3D11ClassInstance* classes[256]{};UINT n{};bool changed{};
        ID3D11ShaderResourceView* srv[2]{};ID3D11UnorderedAccessView* uav{};
    };
    static bool valid(const D3D11_TEXTURE2D_DESC& a) noexcept {
        return a.Width&&a.Height&&a.Width<=16384&&a.Height<=16384&&a.MipLevels==1&&a.ArraySize==1&&
            a.SampleDesc.Count==1&&!a.SampleDesc.Quality&&a.Format==DXGI_FORMAT_R8G8B8A8_UNORM&&
            a.Usage==D3D11_USAGE_DEFAULT&&(a.BindFlags&D3D11_BIND_SHADER_RESOURCE);
    }
    static bool belongs(Texture* t,ID3D11Device* d) noexcept {
        Microsoft::WRL::ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());return owner.Get()==d;
    }
    bool prepare(ID3D11Device* d,bool premultiplied) noexcept {
        if(device_.Get()!=d){shader_[0].Reset();shader_[1].Reset();device_=d;}
        auto& s=shader_[premultiplied?1:0];if(s)return true;
        const D3D_SHADER_MACRO defines[]={{"PREMULTIPLIED",premultiplied?"1":"0"},{nullptr,nullptr}};
        Microsoft::WRL::ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(latewarpHudCompositeShader,sizeof(latewarpHudCompositeShader)-1,nullptr,defines,nullptr,"main","cs_5_0",
                            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code)return false;
        return SUCCEEDED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,s.GetAddressOf()));
    }
    Microsoft::WRL::ComPtr<ID3D11Device> device_;Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader_[2];
};
}
