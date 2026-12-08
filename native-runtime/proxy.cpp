#include "bootstrap.hpp"
#include "game_build_guard.hpp"
#include "startup_trace.hpp"
#ifdef FC4_PRIVATE_NGX_PROXY
#include <wrl/client.h>
#ifndef FC4_ISOLATED_TEST_PROXY
#include "../private-ngx/ngx_proxy_host.hpp"
#endif
#endif
// Test-only, deliberately incomplete D3D11 export surface.
// No DllMain, no injection, no alteration of any original DLL.
namespace {
#ifdef FC4_PRIVATE_NGX_PROXY
bool privateAutoEnabled{};
#ifndef FC4_ISOLATED_TEST_PROXY
bool privateAutoTrial{};
#endif
bool privateFlag(const wchar_t* name) noexcept {
    wchar_t v[2]{};return GetEnvironmentVariableW(name,v,2)==1&&v[0]==L'1';
}
bool privateEnvironment() noexcept {
    return privateFlag(L"FC4_ENHANCED_NATIVE_UPLOAD_MIRROR")&&
        !privateFlag(L"FC4_ENHANCED_DIAGNOSTICS")&&
        !privateFlag(L"FC4_ENHANCED_PUBLICATION_TRACE")&&
        !privateFlag(L"FC4_ENHANCED_SPATIAL_PREVIEW")&&
        !privateFlag(L"FC4_ENHANCED_DISCOVERY_TRACE")&&
        !privateFlag(L"FC4_ENHANCED_TXAA_PROVENANCE");
}
void tryPrivateCandidate(HRESULT,D3D_DRIVER_TYPE,ID3D11Device**,ID3D11DeviceContext**,IDXGISwapChain**) noexcept;
#endif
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
#ifdef FC4_PRIVATE_NGX_PROXY
    // Freeze discovery and private trial options at first forwarded creation.
    privateAutoEnabled=privateFlag(L"FC4_ENHANCED_NGX_AUTO_DISCOVERY")&&privateEnvironment();
#ifndef FC4_ISOLATED_TEST_PROXY
    privateAutoTrial=privateAutoEnabled&&FC4PrivateNgxConfigureAutoTrial();
#endif
#endif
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
    const auto hr=FC4BridgeCreateDevice(a,t,sw,flags,levels,count,sdk,d,level,c);
#ifdef FC4_PRIVATE_NGX_PROXY
    tryPrivateCandidate(hr,t,d,c,nullptr);
#endif
    return hr;
}
extern "C" HRESULT WINAPI ProxyCreateDeviceAndSwapChain(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,const DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** chain,
    ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    configureOnce();
    const auto hr=FC4BridgeCreateDeviceAndSwapChain(a,t,sw,flags,levels,count,sdk,desc,chain,d,level,c);
#ifdef FC4_PRIVATE_NGX_PROXY
    tryPrivateCandidate(hr,t,d,c,chain);
#endif
    return hr;
}
extern "C" UINT WINAPI FC4ProxyStatus() noexcept {return FC4BridgeStatus();}
#ifndef FC4_PRIVATE_NGX_PROXY
extern "C" BOOL WINAPI FC4ProxyStop() noexcept {return FC4BridgeStop();}
#endif
extern "C" HRESULT WINAPI FC4ProxyArmConstants() noexcept {return FC4BridgeArmConstants();}
extern "C" HRESULT WINAPI FC4ProxyWriteReport(const wchar_t* path) noexcept {return FC4BridgeWriteReport(path);}

