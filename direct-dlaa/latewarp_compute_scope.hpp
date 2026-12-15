#pragma once
#include <d3d11.h>
#include <wrl/client.h>
namespace fc4direct {
// Original HUD local state guard, shared by private guide dispatch. No OM,
// global context-state swap, flush or query. Caller owns safe boundary.
template<unsigned Uavs> struct LatewarpComputeScope {
        static_assert(Uavs==1||Uavs==2);
        explicit LatewarpComputeScope(ID3D11DeviceContext* c) noexcept:c(c) {
            n=256;c->CSGetShader(shader.GetAddressOf(),classes,&n);
            c->CSGetShaderResources(0,2,srv);c->CSGetUnorderedAccessViews(0,Uavs,uav);
        }
        ~LatewarpComputeScope() {
            if(changed){
            ID3D11ShaderResourceView* noSrv[2]{};ID3D11UnorderedAccessView* noUav[Uavs]{};
            c->CSSetShaderResources(0,2,noSrv);c->CSSetUnorderedAccessViews(0,Uavs,noUav,nullptr);
            c->CSSetShader(shader.Get(),classes,n);
            c->CSSetShaderResources(0,2,srv);
            UINT keep[Uavs]{};for(auto& k:keep)k=UINT(-1);c->CSSetUnorderedAccessViews(0,Uavs,uav,keep);
            }
            for(UINT i=0;i<n&&i<256;++i)if(classes[i])classes[i]->Release();
            for(auto* p:srv)if(p)p->Release();
            for(auto* p:uav)if(p)p->Release();
        }
        LatewarpComputeScope(const LatewarpComputeScope&)=delete;LatewarpComputeScope& operator=(const LatewarpComputeScope&)=delete;
        bool conflicts(ID3D11Resource* a,ID3D11Resource* b)const noexcept {
            for(auto* v:uav)if(v){Microsoft::WRL::ComPtr<ID3D11Resource> res;v->GetResource(res.GetAddressOf());if(res.Get()==a||res.Get()==b)return true;}
            return false;
        }
        ID3D11DeviceContext* c;Microsoft::WRL::ComPtr<ID3D11ComputeShader> shader;
        ID3D11ClassInstance* classes[256]{};UINT n{};bool changed{};
        ID3D11ShaderResourceView* srv[2]{};ID3D11UnorderedAccessView* uav[Uavs]{};
    };
}
