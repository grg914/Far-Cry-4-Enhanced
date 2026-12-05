#include "bootstrap.hpp"
#include <wrl/client.h>
#include <cstring>
#include <thread>
#include <future>
using Microsoft::WRL::ComPtr;
struct FC4SlHandle {unsigned calls{},fail{};ID3D11Device* device{};FC4EarlyDlaaInstaller installer{};bool attached{};};
static HRESULT WINAPI start(FC4SlHandle* h,UINT mode,BOOL,const char* id,const char* version,BOOL before) noexcept {
    if(h->calls++||mode!=3||!before||std::strlen(id)!=36||std::strcmp(version,"fixture"))return E_UNEXPECTED;
    return h->fail==1?E_FAIL:S_OK;
}
static HRESULT WINAPI device(FC4SlHandle* h,ID3D11Device* d) noexcept {
    if(h->calls++!=1||!d)return E_UNEXPECTED;
    h->device=d;return h->fail==2?E_FAIL:S_OK;
}
static HRESULT WINAPI presentation(FC4SlHandle* h,IDXGISwapChain** chain,BOOL before) noexcept {
    if(h->calls++!=2||!chain||!*chain||!before)return E_UNEXPECTED;
    ComPtr<ID3D11Device> d;
    if(FAILED((*chain)->GetDevice(IID_PPV_ARGS(d.GetAddressOf())))||d.Get()!=h->device)return E_INVALIDARG;
    // Model an SDK failure that consumes the caller's owning reference.
    // Never synthesize or restore the old pointer in the bridge.
    if(h->fail==4){(*chain)->Release();*chain=nullptr;return E_FAIL;}
    return h->fail==3?E_FAIL:S_OK;
}
static bool status(UINT phase,HRESULT result){
    FC4EarlyStatus s{};return FC4BridgeReadEarlyStatus(&s)==S_OK&&s.phase==phase&&s.result==result;
}
static HRESULT arm(FC4SlHandle& h){
    FC4EarlyStartupApi api{start,device,presentation};
    return FC4BridgeArmEarlyStartup(&h,&api,3,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","fixture");
}
static int combined(HWND w,unsigned failure){
    FC4SlHandle h{};h.fail=failure;
    if(arm(h)!=S_OK||!status(FC4EarlyArmed,E_PENDING)||FC4BridgeArm()||FC4BridgeStop()||
       arm(h)!=HRESULT_FROM_WIN32(ERROR_BUSY)||FC4BridgeClearEarlyStartup(FALSE)!=E_INVALIDARG)return 3;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    // Native creation result and output ownership survive optional SDK failures.
    auto hr=FC4BridgeCreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf());
    if(hr!=S_OK||!d||!c||((failure==4)==bool(chain)))return 4;
    if(h.calls!=(failure&&failure<3?failure:3)||!status(failure?FC4EarlyFailed:FC4EarlyPresentationBound,failure?E_FAIL:S_OK))return 5;
    if(FC4BridgeBindEarlyPresentation(chain.GetAddressOf(),TRUE)!=E_INVALIDARG)return 6;
    if(chain&&chain->Present(0,0)!=S_OK)return 7;
    c->ClearState();chain.Reset();c.Reset();d.Reset();
    if(FC4BridgeClearEarlyStartup(TRUE)!=S_OK||!status(FC4EarlyIdle,E_PENDING))return 8;
    return 0;
}
static int nativeFailure(){
    FC4SlHandle h{};
    if(arm(h)!=S_OK)return 17;
    auto hr=FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,nullptr,nullptr,nullptr);
    if(SUCCEEDED(hr)||h.calls!=1||!status(FC4EarlyFailed,hr))return 18;
    // A failed native call must not silently retry SDK init on the next valid one.
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||
       !d||!c||h.calls!=1||!status(FC4EarlyFailed,hr))return 19;
    c.Reset();d.Reset();
    return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:20;
}
static int split(HWND w){
    FC4SlHandle h{};
    if(arm(h)!=S_OK)return 9;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||h.calls!=2||!status(FC4EarlyDeviceBound,S_OK))return 10;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 11;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;
    if(FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 12;
    auto* own=chain.Detach();
    if(FC4BridgeBindEarlyPresentation(&own,FALSE)!=E_INVALIDARG||h.calls!=2)return 13;
    const auto hr=FC4BridgeBindEarlyPresentation(&own,TRUE);chain.Attach(own);
    if(hr!=S_OK||h.calls!=3||!status(FC4EarlyPresentationBound,S_OK))return 14;
    c->ClearState();chain.Reset();c.Reset();d.Reset();factory.Reset();adapter.Reset();dx.Reset();
    return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:15;
}
static HRESULT WINAPI provide(void*,ID3D11DeviceContext*,UINT,FC4SlNativeDlaaFrame*) noexcept {return E_FAIL;}
static HRESULT WINAPI capture(void*,ID3D11DeviceContext*,UINT64,ID3D11UnorderedAccessView*,ID3D11ShaderResourceView*) noexcept {return E_FAIL;}
static HRESULT WINAPI compose(void*,ID3D11DeviceContext*,UINT64,ID3D11ShaderResourceView*,ID3D11RenderTargetView*,ID3D11RenderTargetView*) noexcept {return E_FAIL;}
static void WINAPI cancel(void*) noexcept {}
static HRESULT WINAPI words(void*,UINT64,const float*) noexcept {return E_FAIL;}
static HRESULT WINAPI attachDlaa(FC4SlHandle* h,IDXGISwapChain* chain,FC4EarlyDlaaInstaller installer,
    void*,FC4EarlyDlaaProvider provider,BOOL autoExposure,UINT frameBase) noexcept {
    if(h->calls++!=3||!chain||!installer||provider!=provide||!autoExposure||frameBase!=10)return E_UNEXPECTED;
    h->installer=installer;
    if(h->fail==5)return E_FAIL;
    FC4NativeDlaaCallbacks cb{h,capture,compose,cancel};
    const auto hr=installer(chain,&cb,words,words);
    h->attached=hr==S_OK;return hr;
}
static HRESULT WINAPI detachDlaa(FC4SlHandle* h,BOOL quiet) noexcept {
    if(h->calls++!=4||!quiet||!h->attached)return E_UNEXPECTED;
    const auto hr=h->installer(nullptr,nullptr,nullptr,nullptr);
    if(hr==S_OK)h->attached=false;
    return hr;
}
static int selectedDlaa(HWND w,bool fail){
    FC4SlHandle h{};h.fail=fail?5:0;
    FC4EarlyStartupApi api{start,device,presentation};
    FC4EarlyDlaaApi dlaa{attachDlaa,detachDlaa,nullptr,provide,TRUE,10};
    constexpr char id[]="e86ff07d-5c71-4016-9195-54c21d097336";
    dlaa.linearNonPreExposedScene=FALSE;
    if(FC4BridgeStartSelectedDlaa(&h,&api,&dlaa,id,"fixture")!=E_INVALIDARG||h.calls)return 30;
    dlaa.linearNonPreExposedScene=TRUE;
    if(FC4BridgeStartSelectedDlaa(&h,&api,&dlaa,id,"fixture")!=S_OK||h.calls!=1)return 31;
    ComPtr<ID3D11Device> d,probe;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,probe.GetAddressOf(),nullptr,nullptr)!=S_OK||
       FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||
       FC4BridgeBindSelectedDevice(probe.Get(),FALSE)!=E_INVALIDARG||h.calls!=1)return 32;
    if(FC4BridgeBindSelectedDevice(d.Get(),TRUE)!=S_OK||h.calls!=2||FC4BridgeClearEarlyStartup(TRUE)!=E_INVALIDARG)return 33;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 34;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=128;desc.BufferDesc.Height=72;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;
    if(FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 35;
    auto* own=chain.Detach();
    const auto hr=FC4BridgeBindEarlyPresentation(&own,TRUE);chain.Attach(own);
    if(hr!=(fail?E_FAIL:S_OK)||!chain||h.calls!=4||h.attached==fail)return 36;
    if(!status(fail?FC4EarlyFailed:FC4EarlyPresentationBound,hr))return 37;
    if(chain->Present(0,0)!=S_OK||FC4BridgeStopSelectedDlaa(FALSE)!=E_INVALIDARG||FC4BridgeClearEarlyStartup(TRUE)!=E_INVALIDARG)return 38;
    c->ClearState();c->Flush();
    // The fixture explicitly waits for GPU quiescence before detaching.
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> ready;
    if(FAILED(d->CreateQuery(&qd,ready.GetAddressOf())))return 39;
    c->End(ready.Get());c->Flush();BOOL done=FALSE;
    for(unsigned i=0;i<2000&&!done;++i){
        if(FAILED(c->GetData(ready.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH)))return 40;
        if(!done)Sleep(1);
    }
    if(!done||FC4BridgeStopSelectedDlaa(TRUE)!=S_OK||h.attached||h.calls!=(fail?4u:5u))return 41;
    chain.Reset();c.Reset();d.Reset();probe.Reset();factory.Reset();adapter.Reset();dx.Reset();
    return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:42;
}
static HRESULT WINAPI transferReject(FC4SlHandle*,DWORD,BOOL) noexcept {return E_FAIL;}
static HRESULT WINAPI transferAccept(FC4SlHandle* h,DWORD target,BOOL quiet) noexcept {
    return h&&h->calls==2&&target!=GetCurrentThreadId()&&quiet?S_OK:E_INVALIDARG;
}
static int selectedTransfer(){
    FC4SlHandle h{};
    FC4EarlyStartupApi api{start,device,presentation};
    FC4EarlyDlaaApi dlaa{attachDlaa,detachDlaa,nullptr,provide,TRUE,10};
    if(FC4BridgeStartSelectedDlaa(&h,&api,&dlaa,"e86ff07d-5c71-4016-9195-54c21d097336","fixture")!=S_OK)return 51;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        d.GetAddressOf(),nullptr,c.GetAddressOf())!=S_OK||FC4BridgeBindSelectedDevice(d.Get(),TRUE)!=S_OK)return 52;
    std::promise<DWORD> id;auto target=id.get_future();
    std::promise<bool> go;auto ready=go.get_future();
    int workerResult=0;
    std::thread worker([&]{
        id.set_value(GetCurrentThreadId());
        if(!ready.get())return;
        if(!status(FC4EarlyDeviceBound,S_OK)||FC4BridgeTransferEarlyOwner(transferAccept,GetCurrentThreadId(),TRUE)!=E_INVALIDARG){
            workerResult=53;return;
        }
        // A real WARP swapchain is created on the new owner; do not use a
        // window owned by the waiting startup thread.
        HWND w=CreateWindowExW(0,L"STATIC",L"FC4 transferred owner",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
            0,0,160,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
        if(!w){workerResult=54;return;}
        auto finish=[&]()->int{
            ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
            if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 55;
            DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=128;desc.BufferDesc.Height=72;
            desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
            desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
            ComPtr<IDXGISwapChain> chain;
            if(FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 56;
            if(FC4BridgeBindEarlyPresentation(chain.GetAddressOf(),TRUE)!=S_OK||!h.attached||h.calls!=4)return 57;
            // No GPU submissions in this fixture after creation. Detach on
            // the new owner before releasing the owning chain.
            if(FC4BridgeStopSelectedDlaa(TRUE)!=S_OK||h.attached||h.calls!=5)return 58;
            return FC4BridgeClearEarlyStartup(TRUE)==S_OK?0:59;
        };
        workerResult=finish();DestroyWindow(w);
    });
    const DWORD tid=target.get();
    bool valid=FC4BridgeTransferEarlyOwner(transferAccept,tid,FALSE)==E_INVALIDARG&&
        FC4BridgeTransferEarlyOwner(transferReject,tid,TRUE)==E_FAIL&&status(FC4EarlyDeviceBound,S_OK);
    bool transferred=valid&&FC4BridgeTransferEarlyOwner(transferAccept,tid,TRUE)==S_OK;
    if(transferred){FC4EarlyStatus s{};valid=FC4BridgeReadEarlyStatus(&s)==E_INVALIDARG&&FC4BridgeStopSelectedDlaa(TRUE)==E_INVALIDARG;}
    go.set_value(transferred);worker.join();
    if(!transferred){FC4BridgeStopSelectedDlaa(TRUE);FC4BridgeClearEarlyStartup(TRUE);return 60;}
    return valid?workerResult:61;
}
int main(){
    HWND w=CreateWindowExW(0,L"STATIC",L"FC4 early startup",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
        0,0,160,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w)return 1;
    for(unsigned i=0;i<5;++i){const int rc=combined(w,i);if(rc)return rc;}
    auto rc=split(w);
    if(!rc)rc=selectedDlaa(w,false);
    if(!rc)rc=selectedDlaa(w,true);
    if(!rc)rc=selectedTransfer();
    DestroyWindow(w);
    if(rc)return rc;
    if(const auto failed=nativeFailure())return failed;
    if(!FC4BridgeArm()||!FC4BridgeStop())return 16;
    return 0;
}
