#pragma once
#include <d3d11.h>
namespace fc4native {
// A scissor enable bit alone is not evidence of clipping. Every possible
// rasterized viewport index must have an actual exact full-target rectangle.
// Caller already verifies the full viewport extent and possible index range.
inline bool fullScissorRects(ID3D11DeviceContext* c,UINT width,UINT height,UINT required,bool allowContaining=false) noexcept {
    constexpr UINT capacity=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    if(!c||!width||!height||width>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||
       height>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||!required||required>capacity)return false;
    D3D11_RECT rects[capacity]{};UINT count=capacity;
    c->RSGetScissorRects(&count,rects);
    if(count<required||count>capacity)return false;
    for(UINT i=0;i<required;++i){
        const auto& r=rects[i];
        if(allowContaining){
            if(r.left>0||r.top>0||r.right<static_cast<LONG>(width)||r.bottom<static_cast<LONG>(height))return false;
        }else if(r.left!=0||r.top!=0||r.right!=static_cast<LONG>(width)||r.bottom!=static_cast<LONG>(height))return false;
    }
    return true;
}
}
