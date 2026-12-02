#include "native_hooks.hpp"
#include "resolution.hpp"
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
int run(ID3D11Device* dev,IDXGIFactory* factory,HWND window){
    FC4SwapInfo info{};
    if(FC4ReadSwapChain(&info)||!FC4WatchFactory(factory)||FC4WatchFactory(factory))return 2;
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferDesc.Width=128;d.BufferDesc.Height=72;d.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count=1;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.BufferCount=1;
    d.OutputWindow=window;d.Windowed=TRUE;d.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    if(FAILED(factory->CreateSwapChain(dev,&d,chain.GetAddressOf()))||!chain)return 3;
    if(!FC4ReadSwapChain(&info)||info.width!=128||info.height!=72||info.samples!=1||info.format!=DXGI_FORMAT_R8G8B8A8_UNORM)return 4;
    using namespace fc4native;
    if(compare({64,36},{info.width,info.height})!=ResolutionEvidence::smallerSameAspect)return 5;
    // No buffer/RTV is held by the observer: a real resize should succeed.
    if(FAILED(chain->ResizeBuffers(1,192,108,DXGI_FORMAT_UNKNOWN,0)))return 6;
    if(!FC4ReadSwapChain(&info)||info.width!=192||info.height!=108)return 7;
    // Optional HDR query can be unsupported on WARP/headless CI, never blocks descriptor retrieval.
    return 0;
}
int main(){
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),nullptr,ctx.GetAddressOf())))return 1;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(dev.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 8;
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 DXGI test",WS_OVERLAPPEDWINDOW,0,0,200,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 9;
    if(!FC4Start(dev.Get(),ctx.Get(),discard)){DestroyWindow(window);return 10;}
    const int result=run(dev.Get(),factory.Get(),window);
    ctx->ClearState();if(!FC4Stop())return 11;
    FC4SwapInfo info{};if(FC4ReadSwapChain(&info))return 12;
    DestroyWindow(window);return result;
}
