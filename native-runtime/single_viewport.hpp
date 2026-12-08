#pragma once
#include <d3d11.h>
namespace fc4native {
// Read the complete bounded viewport set once. A one-element output
// array is insufficient to distinguish one viewport from truncation.
// No cached binding, and leave the caller's output unchanged on refusal.
inline bool singleViewport(ID3D11DeviceContext* c,D3D11_VIEWPORT& out) noexcept {
    if(!c)return false;
    constexpr UINT capacity=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT v[capacity]{};UINT count=capacity;
    c->RSGetViewports(&count,v);
    if(count!=1)return false;
    out=v[0];return true;
}
}
