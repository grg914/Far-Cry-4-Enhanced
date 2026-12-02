#include "native_hooks.hpp"
#include <wrl/client.h>
#include <thread>
#include <atomic>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
std::atomic<unsigned> callbacks{0};
void WINAPI presented() noexcept {++callbacks;}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> f;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(f.GetAddressOf()))))return 2;
    if(!FC4Start(d.Get(),c.Get(),discard)||!FC4EnableRenderDiscovery()||!FC4EnablePresentObserver(presented)||!FC4WatchFactory(f.Get()))return 3;
    int workerResult=0;
    std::thread worker([&]{
        HWND w=CreateWindowExW(0,L"STATIC",L"FC4 cross-thread factory",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!w){workerResult=4;return;}
        DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
        desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;
        desc.OutputWindow=w;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        ComPtr<IDXGISwapChain> chain;
        if(FAILED(f->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf()))||!chain)workerResult=5;
        else {
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=0)workerResult=6;
            // This is the real immediate context, on the worker. No draw
            // resources are needed to identify a PSSetShader call.
            c->PSSetShader(nullptr,nullptr,0);
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=1)workerResult=7;
            if(chain->Present(0,0)!=S_OK||callbacks.load()!=2)workerResult=11;
            HWND w2=CreateWindowExW(0,L"STATIC",L"Replacement chain",WS_OVERLAPPEDWINDOW|WS_VISIBLE,180,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!w2)workerResult=12;
            else {
                desc.OutputWindow=w2;desc.BufferDesc.Width=96;desc.BufferDesc.Height=80;
                ComPtr<IDXGISwapChain> second;
                if(FAILED(f->CreateSwapChain(d.Get(),&desc,second.GetAddressOf()))||!second)workerResult=13;
                else {
                    for(unsigned i=0;i<29;++i)
                        if(second->Present(0,0)!=S_OK||callbacks.load()!=2)workerResult=14;
                    if(second->Present(0,0)!=S_OK||callbacks.load()!=3)workerResult=15;
                    FC4TargetInfo info{};
                    if(!FC4ReadBackBuffer(&info)||info.width!=96||info.height!=80)workerResult=16;
                    if(!FC4SetObservationEnabled(TRUE))workerResult=17;
                    if(chain->Present(0,0)!=S_OK||callbacks.load()!=3)workerResult=18;
                    if(second->Present(0,0)!=S_OK||callbacks.load()!=4)workerResult=19;
                }
                second.Reset();DestroyWindow(w2);
            }
        }
        chain.Reset();DestroyWindow(w);
    });
    worker.join();
    int result=workerResult;
    if(!result&&!FC4PresentWatching())result=8;
    if(!result&&callbacks.load()!=4)result=9;
    c->ClearState();if(!FC4Stop())return 10;
    return result;
}
