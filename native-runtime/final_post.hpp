#pragma once
// Pass 262: sharpening and vibrance on the final image (game picture with its
// interface), drawn on the swap chain's back buffer right before Present. Used
// by the Enhanced menu's "image finale" choice, and in mode "Désactivé" (no
// DLSS/DLAA output to work on). Our own shader and values.
#include <d3d11_1.h>
#include <dxgi.h>
#include <wrl/client.h>
namespace fc4native {
class FinalPost {
    bool attempted_{}, failed_{};
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> scratch_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Buffer> params_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> copy_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    D3D11_TEXTURE2D_DESC copyDesc_{};
    unsigned passes_{};
    HRESULT initialize(ID3D11Device*) noexcept;
public:
    // S_OK drawn, S_FALSE nothing to do (both 0, unsupported back buffer).
    // Pass 272: contrast / saturation (0 = game's) and exposure (EV) after the sharpening.
    HRESULT apply(ID3D11Device*, ID3D11DeviceContext*, IDXGISwapChain*, float sharpen, float vibrance,
        float contrast = 0.f, float saturation = 0.f, float exposureEv = 0.f) noexcept;
    void release() noexcept { copy_.Reset(); srv_.Reset(); copyDesc_ = {}; } // before ResizeBuffers
    unsigned passes() const noexcept { return passes_; }
    // Format the pass accepts (8-bit, 10-bit and 16-bit float back buffers).
    static bool supported(DXGI_FORMAT f) noexcept;
};
}
