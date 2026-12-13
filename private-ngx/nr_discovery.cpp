// Standalone private NGX feature discovery. No game hooks, no Init,
// CreateFeature, EvaluateFeature, scratch, or direct snippet entrypoints.
// Use the general, pinned NGX SDK with the owner's own project identity.
// Reserved18 is a community NR candidate, NOT an official NR API contract.
#include <windows.h>
#include <dxgi1_2.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <nvsdk_ngx.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>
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
int run(int argc,wchar_t** argv) {
    if(argc!=6||std::wstring_view(argv[1])!=L"--confirm-authorized-nr-use"){
        std::puts("Usage: fc4_private_nr_discovery --confirm-authorized-nr-use d3d11|d3d12 <own-project-guid> <trusted-private-runtime-dir> <private-data-dir>");
        return 2;
    }
    const std::wstring_view api=argv[2];
    if(api!=L"d3d11"&&api!=L"d3d12")return 2;
    std::string project;
    const fs::path runtime=argv[4],data=argv[5];
    if(!guid(argv[3],project)||!ordinaryDirectory(runtime)||!ordinaryDirectory(data))return 2;
    if(fs::equivalent(runtime,data))return 2;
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
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    try{return run(argc,argv);}
    catch(const std::exception&){std::puts("private_discovery_environment_refused");return 2;}
}
