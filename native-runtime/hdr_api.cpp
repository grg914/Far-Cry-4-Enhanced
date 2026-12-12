#include "hdr_api.hpp"
#include "hdr_pass.hpp"
#include "native_query_guard.hpp"
#include "hdr_dxgi.hpp"
#include "hdr_output_policy.hpp"
#include <wrl/client.h>
#include <new>
using Microsoft::WRL::ComPtr;
struct FC4HdrHandle {
    fc4native::HdrPass pass;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    DWORD owner{};
};
namespace {
bool owner(FC4HdrHandle* h) noexcept {return h&&h->owner==GetCurrentThreadId();}
struct GuardedRender {
    FC4HdrHandle* handle{};
    ID3D11ShaderResourceView* scene{};
    ID3D11ShaderResourceView* ui{};
    ID3D11RenderTargetView* output{};
    fc4::hdr::Settings settings{};
};
HRESULT renderUnderQueryGuard(void* value) noexcept {
    auto* r=static_cast<GuardedRender*>(value);
    return r&&r->handle?r->handle->pass.render(r->scene,r->ui,r->output,r->settings):E_INVALIDARG;
}
}
extern "C" HRESULT WINAPI FC4HdrCreate(ID3D11DeviceContext* ctx,FC4HdrHandle** out) noexcept {
    if(!out||!ctx)return E_POINTER;
    if(*out)return E_INVALIDARG;
    auto h=new(std::nothrow) FC4HdrHandle{};
    if(!h)return E_OUTOFMEMORY;
    const auto hr=h->pass.initialize(ctx);
    if(FAILED(hr)){delete h;return hr;}
    ctx->GetDevice(h->device.GetAddressOf());h->context=ctx;h->owner=GetCurrentThreadId();*out=h;return S_OK;
}
extern "C" HRESULT WINAPI FC4HdrRender(FC4HdrHandle* h,ID3D11ShaderResourceView* scene,ID3D11ShaderResourceView* ui,ID3D11RenderTargetView* output,float peak,float white,float uiWhite) noexcept {
    if(!owner(h))return E_INVALIDARG;
    return h->pass.render(scene,ui,output,{peak,white,uiWhite});
}
extern "C" HRESULT WINAPI FC4HdrRenderCalibrated(FC4HdrHandle* h,ID3D11ShaderResourceView* scene,ID3D11ShaderResourceView* ui,ID3D11RenderTargetView* output,float peak,float white,float uiWhite,float exposureEv,float blackClipNits) noexcept {
    if(!owner(h))return E_INVALIDARG;
    return h->pass.render(scene,ui,output,{peak,white,uiWhite,exposureEv,blackClipNits});
}
extern "C" HRESULT WINAPI FC4HdrRenderGuarded(FC4HdrHandle* h,ID3D11ShaderResourceView* scene,ID3D11ShaderResourceView* ui,ID3D11RenderTargetView* output,float peak,float white,float uiWhite,float exposureEv,float blackClipNits) noexcept {
    if(!owner(h))return E_INVALIDARG;
    GuardedRender call{h,scene,ui,output,{peak,white,uiWhite,exposureEv,blackClipNits}};
    return fc4native::withNativeQueryGuard(h->context.Get(),renderUnderQueryGuard,&call);
}
extern "C" HRESULT WINAPI FC4HdrConfigureOutput(FC4HdrHandle* h,IDXGISwapChain* chain) noexcept {
    if(!owner(h)||!chain)return E_INVALIDARG;
    ComPtr<ID3D11Device> d;ComPtr<IUnknown> actual,expected;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(d.GetAddressOf())))||FAILED(d.As(&actual))||FAILED(h->device.As(&expected))||actual.Get()!=expected.Get())return E_INVALIDARG;
    ComPtr<IDXGISwapChain3> sc;
    HRESULT hr=chain->QueryInterface(IID_PPV_ARGS(sc.GetAddressOf()));if(FAILED(hr))return hr;
    DXGI_SWAP_CHAIN_DESC1 desc{};hr=sc->GetDesc1(&desc);if(FAILED(hr))return hr;
    if(desc.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||desc.SampleDesc.Count!=1||
      (desc.SwapEffect!=DXGI_SWAP_EFFECT_FLIP_DISCARD&&desc.SwapEffect!=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL))return DXGI_ERROR_UNSUPPORTED;
    fc4::hdr::OutputSupport support{};
    hr=fc4::hdr::inspectOutput(chain,support);if(FAILED(hr))return hr;
    if(!fc4native::allowScRgbOutput(true,support.float16Flip,support.displayHdr,support.scRgbPresent))return DXGI_ERROR_UNSUPPORTED;
    return sc->SetColorSpace1(DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709);
}
extern "C" HRESULT WINAPI FC4HdrDestroy(FC4HdrHandle* h) noexcept {
    if(!owner(h))return E_INVALIDARG;
    delete h;return S_OK;
}
