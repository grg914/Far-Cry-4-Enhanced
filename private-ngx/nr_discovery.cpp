// Standalone private NGX discovery and optional initialized capability query.
// Optional isolated D3D12 creation/retirement, no game hooks, evaluation or direct snippet calls.
// Optional generic scratch-size queries only; no scratch allocations.
// Use the general, pinned NGX SDK with the owner's own project identity.
// Reserved18 is a community NR candidate, NOT an official NR API contract.
#include <windows.h>
#include <d3d11.h>
#include <d3d12.h>
#include <dxgi1_2.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_params.h>
#ifdef FC4_NR_CAPABILITY_DEFS
#include FC4_NR_DEFS_FILE
#endif
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <exception>
#include <limits>
#include <string>
#include <string_view>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
namespace {
constexpr char nrHash[]="2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f";
constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
static_assert(NVSDK_NGX_Feature_Reserved18==18,"Pinned SDK reserved feature changed");
struct PinnedFile {
    HANDLE h{INVALID_HANDLE_VALUE};
    PinnedFile()=default;
    PinnedFile(const PinnedFile&)=delete;
    PinnedFile& operator=(const PinnedFile&)=delete;
    ~PinnedFile(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    bool open(const fs::path& path,LONGLONG length,const char* digest) {
        if(h!=INVALID_HANDLE_VALUE)return false;
        h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                      FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        BY_HANDLE_FILE_INFORMATION info{};
        LARGE_INTEGER size{};
        if(!GetFileInformationByHandle(h,&info) ||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) ||
           !GetFileSizeEx(h,&size)||size.QuadPart!=length)return false;
        BCRYPT_ALG_HANDLE alg{};
        BCRYPT_HASH_HANDLE hash{};
        if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
        bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
        std::array<UCHAR,65536> bytes{};
        std::array<UCHAR,32> raw{};
        DWORD n=0; LONGLONG count=0;
        while(ok) {
            if(!ReadFile(h,bytes.data(),static_cast<DWORD>(bytes.size()),&n,nullptr)){ok=false;break;}
            if(!n)break;
            count+=n;
            if(count>length||BCryptHashData(hash,bytes.data(),n,0)<0)ok=false;
        }
        ok=ok&&count==length&&BCryptFinishHash(hash,raw.data(),static_cast<ULONG>(raw.size()),0)>=0;
        if(hash)BCryptDestroyHash(hash);
        BCryptCloseAlgorithmProvider(alg,0);
        if(!ok)return false;
        constexpr char hex[]="0123456789abcdef";
        char actual[65]{};
        for(size_t i=0;i<raw.size();++i){actual[2*i]=hex[raw[i]>>4];actual[2*i+1]=hex[raw[i]&15];}
        return std::strcmp(actual,digest)==0;
    }
};
bool ordinaryDirectory(const fs::path& p) {
    if(!p.is_absolute()||p.root_name().native().size()!=2||p.root_name().native()[1]!=L':'||
       p!=p.lexically_normal())return false;
    for(fs::path cur=p;;cur=cur.parent_path()) {
        auto flags=GetFileAttributesW(cur.c_str());
        if(flags==INVALID_FILE_ATTRIBUTES||!(flags&FILE_ATTRIBUTE_DIRECTORY)||
           (flags&FILE_ATTRIBUTE_REPARSE_POINT))return false;
        if(cur==cur.root_path())break;
        if(cur.parent_path()==cur||cur.parent_path().empty())return false;
    }
    return true;
}
bool guid(std::wstring_view v,std::string& out) {
    if(v.size()!=36)return false;
    for(size_t i=0;i<v.size();++i) {
        wchar_t c=v[i];
        if(i==8||i==13||i==18||i==23){if(c!=L'-')return false;}
        else if(!((c>=L'0'&&c<=L'9')||(c>=L'a'&&c<=L'f')||(c>=L'A'&&c<=L'F')))return false;
        out.push_back(static_cast<char>(c));
    }
    return out!="00000000-0000-0000-0000-000000000000";
}
// Explicitly refuse ambiguity on systems with multiple NVIDIA adapters.
bool adapter(ComPtr<IDXGIAdapter1>& selected) {
    ComPtr<IDXGIFactory1> factory;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return false;
    for(UINT i=0;i<32;++i) {
        ComPtr<IDXGIAdapter1> candidate;
        auto hr=factory->EnumAdapters1(i,candidate.GetAddressOf());
        if(hr==DXGI_ERROR_NOT_FOUND)return selected!=nullptr;
        if(FAILED(hr))return false;
        DXGI_ADAPTER_DESC1 d{};
        if(FAILED(candidate->GetDesc1(&d)))return false;
        if(d.VendorId!=0x10de||(d.Flags&DXGI_ADAPTER_FLAG_SOFTWARE))continue;
        if(selected){std::puts("ambiguous_nvidia_adapter");return false;}
        selected=candidate;
    }
    return false;
}
enum class ModuleState { notResident, pinned, unexpected };
ModuleState module(const wchar_t* name,const fs::path& expected) {
    HMODULE h=GetModuleHandleW(name);
    if(!h)return ModuleState::notResident;
    std::array<wchar_t,32768> path{};
    auto n=GetModuleFileNameW(h,path.data(),static_cast<DWORD>(path.size()));
    std::error_code ec;
    if(!n||n>=path.size()||!fs::equivalent(expected,path.data(),ec)||ec)
        return ModuleState::unexpected;
    return ModuleState::pinned;
}
const char* moduleName(ModuleState s){
    return s==ModuleState::pinned?"pinned_resident":s==ModuleState::notResident?"not_resident_after_query":"unexpected_path";
}
bool query(bool d12,IDXGIAdapter* a,NVSDK_NGX_FeatureDiscoveryInfo& info,
           NVSDK_NGX_Feature feature,const char* label) {
    info.FeatureID=feature;
    NVSDK_NGX_FeatureRequirement req{};
    // Nonzero initial value: a zero-initialized result is not support evidence.
    req.FeatureSupported=NVSDK_NGX_FeatureSupportResult_NotImplemented;
    auto r=d12?NVSDK_NGX_D3D12_GetFeatureRequirements(a,&info,&req)
              :NVSDK_NGX_D3D11_GetFeatureRequirements(a,&info,&req);
    std::printf("%s feature=%u result=0x%08x",label,static_cast<unsigned>(feature),static_cast<unsigned>(r));
    if(r!=NVSDK_NGX_Result_Success){std::puts(" support_mask=unavailable");return false;}
    std::printf(" support_mask=0x%08x minimum_hw=%u\n",static_cast<unsigned>(req.FeatureSupported),req.MinHWArchitecture);
    return req.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported;
}
#ifdef FC4_NR_CAPABILITY_DEFS
// Capability query uses only NVIDIA's locally supplied named keys and
// documented general SDK methods. No model parameter map is edited.
bool capInt(NVSDK_NGX_Parameter* p,const char* key,const char* label,int& value) {
    value=0;
    const auto r=NVSDK_NGX_Parameter_GetI(p,key,&value);
    std::printf("%s result=0x%08x",label,static_cast<unsigned>(r));
    if(r!=NVSDK_NGX_Result_Success){std::puts(" value=unavailable");return false;}
    std::printf(" value=%d (0x%08x)\n",value,static_cast<unsigned>(value));
    return true;
}
// Real general NGX API, not a feature-specific NR creation contract.
// Independent maps so the SR control cannot seed the NR query.
bool scratchQuery(bool d12,NVSDK_NGX_Feature feature,const char* label) {
    NVSDK_NGX_Parameter* p=nullptr;
    const auto alloc=d12?NVSDK_NGX_D3D12_AllocateParameters(&p):
        NVSDK_NGX_D3D11_AllocateParameters(&p);
    std::printf("%s map result=0x%08x nonnull=%d\n",label,static_cast<unsigned>(alloc),p?1:0);
    if(alloc!=NVSDK_NGX_Result_Success&&p) {
        std::puts("failed_scratch_map_nonnull_ownership_unconfirmed");
        std::fflush(stdout); ExitProcess(9);
    }
    if(alloc!=NVSDK_NGX_Result_Success||!p)return false;
    // Generic same-size 1080p, NOT a validated NR parameter recipe.
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_Width,1920);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_Height,1080);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_OutWidth,1920);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_OutHeight,1080);
    constexpr auto unset=(std::numeric_limits<size_t>::max)();
    size_t bytes=unset;
    const auto r=d12?NVSDK_NGX_D3D12_GetScratchBufferSize(feature,p,&bytes):
        NVSDK_NGX_D3D11_GetScratchBufferSize(feature,p,&bytes);
    std::printf("%s scratch result=0x%08x",label,static_cast<unsigned>(r));
    const bool ok=r==NVSDK_NGX_Result_Success&&bytes!=unset;
    if(ok)std::printf(" bytes=%zu\n",bytes);
    else std::puts(" bytes=unavailable");
    const auto destroy=d12?NVSDK_NGX_D3D12_DestroyParameters(p):
        NVSDK_NGX_D3D11_DestroyParameters(p);
    std::printf("%s destroy result=0x%08x\n",label,static_cast<unsigned>(destroy));
    if(destroy!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    return ok;
}
// The ordinary NGX D3D12 core route is observed in the pinned community
// implementation. This deliberately minimal creation recipe is experimental,
// not a complete NVIDIA D3D12 NR contract. No compatibility runtime.
[[noreturn]] void creationAbort(const char* reason) noexcept {
    // Standalone process only. After an ambiguous SDK result or submission,
    // do not release a handle/map/allocator whose ownership is unproven.
    std::puts(reason); std::fflush(stdout); ExitProcess(13);
}
bool createNr12(ID3D12Device* device,const fs::path& sr,const fs::path& nr) {
    if(!device||device->GetNodeCount()!=1||
       module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)return false;
    D3D12_COMMAND_QUEUE_DESC qdesc{};
    qdesc.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
    qdesc.NodeMask=1;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<ID3D12CommandAllocator> allocator;
    ComPtr<ID3D12GraphicsCommandList> list;
    ComPtr<ID3D12Fence> fence;
    if(FAILED(device->CreateCommandQueue(&qdesc,IID_PPV_ARGS(queue.GetAddressOf())))||
       FAILED(device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
           IID_PPV_ARGS(allocator.GetAddressOf())))||
       FAILED(device->CreateCommandList(1,D3D12_COMMAND_LIST_TYPE_DIRECT,
           allocator.Get(),nullptr,IID_PPV_ARGS(list.GetAddressOf())))||
       FAILED(device->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(fence.GetAddressOf()))))
        return false;
    // Establish a bounded retirement mechanism before calling the runtime.
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event)return false;
    struct EventOwner {
        HANDLE h;
        ~EventOwner(){CloseHandle(h);}
    } eventOwner{event};
    NVSDK_NGX_Parameter* p=nullptr;
    const auto map=NVSDK_NGX_D3D12_GetCapabilityParameters(&p);
    std::printf("nr_create_map result=0x%08x nonnull=%d\n",static_cast<unsigned>(map),p?1:0);
    if(map!=NVSDK_NGX_Result_Success&&p)creationAbort("nr_create_map_ownership_unconfirmed");
    if(map!=NVSDK_NGX_Result_Success||!p)return false;
    // Observed community D3D12 creation keys, independently expressed.
    // Exact vendor preset name/value from the locally authorized header;
    // NVIDIA Remix uses preset B for its lightweight NR network on Vulkan.
    // No assumed equivalence to SR presets, no guessed style/tuning values.
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",1920u);
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",1080u);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_CreationNodeMask,1u);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_VisibilityNodeMask,1u);
    NVSDK_NGX_Parameter_SetI(p,NVSDK_NGX_Parameter_DLSSNR_Hint_Render_Preset,
        NVSDK_NGX_DLSSNR_Hint_Render_Preset_B);
    // Scratch-size result is NOT an admission criterion: the observed
    // community direct CreateFeature route does not require that query.
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_create_module_changed_before_call");
    NVSDK_NGX_Handle* feature=nullptr;
    const auto result=NVSDK_NGX_D3D12_CreateFeature(list.Get(),
        NVSDK_NGX_Feature_Reserved18,p,&feature);
    std::printf("nr_create result=0x%08x nonnull=%d\n",static_cast<unsigned>(result),feature?1:0);
    if(result!=NVSDK_NGX_Result_Success||!feature)
        creationAbort("nr_create_refused_or_partial; no command submission; inconclusive recipe");
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_create_module_changed_after_call");
    if(FAILED(list->Close())||FAILED(device->GetDeviceRemovedReason()))
        creationAbort("nr_create_command_close_or_device_failure");
    ID3D12CommandList* lists[]{list.Get()};
    queue->ExecuteCommandLists(1,lists);
    constexpr UINT64 target=1;
    if(FAILED(queue->Signal(fence.Get(),target))||
       FAILED(fence->SetEventOnCompletion(target,event)))
        creationAbort("nr_create_retirement_signal_failed");
    if(WaitForSingleObject(event,30000)!=WAIT_OBJECT_0)
        creationAbort("nr_create_retirement_timeout_or_wait_failure");
    const auto completed=fence->GetCompletedValue();
    if(completed==(std::numeric_limits<UINT64>::max)()||completed<target||
       FAILED(device->GetDeviceRemovedReason()))
        creationAbort("nr_create_retirement_unproven");
    const auto release=NVSDK_NGX_D3D12_ReleaseFeature(feature);
    std::printf("nr_release result=0x%08x\n",static_cast<unsigned>(release));
    if(release!=NVSDK_NGX_Result_Success)creationAbort("nr_release_failed");
    const auto destroy=NVSDK_NGX_D3D12_DestroyParameters(p);
    std::printf("nr_create_destroy_map result=0x%08x\n",static_cast<unsigned>(destroy));
    if(destroy!=NVSDK_NGX_Result_Success)creationAbort("nr_create_destroy_map_failed");
    if(FAILED(device->GetDeviceRemovedReason()))creationAbort("nr_create_device_removed_after_release");
    if(module(L"nvngx_dlss.dll",sr)==ModuleState::unexpected||
       module(L"nvngx_dlssnr.dll",nr)==ModuleState::unexpected)
        creationAbort("nr_create_module_changed_after_release");
    std::puts("nr_create_and_retire_positive_only; no evaluation, no SR coexistence proof");
    return true;
}
int initializedCapabilities(bool d12,IDXGIAdapter* adapter,const std::string& project,
    const wchar_t* data,NVSDK_NGX_FeatureCommonInfo& common,
    const fs::path& sr,const fs::path& nr,bool scratch,bool create) {
    ComPtr<ID3D11Device> d11;
    ComPtr<ID3D11DeviceContext> c11;
    ComPtr<ID3D12Device> device12;
    HRESULT hr;
    if(d12) hr=D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,
        IID_PPV_ARGS(device12.GetAddressOf()));
    else {
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        hr=D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
            D3D11_SDK_VERSION,d11.GetAddressOf(),nullptr,c11.GetAddressOf());
    }
    std::printf("isolated_device result=0x%08lx\n",static_cast<unsigned long>(hr));
    if(FAILED(hr))return 7;
    const auto init=d12
        ? NVSDK_NGX_D3D12_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-NR-discovery",data,device12.Get(),&common)
        : NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-NR-discovery",data,d11.Get(),&common);
    std::printf("init result=0x%08x\n",static_cast<unsigned>(init));
    if(init!=NVSDK_NGX_Result_Success)return 8;
    NVSDK_NGX_Parameter* params=nullptr;
    const auto caps=d12?NVSDK_NGX_D3D12_GetCapabilityParameters(&params):
        NVSDK_NGX_D3D11_GetCapabilityParameters(&params);
    std::printf("capability_map result=0x%08x nonnull=%d\n",
        static_cast<unsigned>(caps),params?1:0);
    bool positive=false,control=false;
    if(caps==NVSDK_NGX_Result_Success&&params) {
        int srAvailable=0,needsDriver=0,nrAvailable=0,featureInit=0;
        control=capInt(params,NVSDK_NGX_Parameter_SuperSampling_Available,
            "sr_available",srAvailable)&&srAvailable==1;
        const bool driverKnown=capInt(params,NVSDK_NGX_Parameter_DLSSNR_NeedsUpdatedDriver,
            "nr_needs_updated_driver",needsDriver);
        const bool availabilityKnown=capInt(params,NVSDK_NGX_Parameter_DLSSNR_Available,
            "nr_available",nrAvailable);
        capInt(params,NVSDK_NGX_Parameter_DLSSNR_FeatureInitResult,
            "nr_feature_init_result",featureInit);
        positive=driverKnown&&needsDriver==0&&availabilityKnown&&nrAvailable==1;
    }
    const auto srState=module(L"nvngx_dlss.dll",sr),nrState=module(L"nvngx_dlssnr.dll",nr);
    std::printf("after_capabilities sr_module=%s nr_module=%s\n",
        moduleName(srState),moduleName(nrState));
    // In this process no features or GPU workloads have been submitted by us.
    // Do not touch a parameter map returned on failure: ownership unproven.
    if(caps!=NVSDK_NGX_Result_Success&&params){
        std::puts("failed_capability_map_nonnull_ownership_unconfirmed");
        std::fflush(stdout);
        ExitProcess(9);
    }
    if(params) {
        const auto r=d12?NVSDK_NGX_D3D12_DestroyParameters(params):
            NVSDK_NGX_D3D11_DestroyParameters(params);
        std::printf("destroy_capability_map result=0x%08x\n",static_cast<unsigned>(r));
        if(r!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    }
    bool scratchPositive=false;
    bool unexpectedScratchModule=false;
    if(scratch&&control&&positive&&srState!=ModuleState::unexpected&&nrState==ModuleState::pinned) {
        std::puts("generic_scratch_probe_1920x1080_same_extent; no feature-specific configuration");
        const bool srScratch=scratchQuery(d12,NVSDK_NGX_Feature_SuperSampling,"sr_control");
        const auto srAfter=module(L"nvngx_dlss.dll",sr),nrAfter=module(L"nvngx_dlssnr.dll",nr);
        unexpectedScratchModule=srAfter==ModuleState::unexpected||nrAfter==ModuleState::unexpected;
        if(srScratch&&srAfter==ModuleState::pinned&&nrAfter==ModuleState::pinned) {
            const bool nrScratch=scratchQuery(d12,NVSDK_NGX_Feature_Reserved18,"reserved18_candidate");
            const auto srFinal=module(L"nvngx_dlss.dll",sr),nrFinal=module(L"nvngx_dlssnr.dll",nr);
            unexpectedScratchModule=srFinal==ModuleState::unexpected||nrFinal==ModuleState::unexpected;
            scratchPositive=nrScratch&&srFinal==ModuleState::pinned&&nrFinal==ModuleState::pinned;
        }
        std::puts(scratchPositive?"generic_scratch_positive_only":"generic_scratch_inconclusive");
    }
    bool createPositive=false;
    if(create&&d12&&control&&positive&&srState==ModuleState::pinned&&nrState==ModuleState::pinned)
        createPositive=createNr12(device12.Get(),sr,nr);
    const auto shutdown=d12?NVSDK_NGX_D3D12_Shutdown1(device12.Get()):
        NVSDK_NGX_D3D11_Shutdown1(d11.Get());
    std::printf("shutdown result=0x%08x\n",static_cast<unsigned>(shutdown));
    if(shutdown!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    if(srState==ModuleState::unexpected||nrState==ModuleState::unexpected||unexpectedScratchModule)return 4;
    if(!control){std::puts("initialized_sr_control_failed");return 5;}
    if(!positive){std::puts("initialized_nr_capability_not_positive");return 10;}
    std::puts(create?"initialized_nr_capability_positive; see separate creation result":"initialized_nr_capability_positive_only; no creation or evaluation");
    // Lack of residency is not proof of refusal, but is insufficient to
    // attribute this capability result to the reviewed runtime.
    if(nrState!=ModuleState::pinned)return 11;
    if(scratch&&!scratchPositive)return 12;
    if(create&&!createPositive)return 13;
    return 0;
}
#endif
int run(int argc,wchar_t** argv) {
    const bool scratch=argc==7&&std::wstring_view(argv[6])==L"--generic-scratch";
    const bool create=argc==7&&std::wstring_view(argv[6])==L"--create-nr-d3d12";
    const bool initialized=create||scratch||(argc==7&&std::wstring_view(argv[6])==L"--initialized-capabilities");
    if((argc!=6&&!initialized)||std::wstring_view(argv[1])!=L"--confirm-authorized-nr-use"){
        std::puts("Usage: fc4_private_nr_discovery --confirm-authorized-nr-use d3d11|d3d12 <own-project-guid> <trusted-private-runtime-dir> <private-data-dir> [--initialized-capabilities|--generic-scratch|--create-nr-d3d12]");
        return 2;
    }
#ifndef FC4_NR_CAPABILITY_DEFS
    if(initialized){std::puts("initialized_capabilities_not_built; local NR definitions required");return 2;}
#endif
    const std::wstring_view api=argv[2];
    if(api!=L"d3d11"&&api!=L"d3d12")return 2;
    if(create&&api!=L"d3d12")return 2;
    std::string project;
    const fs::path runtime=argv[4],data=argv[5];
    if(!guid(argv[3],project)||!ordinaryDirectory(runtime)||!ordinaryDirectory(data))return 2;
    if(fs::equivalent(runtime,data)||!fs::is_empty(data))return 2;
    // The user must control the entire directory and trust the installed
    // driver. Require exactly the two reviewed, unchanged runtime files.
    unsigned entries=0;
    for(const auto& entry:fs::directory_iterator(runtime)){
        if(++entries>2)return 2;
        const auto name=entry.path().filename().native();
        if(name!=L"nvngx_dlss.dll"&&name!=L"nvngx_dlssnr.dll")return 2;
    }
    const auto sr=runtime/L"nvngx_dlss.dll",nr=runtime/L"nvngx_dlssnr.dll";
    PinnedFile srPin,nrPin;
    if(entries!=2||!srPin.open(sr,58956912,srHash)||!nrPin.open(nr,266424944,nrHash)){
        std::puts("runtime_pair_hash_or_size_refused");return 2;
    }
    // Keep handles open denying writes/deletion throughout the query.
    // The SDK chooses its own driver/runtime discovery path; no direct DLL load.
    if(GetModuleHandleW(L"nvngx_dlss.dll")||GetModuleHandleW(L"nvngx_dlssnr.dll")||
       GetModuleHandleW(L"sl.interposer.dll"))return 2;
    if(!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_APPLICATION_DIR))return 2;
    ComPtr<IDXGIAdapter1> a;
    if(!adapter(a))return 3;
    DXGI_ADAPTER_DESC1 desc{};
    if(FAILED(a->GetDesc1(&desc)))return 3;
    std::printf("api=%s adapter_vendor=0x%04x device=0x%04x luid=%08lx:%08lx sdk=0x%x\n",
        api==L"d3d12"?"d3d12":"d3d11",desc.VendorId,desc.DeviceId,
        static_cast<unsigned long>(desc.AdapterLuid.HighPart),static_cast<unsigned long>(desc.AdapterLuid.LowPart),
        static_cast<unsigned>(NVSDK_NGX_Version_API));
    std::puts("runtime_pair_sha256_matches_reviewed_inventory; not a new Authenticode check");
    const auto dir=runtime.wstring(),app=data.wstring();
    const wchar_t* paths[]{dir.c_str()};
    NVSDK_NGX_FeatureCommonInfo common{};
    common.PathListInfo.Path=paths;
    common.PathListInfo.Length=1;
    NVSDK_NGX_FeatureDiscoveryInfo info{};
    info.SDKVersion=NVSDK_NGX_Version_API;
    info.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
    info.Identifier.v.ProjectDesc.ProjectId=project.c_str();
    info.Identifier.v.ProjectDesc.EngineType=NVSDK_NGX_ENGINE_TYPE_CUSTOM;
    info.Identifier.v.ProjectDesc.EngineVersion="FC4Enhanced-NR-discovery";
    info.ApplicationDataPath=app.c_str();
    info.FeatureInfo=&common;
    const bool d12=api==L"d3d12";
    // Positive control on the same API, adapter and own identity.
    const bool control=query(d12,a.Get(),info,NVSDK_NGX_Feature_SuperSampling,"sr_control");
    const auto srState=module(L"nvngx_dlss.dll",sr);
    if(srState==ModuleState::unexpected){std::puts("sr_module_unexpected_path");return 4;}
    const bool nrSupport=query(d12,a.Get(),info,NVSDK_NGX_Feature_Reserved18,"reserved18_candidate");
    const auto nrState=module(L"nvngx_dlssnr.dll",nr);
    const auto srAfter=module(L"nvngx_dlss.dll",sr);
    std::printf("sr_module=%s nr_module=%s\n",moduleName(srAfter),moduleName(nrState));
    if(nrState==ModuleState::unexpected||srAfter==ModuleState::unexpected)return 4;
    // A query may unload the DLL before returning. Do not attribute the result
    // to the pinned file unless residency is observed; even then no execution
    // or actual NR support is established by this query.
    std::puts("discovery_only; no device, session, feature creation or evaluation; not NR availability");
    if(!control){std::puts("sr_control_failed_result_inconclusive");return 5;}
    if(!nrSupport){std::puts("reserved18_not_admitted_by_discovery");return 6;}
    std::puts("reserved18_discovery_positive_only");
#ifdef FC4_NR_CAPABILITY_DEFS
    if(initialized)return initializedCapabilities(d12,a.Get(),project,app.c_str(),common,sr,nr,scratch,create);
#endif
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    try{return run(argc,argv);}
    catch(const std::exception&){std::puts("private_discovery_environment_refused");return 2;}
}
