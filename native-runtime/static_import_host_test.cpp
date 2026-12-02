#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <cwchar>
#include <cstdio>
#include <string>
using Microsoft::WRL::ComPtr;
// MSVC x64 import-library symbol: the resolved IAT slot, not the EXE thunk.
// Read only; never patch the import table.
extern "C" decltype(&D3D11CreateDevice) __imp_D3D11CreateDevice;
using Status=UINT(WINAPI*)();
using Stop=BOOL(WINAPI*)();
static int fail(int code,HRESULT hr=E_FAIL){
    std::fprintf(stderr,"static import host step %d HRESULT=0x%08lx\n",code,static_cast<unsigned long>(hr));return code;
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return fail(1);
    const bool active=std::wcscmp(argv[1],L"active")==0;
    if(!active&&std::wcscmp(argv[1],L"passive")!=0)return fail(2);
    // No LoadLibrary call: the Windows loader must resolve the ordinary import.
    HMODULE proxy=nullptr;
    if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS|GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
        reinterpret_cast<LPCWSTR>(__imp_D3D11CreateDevice),&proxy))return fail(3);
    wchar_t exe[1024]{},dll[1024]{};
    DWORD e=GetModuleFileNameW(nullptr,exe,1024),m=GetModuleFileNameW(proxy,dll,1024);
    if(!e||e>=1024||!m||m>=1024)return fail(4);
    auto* slash=std::wcsrchr(exe,L'\\');if(!slash)return fail(5);
    std::wstring expected(exe,slash+1);expected+=L"d3d11.dll";
    if(_wcsicmp(expected.c_str(),dll)!=0){std::fwprintf(stderr,L"Unexpected import module: %ls\n",dll);return fail(6);}
    auto status=reinterpret_cast<Status>(GetProcAddress(proxy,"FC4ProxyStatus"));
    auto stop=reinterpret_cast<Stop>(GetProcAddress(proxy,"FC4ProxyStop"));
    if(!status||!stop||status()!=0||
       reinterpret_cast<decltype(&D3D11CreateDevice)>(GetProcAddress(proxy,"D3D11CreateDevice"))!=__imp_D3D11CreateDevice)return fail(7);
    wchar_t folder[MAX_PATH]{},report[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"fc4",0,report))return fail(8);
    DeleteFileW(report);
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_DIAGNOSTICS",active?L"1":L"0")||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT",report)||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_REPORT_FRAMES",L"2")||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_CONSTANTS",L"0"))return fail(9);
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    auto hr=D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf());
    if(FAILED(hr)||!d||!c)return fail(10,hr);
    int result=0;
    if(status()!=(active?2u:0u))result=fail(11);
    // Create a separate legacy factory, as indicated by FC64's normal imports.
    ComPtr<IDXGIFactory> factory;
    hr=CreateDXGIFactory(IID_PPV_ARGS(factory.GetAddressOf()));
    if(FAILED(hr))result=fail(12,hr);
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 isolated import host",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,160,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)result=fail(13);
    ComPtr<IDXGISwapChain> chain;
    if(!result){
        DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
        desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;
        desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
        hr=factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf());
        if(FAILED(hr)||!chain)result=fail(14,hr);
    }
    if(!result){
        hr=chain->Present(0,DXGI_PRESENT_TEST);if(hr!=S_OK)result=fail(15,hr);
        if(GetFileAttributesW(report)!=INVALID_FILE_ATTRIBUTES)result=fail(16);
        for(int i=0;i<2&&!result;++i){hr=chain->Present(0,0);if(hr!=S_OK)result=fail(17,hr);}
        const bool exists=GetFileAttributesW(report)!=INVALID_FILE_ATTRIBUTES;
        if(exists!=active)result=fail(18);
    }
    c->ClearState();if(!stop())return fail(19);
    chain.Reset();if(window)DestroyWindow(window);DeleteFileW(report);
    return result;
}
