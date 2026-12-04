#include "bootstrap.hpp"
#include "game_build_guard.hpp"
#include "startup_trace.hpp"
// Test-only, deliberately incomplete D3D11 export surface.
// No DllMain, no injection, no alteration of any original DLL.
namespace {
UINT reportDeadline() noexcept {
    wchar_t value[8]{};
    const DWORD n=GetEnvironmentVariableW(L"FC4_ENHANCED_REPORT_FRAMES",value,8);
    if(!n||n>=8)return 1800;
    UINT result=0;
    for(DWORD i=0;i<n;++i){
        if(value[i]<L'0'||value[i]>L'9')return 1800;
        result=result*10+static_cast<UINT>(value[i]-L'0');
        if(result>36000)return 1800;
    }
    return result?result:1800;
}
INIT_ONCE once=INIT_ONCE_STATIC_INIT;
BOOL CALLBACK configure(PINIT_ONCE,PVOID,PVOID*) noexcept {
    wchar_t v[2]{};
    if(GetEnvironmentVariableW(L"FC4_ENHANCED_DIAGNOSTICS",v,2)!=1||v[0]!=L'1')return TRUE;
#ifndef FC4_ISOLATED_TEST_PROXY
    const auto result=fc4native::checkGameBuild();
    const auto label=fc4native::buildCheckLabel(result);
    static fc4native::StartupTrace guardTrace;
    guardTrace.event(L".guard.log",0,label,result==fc4native::BuildCheck::verified?S_OK:E_ACCESSDENIED,true);
    OutputDebugStringA(label);
    // INIT_ONCE caches the decision even on rejection. Never arm later.
    if(result!=fc4native::BuildCheck::verified)return TRUE;
#endif
    // Validate the required diagnostic destination before arming. A missing,
    // malformed or existing output cannot silently become an armed session.
    wchar_t path[1024]{},capture[2]{};
    const auto n=GetEnvironmentVariableW(L"FC4_ENHANCED_REPORT",path,1024);
    if(n<4||n>=1024||path[1]!=L':'||path[2]!=L'\\'||
       GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES||GetLastError()!=ERROR_FILE_NOT_FOUND){
        OutputDebugStringA("fc4_diagnostic_report_path_rejected");
        return TRUE;
    }
    if(!FC4BridgeArm())return TRUE;
    const bool constants=GetEnvironmentVariableW(L"FC4_ENHANCED_CONSTANTS",capture,2)==1&&capture[0]==L'1';
    bool configured=SUCCEEDED(FC4BridgeScheduleReport(path,reportDeadline(),constants?TRUE:FALSE));
    wchar_t discovery[2]{};
    if(configured&&GetEnvironmentVariableW(L"FC4_ENHANCED_DISCOVER_RENDER",discovery,2)==1&&discovery[0]==L'1')
        configured=FC4BridgeEnableRenderDiscovery()!=FALSE;
    wchar_t marker[1024]{};
    const auto m=GetEnvironmentVariableW(L"FC4_ENHANCED_START_MARKER",marker,1024);
    if(configured&&m)
        configured=m<1024&&SUCCEEDED(FC4BridgeWaitForMarker(marker));
    if(!configured){
        // Still on the arm owner, before either forwarded creation. No
        // diagnostic hooks have been installed. INIT_ONCE prevents retry.
        FC4BridgeStop();
        OutputDebugStringA("fc4_diagnostic_configuration_rejected");
    }
    return TRUE;
}
void configureOnce() noexcept {
    InitOnceExecuteOnce(&once,configure,nullptr,nullptr);
}
}
extern "C" HRESULT WINAPI ProxyCreateDevice(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    configureOnce();
    return FC4BridgeCreateDevice(a,t,sw,flags,levels,count,sdk,d,level,c);
}
extern "C" HRESULT WINAPI ProxyCreateDeviceAndSwapChain(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,const DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** chain,
    ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    configureOnce();
    return FC4BridgeCreateDeviceAndSwapChain(a,t,sw,flags,levels,count,sdk,desc,chain,d,level,c);
}
extern "C" UINT WINAPI FC4ProxyStatus() noexcept {return FC4BridgeStatus();}
extern "C" BOOL WINAPI FC4ProxyStop() noexcept {return FC4BridgeStop();}
extern "C" HRESULT WINAPI FC4ProxyArmConstants() noexcept {return FC4BridgeArmConstants();}
extern "C" HRESULT WINAPI FC4ProxyWriteReport(const wchar_t* path) noexcept {return FC4BridgeWriteReport(path);}
