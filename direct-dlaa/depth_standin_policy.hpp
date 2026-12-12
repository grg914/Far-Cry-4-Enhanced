#pragma once
// Shared Pass 240 depth stand-in policy. Keep the exact decision logic
// testable without adding draw calls, resource reads, or runtime hooks.
#include <d3d11.h>

namespace fc4direct {

inline bool depthStencilDescriptorMayWrite(const D3D11_DEPTH_STENCIL_DESC& d) noexcept {
    if (d.DepthEnable && d.DepthWriteMask == D3D11_DEPTH_WRITE_MASK_ALL) return true;
    if (!d.StencilEnable || !d.StencilWriteMask) return false;
    const auto writes = [&d](const D3D11_DEPTH_STENCILOP_DESC& o) noexcept {
        // With depth testing disabled, StencilDepthFailOp is unreachable.
        return o.StencilFailOp != D3D11_STENCIL_OP_KEEP ||
               (d.DepthEnable && o.StencilDepthFailOp != D3D11_STENCIL_OP_KEEP) ||
               o.StencilPassOp != D3D11_STENCIL_OP_KEEP;
    };
    return writes(d.FrontFace) || writes(d.BackFace);
}

inline bool depthStencilStateMayWrite(ID3D11DepthStencilState* state) noexcept {
    if (!state) return true; // D3D11 default state enables depth writes.
    D3D11_DEPTH_STENCIL_DESC d{};
    state->GetDesc(&d);
    return depthStencilDescriptorMayWrite(d);
}

// The always flag is reserved for DrawAuto/indirect calls whose arguments
// cannot prove that the source depth is untouched.
inline bool depthStandInNeedsRefresh(bool sourceDepthBound, bool sourceMatches,
                                     bool alreadyDirty, bool always,
                                     bool boundStateMayWrite) noexcept {
    return sourceDepthBound && sourceMatches && !alreadyDirty &&
           (always || boundStateMayWrite);
}

} // namespace fc4direct
