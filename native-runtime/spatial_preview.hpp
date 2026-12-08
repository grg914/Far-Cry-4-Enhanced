#pragma once
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <string_view>
#include <string>
#include <array>
namespace fc4native {
// Experimental SDR spatial publication only. Not DLSS, DLAA, or HDR.
// Call on selected immediate context; never retains swapchain buffers.
class SpatialPreview {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    Identity source_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> privateSource_;
    UINT64 producerOrdinal_{};
    bool used_{},attempted_{},failed_{};
    std::array<UINT64,12> stats_{};
    void bump(unsigned i) noexcept {if(stats_[i]<0xffffffffffffffffull)++stats_[i];}
    HRESULT reject(unsigned i) noexcept {bump(i);return S_FALSE;}
    // Cached scratch state and all shaders/views belong to one device.
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> scratch_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    HRESULT initialize(ID3D11Device*) noexcept;
    bool observeProducerImpl(ID3D11DeviceContext*,IDXGISwapChain*,UINT64,bool privateQuality) noexcept;
public:
    static constexpr std::string_view producer="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5";
    static constexpr std::string_view blit="1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d";
    std::string stats()const;
    UINT64 drawnCount()const noexcept{return stats_[11];}
    void boundary() noexcept {source_.Reset();privateSource_.Reset();producerOrdinal_=0;used_=false;}
    // Call just before the audited producer's original draw, which must run.
    bool observeProducer(ID3D11DeviceContext*,IDXGISwapChain*,UINT64) noexcept;
    // Controlled SR host only: private output is already rendered, with
    // independently verified same-interval content/encoding and pre-HUD
    // boundary, exact native producer and consumer shader identities and
    // no active queries. Native producer still executes normally. Never
    // accept a private source merely because it has display dimensions.
    bool observePrivateProducer(ID3D11DeviceContext*,IDXGISwapChain*,UINT64,
        ID3D11ShaderResourceView* privateColor,bool publicationVerified) noexcept;
    // S_OK: submitted replacement. S_FALSE/error before submission: native draw.
    HRESULT replace(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*,UINT64) noexcept;
};
}
