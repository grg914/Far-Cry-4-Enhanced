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
    bool latencyOnly_{false};
    bool labelDirty_{true};
    int tag_{-1};
    int latencyTenths_{0};
    int shownTenths_{10}; // Pass 297: images shown per real frame x10 (frame generation)
    char uploadedLabel_[32]{};
    UINT64 maskUploads_{};
    // Cached scratch state and all shaders/views belong to one device.
    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3DDeviceContextState> scratch_;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vs_;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> ps_;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> mask_;
    Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> srv_;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster_;
    HRESULT initialize(ID3D11Device*) noexcept;
public:
    void showFrameTime(bool enabled) noexcept {if(frameTime_!=enabled){frameTime_=enabled;labelDirty_=true;}}
    // Latency only ("L<ms> MS", "L---- MS" while unknown); wins over the two modes above.
    void showLatencyOnly(bool enabled) noexcept {if(latencyOnly_!=enabled){latencyOnly_=enabled;labelDirty_=true;}}
    // Optional single digit shown after the label (diagnostic variant); -1 hides it.
    void setTag(int tag) noexcept {if(tag_!=tag){tag_=tag;labelDirty_=true;}}
    // PC latency in ms (NVIDIA Reflex markers); when > 0 it replaces the frame time, shown as L<ms> MS.
    void setLatency(double ms) noexcept {const int t=int(ms*10+.5);if(t!=latencyTenths_){latencyTenths_=t;labelDirty_=true;}}
    // Pass 297: frame generation shows `ratio` images per rendered frame. Above
    // 1.05 the label counts shown images (FPS and frame time) and adds X<n>.
    void setShownPerReal(double ratio) noexcept {const int t=ratio>1.05&&ratio<9.5?int(ratio*10+.5):10;if(t!=shownTenths_){shownTenths_=t;labelDirty_=true;}}
    void resetTiming() noexcept {meter_.reset();labelDirty_=true;}
    // Counts submitted mask uploads, not completed GPU work.
    UINT64 maskUploads() const noexcept {return maskUploads_;}
    void presented() noexcept;
    HRESULT draw(ID3D11Device*,ID3D11DeviceContext*,IDXGISwapChain*) noexcept;
};
}
