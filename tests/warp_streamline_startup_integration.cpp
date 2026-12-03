// Cross-module test: native bridge + real Session + dynamically loaded
// repository-built SDK double. No vendor runtime or game assets.
#include "../native-runtime/bootstrap.hpp"
#include "streamline_loader.hpp"
#include "startup_thread_owner.hpp"
#include <wrl/client.h>
#include <atomic>
#include <thread>
#include <cstdio>
using Microsoft::WRL::ComPtr;
struct FC4SlHandle {
    fc4::Session& session;
    const wchar_t* paths[1]{L"C:\\fixture"};
    unsigned calls{};
    fc4::StartupThreadOwner threadOwner;
};
static HRESULT WINAPI start(FC4SlHandle* h,UINT mode,BOOL m,const char* project,const char* version,BOOL before) noexcept {
    if(!h||h->calls++||mode||m||!before||h->session.phase()!=fc4::Phase::idle)return E_INVALIDARG;
    try{return h->session.start(h->paths,1,0,project,true,version).outcome==fc4::Outcome::ready?S_OK:E_FAIL;}
    catch(...){return E_FAIL;}
}
static HRESULT WINAPI bindDevice(FC4SlHandle* h,ID3D11Device* d) noexcept {
    if(!h||h->calls++!=1||!d||h->session.phase()!=fc4::Phase::initialized)return E_INVALIDARG;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||FAILED(dx->GetAdapter(adapter.GetAddressOf())))return E_FAIL;
    DXGI_ADAPTER_DESC desc{};if(FAILED(adapter->GetDesc(&desc)))return E_FAIL;
    sl::AdapterInfo info{};info.deviceLUID=reinterpret_cast<uint8_t*>(&desc.AdapterLuid);info.deviceLUIDSizeInBytes=sizeof(LUID);
    try{return h->session.bindDevice(d,info).outcome==fc4::Outcome::ready?S_OK:E_FAIL;}
    catch(...){return E_FAIL;}
}
static HRESULT WINAPI bindPresentation(FC4SlHandle* h,IDXGISwapChain** chain,BOOL before) noexcept {
    if(!h||h->calls++!=2||!chain||!*chain||!before||h->session.phase()!=fc4::Phase::device_bound)return E_INVALIDARG;
    ComPtr<ID3D11Texture2D> buffer;
    if(FAILED((*chain)->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return E_FAIL;
    D3D11_TEXTURE2D_DESC desc{};buffer->GetDesc(&desc);buffer.Reset();
    if(desc.SampleDesc.Count!=1||h->session.setInitialOutput(desc.Width,desc.Height).outcome!=fc4::Outcome::ready)return E_FAIL;
    fc4::Presentation p{*chain,false};
    try{
        const auto reply=h->session.bindPresentation(p,true);
        *chain=static_cast<IDXGISwapChain*>(p.nativeInterface);
        return reply.outcome==fc4::Outcome::ready&&p.upgraded?S_OK:E_FAIL;
    }catch(...){*chain=static_cast<IDXGISwapChain*>(p.nativeInterface);return E_FAIL;}
}
static int run(fc4::RuntimeLibrary& lib,HWND window){
    fc4::Session session(lib.api(),{0,0,false,true,fc4::QualityMode::quality,false});
    FC4SlHandle h{session};FC4EarlyStartupApi api{start,bindDevice,bindPresentation};
    if(FC4BridgeArmEarlyStartup(&h,&api,0,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","FC4Enhanced-CI/1")!=S_OK)return 3;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=3840;desc.BufferDesc.Height=2160;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;
    desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    int rc=0;
    const auto hr=FC4BridgeCreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
        D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf());
    FC4EarlyStatus status{};
    if(hr!=S_OK||!d||!c||!chain||h.calls!=3||FC4BridgeReadEarlyStatus(&status)!=S_OK||
       status.phase!=FC4EarlyPresentationBound||status.result!=S_OK||session.phase()!=fc4::Phase::presentation_bound)rc=4;
    else{
        sl::DLSSOptimalSettings optimal{};
        if(session.prepare(false,true,1).outcome!=fc4::Outcome::ready||!session.preparedSettings(optimal)||
           optimal.optimalRenderWidth!=2560||optimal.optimalRenderHeight!=1440)rc=5;
    }
    // No draw/evaluation. Clear the state and release all owning interfaces
    // after SDK shutdown, before clearing bridge and unloading the fixture.
    if(c)c->ClearState();
    if(session.shutdown().outcome==fc4::Outcome::api_failure)ExitProcess(6);
    chain.Reset();c.Reset();d.Reset();
    if(FC4BridgeClearEarlyStartup(TRUE)!=S_OK)ExitProcess(7);
    return rc;
}
// Exercise the real Session and native bridge on two threads with a probe
// device followed by a different, explicitly selected main device. Mock SDK
// only; never infer the primary device or allow a late swapchain upgrade.
static HRESULT WINAPI transferOwner(FC4SlHandle* h,DWORD target,BOOL quiet) noexcept {
    if(!h||h->session.phase()!=fc4::Phase::initialized||h->calls!=1)return E_INVALIDARG;
    return h->threadOwner.transfer(GetCurrentThreadId(),target,quiet!=FALSE,true)?S_OK:E_INVALIDARG;
}
static int runSelected(fc4::RuntimeLibrary& lib){
    fc4::Session session(lib.api(),{0,0,false,true,fc4::QualityMode::quality,false});
    FC4SlHandle h{session};FC4EarlyStartupApi api{start,bindDevice,bindPresentation};
    if(!h.threadOwner.initialize(GetCurrentThreadId()))return 20;
    if(FC4BridgeStartSelectedStartup(&h,&api,0,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","FC4Enhanced-CI/1")!=S_OK)return 21;
    auto cleanup=[&](){
        if(session.shutdown().outcome==fc4::Outcome::api_failure)ExitProcess(22);
        if(FC4BridgeClearEarlyStartup(TRUE)!=S_OK)ExitProcess(23);
    };
    ComPtr<ID3D11Device> probe,d;ComPtr<ID3D11DeviceContext> probeContext,c;
    auto create=[&](auto& device,auto& context){
        return FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
            device.GetAddressOf(),nullptr,context.GetAddressOf());
    };
    FC4EarlyStatus status{};
    if(create(probe,probeContext)!=S_OK||create(d,c)!=S_OK||!probe||!d||probe.Get()==d.Get()||
       h.calls!=1||FC4BridgeReadEarlyStatus(&status)!=S_OK||status.phase!=FC4EarlyInitialized||
       session.phase()!=fc4::Phase::initialized||FC4BridgeBindSelectedDevice(probe.Get(),FALSE)!=E_INVALIDARG||h.calls!=1){
        cleanup();return 24;
    }
    std::atomic<DWORD> tid{0};std::atomic<int> proceed{0};int workerResult=0;
    std::thread worker([&]{
        tid.store(GetCurrentThreadId(),std::memory_order_release);
        int signal=0;while(!(signal=proceed.load(std::memory_order_acquire)))std::this_thread::yield();
        if(signal<0)return;
        ComPtr<IDXGISwapChain> chain;ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
        HWND w=nullptr;
        workerResult=[&](){
            if(!h.threadOwner.owns(GetCurrentThreadId())||
               FC4BridgeReadEarlyStatus(&status)!=S_OK||status.phase!=FC4EarlyInitialized||
               FC4BridgeBindSelectedDevice(d.Get(),TRUE)!=S_OK||h.calls!=2||
               FC4BridgeBindSelectedDevice(probe.Get(),TRUE)!=E_INVALIDARG)return 25;
            if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||
               FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 26;
            w=CreateWindowExW(0,L"STATIC",L"FC4 selected startup",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!w)return 27;
            DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=3840;desc.BufferDesc.Height=2160;
            desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
            desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=w;desc.Windowed=TRUE;
            if(FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 28;
            auto* owned=chain.Detach();
            const auto hr=FC4BridgeBindEarlyPresentation(&owned,TRUE);chain.Attach(owned);
            if(hr!=S_OK||!chain||h.calls!=3||FC4BridgeReadEarlyStatus(&status)!=S_OK||
               status.phase!=FC4EarlyPresentationBound)return 29;
            sl::DLSSOptimalSettings optimal{};
            if(session.prepare(false,true,1).outcome!=fc4::Outcome::ready||
               !session.preparedSettings(optimal)||optimal.optimalRenderWidth!=2560||optimal.optimalRenderHeight!=1440)return 30;
            return 0;
        }();
        if(c)c->ClearState();
        if(session.shutdown().outcome==fc4::Outcome::api_failure)ExitProcess(31);
        chain.Reset();c.Reset();d.Reset();factory.Reset();adapter.Reset();dx.Reset();probeContext.Reset();probe.Reset();
        if(w)DestroyWindow(w);
        if(FC4BridgeClearEarlyStartup(TRUE)!=S_OK)ExitProcess(32);
    });
    DWORD target=0;while(!(target=tid.load(std::memory_order_acquire)))std::this_thread::yield();
    const bool transferred=FC4BridgeTransferEarlyOwner(transferOwner,target,FALSE)==E_INVALIDARG&&
        FC4BridgeTransferEarlyOwner(transferOwner,target,TRUE)==S_OK;
    if(!transferred){proceed.store(-1,std::memory_order_release);worker.join();cleanup();return 33;}
    FC4EarlyStatus denied{};
    const bool formerOwnerRejected=FC4BridgeReadEarlyStatus(&denied)==E_INVALIDARG;
    proceed.store(1,std::memory_order_release);worker.join();
    return formerOwnerRejected?workerResult:34;
}
int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 1;
    char hash[65]{};
    fc4::RuntimeLibrary lib;
    if(FAILED(fc4::sha256File(argv[1],hash))||FAILED(lib.load(argv[1],hash)))return 2;
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 cross-module startup",WS_OVERLAPPEDWINDOW,
        0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 8;
    int rc=run(lib,window);DestroyWindow(window);
    if(!rc)rc=runSelected(lib);
    lib.close();
    return rc;
}
