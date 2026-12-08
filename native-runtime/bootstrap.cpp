#include "bootstrap.hpp"
#include "report.hpp"
#include "report_schedule.hpp"
#include "startup_trace.hpp"
#include <array>
#include <atomic>
#include <cwchar>
#include <cstring>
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
// Controlled startup bridge. No dependency on SDK headers or vendor DLLs.
// Configuration/creation/reset are serialized by the host.
struct EarlyStartup {
    FC4SlHandle* handle{};
    FC4EarlyStartupApi api{};
    DWORD owner{};
    UINT mode{};
    BOOL experimental{};
    bool selected{},transferred{};
    FC4EarlyDlaaApi dlaa{};
    bool nativeHooks{},liveAttached{};
    char project[37]{},version[128]{};
    FC4EarlyPhase phase{FC4EarlyIdle};
    HRESULT result{E_PENDING};
} early;
bool earlyOwner() noexcept {return early.owner==GetCurrentThreadId();}
void earlyFail(HRESULT hr) noexcept {early.result=hr==S_OK?E_FAIL:hr;early.phase=FC4EarlyFailed;}
bool copyBounded(char* dst,size_t capacity,const char* src) noexcept {
    if(!src)return false;
    for(size_t i=0;i<capacity;++i){dst[i]=src[i];if(!src[i])return i!=0;}
    return false;
}
bool startEarly() noexcept {
    if(early.phase!=FC4EarlyArmed||!earlyOwner())return false;
    early.phase=FC4EarlyCreating;
    const auto hr=early.api.start(early.handle,early.mode,early.experimental,early.project,early.version,TRUE);
    if(hr!=S_OK){earlyFail(hr);return false;}
    return true;
}
void bindEarlyDevice(bool started,HRESULT native,ID3D11Device** d,ID3D11DeviceContext** c) noexcept {
    if(!started)return;
    if(native!=S_OK){earlyFail(FAILED(native)?native:E_FAIL);return;}
    Microsoft::WRL::ComPtr<ID3D11Device> device;
    if(d&&*d)device=*d;
    if(!device&&c&&*c)(*c)->GetDevice(device.GetAddressOf());
    if(!device){earlyFail(E_POINTER);return;}
    const auto hr=early.api.device(early.handle,device.Get());
    if(hr!=S_OK){earlyFail(hr);return;}
    early.phase=FC4EarlyDeviceBound;early.result=S_OK;
}
void WINAPI discardObservation(const FC4Observation*) noexcept {}
void WINAPI selectedPresent() noexcept {}
bool diagnosticFlag(const wchar_t* name) noexcept {
    wchar_t v[2]{};return GetEnvironmentVariableW(name,v,2)==1&&v[0]==L'1';
}
bool nativeDlaaEnvironment() noexcept {
    return !diagnosticFlag(L"FC4_ENHANCED_DIAGNOSTICS")&&
        !diagnosticFlag(L"FC4_ENHANCED_PUBLICATION_TRACE")&&
        !diagnosticFlag(L"FC4_ENHANCED_SPATIAL_PREVIEW")&&
        !diagnosticFlag(L"FC4_ENHANCED_DISCOVERY_TRACE")&&
        !diagnosticFlag(L"FC4_ENHANCED_TXAA_PROVENANCE");
}
HRESULT stopSelectedHooks() noexcept {
    // Caller is final owner and guarantees no outstanding GPU work.
    // SDK detach first, then unhook and release native references.
    if(early.liveAttached){
        const auto hr=early.dlaa.detach(early.handle,TRUE);
        if(hr!=S_OK&&hr!=S_FALSE)return hr;
        early.liveAttached=false;
    }
    if(early.nativeHooks){
        if(!FC4Stop())return E_FAIL;
        early.nativeHooks=false;
    }
    return S_OK;
}
HRESULT bindEarlyChain(IDXGISwapChain** chain,BOOL beforeUse) noexcept {
    if(!earlyOwner()||early.phase!=FC4EarlyDeviceBound||!beforeUse||!chain||!*chain)return E_INVALIDARG;
    const auto hr=early.api.presentation(early.handle,chain,TRUE);
    // Never resurrect the obsolete owning pointer after a possible upgrade.
    if(hr!=S_OK||!*chain){earlyFail(hr);return early.result;}
    if(early.dlaa.attach){
        // Upgrade has already replaced the caller's owning pointer. Adopt
        // exactly that interface, never a pre-upgrade or observed later one.
        if(!early.nativeHooks||!FC4AdoptSwapChain(*chain)||!FC4PresentWatching()){
            earlyFail(E_FAIL);return early.result;
        }
        const auto attached=early.dlaa.attach(early.handle,*chain,FC4SetNativeDlaaRouteWithInputs,
            early.dlaa.user,early.dlaa.provider,early.dlaa.linearNonPreExposedScene,early.dlaa.frameBase);
        if(attached!=S_OK){earlyFail(attached);return early.result;}
        early.liveAttached=true;
    }
    early.phase=FC4EarlyPresentationBound;early.result=S_OK;return S_OK;
}
bool discoverRender{};
std::atomic<DWORD> captureOwner{0};
std::array<FC4FrameEvidence,32> samples{};
bool factoryWatching{};
bool bridgeNativeHooks{}; // ownership acquired by this bridge, not another host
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
// Initialization is still on the startup owner before returning the native
// device. Stop removes the installed diagnostic hooks. If removal fails,
// retain explicit failed ownership for a later owner-thread stop; never
// pretend the runtime is safe to unload or allow another automatic attach.
void rollbackAttach() noexcept {
    reportResult=E_FAIL;
    state=FC4AttachFailed;
    const bool stopped=FC4BridgeStop()!=FALSE;
    note(26,"attach_rollback",stopped?S_OK:E_FAIL);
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
    BOOL retained=FALSE;
    const BOOL started=FC4StartTracked(dev.Get(),ctx.Get(),record,&retained);
    bridgeNativeHooks=retained!=FALSE;
    state=started?FC4Attached:FC4AttachFailed;
    note(8,"attach_result",state.load()==FC4Attached?S_OK:E_FAIL);
    if(state.load()==FC4Attached){
        if(schedule.pending()){
            if(discoverRender){
                if(!FC4EnableRenderDiscovery()){note(18,"discovery_rejected",E_FAIL);rollbackAttach();return;}
            }else{
                if(waitingForMarker){
                    if(!FC4SetObservationEnabled(FALSE)){note(27,"observation_pause_failed",E_FAIL);rollbackAttach();return;}
                }
                else if(captureRequested){note(17,"constants_arm",FC4ArmConstants());note(23,"camera_arm",FC4ArmCamera());}
            }
            if(!FC4EnablePresentObserver(afterPresent)){note(13,"observer_failed",E_FAIL);rollbackAttach();return;}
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
    if(state.load()!=FC4Idle||early.phase!=FC4EarlyIdle) return FALSE;
    owner=GetCurrentThreadId();discoverRender=false;captureOwner=0;used=0;presentationInterval=0;factoryWatching=false;schedule={};reportPath[0]=0;captureRequested=false;markerPath[0]=0;markerPoll=0;waitingForMarker=false;reportResult=E_PENDING;state=FC4Armed;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeEnableRenderDiscovery() noexcept {
    if(!sameThread()||state.load()!=FC4Armed||!schedule.pending())return FALSE;
    discoverRender=true;return TRUE;
}
extern "C" BOOL WINAPI FC4BridgeStop() noexcept {
    const auto current=state.load();
    if(early.phase!=FC4EarlyIdle)return FALSE;
    if(current==FC4Idle)return TRUE;
    if(!sameThread())return FALSE;
    if(bridgeNativeHooks&&!FC4Stop())return FALSE;
    bridgeNativeHooks=false;
    owner=0;used=0;factoryWatching=false;state=FC4Idle;return TRUE;
}
extern "C" HRESULT WINAPI FC4BridgeArmEarlyStartup(FC4SlHandle* handle,const FC4EarlyStartupApi* api,
    UINT mode,BOOL experimental,const char* project,const char* version) noexcept {
    if(early.phase!=FC4EarlyIdle||state.load()!=FC4Idle)return HRESULT_FROM_WIN32(ERROR_BUSY);
    if(!handle||!api||!api->start||!api->device||!api->presentation||mode>3)return E_INVALIDARG;
    EarlyStartup next{};
    if(!copyBounded(next.project,sizeof(next.project),project)||std::strlen(next.project)!=36||
       !copyBounded(next.version,sizeof(next.version),version))return E_INVALIDARG;
    next.handle=handle;next.api=*api;next.owner=GetCurrentThreadId();next.mode=mode;
    next.experimental=experimental;next.phase=FC4EarlyArmed;
    early=next;return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeStartSelectedStartup(FC4SlHandle* handle,const FC4EarlyStartupApi* api,
    UINT mode,BOOL experimental,const char* project,const char* version) noexcept {
    const auto armed=FC4BridgeArmEarlyStartup(handle,api,mode,experimental,project,version);
    if(armed!=S_OK)return armed;
    early.selected=true;
    // Unlike the legacy next-create path, start now, at an explicit verified
    // pre-graphics host boundary. All later native creations forward unchanged.
    if(!startEarly())return early.result;
    early.phase=FC4EarlyInitialized;early.result=S_OK;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeStartSelectedDlaa(FC4SlHandle* handle,const FC4EarlyStartupApi* api,
    const FC4EarlyDlaaApi* dlaa,const char* project,const char* version) noexcept {
    if(!dlaa||!dlaa->attach||!dlaa->detach||!dlaa->provider||!dlaa->linearNonPreExposedScene||
       dlaa->frameBase==UINT(-1)||!nativeDlaaEnvironment())return E_INVALIDARG;
    const auto hr=FC4BridgeStartSelectedStartup(handle,api,3,FALSE,project,version);
    if(hr!=S_OK)return hr;
    early.dlaa=*dlaa;return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeStopSelectedDlaa(BOOL graphicsQuiescent) noexcept {
    if(!earlyOwner()||!early.dlaa.attach||!graphicsQuiescent||early.phase==FC4EarlyCreating)return E_INVALIDARG;
    return stopSelectedHooks();
}
extern "C" HRESULT WINAPI FC4BridgeBindSelectedDevice(ID3D11Device* device,BOOL primaryVerified) noexcept {
    if(!earlyOwner()||!early.selected||early.phase!=FC4EarlyInitialized||!device||!primaryVerified)
        return E_INVALIDARG;
    // This is an explicit host attestation, not discovery by device order.
    const auto hr=early.api.device(early.handle,device);
    if(hr!=S_OK){earlyFail(hr);return early.result;}
    if(early.dlaa.attach){
        if(!nativeDlaaEnvironment()){earlyFail(E_INVALIDARG);return early.result;}
        Microsoft::WRL::ComPtr<ID3D11DeviceContext> ctx;
        device->GetImmediateContext(ctx.GetAddressOf());
        if(!ctx){earlyFail(E_FAIL);return early.result;}
        BOOL retained=FALSE;
        const BOOL started=FC4StartTracked(device,ctx.Get(),discardObservation,&retained);
        early.nativeHooks=retained!=FALSE;
        if(!started){earlyFail(E_FAIL);return early.result;}
        // Shader registration must start before scene creation, not after
        // the first Present. No factory discovery or diagnostic report.
        if(!FC4SetObservationEnabled(FALSE)||!FC4EnablePresentObserver(selectedPresent)){
            earlyFail(E_FAIL);return early.result;
        }
    }
    early.phase=FC4EarlyDeviceBound;early.result=S_OK;
    return S_OK;
}
namespace {
HRESULT WINAPI transferSelectedSdk(void* user,DWORD target,BOOL quiescent) noexcept {
    const auto* transfer=static_cast<const FC4EarlyTransferOwner*>(user);
    return (*transfer)(early.handle,target,quiescent);
}
}
extern "C" HRESULT WINAPI FC4BridgeTransferEarlyOwner(FC4EarlyTransferOwner transfer,DWORD target,BOOL quiescent) noexcept {
    if(!earlyOwner()||!early.selected||early.transferred||!transfer||!target||
       target==GetCurrentThreadId()||!quiescent||
       (early.phase!=FC4EarlyInitialized&&early.phase!=FC4EarlyDeviceBound))
        return E_INVALIDARG;
    // Caller serializes both sides and releases the waiting thread only
    // after this returns. Do not guess the render thread from Present.
    const auto hr=early.nativeHooks?
        FC4TransferPrePresentationOwner(target,TRUE,transferSelectedSdk,&transfer):
        transfer(early.handle,target,TRUE);
    if(hr!=S_OK)return hr;
    early.transferred=true;early.owner=target;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeBindEarlyPresentation(IDXGISwapChain** chain,BOOL beforeUse) noexcept {
    return bindEarlyChain(chain,beforeUse);
}
extern "C" HRESULT WINAPI FC4BridgeReadEarlyStatus(FC4EarlyStatus* out) noexcept {
    if(!out)return E_POINTER;
    if(early.phase!=FC4EarlyIdle&&!earlyOwner())return E_INVALIDARG;
    *out={early.phase,early.result};return S_OK;
}
extern "C" HRESULT WINAPI FC4BridgeClearEarlyStartup(BOOL complete) noexcept {
    if(early.phase==FC4EarlyIdle)return S_FALSE;
    if(!earlyOwner()||!complete||early.phase==FC4EarlyCreating||early.nativeHooks||early.liveAttached)return E_INVALIDARG;
    early={};return S_OK;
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
    const bool started=startEarly();
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,d,level,c);
    if(hr==S_OK&&(state.load()==FC4Armed||state.load()==FC4Attached))
        FC4RecordStartupCreation(d?*d:nullptr,c?*c:nullptr,nullptr,FALSE);
    bindEarlyDevice(started,hr,d,c);tryAttach(hr,d,c);return hr;
}
extern "C" HRESULT WINAPI FC4BridgeCreateDeviceAndSwapChain(IDXGIAdapter* a,D3D_DRIVER_TYPE t,HMODULE sw,UINT flags,
    const D3D_FEATURE_LEVEL* levels,UINT count,UINT sdk,const DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** chain,
    ID3D11Device** d,D3D_FEATURE_LEVEL* level,ID3D11DeviceContext** c) noexcept {
    note(14,"create_device_swap_called");
    static const auto fn=resolve<CreateSwap>("D3D11CreateDeviceAndSwapChain");
    if(!fn){note(2,"system_export_missing",HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND));return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);}
    const bool started=startEarly();
    const auto hr=fn(a,t,sw,flags,levels,count,sdk,desc,chain,d,level,c);
    if(hr==S_OK&&(state.load()==FC4Armed||state.load()==FC4Attached))
        FC4RecordStartupCreation(d?*d:nullptr,c?*c:nullptr,chain?*chain:nullptr,TRUE);
    bindEarlyDevice(started,hr,d,c);
    if(started&&early.phase==FC4EarlyDeviceBound){
        if(!chain||!*chain)earlyFail(E_POINTER);
        else bindEarlyChain(chain,TRUE);
    }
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
    wchar_t publicationFlag[2]{};
    const bool publication=GetEnvironmentVariableW(L"FC4_ENHANCED_PUBLICATION_TRACE",publicationFlag,2)==1&&publicationFlag[0]==L'1';
    if(len<4||len>=std::size(reportPath)||path[1]!=L':'||path[2]!=L'\\'||!schedule.arm(deadline,publication))return E_INVALIDARG;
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
