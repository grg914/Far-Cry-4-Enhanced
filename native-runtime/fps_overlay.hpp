#pragma once
#include "fps_meter.hpp"
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>
namespace fc4native {
class FpsOverlay {
    FpsMeter meter_;
    bool attempted_{},failed_{};
    bool frameTime_{true};
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> scratch_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> mask_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    HRESULT initialize(ID3D11Device*) noexcept;
public:
    void showFrameTime(bool enabled) noexcept {frameTime_=enabled;}
    void resetTiming() noexcept {meter_.reset();}
    void presented() noexcept;
    HRESULT draw(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*) noexcept;
};
}
