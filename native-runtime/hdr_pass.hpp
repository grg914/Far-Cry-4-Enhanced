#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>
#include "hdr.hpp"
namespace fc4native {
// Controlled immediate context only. Caller proves scene is linear Rec.709,
// pre-tone-map, calibrated, and UI is separately linearized straight alpha.
class HdrPass {
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext1> context_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend_;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth_;
    UINT uavCount_{};
    bool cbOffsets_{};
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> constants_;
    DWORD owner_{};
public:
    HdrPass()=default;
    HdrPass(const HdrPass&)=delete;
    HdrPass& operator=(const HdrPass&)=delete;
    HRESULT initialize(ID3D11DeviceContext*) noexcept;
    HRESULT render(ID3D11ShaderResourceView* scene,ID3D11ShaderResourceView* ui,
                   ID3D11RenderTargetView* destination,fc4::hdr::Settings) noexcept;
};
}
