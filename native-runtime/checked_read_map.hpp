#pragma once
#include <d3d11.h>
namespace fc4native {
// Private nonblocking readback only. Do not alter native Map/Unmap forwarding.
// Only S_OK owns a map; any malformed successful output must be unmapped once.
// A successful result transfers that obligation to the caller, including
// paired readbacks when the second map fails.
template<class Context>
HRESULT checkedReadMap(Context* context,ID3D11Resource* resource,
    D3D11_MAPPED_SUBRESOURCE& mapped,UINT minRowBytes=0) noexcept {
    mapped={};
    if(!context||!resource)return E_INVALIDARG;
    const auto hr=context->Map(resource,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
    if(hr!=S_OK){mapped={};return FAILED(hr)?hr:E_FAIL;}
    if(!mapped.pData||(minRowBytes&&mapped.RowPitch<minRowBytes)){
        context->Unmap(resource,0);mapped={};return E_FAIL;
    }
    return S_OK;
}
}
