#ifdef _WIN32
#include "hdr_dxgi.hpp"
#include <wrl/client.h>
namespace fc4::hdr {
HRESULT inspectOutput(IDXGISwapChain* c,OutputSupport& result) noexcept {
    result={}; if(!c)return E_POINTER;
    using Microsoft::WRL::ComPtr; ComPtr<IDXGISwapChain3> sc; HRESULT hr=c->QueryInterface(IID_PPV_ARGS(sc.GetAddressOf()));if(FAILED(hr))return hr;
    DXGI_SWAP_CHAIN_DESC1 desc{};hr=sc->GetDesc1(&desc);if(FAILED(hr))return hr;
    result.float16Flip=desc.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&(desc.SwapEffect==DXGI_SWAP_EFFECT_FLIP_DISCARD||desc.SwapEffect==DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL)&&desc.SampleDesc.Count==1;
    ComPtr<IDXGIOutput> out;hr=sc->GetContainingOutput(out.GetAddressOf());if(FAILED(hr))return hr;
    ComPtr<IDXGIOutput6> advanced;hr=out.As(&advanced);if(FAILED(hr))return hr;
    DXGI_OUTPUT_DESC1 od{};hr=advanced->GetDesc1(&od);if(FAILED(hr))return hr;
    result.displayHdr=od.ColorSpace==DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;result.maxLuminance=od.MaxLuminance;
    UINT support=0;hr=sc->CheckColorSpaceSupport(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709,&support);if(FAILED(hr))return hr;
    result.scRgbPresent=(support&DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)!=0;return S_OK;
}
}
#endif
