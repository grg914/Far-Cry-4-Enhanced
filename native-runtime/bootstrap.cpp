#include "bootstrap.hpp"
#include "report.hpp"
#include "report_schedule.hpp"
#include "startup_trace.hpp"
#include <array>
#include <atomic>
#include <cwchar>
#include <wrl/client.h>
namespace {
fc4native::StartupTrace trace;
void note(unsigned id,const char* label,HRESULT hr=S_OK) noexcept {trace.event(L".bridge.log",id,label,hr);}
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
bool discoverRender{};
std::atomic<DWORD> captureOwner{0};
std::array<FC4FrameEvidence,32> samples{};
bool factoryWatching{};
UINT used{};
UINT presentationInterval{}; // 0 = no observed starting Present
fc4native::ReportSchedule schedule;
wchar_t reportPath[1024]{};
bool captureRequested{};
wchar_t markerPath[1024]{};
UINT markerPoll{};
bool waitingForMarker{};
HRESULT reportResult=E_PENDING;
bool sameThread() noexcept { return owner==GetCurrentThreadId(); }
bool captureThread() noexcept {return GetCurrentThreadId()==(discoverRender?captureOwner.load():owner);}
void WINAPI record(const FC4Observation* o) noexcept {
    if(o && captureThread() && used<samples.size()){
        auto& sample=samples[used++];sample={};sample.temporal=*o;
        FC4ReadBackBuffer(&sample.backBuffer);
        sample.presentationInterval=presentationInterval;
    }
}
void WINAPI afterPresent() noexcept {
    if(discoverRender&&!captureOwner.load()){
        captureOwner.store(GetCurrentThreadId());note(16,"capture_thread_selected");
        if(!waitingForMarker){
            if(captureRequested){note(17,"constants_arm",FC4ArmConstants());note(23,"camera_arm",FC4ArmCamera());}
            FC4SetObservationEnabled(TRUE);
            presentationInterval=1;
        }
        return;
    }
    static bool noted=false;if(!noted){noted=true;note(10,"owner_present");}
    if(!schedule.pending())return;
    if(waitingForMarker){
        if((markerPoll++%30)!=0)return;
        const DWORD attributes=GetFileAttributesW(markerPath);
        if(attributes==INVALID_FILE_ATTRIBUTES||(attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return;
        waitingForMarker=false;note(11,"marker_seen");
        if(captureRequested){note(17,"constants_arm",FC4ArmConstants());note(23,"camera_arm",FC4ArmCamera());}
        FC4SetObservationEnabled(TRUE);
        presentationInterval=1;
        return; // budget starts with the following presented frame
    }
    ++presentationInterval; // successful selected-chain Present; next interval
    const auto capture=FC4PollConstants();
    if(schedule.tick(used,capture==FC4ConstantsArmed||capture==FC4ConstantsPending)){
        FC4ConstantSample sample{};
        const bool ready=FC4ReadConstants(&sample)!=FALSE;
        FC4ShaderStats stats{};
        const bool haveStats=FC4ReadShaderStats(&stats)!=FALSE;
        FC4TxaaUsage txaa{};const bool haveTxaa=FC4ReadTxaaUsage(&txaa)!=FALSE;
        FC4CandidateUsage candidates{};const bool haveCandidates=FC4ReadCandidateUsage(&candidates)!=FALSE;
        FC4ConsumerLinks consumers{};const bool haveConsumers=FC4ReadConsumerLinks(&consumers)!=FALSE;
        reportResult=fc4native::writeDiagnosticReport(reportPath,samples.data(),used,FC4CreatedShaders(),factoryWatching,capture,ready?&sample:nullptr,haveStats?&stats:nullptr,haveTxaa?&txaa:nullptr,haveCandidates?&candidates:nullptr,haveConsumers?&consumers:nullptr);
        note(19,"shader_inventory_write",FC4WriteShaderInventory(reportPath));
        note(22,"compute_inventory_write",FC4WriteComputeInventory(reportPath));
        note(24,"camera_inventory_write",FC4WriteCameraInventory(reportPath));
        note(25,"active_pixel_inventory_write",FC4WriteActivePixelInventory(reportPath));
        note(12,"report_write",reportResult);
        FC4SetObservationEnabled(FALSE);
    }
}
void tryAttach(HRESULT hr, ID3D11Device** d, ID3D11DeviceContext** c) noexcept {
    if(FAILED(hr)){note(3,"device_create_failed",hr);return;}
    note(4,"device_create_success",hr);
    if(state.load()!=FC4Armed){note(5,"not_armed",static_cast<HRESULT>(state.load()));return;}
    if(!sameThread()){note(6,"attach_thread_mismatch",E_FAIL);return;}
    Microsoft::WRL::ComPtr<ID3D11Device> dev;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
    if(d&&*d)dev=*d;
    if(c&&*c)ctx=*c;
    if(!dev&&ctx)ctx->GetDevice(dev.GetAddressOf());
    if(dev&&!ctx)dev->GetImmediateContext(ctx.GetAddressOf());
    if(!dev||!ctx){note(7,"missing_device_context",E_FAIL);return;}
    state=FC4Start(dev.Get(),ctx.Get(),record)?FC4Attached:FC4AttachFailed;
    note(8,"attach_result",state.load()==FC4Attached?S_OK:E_FAIL);
    if(state.load()==FC4Attached){
        if(schedule.pending()){
            if(discoverRender){
                if(!FC4EnableRenderDiscovery()){note(18,"discovery_rejected",E_FAIL);return;}
            }else{
                if(waitingForMarker)FC4SetObservationEnabled(FALSE);
                else if(captureRequested){note(17,"constants_arm",FC4ArmConstants());note(23,"camera_arm",FC4ArmCamera());}
            }
            if(!FC4EnablePresentObserver(afterPresent)){reportResult=E_FAIL;note(13,"observer_failed",E_FAIL);}
        }
        Microsoft::WRL::ComPtr<IDXGIDevice> dx;
        Microsoft::WRL::ComPtr<IDXGIAdapter> adapter;
        Microsoft::WRL::ComPtr<IDXGIFactory> factory;
        if(SUCCEEDED(dev.As(&dx))&&SUCCEEDED(dx->GetAdapter(adapter.GetAddressOf()))&&
           SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))
            factoryWatching=FC4WatchFactory(factory.Get())!=FALSE;
        note(9,"factory_hook",factoryWatching?S_OK:E_FAIL);
    }
    // Never replace the D3D result or its output pointers with diagnostic status.
}
}
extern "C" BOOL WINAPI FC4BridgeArm() noexcept {
    note(1,"arm_called");
    if(state.load()!=FC4Idle) return FALSE;
    owner=GetCurrentThreadId();discoverRender=false;captureOwner=0;used=0;presentationInterval=0;factoryWatching=false;schedule={};reportPath[0]=0;captureRequested=false;markerPath[0]=0;markerPoll=0;waitingForMarker=false;reportResult=E_PENDING;state=FC4Armed;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeEnableRenderDiscovery() noexcept {
    if(!sameThread()||state.load()!=FC4Armed||!schedule.pending())return FALSE;
    discoverRender=true;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeStop() noexcept {
    const auto current=state.load();
    if(current==FC4Idle)return TRUE;
    if(!sameThread())return FALSE;
    if((current==FC4Attached||current==FC4AttachFailed)&&!FC4Stop())return FALSE;
    owner=0;used=0;factoryWatching=false;state=FC4Idle;return TRUE;
}
extern "C" UINT WINAPI FC4BridgeStatus() noexcept { return state.load(); }
extern "C" UINT WINAPI FC4BridgeObservationCount() noexcept { return captureThread()?used:0; }
extern "C" BOOL WINAPI FC4BridgeReadObservation(UINT i, FC4Observation* out) noexcept {
    if(!out||!captureThread()||i>=used)return FALSE;
    *out=samples[i].temporal;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeReadFrameEvidence(UINT i,FC4FrameEvidence* out) noexcept {
    if(!out||!captureThread()||i>=used)return FALSE;
    *out=samples[i];return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeFactoryWatching() noexcept {
    return sameThread()&&factoryWatching?TRUE:FALSE;
}
extern "C" BOOL WINAPI FC4BridgeReadSwapChain(FC4SwapInfo* out) noexcept {
    return FC4ReadSwapChain(out);
}
extern "C" HRESULT WINAPI FC4BridgeCreateDevice(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    note(0,"create_device_called");
    static const auto fn=resolve<CreateDevice>("D3D11CreateDevice");
    if(!fn){note(2,"system_export_missing",HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND));return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);}
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,d,level,c);tryAttach(hr,d,c);return hr;
}
extern "C" HRESULT WINAPI FC4BridgeCreateDeviceAndSwapChain(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,const DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** chain,
    ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    note(14,"create_device_swap_called");
    static const auto fn=resolve<CreateSwap>("D3D11CreateDeviceAndSwapChain");
    if(!fn){note(2,"system_export_missing",HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND));return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);}
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,desc,chain,d,level,c);
    tryAttach(hr,d,c);
    if(SUCCEEDED(hr)&&state.load()==FC4Attached&&sameThread()&&chain&&*chain)FC4AdoptSwapChain(*chain);
    return hr;
}