#ifdef FC4_PRIVATE_NGX_PROXY
namespace {
using Microsoft::WRL::ComPtr;
void WINAPI privateObserve(const FC4Observation*) noexcept {}
void WINAPI privatePresent() noexcept {}
SRWLOCK privateLock=SRWLOCK_INIT;
struct PrivateLock {
    PrivateLock() noexcept {AcquireSRWLockExclusive(&privateLock);}
    ~PrivateLock(){ReleaseSRWLockExclusive(&privateLock);}
};
bool privateDiscoveryArmed{},privateAttempted{};
bool privateBuildAllowed() noexcept {
#ifdef FC4_ISOLATED_TEST_PROXY
    // Only the existing isolated WARP fixture, never the packaged proxy.
    return true;
#else
    return fc4native::checkGameBuild()==fc4native::BuildCheck::verified;
#endif
}
HRESULT privateArmLocked(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* initial,
    FC4PresentSink sink,BOOL quiet,bool autoTrial=false) noexcept {
    FC4EarlyStatus early{};
    if(privateAttempted||privateDiscoveryArmed||!d||!c||!sink||!quiet||
       FC4BridgeStatus()!=FC4Idle||FC4BridgeReadEarlyStatus(&early)!=S_OK||early.phase!=FC4EarlyIdle||
       !privateEnvironment()||!privateBuildAllowed())return E_INVALIDARG;
    // One attempt per process, including partial startup failure.
    privateAttempted=true;
    BOOL retained=FALSE;
    const BOOL started=FC4StartTracked(d,c,privateObserve,&retained);
    // This is also a retained-cleanup obligation on a failed rollback.
    privateDiscoveryArmed=retained!=FALSE;
    if(!started)return E_FAIL;
    auto rollback=[]() noexcept {if(FC4Stop())privateDiscoveryArmed=false;return E_FAIL;};
    if(!FC4EnableNativePublicationDiscovery())return rollback();
#ifndef FC4_ISOLATED_TEST_PROXY
    if(autoTrial&&!FC4EnableNativePublicationActivation(FC4PrivateNgxAutoActivate,
        privateFlag(L"FC4_ENHANCED_NGX_QUALITY_PREPARE_ONLY")?TRUE:FALSE))return rollback();
#else
    if(autoTrial)return rollback();
#endif
    if(!FC4EnablePresentObserver(sink))return rollback();
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> a;ComPtr<IDXGIFactory> f;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||
       FAILED(dx->GetAdapter(a.GetAddressOf()))||FAILED(a->GetParent(IID_PPV_ARGS(f.GetAddressOf())))||
       !FC4WatchFactory(f.Get()))return rollback();
    if(initial&&(!FC4AdoptSwapChain(initial)||!FC4PresentWatching()))return rollback();
    return S_OK;
}
bool privateCandidate(ID3D11Device* d,D3D_DRIVER_TYPE driver) noexcept {
    if(!d||d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0||
       (d->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED))return false;
#ifdef FC4_ISOLATED_TEST_PROXY
    if(driver==D3D_DRIVER_TYPE_WARP)return true;
#endif
    if(driver!=D3D_DRIVER_TYPE_HARDWARE&&driver!=D3D_DRIVER_TYPE_UNKNOWN)return false;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;
    DXGI_ADAPTER_DESC desc{};
    return SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))&&
        SUCCEEDED(dx->GetAdapter(adapter.GetAddressOf()))&&
        SUCCEEDED(adapter->GetDesc(&desc))&&desc.VendorId==0x10de;
}
void tryPrivateCandidate(HRESULT hr,D3D_DRIVER_TYPE driver,ID3D11Device** d,
    ID3D11DeviceContext** c,IDXGISwapChain** chain) noexcept {
    if(!privateAutoEnabled||hr!=S_OK)return;
    PrivateLock lock;
    if(privateAttempted||privateDiscoveryArmed||!privateEnvironment()||FC4BridgeStatus()!=FC4Idle)return;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    IDXGISwapChain* initial=chain?*chain:nullptr;
    if(d&&*d)dev=*d;
    if(c&&*c)ctx=*c;
    if(!dev&&ctx)ctx->GetDevice(dev.GetAddressOf());
    if(!dev&&initial&&FAILED(initial->GetDevice(IID_PPV_ARGS(dev.GetAddressOf()))))return;
    if(!privateCandidate(dev.Get(),driver))return;
    if(!ctx)dev->GetImmediateContext(ctx.GetAddressOf());
    if(!ctx)return;
    // First eligible device is only a candidate, before returning it to the
    // caller. Exact native compose/blit/Present discovery still selects the
    // chain later. No SDK calls, geometry changes or guessed owner transfer.
    const auto armed=privateArmLocked(dev.Get(),ctx.Get(),initial,privatePresent,TRUE
#ifndef FC4_ISOLATED_TEST_PROXY
        ,privateAutoTrial
#endif
    );
    OutputDebugStringA(armed==S_OK?"fc4_ngx_candidate_discovery_armed":"fc4_ngx_candidate_discovery_rejected");
    // Never change the original creation HRESULT or its output pointers.
}
}
// A successful diagnostic stop alone cannot authorize unloading a private
// proxy with live hooks or a retained SDK host. Stop that route explicitly.
extern "C" BOOL WINAPI FC4ProxyStop() noexcept {
    PrivateLock lock;
    if(privateDiscoveryArmed)return FALSE;
#ifndef FC4_ISOLATED_TEST_PROXY
    if(FC4PrivateNgxHostRetained())return FALSE;
#endif
    return FC4BridgeStop();
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxArmDiscovery(ID3D11Device* d,ID3D11DeviceContext* c,
    IDXGISwapChain* initial,FC4PresentSink sink,BOOL quiet) noexcept {
    PrivateLock lock;return privateArmLocked(d,c,initial,sink,quiet);
}
extern "C" __declspec(dllexport) BOOL WINAPI FC4PrivateNgxDiscoveryArmed() noexcept {
    PrivateLock lock;return privateDiscoveryArmed?TRUE:FALSE;
}
extern "C" __declspec(dllexport) HRESULT WINAPI FC4PrivateNgxStopDiscovery(BOOL quiet) noexcept {
    PrivateLock lock;
    if(!privateDiscoveryArmed)return S_FALSE;
#ifndef FC4_ISOLATED_TEST_PROXY
    if(FC4PrivateNgxHostRetained())return E_FAIL;
#endif
    if(!quiet||!FC4Stop())return E_FAIL;
    privateDiscoveryArmed=false;return S_OK;
}
#endif
