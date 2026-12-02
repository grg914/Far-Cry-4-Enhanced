#include "bootstrap.hpp"
#include <wrl/client.h>
#include <string>
using Microsoft::WRL::ComPtr;
int run(IDXGISwapChain* chain,const wchar_t* path,const wchar_t* marker){
    if(!FC4BridgePresentWatching()||FC4BridgeReportResult()!=E_PENDING)return 4;
    if(chain->Present(0,DXGI_PRESENT_TEST)!=S_OK||FC4BridgeReportResult()!=E_PENDING)return 5;
    if(marker){
        for(unsigned i=0;i<31;++i)if(chain->Present(0,0)!=S_OK||FC4BridgeReportResult()!=E_PENDING)return 13;
        HANDLE f=CreateFileW(marker,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return 14;CloseHandle(f);
        // Poll at indices 0,30,60. After the 31 earlier presents, 30 more
        // presents reach index 60 and arm, without consuming the deadline.
        for(unsigned i=0;i<30;++i)if(chain->Present(0,0)!=S_OK||FC4BridgeReportResult()!=E_PENDING)return 15;
    }
    if(chain->Present(0,0)!=S_OK||FC4BridgeReportResult()!=E_PENDING)return 6;
    if(chain->Present(0,0)!=S_OK||FC4BridgeReportResult()!=S_OK)return 7;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 8;
    char bytes[1024]{};DWORD n=0;BOOL ok=ReadFile(f,bytes,sizeof(bytes)-1,&n,nullptr);CloseHandle(f);
    if(!ok||std::string(bytes,n).find("\"frames\":[]")==std::string::npos)return 9;
    if(chain->Present(0,0)!=S_OK||FC4BridgeReportResult()!=S_OK)return 10;
    return 0;
}
int main(int argc,char**){
    const bool manual=argc>1;
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"fc4",0,path))return 1;
    DeleteFileW(path);
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path))return 17;
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 Present report",WS_OVERLAPPEDWINDOW|WS_VISIBLE,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 2;
    if(!FC4BridgeArm()||FAILED(FC4BridgeScheduleReport(path,2,FALSE)))return 3;
    std::wstring marker=std::wstring(path)+L".start";
    if(manual&&FAILED(FC4BridgeWaitForMarker(marker.c_str())))return 16;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    auto hr=FC4BridgeCreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf());
    int result=FAILED(hr)?11:run(chain.Get(),path,manual?marker.c_str():nullptr);
    if(c)c->ClearState();if(!FC4BridgeStop())return 12;
    chain.Reset();DestroyWindow(window);DeleteFileW(path);if(manual)DeleteFileW(marker.c_str());
    for(const auto* suffix:{L".bridge.log",L".hooks.log"}){
        const auto log=std::wstring(path)+suffix;
        HANDLE f=CreateFileW(log.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return 18;
        char data[4096]{};DWORD count=0;BOOL ok=ReadFile(f,data,sizeof(data)-1,&count,nullptr);CloseHandle(f);
        const std::string contents(data,count);
        if(!ok||contents.find(suffix[1]==L'b'?"report_write":"present_success")==std::string::npos)return 19;
    }
    return result;
}
