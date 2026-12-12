#pragma once
// Bounded diagnostic: read back the actual bound producer CB, not a CPU mirror.
// The evidence is a binding observation, not proof of pixel coverage or writes.
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>

namespace fc4direct {
inline constexpr const char* kMotionProducerHashes[]{
    "3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449",
    "865199386217214a52004939e872254ff78f48168c9a62d8b94a5d7ed12589d8",
    "1cf946ef4596b47ae3a63dabfde219554b01589b2b238cb29bcf79cbe23f7bff",
    "14ffd8b67bac84e9280c90cb909c0f1cf4852f5e4a618796b17b6019fbd7687a",
    "bf2fdec3e3fc5eec50762352efc327bc5013b1a0a98d38915ea238cc26266770",
    "1cfffc42f2038c1578eb5705ea51c44ccdf87b47f3caab0d60efbcad28635f85",
    "597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55",
    "6d5cd9953c90fe12c27136c95a275ecd7edce115bc0e378961a841d81f4cb263",
    "baf028b5fa6b33745e10c0280b9ad52641d73b91b1dbb3dc27c871768c72235e",
};
inline constexpr unsigned kMotionProducerCount=9;
inline constexpr uint32_t kMotionProducerIds[kMotionProducerCount]{
    0x3b202fdbu,0x86519938u,0x1cf946efu,0x14ffd8b6u,0xbf2fdec3u,
    0x1cfffc42u,0x597b7defu,0x6d5cd995u,0xbaf028b5u
};
inline constexpr UINT kMotionSizeOffset=832, kMotionOffsetOffset=848, kMotionEnd=864;
struct ProducerSample {
    uint64_t frame{};
    UINT width{},height{},format{},bytes{},patched{},joined{};
    float viewport[4]{};
    uint32_t words[8]{};
};
class MotionProducerFrameGate {
    static constexpr unsigned kTargetsPerProducer=8;
    Microsoft::WRL::ComPtr<IUnknown> targets_[kMotionProducerCount][kTargetsPerProducer];
    uint64_t frames_[kMotionProducerCount][kTargetsPerProducer]{};
public:
    bool note(unsigned producer,uint64_t frame,ID3D11Resource* resource) noexcept {
        if(producer>=kMotionProducerCount || !resource) return false;
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(FAILED(resource->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))) return false;
        const uint64_t tag=frame+1;
        for(unsigned i=0;i<kTargetsPerProducer;++i)
            if(frames_[producer][i]==tag && targets_[producer][i].Get()==identity.Get()) return true;
        for(unsigned i=0;i<kTargetsPerProducer;++i) {
            if(frames_[producer][i]!=tag || !targets_[producer][i]) {
                targets_[producer][i]=identity; frames_[producer][i]=tag; return true;
            }
        }
        return false; // bounded and fail closed
    }
    bool matches(uint64_t frame,ID3D11Resource* resource) const noexcept {
        if(!resource) return false;
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(FAILED(resource->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))) return false;
        const uint64_t tag=frame+1;
        for(unsigned p=0;p<kMotionProducerCount;++p)
            for(unsigned i=0;i<kTargetsPerProducer;++i)
                if(frames_[p][i]==tag && targets_[p][i].Get()==identity.Get()) return true;
        return false;
    }
    void reset() noexcept {
        for(unsigned p=0;p<kMotionProducerCount;++p)
            for(unsigned i=0;i<kTargetsPerProducer;++i) { targets_[p][i].Reset(); frames_[p][i]=0; }
    }
};
class ProducerReadback {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11Buffer> staging_;
    Ptr<IUnknown> target_;
    ProducerSample sample_{};
    UINT bytes_{};
    bool pending_{};
public:
    bool pending() const noexcept { return pending_; }
    void reset() noexcept { staging_.Reset(); target_.Reset(); sample_={}; bytes_=0; pending_=false; }
    HRESULT submit(ID3D11DeviceContext* c, ID3D11Buffer* cb, ID3D11Resource* target,
                   UINT first, UINT count, const ProducerSample& sample) noexcept {
        if(pending_) return S_FALSE;
        if(!c || !cb || !target || c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE ||
           first!=0 || count<kMotionEnd/16) return E_INVALIDARG;
        D3D11_BUFFER_DESC d{}; cb->GetDesc(&d);
        if(!(d.BindFlags&D3D11_BIND_CONSTANT_BUFFER) || d.ByteWidth<kMotionEnd || d.ByteWidth>4096) return E_INVALIDARG;
        Ptr<ID3D11Device> dev, cbDev, targetDev;
        c->GetDevice(dev.GetAddressOf()); cb->GetDevice(cbDev.GetAddressOf()); target->GetDevice(targetDev.GetAddressOf());
        if(dev.Get()!=cbDev.Get() || dev.Get()!=targetDev.Get()) return E_INVALIDARG;
        Ptr<IUnknown> identity;
        if(FAILED(target->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))) return E_INVALIDARG;
        if(!staging_ || bytes_!=d.ByteWidth) {
            staging_.Reset(); bytes_=0;
            D3D11_BUFFER_DESC sd{}; sd.ByteWidth=d.ByteWidth; sd.Usage=D3D11_USAGE_STAGING; sd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            HRESULT hr=dev->CreateBuffer(&sd,nullptr,staging_.GetAddressOf());
            if(FAILED(hr)) return hr;
            bytes_=d.ByteWidth;
        }
        c->CopyResource(staging_.Get(),cb);
        sample_=sample; sample_.bytes=bytes_; sample_.joined=0; target_=identity; pending_=true;
        return S_OK;
    }
    void join(uint64_t frame, ID3D11Resource* incoming) noexcept {
        if(!pending_ || sample_.frame!=frame || !incoming) return;
        Ptr<IUnknown> identity;
        if(SUCCEEDED(incoming->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf()))))
            sample_.joined=identity.Get()==target_.Get()?1u:2u;
    }
    HRESULT poll(ID3D11DeviceContext* c, ProducerSample& out) noexcept {
        if(!pending_ || !c) return S_FALSE;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=c->Map(staging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return S_FALSE;
        pending_=false; target_.Reset();
        if(FAILED(hr)) return hr;
        std::memcpy(sample_.words,static_cast<const unsigned char*>(m.pData)+kMotionSizeOffset,sizeof(sample_.words));
        c->Unmap(staging_.Get(),0); out=sample_; return S_OK;
    }
};
}