extern "C" HRESULT WINAPI FC4BridgeArmConstants() noexcept {
    if(!captureThread()||state.load()!=FC4Attached)return E_INVALIDARG;
    return FC4ArmConstants();
}
extern "C" HRESULT WINAPI FC4BridgeWriteReport(const wchar_t* path) noexcept {
    if(!captureThread()||state.load()!=FC4Attached)return E_INVALIDARG;
    const auto capture=FC4PollConstants();FC4ConstantSample sample{};
    const bool ready=FC4ReadConstants(&sample)!=FALSE;
    FC4ShaderStats stats{};const bool haveStats=FC4ReadShaderStats(&stats)!=FALSE;
    FC4TxaaUsage txaa{};const bool haveTxaa=FC4ReadTxaaUsage(&txaa)!=FALSE;
    FC4CandidateUsage candidates{};const bool haveCandidates=FC4ReadCandidateUsage(&candidates)!=FALSE;
    FC4ConsumerLinks consumers{};const bool haveConsumers=FC4ReadConsumerLinks(&consumers)!=FALSE;
    return fc4native::writeDiagnosticReport(path,samples.data(),used,FC4CreatedShaders(),factoryWatching,capture,ready?&sample:nullptr,haveStats?&stats:nullptr,haveTxaa?&txaa:nullptr,haveCandidates?&candidates:nullptr,haveConsumers?&consumers:nullptr);
}

