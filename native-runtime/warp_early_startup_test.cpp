#include "bootstrap.hpp"
#include <wrl/client.h>
#include <cstring>
using Microsoft::WRL::ComPtr;
struct FC4SlHandle {unsigned calls{},fail{};ID3D11Device* device{};};
static HRESULT WINAPI start(FC4SlHandle* h,UINT mode,BOOL,const char* id,const char* version,BOOL before) noexcept {
    if(h->calls++||mode!=3||!before||std::strlen(id)!=36||std::strcmp(version,"fixture"))return E_UNEXPECTED;
    return h->fail==1?E_FAIL:S_OK;
}
static HRESULT WINAPI device(FC4SlHandle* h,ID3D11Device* d) noexcept {
    if(h->calls++!=1||!d)return E_UNEXPECTED;
    h->device=d;return h->fail==2?E_FAIL:S_OK;
}
static HRESULT WINAPI presentation(FC4SlHandle* h,IDXGISwapChain** chain,BOOL before) noexcept {
    if(h->calls++!=2||!chain||!*chain||!before)return E_UNEXPECTED;
    ComPtr<ID3D11Device> d;
    if(FAILED((*chain)->GetDevice(IID_PPV_ARGS(d.GetAddressOf())))||d.Get()!=h->device)return E_INVALIDARG;
    // Model an SDK failure that consumes the caller's owning reference.
    // Never synthesize or restore the old pointer in the bridge.
    if(h->fail==4){(*chain)->Release();*chain=nullptr;return E_FAIL;}
    return h->fail==3?E_FAIL:S_OK;
}
static bool status(UINT phase,HRESULT result){
    FC4EarlyStatus s{};return FC4BridgeReadEarlyStatus(&s)==S_OK&&s.phase==phase&&s.result==result;
}
static HRESULT arm(FC4SlHandle& h){
    FC4EarlyStartupApi api{start,device,presentation};
    return FC4BridgeArmEarlyStartup(&h,&api,3,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","fixture");
}
static int combined(HWND w,unsigned failure){
    FC4SlHandle h{};h.fail=failure;
    if(arm(h)!=S_OK||!status(FC4EarlyArmed,E_PENDING)||FC4BridgeArm()||FC4BridgeStop()||
       arm(h)!=HRESULT_FROM_WIN32(ERROR_BUSY)||FC4BridgeClearEarlyStartup(FALSE)!=E_INVALIDARG)return 3;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    // Native creation result and output ownership survive optional SDK failures.
    auto hr=FC4BridgeCreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf());
    if(hr!=S_OK||!d||!c||((failure==4)==bool(chain)))return 4;
    if(h.calls!=(failure&&failure<3?failure:3)||!status(failure?FC4EarlyFailed:FC4EarlyPresentationBound,failure?E_FAIL:S_OK))return 5;
    if(FC4BridgeBindEarlyPresentation(chain.GetAddressOf(),TRUE)!=E_INVALIDARG)return 6;
    if(chain&&chain->Present(0,0)!=S_OK)return 7;
    c->ClearState();chain.Reset();c.Reset();d.Reset();
    if(FC4BridgeClearEarlyStartup(TRUE)!=S_OK||!status(FC4EarlyIdle,E_PENDING))return 8;
    return 0;
}
static int nativeFailure(){
    FC4SlHandle h{};
    if(arm(h)!=S_OK)return 17;
    auto hr=FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,nullptr,nullptr,nullptr);
    if(SUCCEEDED(hr)||h.calls!=1||!status(FC4EarlyFailed,hr))return 18;
    // A failed native call must not silently retry SDK init on the next valid one.
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||
       !d||!c||h.calls!=1||!status(FC4EarlyFailed,hr))return 19;
    c.Reset();d.Reset();
    return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:20;
}
static int split(HWND w){
    FC4SlHandle h{};
    if(arm(h)!=S_OK)return 9;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||h.calls!=2||!status(FC4EarlyDeviceBound,S_OK))return 10;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 11;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;
    if(FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 12;
    auto* own=chain.Detach();
    if(FC4BridgeBindEarlyPresentation(&own,FALSE)!=E_INVALIDARG||h.calls!=2)return 13;
    const auto hr=FC4BridgeBindEarlyPresentation(&own,TRUE);chain.Attach(own);
    if(hr!=S_OK||h.calls!=3||!status(FC4EarlyPresentationBound,S_OK))return 14;
    c->ClearState();chain.Reset();c.Reset();d.Reset();factory.Reset();adapter.Reset();dx.Reset();
    return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:15;
}
int main(){
    HWND w=CreateWindowExW(0,L"STATIC",L"FC4 early startup",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        0,0,160,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w)return 1;
    for(unsigned i=0;i<5;++i){const int rc=combined(w,i);if(rc)return rc;}
    const auto rc=split(w);DestroyWindow(w);
    if(rc)return rc;
    if(const auto failed=nativeFailure())return failed;
    if(!FC4BridgeArm()||!FC4BridgeStop())return 16;
    return 0;
}
