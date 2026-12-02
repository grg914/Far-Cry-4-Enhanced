#include "reflection.hpp"
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
namespace {
int texture(ID3D11ShaderReflection* r,const char* name) noexcept {
    D3D11_SHADER_INPUT_BIND_DESC d{};
    if(FAILED(r->GetResourceBindingDescByName(name,&d)))return -1;
    if(d.Type!=D3D_SIT_TEXTURE||d.Dimension!=D3D_SRV_DIMENSION_TEXTURE2D||d.BindCount!=1||d.BindPoint>=128)return -2;
    return static_cast<int>(d.BindPoint);
}
}
bool reflectTemporalCandidate(const void* data,std::size_t size,fc4::TemporalSlots& out) noexcept {
    out={-1,-1,-1,-1,-1,-1};
    if(!data||size<32||size>16*1024*1024)return false;
    ComPtr<ID3D11ShaderReflection> r;
    if(FAILED(D3DReflect(data,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(r.GetAddressOf()))))return false;
    int a=texture(r.Get(),"MotionVectorsTexture_TextureObject"),b=texture(r.Get(),"MotionVectorsTexture");
    if(a==-2||b==-2||(a>=0&&b>=0))return false;
    fc4::TemporalSlots s{a>=0?a:b,texture(r.Get(),"MotionVectorsHistoryTexture"),
        texture(r.Get(),"SceneColorTexture"),texture(r.Get(),"SceneColorPreviousFrameTexture"),
        texture(r.Get(),"SceneColorAccumulationTexture"),-1};
    int slots[]{s.motion,s.motionHistory,s.color,s.colorHistory,s.accumulation};
    for(unsigned i=0;i<5;++i) {
        if(slots[i]<0){if(i<4||slots[i]!=-1)return false;continue;}
        for(unsigned j=0;j<i;++j)if(slots[j]==slots[i])return false;
    }
    D3D11_SHADER_INPUT_BIND_DESC cb{};
    if(SUCCEEDED(r->GetResourceBindingDescByName("CTemporalEffectsProvider",&cb))){
        if(cb.Type!=D3D_SIT_CBUFFER||cb.BindCount!=1||cb.BindPoint>=14)return false;
        s.constants=static_cast<int>(cb.BindPoint);
    }
    out=s;return true;
}
