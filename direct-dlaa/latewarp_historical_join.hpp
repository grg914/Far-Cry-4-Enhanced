#pragma once
#include <d3d11.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
namespace fc4direct {
// Historical full SHA-256, exact bytecode identity only. No HUD coverage,
// native input timing, color-space or publication authority.
inline constexpr unsigned char kHistoricalTailHashes[5][32]={
    {0x13,0x0f,0xcc,0xec,0x96,0x2f,0x03,0x9c,0x61,0x03,0xe7,0x3c,0x60,0x5a,0x77,0xc5,0x3a,0xd7,0x1c,0xf9,0x32,0x93,0x48,0xf4,0x66,0xbb,0xf5,0xaf,0x7d,0xdd,0xd0,0xb5},
    {0x1f,0x57,0x2a,0x8b,0x21,0xb1,0xd0,0x7e,0x4a,0xfd,0xcb,0x03,0x8a,0xac,0x09,0x16,0x27,0x66,0xe1,0xdb,0xce,0x32,0xe4,0x3c,0xc5,0x19,0xc6,0x25,0x4d,0x92,0x5b,0x1d},
    {0x33,0x5b,0xd3,0x90,0x5d,0x05,0xe8,0x82,0x65,0x21,0x52,0x66,0x2f,0x2a,0xd1,0xda,0x62,0xd7,0x3f,0x36,0x7f,0xdc,0xea,0x14,0x1c,0xb5,0x00,0xf8,0x03,0xf0,0xe5,0x22},
    {0x59,0x83,0xc8,0x2a,0xd6,0x30,0xd1,0xde,0xd2,0xf4,0x82,0x7c,0xc4,0x6f,0x75,0xdf,0xc7,0x2f,0xc9,0x12,0x5f,0x43,0xae,0xbd,0xf5,0x1d,0x97,0x46,0x9f,0x8d,0x37,0x9c},
    {0x11,0xfb,0xd7,0x96,0x83,0x23,0x0e,0x08,0xde,0x1d,0x91,0xc5,0xfd,0xe7,0xf0,0xb8,0x5a,0x40,0x31,0x79,0xb6,0xf4,0xdd,0x07,0x1f,0xc4,0x57,0x5f,0x75,0x9c,0x5b,0x86}
};
enum class HistoricalTailRole {unknown,compose,finalBlit,tailA,tailB,dxgiLut};
inline HistoricalTailRole historicalTailRole(const unsigned char* digest)noexcept{
    if(digest)for(unsigned i=0;i<5;++i)if(!std::memcmp(digest,kHistoricalTailHashes[i],32))return HistoricalTailRole(i+1);
    return HistoricalTailRole::unknown;
}
// Historical traces bind five viewports. Viewport zero being full-size is
// enough for diagnostic capture, NOT proof of which viewport a shader uses.
inline bool historicalViewportCandidate(const D3D11_VIEWPORT* v,UINT n,UINT w,UINT h)noexcept {
    return v&&n&&n<=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE&&w&&h&&
        v[0].TopLeftX==0.f&&v[0].TopLeftY==0.f&&v[0].Width==float(w)&&v[0].Height==float(h)&&
        v[0].MinDepth==0.f&&v[0].MaxDepth==1.f;
}
// The archived Final Blit VS has no viewport array-index output. Recheck
// the actual DXBC at creation, not only the historical hash. With no
// later shader stage, rasterization uses viewport zero even with 5 bound.
inline constexpr GUID kHistoricalFinalVertexTag={0xd6b673b8,0x657a,0x4579,{0xa6,0xf7,0xa9,0x57,0x62,0xf8,0xc8,0x5f}};
inline constexpr unsigned char kHistoricalFinalVertexHash[32]={0x1d,0x73,0xa1,0xa9,0x86,0x82,0xad,0xcc,0x43,0x9f,0xcf,0xa6,0x22,0xf2,0xcb,0x4e,0xd5,0x9d,0xea,0xd7,0x51,0x98,0xb4,0xeb,0xca,0x43,0xe6,0x25,0x6b,0xbe,0x10,0x21};
inline bool historicalVertexUsesViewportZero(const void* code,SIZE_T bytes) noexcept {
    if(!code||!bytes)return false;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> reflection;
    if(FAILED(D3DReflect(code,bytes,IID_PPV_ARGS(reflection.GetAddressOf())))||!reflection)return false;
    D3D11_SHADER_DESC d{};
    if(FAILED(reflection->GetDesc(&d))||!d.OutputParameters||d.OutputParameters>32)return false;
    bool position=false;
    for(UINT i=0;i<d.OutputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(reflection->GetOutputParameterDesc(i,&p))||!p.SemanticName)return false;
        if(p.SystemValueType==D3D_NAME_VIEWPORT_ARRAY_INDEX||!_stricmp(p.SemanticName,"SV_ViewportArrayIndex"))return false;
        position|=p.SystemValueType==D3D_NAME_POSITION;
    }
    return position;
}
inline bool historicalFinalViewport(const D3D11_VIEWPORT* v,UINT n,UINT w,UINT h,
                                    bool exactVertex,bool laterStagesAbsent,D3D11_PRIMITIVE_TOPOLOGY topology) noexcept {
    return historicalViewportCandidate(v,n,w,h)&&exactVertex&&laterStagesAbsent&&
        topology==D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP;
}
class HistoricalComposeJoin final {
    using Resource=ID3D11Resource;
    Microsoft::WRL::ComPtr<Resource> source_;
    std::uint64_t frame_{},ordinal_{},epoch_{};
public:
    void clear()noexcept{source_.Reset();frame_=ordinal_=epoch_=0;}
    void noteWrite(Resource* r)noexcept{if(r&&r==source_.Get())clear();}
    bool pending()const noexcept{return bool(source_);}
    void begin(Resource* r,std::uint64_t frame,std::uint64_t ordinal,std::uint64_t epoch)noexcept{
        clear();if(!r||!frame||!ordinal||ordinal==UINT64_MAX)return;
        source_=r;frame_=frame;ordinal_=ordinal;epoch_=epoch;
    }
    bool consume(Resource* r,Resource* target,Resource* back,std::uint64_t frame,
                 std::uint64_t ordinal,std::uint64_t epoch)noexcept{
        const bool valid=source_&&r==source_.Get()&&target&&target==back&&r!=target&&
            frame==frame_&&ordinal==ordinal_+1&&epoch==epoch_;
        clear();return valid;
    }
};
}
