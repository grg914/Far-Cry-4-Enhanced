#include "d3d11_temporal_probe.hpp"
#ifdef _WIN32
#include "d3d11_bridge.hpp"
#include <bcrypt.h>
#include <limits>
namespace fc4 {
namespace {
bool digest(const void* data,size_t size,std::array<char,64>& hex) noexcept {
    if(!data||size<32||size>16*1024*1024)return false;
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
    std::array<unsigned char,32> out{};
    auto rc=BCryptHash(alg,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(data)),static_cast<ULONG>(size),out.data(),static_cast<ULONG>(out.size()));
    BCryptCloseAlgorithmProvider(alg,0);
    if(rc<0)return false;
    constexpr char chars[]="0123456789abcdef";
    for(size_t i=0;i<out.size();++i){hex[2*i]=chars[out[i]>>4];hex[2*i+1]=chars[out[i]&15];}return true;
}
}
bool TemporalShaderProbe::identify(ID3D11PixelShader* shader,const void* bytecode,size_t size) noexcept {
    shader_.Reset();slots_=nullptr;std::array<char,64> h{};
    if(!shader||!digest(bytecode,size,h))return false;
    slots_=findTemporalShader(std::string_view(h.data(),h.size()));if(!slots_)return false;
    shader_=shader;return true;
}
ObservationStatus TemporalShaderProbe::observe(ID3D11DeviceContext* ctx,TemporalObservation& out)const noexcept {
    out={};if(!slots_||!ctx||ctx->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return ObservationStatus::UnknownShader;
    ComPtr<ID3D11PixelShader> bound;ctx->PSGetShader(bound.GetAddressOf(),nullptr,nullptr);
    if(bound.Get()!=shader_.Get())return ObservationStatus::UnknownShader;
    const int indices[]{slots_->motion,slots_->motionHistory,slots_->color,slots_->colorHistory,slots_->accumulation};
    for(size_t i=0;i<5;++i){if(indices[i]<0)continue;ComPtr<ID3D11ShaderResourceView> srv;ctx->PSGetShaderResources(static_cast<UINT>(indices[i]),1,srv.GetAddressOf());TextureInfo info;if(!describeSRV(srv.Get(),info))continue;D3D11_SHADER_RESOURCE_VIEW_DESC desc{};srv->GetDesc(&desc);out.textures[i]={info.desc.Width,info.desc.Height,info.desc.SampleDesc.Count,static_cast<std::uint32_t>(desc.Format),true};}
    if(slots_->constants>=0){ComPtr<ID3D11Buffer> cb;ctx->PSGetConstantBuffers(static_cast<UINT>(slots_->constants),1,cb.GetAddressOf());if(cb){D3D11_BUFFER_DESC desc{};cb->GetDesc(&desc);out.constantBytes=desc.ByteWidth;}}
    return assessTemporalObservation(slots_,out);
}
}
#endif
