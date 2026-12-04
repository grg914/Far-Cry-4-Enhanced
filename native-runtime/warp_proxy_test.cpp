#include "bootstrap.hpp"
#include <wrl/client.h>
#include <cwchar>
using Microsoft::WRL::ComPtr;
using Status=UINT (WINAPI*)();
using Stop=BOOL (WINAPI*)();
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 1;
    const bool armed=std::wcscmp(argv[2],L"armed")==0;
    const bool swap=std::wcscmp(argv[2],L"swap")==0;
    const bool blocked=std::wcscmp(argv[2],L"blocked")==0;
    if(!armed&&!swap&&!blocked&&std::wcscmp(argv[2],L"passive")!=0)return 2;
    // Opt-in is scoped to this test process, before the first call.
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_DIAGNOSTICS",(armed||blocked)?L"1":L"0"))return 3;
    HMODULE proxy=LoadLibraryExW(argv[1],nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_APPLICATION_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!proxy)return 4;
    auto create=reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(proxy,"D3D11CreateDevice"));
    auto createSwap=reinterpret_cast<decltype(&D3D11CreateDeviceAndSwapChain)>(GetProcAddress(proxy,"D3D11CreateDeviceAndSwapChain"));
    auto status=reinterpret_cast<Status>(GetProcAddress(proxy,"FC4ProxyStatus"));
    auto stop=reinterpret_cast<Stop>(GetProcAddress(proxy,"FC4ProxyStop"));
    if(!create||!createSwap||!status||!stop||status()!=FC4Idle)return 5;
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    HWND window=nullptr;
    int result=0;
    if(swap){
        window=CreateWindowExW(0,L"STATIC",L"FC4 proxy test",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!window)return 6;
        DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
        desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;
        desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        auto hr=createSwap(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),device.GetAddressOf(),nullptr,context.GetAddressOf());
        if(FAILED(hr)||!device||!context||!chain||status()!=FC4Idle)result=7;
    }else{
        auto bad=create(nullptr,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,nullptr,nullptr,nullptr);
        if(SUCCEEDED(bad)||status()!=(armed?FC4Armed:FC4Idle))result=8;
        // No immediate context output: bootstrap must obtain it from the device.
        auto hr=create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,nullptr);
        if(FAILED(hr)||!device||status()!=(armed?FC4Attached:FC4Idle))result=9;
        if(device){device->GetImmediateContext(context.GetAddressOf());if(!context)result=10;}
    }
    if(context)context->ClearState();
    // On failure retain the loaded DLL until process exit; never unload live hooks.
    if(!stop()||status()!=FC4Idle)return 11;
    chain.Reset();context.Reset();device.Reset();if(window)DestroyWindow(window);
    if(!FreeLibrary(proxy))return 12;
    return result;
}
