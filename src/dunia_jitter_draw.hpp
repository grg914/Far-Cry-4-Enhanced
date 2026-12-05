#pragma once
#ifdef _WIN32
#include "d3d11_bridge.hpp"
#include "dunia_conversion.hpp"
#include <array>
namespace fc4 {
// Explicit controlled geometry path. One upload per verified source generation,
// reused for multiple draws. No game hooks, no GPU readback or global mutation.
// Caller must independently verify all shader uses of the substituted fields,
// exact fresh CPU mirror, main scene depth, and coverage across the frame.
class DuniaJitterDraw {
    ComPtr<ID3D11DeviceContext1> context_;
    ComPtr<ID3D11Buffer> scratch_,source_;
    ComPtr<ID3D11VertexShader> vertex_;
    ComPtr<ID3D11PixelShader> pixel_;
    ComPtr<ID3D11DepthStencilView> depth_;
    DWORD owner_{};
    UINT width_{},height_{},bytes_{};
    UINT64 epoch_{};
    bool ready_{};
public:
    HRESULT initialize(ID3D11DeviceContext*,UINT allocationBytes) noexcept;
    // CPU mirror is the entire original allocation; no truncated tail.
    HRESULT prepare(ID3D11Buffer*,const float* words,UINT allocationBytes,
        ID3D11VertexShader*,ID3D11PixelShader*,ID3D11DepthStencilView*,UINT width,UINT height,
        UINT64 epoch,sl::float2 jitter,bool sourceFreshAndRouteVerified) noexcept;
    // Exact source binding/viewport/shaders/depth checked again. Callback
    // submits exactly one geometry draw, no state changes or reentrancy.
    // S_OK means draw submitted with scratch constants; failure means no draw.
    HRESULT draw(UINT64 epoch,void (*submit)(void*) noexcept,void* user) noexcept;
    void invalidate() noexcept;
};
}
#endif
