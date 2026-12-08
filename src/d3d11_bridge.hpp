#pragma once
#ifdef _WIN32
#include <d3d11_1.h>
#include <wrl/client.h>
#include "adapter.hpp"
namespace fc4 {
using Microsoft::WRL::ComPtr;
// The host must supply a known valid COM resource; no arbitrary pointer probing.
struct TextureInfo { ComPtr<ID3D11Texture2D> resource; D3D11_TEXTURE2D_DESC desc{}; Texture view() const noexcept; };
bool describeTexture(ID3D11Resource*,TextureInfo&) noexcept;
bool describeSRV(ID3D11ShaderResourceView*,TextureInfo&) noexcept;
// Strictly limited to single-mip, single-slice, typed floating/UNORM color.
// Refuses active predication before allocation/submission; out is unchanged on failure.
// Does not guess depth/motion roles or replace any game render target.
HRESULT resolveColor(ID3D11DeviceContext*,const TextureInfo&,TextureInfo&) noexcept;
// Explicit state isolation on a verified immediate D3D11.1 context only.
// Must be entered at a safe boundary (no active queries or stream output, single owner).
// State restoration does not undo writes to textures, UAVs or other GPU resources.
// Active asynchronous queries are NOT suspended by SwapDeviceContextState.
class StateScope {
    ComPtr<ID3D11DeviceContext1> ctx_; ComPtr<ID3DDeviceContextState> previous_,scratch_;
    bool active_{};
public:
    StateScope()=default; StateScope(const StateScope&)=delete; StateScope& operator=(const StateScope&)=delete;
    ~StateScope(){restore();}
    HRESULT enter(ID3D11DeviceContext*) noexcept;
    void restore() noexcept;
};
}
#endif
