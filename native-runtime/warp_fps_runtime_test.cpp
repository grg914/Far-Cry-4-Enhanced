#include "native_hooks.hpp"
#include <wrl/client.h>
#include <thread>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
void WINAPI afterPresent() noexcept {}
int exercise(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain){
    FC4FpsOverlayState state{};
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED)return 3;
    if(!FC4Start(d,c,discard))return 4;
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED)return 5;
    if(!FC4EnablePresentObserver(afterPresent)||!FC4AdoptSwapChain(chain)||!FC4PresentWatching())return 6;
    if(FC4ReadFpsOverlayState(&state)!=S_OK||state.requestedMode!=FC4FpsOff||
       state.lastDrawAndPresent!=E_PENDING)return 7;
    HRESULT request=E_FAIL;
    std::thread ui([&]{request=FC4RequestFpsOverlayMode(FC4FpsOnly);});
    ui.join();
    if(request!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.requestedMode!=FC4FpsOnly||state.lastProcessedMode!=FC4FpsOff||
       state.lastDrawAndPresent!=E_PENDING)return 8;
    if(FC4RequestFpsOverlayMode(3)!=E_INVALIDARG)return 9;
    if(chain->Present(0,DXGI_PRESENT_TEST)!=S_OK||
       FC4ReadFpsOverlayState(&state)!=S_OK||state.lastDrawAndPresent!=E_PENDING)return 10;
    if(chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOnly||state.lastDrawAndPresent!=S_OK)return 11;
    if(FC4RequestFpsOverlayMode(FC4FpsDiagnosticFrameTime)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsDiagnosticFrameTime||state.lastDrawAndPresent!=S_OK)return 12;
    if(FC4RequestFpsOverlayMode(FC4FpsOff)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOff||state.lastDrawAndPresent!=S_FALSE)return 13;
    if(FC4RequestFpsOverlayMode(FC4FpsOnly)!=S_OK||
       chain->Present(0,0)!=S_OK||FC4ReadFpsOverlayState(&state)!=S_OK||
       state.lastProcessedMode!=FC4FpsOnly||state.lastDrawAndPresent!=S_OK)return 14;
    return 0;
}
int main(){
    SetEnvironmentVariableW(L"FC4_ENHANCED_FPS",nullptr);
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 FPS runtime setting",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        0,0,400,280,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 1;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=320;desc.BufferDesc.Height=180;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;
    desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    if(FAILED(D3D11CreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf())))return 2;
    const int result=exercise(d.Get(),c.Get(),chain.Get());
    c->ClearState();
    if(!FC4Stop())return 15;
    FC4FpsOverlayState state{};
    if(FC4ReadFpsOverlayState(&state)!=E_UNEXPECTED||
       FC4RequestFpsOverlayMode(FC4FpsOnly)!=E_UNEXPECTED)return 16;
    chain.Reset();DestroyWindow(window);
    return result;
}
