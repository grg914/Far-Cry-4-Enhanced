#pragma once
#include "native_hooks.hpp"
#include <wrl/client.h>
namespace fc4native {
// Descriptor-only: recognize the actual sample count of base 2D views. The
// resource is never retained outside this function. MSAA is NOT DLSS-compatible.
inline FC4TargetInfo describeSampledView(ID3D11ShaderResourceView* view) noexcept {
    if(!view)return {};
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};view->GetDesc(&v);
    if(v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2DMS&&
       (v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||v.Texture2D.MostDetailedMip!=0))return {};
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
    Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
    if(!resource||FAILED(resource.As(&texture)))return {};
    D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
    if(d.ArraySize!=1||!d.SampleDesc.Count||
       (v.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2DMS?d.SampleDesc.Count<=1:d.SampleDesc.Count!=1))return {};
    return {d.Width,d.Height,d.SampleDesc.Count,static_cast<UINT>(v.Format)};
}
}
