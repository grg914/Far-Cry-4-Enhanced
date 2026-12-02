#include "bootstrap.hpp"
#include <array>
#include <atomic>
#include <cwchar>
#include <wrl/client.h>
namespace {
using CreateDevice = decltype(&D3D11CreateDevice);
using CreateSwap = decltype(&D3D11CreateDeviceAndSwapChain);
// Process lifetime system module; no work in DllMain and no FreeLibrary race.
HMODULE systemD3D() noexcept {
    static const HMODULE mod=[]() noexcept -> HMODULE {
        wchar_t path[1024]{};
        const UINT n=GetSystemDirectoryW(path,static_cast<UINT>(std::size(path)));
        constexpr wchar_t tail[]=L"\\d3d11.dll";
        if(!n||n>=std::size(path)||n+std::size(tail)>std::size(path))return nullptr;
        std::wmemcpy(path+n,tail,std::size(tail));
        const auto h=LoadLibraryExW(path,nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!h)return nullptr;
        wchar_t actual[1024]{};
        const DWORD len=GetModuleFileNameW(h,actual,static_cast<DWORD>(std::size(actual)));
        if(!len||len>=std::size(actual)||_wcsicmp(actual,path)!=0){FreeLibrary(h);return nullptr;}
        return h;
    }();
    return mod;
}
template<class T> T resolve(const char* symbol) noexcept {
    const auto mod=systemD3D();
    return mod ? reinterpret_cast<T>(GetProcAddress(mod,symbol)) : nullptr;
}
std::atomic<UINT> state{FC4Idle};
DWORD owner{};
std::array<FC4Observation,32> samples{};
UINT used{};
bool sameThread() noexcept { return owner==GetCurrentThreadId(); }
void WINAPI record(const FC4Observation* o) noexcept {
    if(o && sameThread() && used<samples.size()) samples[used++]=*o;
}
void tryAttach(HRESULT hr, ID3D11Device** d, ID3D11DeviceContext** c) noexcept {
    if(FAILED(hr)||state.load()!=FC4Armed||!sameThread())return;
    Microsoft::WRL::ComPtr<ID3D11Device> dev;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if(d&&*d)dev=*d;
    if(c&&*c)ctx=*c;
    if(!dev&&ctx)ctx->GetDevice(dev.GetAddressOf());
    if(dev&&!ctx)dev->GetImmediateContext(ctx.GetAddressOf());
    if(!dev||!ctx)return;
    state=FC4Start(dev.Get(),ctx.Get(),record)?FC4Attached:FC4AttachFailed;
    // Never replace the D3D result or its output pointers with diagnostic status.
}
}
extern "C" BOOL WINAPI FC4BridgeArm() noexcept {
    if(state.load()!=FC4Idle) return FALSE;
    owner=GetCurrentThreadId();used=0;state=FC4Armed;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeStop() noexcept {
    const auto current=state.load();
    if(current==FC4Idle)return TRUE;
    if(!sameThread())return FALSE;
    if((current==FC4Attached||current==FC4AttachFailed)&&!FC4Stop())return FALSE;
    owner=0;used=0;state=FC4Idle;return TRUE;
}
extern "C" UINT WINAPI FC4BridgeStatus() noexcept { return state.load(); }
extern "C" UINT WINAPI FC4BridgeObservationCount() noexcept { return sameThread()?used:0; }
extern "C" BOOL WINAPI FC4BridgeReadObservation(UINT i, FC4Observation* out) noexcept {
    if(!out||!sameThread()||i>=used)return FALSE;
    *out=samples[i];return TRUE;
}
extern "C" HRESULT WINAPI FC4BridgeCreateDevice(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    static const auto fn=resolve<CreateDevice>("D3D11CreateDevice");
    if(!fn)return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,d,level,c);tryAttach(hr,d,c);return hr;
}
extern "C" HRESULT WINAPI FC4BridgeCreateDeviceAndSwapChain(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,const DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** chain,
    ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    static const auto fn=resolve<CreateSwap>("D3D11CreateDeviceAndSwapChain");
    if(!fn)return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,desc,chain,d,level,c);tryAttach(hr,d,c);return hr;
}
