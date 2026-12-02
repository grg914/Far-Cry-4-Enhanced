#include "reflection.hpp"
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <initializer_list>
using Microsoft::WRL::ComPtr;
namespace {
int texture(ID3D11ShaderReflection* r,const char* name) noexcept {
    D3D11_SHADER_INPUT_BIND_DESC d{};
    if(FAILED(r->GetResourceBindingDescByName(name,&d)))return -1;
    if(d.Type!=D3D_SIT_TEXTURE||d.Dimension!=D3D_SRV_DIMENSION_TEXTURE2D||d.BindCount!=1||d.BindPoint>=128)return -2;
    return static_cast<int>(d.BindPoint);
}
int uniqueTexture(ID3D11ShaderReflection* r,std::initializer_list<const char*> names) noexcept {
    int found=-1;
    for(auto name:names){
        int slot=texture(r,name);
        if(slot==-2||(slot>=0&&found>=0))return -2;
        if(slot>=0)found=slot;
    }
    return found;
}
}
bool reflectTemporalCandidate(const void* data,std::size_t size,fc4::TemporalSlots& out) noexcept {
    out={-1,-1,-1,-1,-1,-1};
    if(!data||size<32||size>16*1024*1024)return false;
    ComPtr<ID3D11ShaderReflection> r;
    if(FAILED(D3DReflect(data,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(r.GetAddressOf()))))return false;
    // Static audit shows these alternative names in the original shader archive.
    // A partial motion/scene pass is a diagnostic candidate, never DLSS evidence.
    // Generic sampler names, MSAA, duplicate aliases and wrong types remain rejected.
    fc4::TemporalSlots s{uniqueTexture(r.Get(),{"MotionVectorsTexture_TextureObject","MotionVectorsTexture","MotionVectorTexture"}),
        texture(r.Get(),"MotionVectorsHistoryTexture"),
        uniqueTexture(r.Get(),{"SceneColorTexture","OriginalSceneTexture"}),texture(r.Get(),"SceneColorPreviousFrameTexture"),
        texture(r.Get(),"SceneColorAccumulationTexture"),-1};
    int slots[]{s.motion,s.motionHistory,s.color,s.colorHistory,s.accumulation};
    for(unsigned i=0;i<5;++i) {
        if(slots[i]<0){if(i==0||i==2||slots[i]!=-1)return false;continue;}
        for(unsigned j=0;j<i;++j)if(slots[j]==slots[i])return false;
    }
    D3D11_SHADER_INPUT_BIND_DESC cb{};
    if(SUCCEEDED(r->GetResourceBindingDescByName("CTemporalEffectsProvider",&cb))){
        if(cb.Type!=D3D_SIT_CBUFFER||cb.BindCount!=1||cb.BindPoint>=14)return false;
        s.constants=static_cast<int>(cb.BindPoint);
    }
    out=s;return true;
}
int reflectDepthCandidate(const void* data,std::size_t size) noexcept {
    if(!data||size<32||size>16*1024*1024)return -1;
    ComPtr<ID3D11ShaderReflection> r;
    if(FAILED(D3DReflect(data,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(r.GetAddressOf()))))return -1;
    return uniqueTexture(r.Get(),{"DepthTexture","DepthTexture_TextureObject","LinearDepthTexture","LinearDepthTexture__TexObj__","HalfLinearDepthTexture"});
}

void reflectComputeCandidate(const void* data,std::size_t size,int& depth,int& uav,unsigned* threads) noexcept {
    depth=uav=-1;
    if(threads)threads[0]=threads[1]=threads[2]=0;
    if(!data||size<32||size>16*1024*1024)return;
    ComPtr<ID3D11ShaderReflection> r;
    if(FAILED(D3DReflect(data,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(r.GetAddressOf()))))return;
    D3D11_SHADER_DESC desc{};
    if(FAILED(r->GetDesc(&desc))||D3D11_SHVER_GET_TYPE(desc.Version)!=D3D11_SHVER_COMPUTE_SHADER)return;
    depth=uniqueTexture(r.Get(),{"DepthTexture","DepthTexture_TextureObject","LinearDepthTexture","LinearDepthTexture__TexObj__","HalfLinearDepthTexture"});
    if(threads)r->GetThreadGroupSize(&threads[0],&threads[1],&threads[2]);
    // A unique typed 2D UAV is a lead only, not necessarily motion output.
    for(UINT i=0;i<desc.BoundResources;++i){
        D3D11_SHADER_INPUT_BIND_DESC d{};
        if(FAILED(r->GetResourceBindingDesc(i,&d))){uav=-2;return;}
        if(d.Type!=D3D_SIT_UAV_RWTYPED)continue;
        if(d.Dimension!=D3D_SRV_DIMENSION_TEXTURE2D||d.BindCount!=1||d.BindPoint>=8||uav>=0){uav=-2;return;}
        uav=static_cast<int>(d.BindPoint);
    }
}

bool reflectPixelPrepass(const void* data,std::size_t size,int& depth,int& motion) noexcept {
    depth=motion=-1;
    if(!data||size<32||size>16*1024*1024)return false;
    ComPtr<ID3D11ShaderReflection> r;
    if(FAILED(D3DReflect(data,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(r.GetAddressOf()))))return false;
    D3D11_SHADER_DESC d{};D3D11_SHADER_INPUT_BIND_DESC cb{};
    // Exact layout family in FC4 audit: only depth, motion and temporal CB.
    // No inference about whether SV_Target contains depth or motion.
    if(FAILED(r->GetDesc(&d))||D3D11_SHVER_GET_TYPE(d.Version)!=D3D11_SHVER_PIXEL_SHADER||d.BoundResources!=3||
       FAILED(r->GetResourceBindingDescByName("CTemporalEffectsProvider",&cb))||cb.Type!=D3D_SIT_CBUFFER||cb.BindCount!=1||cb.BindPoint>=14)return false;
    depth=texture(r.Get(),"DepthTexture");motion=texture(r.Get(),"MotionVectorsTexture");
    return depth>=0&&motion>=0&&depth!=motion;
}
