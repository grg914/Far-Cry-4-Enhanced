#include "bootstrap.hpp"
#include <wrl/client.h>
#include <cwchar>
#include <d3d11_1.h>
#include <array>
#include <cstring>
using Microsoft::WRL::ComPtr;
using Status=UINT (WINAPI*)();
using Stop=BOOL (WINAPI*)();
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 1;
    const bool privateDiscovery=std::wcscmp(argv[2],L"private-discovery")==0;
    const bool privatePassive=std::wcscmp(argv[2],L"private-passive")==0;
    const bool armed=std::wcscmp(argv[2],L"armed")==0;
    const bool swap=std::wcscmp(argv[2],L"swap")==0;
    const bool blocked=std::wcscmp(argv[2],L"blocked")==0;
    const bool missing=std::wcscmp(argv[2],L"missing-report")==0;
    const bool invalid=std::wcscmp(argv[2],L"invalid-report")==0;
    const bool existing=std::wcscmp(argv[2],L"existing-report")==0;
    const bool badMarker=std::wcscmp(argv[2],L"invalid-marker")==0;
    const bool rejected=missing||invalid||existing||badMarker;
    const bool discoveryRejected=std::wcscmp(argv[2],L"discovery-singlethreaded")==0;
    if(!privateDiscovery&&!privatePassive&&!armed&&!swap&&!blocked&&!rejected&&!discoveryRejected&&std::wcscmp(argv[2],L"passive")!=0)return 2;
    // Isolate environment and use a unique temporary destination. No game files.
    wchar_t folder[MAX_PATH]{},report[MAX_PATH]{};
    const auto count=GetTempPathW(MAX_PATH,folder);
    if(!count||count>=MAX_PATH||!GetTempFileNameW(folder,L"fc4",0,report))return 13;
    struct Cleanup {const wchar_t* p;~Cleanup(){DeleteFileW(p);}} cleanup{report};
    if(!existing&&!DeleteFileW(report))return 14;
    SetEnvironmentVariableW(L"FC4_ENHANCED_NGX_AUTO_DISCOVERY",(privateDiscovery||privatePassive)?L"1":nullptr);
    SetEnvironmentVariableW(L"FC4_ENHANCED_NATIVE_UPLOAD_MIRROR",(privateDiscovery||privatePassive)?L"1":nullptr);
    SetEnvironmentVariableW(L"FC4_ENHANCED_START_MARKER",nullptr);
    SetEnvironmentVariableW(L"FC4_ENHANCED_DISCOVER_RENDER",nullptr);
    SetEnvironmentVariableW(L"FC4_ENHANCED_CONSTANTS",L"0");
    SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT_FRAMES",L"1800");
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_DIAGNOSTICS",(armed||blocked||rejected||discoveryRejected)?L"1":L"0"))return 3;
    if(missing){
        SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT",nullptr);
    }else if(!SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT",invalid?L"relative.json":report))return 15;
    if(badMarker&&!SetEnvironmentVariableW(L"FC4_ENHANCED_START_MARKER",report))return 16;
    if(discoveryRejected&&!SetEnvironmentVariableW(L"FC4_ENHANCED_DISCOVER_RENDER",L"1"))return 19;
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
        if(SUCCEEDED(bad)||status()!=((armed||discoveryRejected)?FC4Armed:FC4Idle))result=8;
        if(rejected){
            // Correcting the environment after first creation must not arm late.
            if(existing&&!DeleteFileW(report))return 17;
            if(!SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT",report))return 18;
            SetEnvironmentVariableW(L"FC4_ENHANCED_START_MARKER",nullptr);
        }
        // No immediate context output: bootstrap must obtain it from the device.
        auto hr=create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,discoveryRejected?D3D11_CREATE_DEVICE_SINGLETHREADED:0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,nullptr);
        if(FAILED(hr)||!device||status()!=(armed?FC4Attached:FC4Idle))result=9;
        if(device){device->GetImmediateContext(context.GetAddressOf());if(!context)result=10;}
        if(discoveryRejected){
            if(!device||!(device->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED))return 20;
            if(!SetEnvironmentVariableW(L"FC4_ENHANCED_DISCOVER_RENDER",nullptr))return 21;
            ComPtr<ID3D11Device> second;
            const auto next=create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,second.GetAddressOf(),nullptr,nullptr);
            if(FAILED(next)||!second||status()!=FC4Idle)result=22;
        }
    }
    if(privateDiscovery||privatePassive){
        auto discovery=reinterpret_cast<BOOL (WINAPI*)()>(GetProcAddress(proxy,"FC4PrivateNgxDiscoveryArmed"));
        auto end=reinterpret_cast<HRESULT (WINAPI*)(BOOL)>(GetProcAddress(proxy,"FC4PrivateNgxStopDiscovery"));
        if(privatePassive){if(discovery||end)return 24;}
        else {
            if(!discovery||!end||!discovery())return 25;
            // Generic stop must not claim the private proxy is safe to unload.
            if(stop()||!discovery())return 38;
            // Exercise the actual extended detours in the existing isolated
            // WARP proxy; validate forwarding with a fixture-only readback.
            ComPtr<ID3D11DeviceContext1> extended;
            if(!context||FAILED(context.As(&extended)))return 29;
            D3D11_BUFFER_DESC bd{};bd.ByteWidth=128;bd.Usage=D3D11_USAGE_DEFAULT;
            bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
            ComPtr<ID3D11Buffer> constants,staging;
            if(FAILED(device->CreateBuffer(&bd,nullptr,constants.GetAddressOf())))return 30;
            bd.Usage=D3D11_USAGE_STAGING;bd.BindFlags=0;bd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(device->CreateBuffer(&bd,nullptr,staging.GetAddressOf())))return 31;
            std::array<UINT,32> pattern{};
            for(UINT i=0;i<pattern.size();++i)pattern[i]=0x3f800000u+i;
            extended->UpdateSubresource1(constants.Get(),0,nullptr,pattern.data(),0,0,0);
            extended->CopySubresourceRegion1(staging.Get(),0,0,0,0,constants.Get(),0,nullptr,0);
            D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)))return 32;
            const bool identical=mapped.pData&&std::memcmp(mapped.pData,pattern.data(),sizeof(pattern))==0;
            context->Unmap(staging.Get(),0);
            if(!identical)return 33;
            extended->DiscardResource(constants.Get());
            // Exercise real clear and view-discard detours with an isolated
            // one-pixel FP16 texture. Fixture-only CPU readback.
            D3D11_TEXTURE2D_DESC td{};td.Width=td.Height=td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
            td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
            ComPtr<ID3D11Texture2D> color,colorRead;ComPtr<ID3D11RenderTargetView> rtv;
            if(FAILED(device->CreateTexture2D(&td,nullptr,color.GetAddressOf()))||
               FAILED(device->CreateRenderTargetView(color.Get(),nullptr,rtv.GetAddressOf())))return 34;
            td.BindFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            if(FAILED(device->CreateTexture2D(&td,nullptr,colorRead.GetAddressOf())))return 35;
            const FLOAT first[]{0,1,0,1},second[]{1,0,1,0};
            context->ClearRenderTargetView(rtv.Get(),first);
            extended->ClearView(rtv.Get(),second,nullptr,0);
            context->CopyResource(colorRead.Get(),color.Get());
            if(FAILED(context->Map(colorRead.Get(),0,D3D11_MAP_READ,0,&mapped)))return 36;
            const std::array<unsigned short,4> expectedHalf{{0x3c00,0,0x3c00,0}};
            const bool clearOk=mapped.pData&&std::memcmp(mapped.pData,expectedHalf.data(),sizeof(expectedHalf))==0;
            context->Unmap(colorRead.Get(),0);
            if(!clearOk)return 37;
            extended->DiscardView(rtv.Get());
            const D3D11_RECT rect{0,0,1,1};extended->DiscardView1(rtv.Get(),&rect,1);
            rtv.Reset();colorRead.Reset();color.Reset();
            extended.Reset();constants.Reset();staging.Reset();
            ComPtr<ID3D11Device> other;
            if(FAILED(create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,other.GetAddressOf(),nullptr,nullptr))||
               !other||!discovery()||status()!=FC4Idle)return 26;
            if(end(FALSE)!=E_FAIL||!discovery()||end(TRUE)!=S_OK||discovery())return 27;
            other.Reset();
            if(FAILED(create(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,other.GetAddressOf(),nullptr,nullptr))||
               !other||discovery()||end(TRUE)!=S_FALSE)return 28;
        }
    }
    if(context)context->ClearState();
    // On failure retain the loaded DLL until process exit; never unload live hooks.
    if(!stop()||status()!=FC4Idle)return 11;
    chain.Reset();context.Reset();device.Reset();if(window)DestroyWindow(window);
    if(!FreeLibrary(proxy))return 12;
    return result;
}