extern "C" HRESULT WINAPI FC4BridgeScheduleReport(const wchar_t* path,UINT deadline,BOOL capture) noexcept {
    if(!sameThread()||state.load()!=FC4Armed||!path)return E_INVALIDARG;
    const auto len=std::wcslen(path);
    if(len<4||len>=std::size(reportPath)||path[1]!=L':'||path[2]!=L'\\'||!schedule.arm(deadline))return E_INVALIDARG;
    std::wmemcpy(reportPath,path,len+1);captureRequested=capture!=FALSE;note(15,"report_scheduled");return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeReportResult() noexcept {
    return captureThread()?reportResult:E_INVALIDARG;
}
extern "C" BOOL WINAPI FC4BridgePresentWatching() noexcept {
    return sameThread()&&FC4PresentWatching()?TRUE:FALSE;
}

extern "C" HRESULT WINAPI FC4BridgeWaitForMarker(const wchar_t* path) noexcept {
    if(!sameThread()||state.load()!=FC4Armed||!schedule.pending()||waitingForMarker||!path)return E_INVALIDARG;
    const auto len=std::wcslen(path);
    if(len<4||len>=std::size(markerPath)||path[1]!=L':'||path[2]!=L'\\'||_wcsicmp(path,reportPath)==0||
       GetFileAttributesW(path)!=INVALID_FILE_ATTRIBUTES)return E_INVALIDARG;
    std::wmemcpy(markerPath,path,len+1);waitingForMarker=true;return S_OK;
}
