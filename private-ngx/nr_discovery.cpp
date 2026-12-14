// Standalone private NGX discovery and optional initialized capability query.
// Optional isolated D3D11 (preferred) or D3D12 creation/evaluation/retirement, no game hooks or direct snippet calls.
// Optional generic scratch-size queries only; no scratch allocations.
// Use the general, pinned NGX SDK with the owner's own project identity.
// Reserved18 is a community NR candidate, NOT an official NR API contract.
#include <windows.h>
#include <d3d11.h>
#ifndef FC4_NR_NATIVE11_ONLY
#include <d3d12.h>
#include <d3d11_4.h>
#include "../neural-rendering/nr_shared_consumer11.hpp"
#endif
#include <dxgi1_2.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_params.h>
#include <nvsdk_ngx_helpers.h>
#ifdef FC4_NR_CAPABILITY_DEFS
#include FC4_NR_DEFS_FILE
#endif
#include <array>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <exception>
#include <limits>
#include <cstdint>
#include <initializer_list>
#include <vector>
#include <string>
#include <string_view>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
namespace {
constexpr char nrHash[]="2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f";
constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
static_assert(NVSDK_NGX_Feature_Reserved18==18,"Pinned SDK reserved feature changed");
static_assert(static_cast<unsigned>(NVSDK_NGX_Result_FAIL_NotInitialized)==0xbad00007u,"Pinned SDK result changed");
// App callback from the general SDK. Bounded concurrent diagnostic output.
std::atomic<unsigned> ngxLogLines{0};
void NVSDK_CONV ngxLog(const char* message,NVSDK_NGX_Logging_Level level,NVSDK_NGX_Feature component) {
    if(!message)return;
    const auto line=ngxLogLines.fetch_add(1,std::memory_order_relaxed);
    if(line<512u)std::fprintf(stderr,"ngx_log level=%u component=%u %.*s\n",
        static_cast<unsigned>(level),static_cast<unsigned>(component),4096,message);
    else if(line==512u)std::fputs("ngx_log_limit_reached\n",stderr);
}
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
        std::vector<UCHAR> bytes(65536); // large temporary buffer off the stack
        BCRYPT_ALG_HANDLE alg{};
        BCRYPT_HASH_HANDLE hash{};
        if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return false;
        bool ok=BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)>=0;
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
    std::vector<wchar_t> path(32768); // avoid 64 KiB stack allocation on module check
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
#ifdef FC4_NR_NATIVE11_ONLY
    if(d12)return false;
    const auto r=NVSDK_NGX_D3D11_GetFeatureRequirements(a,&info,&req);
#else
    const auto r=d12?NVSDK_NGX_D3D12_GetFeatureRequirements(a,&info,&req)
                    :NVSDK_NGX_D3D11_GetFeatureRequirements(a,&info,&req);
#endif
    std::printf("%s feature=%u result=0x%08x",label,static_cast<unsigned>(feature),static_cast<unsigned>(r));
    if(r!=NVSDK_NGX_Result_Success){std::puts(" support_mask=unavailable");return false;}
    std::printf(" support_mask=0x%08x minimum_hw=%u\n",static_cast<unsigned>(req.FeatureSupported),req.MinHWArchitecture);
    return req.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported;
}
// Capability query uses only verified named keys and documented general SDK
// methods. No model parameter map is edited.
bool capInt(NVSDK_NGX_Parameter* p,const char* key,const char* label,int& value) {
    value=0;
    const auto r=NVSDK_NGX_Parameter_GetI(p,key,&value);
    std::printf("%s result=0x%08x",label,static_cast<unsigned>(r));
    if(r!=NVSDK_NGX_Result_Success){std::puts(" value=unavailable");return false;}
    std::printf(" value=%d (0x%08x)\n",value,static_cast<unsigned>(value));
    return true;
}
// Public general SDK only: diagnostic initialization and SR control.
// No guessed NR capability keys; no feature creation or evaluation.
// A failed generic Reserved18 discovery is inconclusive and does not
// prevent the diagnostic initialization of the D3D11 session.
int publicNativePreflight(IDXGIAdapter* adapter,const std::string& project,
    const wchar_t* data,NVSDK_NGX_FeatureCommonInfo& common,
    const fs::path& sr,const fs::path& nr,bool nrDiscovery) {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
    const auto hr=D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
        D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf());
    std::printf("public_native11_device result=0x%08lx\n",static_cast<unsigned long>(hr));
    if(FAILED(hr)||!device||!context||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return 7;
    const auto init=NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
        "FC4Enhanced-NR-discovery",data,device.Get(),&common);
    std::printf("public_native11_init result=0x%08x\n",static_cast<unsigned>(init));
    if(init!=NVSDK_NGX_Result_Success)return 8;
    NVSDK_NGX_Parameter* p=nullptr;
    const auto caps=NVSDK_NGX_D3D11_GetCapabilityParameters(&p);
    std::printf("public_native11_caps result=0x%08x nonnull=%d\n",static_cast<unsigned>(caps),p?1:0);
    if(caps!=NVSDK_NGX_Result_Success&&p) {
        std::puts("public_native11_map_ownership_unconfirmed");
        std::fflush(stdout); ExitProcess(9);
    }
    bool control=false;
    if(caps==NVSDK_NGX_Result_Success&&p) {
        int available=0,driver=0,featureInit=0;
        const bool a=capInt(p,NVSDK_NGX_Parameter_SuperSampling_Available,"sr_available",available);
        const bool d=capInt(p,NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver,"sr_needs_updated_driver",driver);
        capInt(p,NVSDK_NGX_Parameter_SuperSampling_FeatureInitResult,"sr_feature_init_result",featureInit);
        control=a&&available==1&&d&&driver==0;
    }
    const auto srState=module(L"nvngx_dlss.dll",sr),nrState=module(L"nvngx_dlssnr.dll",nr);
    std::printf("public_native11_modules sr=%s nr=%s generic_nr_discovery_positive=%d d3d12_resident=%d\n",
        moduleName(srState),moduleName(nrState),nrDiscovery?1:0,GetModuleHandleW(L"d3d12.dll")?1:0);
    // Residency only describes this instant, not internal driver API usage.
    if(p) {
        const auto destroyed=NVSDK_NGX_D3D11_DestroyParameters(p);
        if(destroyed!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    }
    const auto shutdown=NVSDK_NGX_D3D11_Shutdown1(device.Get());
    std::printf("public_native11_shutdown result=0x%08x\n",static_cast<unsigned>(shutdown));
    if(shutdown!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    if(srState==ModuleState::unexpected||nrState==ModuleState::unexpected)return 4;
    if(!control||srState!=ModuleState::pinned||FAILED(device->GetDeviceRemovedReason()))return 5;
    // Even a fully positive report is a public preflight, not NR support.
    const bool evidence=nrDiscovery&&nrState==ModuleState::pinned;
    std::puts(evidence?"public_native11_preflight_complete; NR capability and execution unproven":
        "public_native11_preflight_inconclusive_for_NR; no creation or evaluation");
    return evidence?0:15;
}
enum class Chain11 { independent,preHDR,postHDR,preLDR,postLDR };
#if defined(FC4_NR_CAPABILITY_DEFS) || defined(FC4_NR_PUBLIC_EXECUTION) || defined(FC4_NR_PUBLIC_D3D12_COMPARISON)
// Real general NGX API, not a feature-specific NR creation contract.
// Independent maps so the SR control cannot seed the NR query.
bool scratchQuery(bool d12,NVSDK_NGX_Feature feature,const char* label) {
    NVSDK_NGX_Parameter* p=nullptr;
#ifdef FC4_NR_NATIVE11_ONLY
    if(d12)return false;
    const auto alloc=NVSDK_NGX_D3D11_AllocateParameters(&p);
#else
    const auto alloc=d12?NVSDK_NGX_D3D12_AllocateParameters(&p):
        NVSDK_NGX_D3D11_AllocateParameters(&p);
#endif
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
#ifdef FC4_NR_NATIVE11_ONLY
    const auto r=NVSDK_NGX_D3D11_GetScratchBufferSize(feature,p,&bytes);
#else
    const auto r=d12?NVSDK_NGX_D3D12_GetScratchBufferSize(feature,p,&bytes):
        NVSDK_NGX_D3D11_GetScratchBufferSize(feature,p,&bytes);
#endif
    std::printf("%s scratch result=0x%08x",label,static_cast<unsigned>(r));
    const bool ok=r==NVSDK_NGX_Result_Success&&bytes!=unset;
    if(ok)std::printf(" bytes=%zu\n",bytes);
    else std::puts(" bytes=unavailable");
#ifdef FC4_NR_NATIVE11_ONLY
    const auto destroy=NVSDK_NGX_D3D11_DestroyParameters(p);
#else
    const auto destroy=d12?NVSDK_NGX_D3D12_DestroyParameters(p):
        NVSDK_NGX_D3D11_DestroyParameters(p);
#endif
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
// Controlled synthetic surfaces only. The candidate resource states and
// parameter names are observed in community D3D12 code, not an official ABI.
constexpr UINT nrWidth=1920, nrHeight=1080;
constexpr unsigned nrFrames=2;
enum class ProbeImage { color, depth, motion, output };
#ifndef FC4_NR_NATIVE11_ONLY
struct ProbeSurface {
    ComPtr<ID3D12Resource> texture, upload, readback;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT footprint{};
    UINT rows{};
    UINT64 rowBytes{}, total{};
    UINT pixelBytes{}, width{}, height{};
    D3D12_RESOURCE_STATES state{D3D12_RESOURCE_STATE_COPY_DEST};
};
bool probeBuffer(ID3D12Device* dev,UINT64 size,D3D12_HEAP_TYPE type,
    D3D12_RESOURCE_STATES state,ComPtr<ID3D12Resource>& buffer) {
    D3D12_HEAP_PROPERTIES h{}; h.Type=type; h.CreationNodeMask=h.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{}; d.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;
    d.Width=size; d.Height=1; d.DepthOrArraySize=1; d.MipLevels=1;
    d.SampleDesc.Count=1; d.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    return SUCCEEDED(dev->CreateCommittedResource(&h,D3D12_HEAP_FLAG_NONE,&d,state,
        nullptr,IID_PPV_ARGS(buffer.GetAddressOf())));
}
bool probeSurface(ID3D12Device* dev,DXGI_FORMAT fmt,UINT pixelBytes,bool output,ProbeSurface& s,bool shared=false,UINT width=nrWidth,UINT height=nrHeight) {
    D3D12_FEATURE_DATA_FORMAT_SUPPORT support{}; support.Format=fmt;
    if(FAILED(dev->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)))||
       !(support.Support1&D3D12_FORMAT_SUPPORT1_TEXTURE2D)||
       !(support.Support1&D3D12_FORMAT_SUPPORT1_SHADER_LOAD)||
       (output&&(!(support.Support1&D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW)||
                 !(support.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))))return false;
    D3D12_HEAP_PROPERTIES h{}; h.Type=D3D12_HEAP_TYPE_DEFAULT;
    h.CreationNodeMask=h.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{}; d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=width; d.Height=height; d.DepthOrArraySize=1; d.MipLevels=1;
    d.Format=fmt; d.SampleDesc.Count=1; d.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
    d.Flags=output?D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS:D3D12_RESOURCE_FLAG_NONE;
    if(shared) {
        d.Flags|=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
        s.state=D3D12_RESOURCE_STATE_COMMON;
    }
    if(FAILED(dev->CreateCommittedResource(&h,shared?D3D12_HEAP_FLAG_SHARED:D3D12_HEAP_FLAG_NONE,&d,s.state,nullptr,
        IID_PPV_ARGS(s.texture.GetAddressOf()))))return false;
    dev->GetCopyableFootprints(&d,0,1,0,&s.footprint,&s.rows,&s.rowBytes,&s.total);
    s.pixelBytes=pixelBytes; s.width=width; s.height=height;
    const UINT64 required=s.footprint.Offset+UINT64(s.footprint.Footprint.RowPitch)*(height-1)+s.rowBytes;
    if(!width||!height||s.rows!=height||s.rowBytes!=UINT64(width)*pixelBytes||
       s.footprint.Footprint.RowPitch<s.rowBytes||s.footprint.Footprint.Format!=fmt||
       s.footprint.Footprint.Width!=width||s.footprint.Footprint.Height!=height||
       s.footprint.Footprint.Depth!=1||s.total<required||s.total>32ull*1024*1024)return false;
    return probeBuffer(dev,s.total,D3D12_HEAP_TYPE_UPLOAD,D3D12_RESOURCE_STATE_GENERIC_READ,s.upload)&&
        probeBuffer(dev,s.total,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST,s.readback);
}
void probeTransition(ID3D12GraphicsCommandList* list,ProbeSurface& s,D3D12_RESOURCE_STATES next) {
    if(s.state==next)return;
    D3D12_RESOURCE_BARRIER b{}; b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource=s.texture.Get(); b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore=s.state; b.Transition.StateAfter=next;
    list->ResourceBarrier(1,&b); s.state=next;
}
void probeCopy(ID3D12GraphicsCommandList* list,ProbeSurface& s,bool toTexture) {
    D3D12_TEXTURE_COPY_LOCATION tex{},buf{};
    tex.pResource=s.texture.Get(); tex.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    buf.pResource=toTexture?s.upload.Get():s.readback.Get();
    buf.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; buf.PlacedFootprint=s.footprint;
    list->CopyTextureRegion(toTexture?&tex:&buf,0,0,0,toTexture?&buf:&tex,nullptr);
}
// FP16 values exactly representable, normalized synthetic RGB, alpha 1.
// Distinct frames and distinct NaN poison; not a verified HDR encoding.
#endif
void probePixel(ProbeImage kind,UINT x,UINT y,unsigned frame,unsigned char* out,UINT width=nrWidth,bool hdr=false,bool bridgeGuides=false) {
    if(kind==ProbeImage::color||kind==ProbeImage::output) {
        const std::uint16_t levels[]{0x3000,0x3400,0x3800,static_cast<std::uint16_t>(hdr?0x4000:0x3a00)};
        std::uint16_t v[4]{levels[((x/48)+(y/48)+frame)%4],
            levels[((x/96)+2*frame)%4],levels[((y/64)+frame)%4],0x3c00};
        if(kind==ProbeImage::output)for(auto& c:v)c=static_cast<std::uint16_t>(0x7e01+frame);
        std::memcpy(out,v,sizeof(v));
    } else if(kind==ProbeImage::depth) {
        const float z=x<width/2?(bridgeGuides&&frame%2?0.375f:0.25f):0.75f;
        std::memcpy(out,&z,sizeof(z));
    } else {
        const float mv[2]{bridgeGuides&&frame%2?0.25f:0.0f,0.0f};
        std::memcpy(out,mv,sizeof(mv));
    }
}
#ifndef FC4_NR_NATIVE11_ONLY
bool probeUpload(ID3D12GraphicsCommandList* list,ProbeSurface& s,ProbeImage kind,unsigned frame,bool hdr=false) {
    void* mapped=nullptr; const D3D12_RANGE noRead{0,0};
    if(FAILED(s.upload->Map(0,&noRead,&mapped))||!mapped)return false;
    auto* bytes=static_cast<unsigned char*>(mapped);
    std::memset(bytes,0,static_cast<size_t>(s.total));
    for(UINT y=0;y<s.height;++y)for(UINT x=0;x<s.width;++x) {
        auto* dst=bytes+s.footprint.Offset+UINT64(y)*s.footprint.Footprint.RowPitch+UINT64(x)*s.pixelBytes;
        // SR uses FP16 zero motion, NR uses FP32 zero motion.
        if(kind==ProbeImage::motion&&s.pixelBytes==4)std::memset(dst,0,4);
        else probePixel(kind,x,y,frame,dst,s.width,hdr);
    }
    const D3D12_RANGE written{0,static_cast<SIZE_T>(s.total)};
    s.upload->Unmap(0,&written);
    probeTransition(list,s,D3D12_RESOURCE_STATE_COPY_DEST); probeCopy(list,s,true);
    probeTransition(list,s,kind==ProbeImage::output?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:
        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    return true;
}
#endif
struct ProbeResult { UINT64 invalid{}, poison{}, rgbDifferent{}, modified{}, rgbNonzero{}, rgbVariation{}; };
#ifndef FC4_NR_NATIVE11_ONLY
bool probeRead(ProbeSurface& s,ProbeImage kind,unsigned frame,ProbeResult& counts,bool bridgeGuides=false,bool hdr=false,const std::vector<unsigned char>* reference=nullptr,bool rgbOnly=false) {
    void* mapped=nullptr; const D3D12_RANGE read{0,static_cast<SIZE_T>(s.total)};
    if(FAILED(s.readback->Map(0,&read,&mapped))||!mapped)return false;
    const auto* bytes=static_cast<const unsigned char*>(mapped);
    if(reference&&(s.pixelBytes!=8||reference->size()!=size_t(s.width)*s.height*8)) {
        const D3D12_RANGE noWrite{0,0};s.readback->Unmap(0,&noWrite);return false;
    }
    for(UINT y=0;y<s.height;++y)for(UINT x=0;x<s.width;++x) {
        const auto* actual=bytes+s.footprint.Offset+UINT64(y)*s.footprint.Footprint.RowPitch+UINT64(x)*s.pixelBytes;
        unsigned char expected[8]{};
        if(reference)std::memcpy(expected,reference->data()+(size_t(y)*s.width+x)*8,8);
        else if(kind!=ProbeImage::motion||s.pixelBytes!=4)
            probePixel(kind==ProbeImage::output?ProbeImage::color:kind,x,y,frame,expected,s.width,hdr,bridgeGuides);
        if(kind==ProbeImage::output) {
            std::uint16_t rgba[4]{}; std::memcpy(rgba,actual,sizeof(rgba));
            bool bad=false,poison=false;
            for(unsigned k=0;k<(rgbOnly?3u:4u);++k) {
                const auto v=rgba[k];bad|=(v&0x7c00)==0x7c00;poison|=v==0x7e01+frame;
            }
            counts.invalid+=bad; counts.poison+=poison;
            counts.rgbDifferent+=std::memcmp(actual,expected,6)!=0;
            counts.rgbNonzero+=((rgba[0]|rgba[1]|rgba[2])&0x7fff)!=0;
            counts.rgbVariation+=std::memcmp(actual,bytes+s.footprint.Offset,6)!=0;
        } else counts.modified+=std::memcmp(actual,expected,s.pixelBytes)!=0;
    }
    const D3D12_RANGE noWrite{0,0}; s.readback->Unmap(0,&noWrite);
    return true;
}
#endif
void probeRegions(NVSDK_NGX_Parameter* p,UINT width=nrWidth,UINT height=nrHeight) {
    // All four independently declared regions are full-size in this fixture.
    // Literal keys observed in pinned community ModelParameters.h.
    for(const char* k:{"DLSSNR.ColorSubrectBaseX","DLSSNR.ColorSubrectBaseY",
        "DLSSNR.OutputSubrectBaseX","DLSSNR.OutputSubrectBaseY",
        "DLSSNR.DepthSubrectBaseX","DLSSNR.DepthSubrectBaseY",
        "DLSSNR.MVecSubrectBaseX","DLSSNR.MVecSubrectBaseY"})
        NVSDK_NGX_Parameter_SetUI(p,k,0u);
    for(const char* k:{"DLSSNR.ColorSubrectWidth","DLSSNR.OutputSubrectWidth",
        "DLSSNR.DepthSubrectWidth","DLSSNR.MVecSubrectWidth"})NVSDK_NGX_Parameter_SetUI(p,k,width);
    for(const char* k:{"DLSSNR.ColorSubrectHeight","DLSSNR.OutputSubrectHeight",
        "DLSSNR.DepthSubrectHeight","DLSSNR.MVecSubrectHeight"})NVSDK_NGX_Parameter_SetUI(p,k,height);
}
// Native D3D11 discriminator. No D3D12 device, bridge or shared surface
// created by this route. The executable still links both API families;
// DLL residency alone cannot prove what the NVIDIA driver uses internally.
struct ProbeSurface11 {
    ComPtr<ID3D11Texture2D> texture, readback;
    UINT pixelBytes{},width{},height{};
};
bool probeSurface11(ID3D11Device* dev,DXGI_FORMAT format,UINT pixelBytes,
    bool output,ProbeSurface11& s,UINT width=nrWidth,UINT height=nrHeight) {
    UINT support=0;
    if(FAILED(dev->CheckFormatSupport(format,&support))||
       !(support&D3D11_FORMAT_SUPPORT_TEXTURE2D)||
       !(support&D3D11_FORMAT_SUPPORT_SHADER_LOAD)||
       (output&&!(support&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW)))return false;
    D3D11_TEXTURE2D_DESC d{};
    d.Width=width; d.Height=height; d.MipLevels=d.ArraySize=1;
    d.Format=format; d.SampleDesc.Count=1; d.Usage=D3D11_USAGE_DEFAULT;
    d.BindFlags=D3D11_BIND_SHADER_RESOURCE|(output?D3D11_BIND_UNORDERED_ACCESS:0u);
    if(FAILED(dev->CreateTexture2D(&d,nullptr,s.texture.GetAddressOf())))return false;
    d.Usage=D3D11_USAGE_STAGING; d.BindFlags=0; d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(dev->CreateTexture2D(&d,nullptr,s.readback.GetAddressOf())))return false;
    s.pixelBytes=pixelBytes;s.width=width;s.height=height;
    return true;
}
void retire11(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11Query* event) {
    context->End(event);
    context->Flush();
    const ULONGLONG started=GetTickCount64();
    for(;;) {
        BOOL complete=FALSE;
        const auto hr=context->GetData(event,&complete,sizeof(complete),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK&&complete&&SUCCEEDED(device->GetDeviceRemovedReason()))return;
        if(FAILED(hr)||FAILED(device->GetDeviceRemovedReason())||GetTickCount64()-started>=30000)
            creationAbort("nr_d3d11_retirement_failed_or_timeout");
        Sleep(1);
    }
}
bool probeRead11(ID3D11DeviceContext* c,ProbeSurface11& s,ProbeImage kind,
    unsigned frame,ProbeResult& counts,bool hdr=false,bool chain=false,
    const std::vector<unsigned char>* reference=nullptr) {
    const size_t pitch=size_t(s.width)*s.pixelBytes;
    if(reference&&reference->size()!=pitch*s.height)return false;
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(s.readback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return false;
    if(!m.pData||m.RowPitch<pitch){c->Unmap(s.readback.Get(),0);return false;}
    const auto* bytes=static_cast<const unsigned char*>(m.pData);
    const auto* firstRgb=bytes;
    for(UINT y=0;y<s.height;++y)for(UINT x=0;x<s.width;++x) {
        const auto* actual=bytes+size_t(y)*m.RowPitch+size_t(x)*s.pixelBytes;
        unsigned char expected[8]{};
        if(reference)std::memcpy(expected,reference->data()+size_t(y)*pitch+size_t(x)*s.pixelBytes,s.pixelBytes);
        else probePixel(kind==ProbeImage::output?ProbeImage::color:kind,x,y,frame,expected,s.width,hdr);
        if(kind==ProbeImage::output) {
            std::uint16_t rgba[4]{};std::memcpy(rgba,actual,sizeof(rgba));
            bool bad=false,poison=false,lit=false;
            // Alpha is not qualified for chained SR/NR; check RGB and
            // preserve the original strict standalone alpha test.
            for(unsigned k=0;k<(chain?3u:4u);++k) {
                const auto v=rgba[k];bad|=(v&0x7c00)==0x7c00;poison|=v==0x7e01+frame;
                if(k<3)lit|=(v&0x7fff)!=0;
            }
            counts.invalid+=bad;counts.poison+=poison;counts.rgbNonzero+=lit;
            counts.rgbVariation+=std::memcmp(actual,firstRgb,6)!=0;
            counts.rgbDifferent+=std::memcmp(actual,expected,6)!=0;
        } else counts.modified+=std::memcmp(actual,expected,s.pixelBytes)!=0;
    }
    c->Unmap(s.readback.Get(),0);return true;
}
bool snapshot11(ID3D11DeviceContext* c,ProbeSurface11& s,std::vector<unsigned char>& bytes) {
    const size_t pitch=size_t(s.width)*s.pixelBytes;
    if(bytes.size()!=pitch*s.height)return false;
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(s.readback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return false;
    if(!m.pData||m.RowPitch<pitch){c->Unmap(s.readback.Get(),0);return false;}
    for(UINT y=0;y<s.height;++y)
        std::memcpy(bytes.data()+size_t(y)*pitch,static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch,pitch);
    c->Unmap(s.readback.Get(),0);return true;
}
constexpr bool preChain(Chain11 m){return m==Chain11::preHDR||m==Chain11::preLDR;}
constexpr bool postChain(Chain11 m){return m==Chain11::postHDR||m==Chain11::postLDR;}
constexpr bool ldrChain(Chain11 m){return m==Chain11::preLDR||m==Chain11::postLDR;}
const char* chainName(Chain11 m){
    switch(m){case Chain11::preHDR:return "pre_hdr";case Chain11::postHDR:return "post_hdr";
        case Chain11::preLDR:return "pre_ldr";case Chain11::postLDR:return "post_ldr";default:return "independent";}
}
// Same-session coexistence discriminator, not a chained image pipeline.
// SR and NR each own a feature, parameter map, and four distinct textures.
constexpr UINT srWidth=1280, srHeight=720;
struct SrControl11 {
    std::array<ProbeSurface11,4> surfaces{};
    NVSDK_NGX_Parameter* params{};
    NVSDK_NGX_Handle* feature{};
};
bool allocateSr11(ID3D11Device* device,SrControl11& sr) {
    return probeSurface11(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,false,sr.surfaces[0],srWidth,srHeight)&&
        probeSurface11(device,DXGI_FORMAT_R32_FLOAT,4,false,sr.surfaces[1],srWidth,srHeight)&&
        probeSurface11(device,DXGI_FORMAT_R16G16_FLOAT,4,false,sr.surfaces[2],srWidth,srHeight)&&
        probeSurface11(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,true,sr.surfaces[3]);
}
void makeSr11(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11Query* event,
    SrControl11& sr,NVSDK_NGX_Parameter* nrMap,NVSDK_NGX_Handle* nrFeature,Chain11 chain) {
    NVSDK_NGX_Parameter* cap=nullptr;
    const auto capResult=NVSDK_NGX_D3D11_GetCapabilityParameters(&cap);
    if(capResult!=NVSDK_NGX_Result_Success||!cap||cap==nrMap)
        creationAbort("coexist_sr_capability_map_refused_or_alias");
    UINT w=0,h=0,maxw=0,maxh=0,minw=0,minh=0; float sharp=0;
    const auto optimal=NGX_DLSS_GET_OPTIMAL_SETTINGS(cap,nrWidth,nrHeight,
        NVSDK_NGX_PerfQuality_Value_MaxQuality,&w,&h,&maxw,&maxh,&minw,&minh,&sharp);
    std::printf("coexist_sr_optimal result=0x%08x optimal=%ux%u range=%ux%u..%ux%u\n",
        static_cast<unsigned>(optimal),w,h,minw,minh,maxw,maxh);
    if(NVSDK_NGX_D3D11_DestroyParameters(cap)!=NVSDK_NGX_Result_Success)
        creationAbort("coexist_sr_capability_destroy_failed");
    if(optimal!=NVSDK_NGX_Result_Success||w!=srWidth||h!=srHeight||
       minw>w||minh>h||maxw<w||maxh<h)
        creationAbort("coexist_sr_quality_geometry_inconclusive");
    const auto alloc=NVSDK_NGX_D3D11_AllocateParameters(&sr.params);
    if(alloc!=NVSDK_NGX_Result_Success||!sr.params||sr.params==nrMap)
        creationAbort("coexist_sr_parameter_map_refused_or_alias");
    NVSDK_NGX_DLSS_Create_Params create{};
    create.Feature.InWidth=srWidth; create.Feature.InHeight=srHeight;
    create.Feature.InTargetWidth=nrWidth; create.Feature.InTargetHeight=nrHeight;
    create.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_MaxQuality;
    create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    if(!ldrChain(chain))create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    NVSDK_NGX_Parameter_SetUI(sr.params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,
        NVSDK_NGX_DLSS_Hint_Render_Preset_M);
    const auto made=NGX_D3D11_CREATE_DLSS_EXT(context,&sr.feature,sr.params,&create);
    std::printf("coexist_sr_create result=0x%08x nonnull=%d preset_requested=M\n",
        static_cast<unsigned>(made),sr.feature?1:0);
    if(made!=NVSDK_NGX_Result_Success||!sr.feature||sr.feature==nrFeature)
        creationAbort("coexist_sr_create_refused_or_alias");
    retire11(device,context,event);
}
bool evaluateSr11(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11Query* event,
    SrControl11& sr,std::vector<unsigned char>& upload,unsigned frame,Chain11 chain,ID3D11Texture2D* chainColor=nullptr) {
    context->ClearState();
    // Independent mode retains its uniform field/history. Chained modes
    // use reset frames and a pattern (HDR may exceed 1).
    for(unsigned i=0;i<sr.surfaces.size();++i) {
        if(i==0&&chainColor)continue;
        const UINT w=i==3?nrWidth:srWidth,h=i==3?nrHeight:srHeight;
        const UINT stride=sr.surfaces[i].pixelBytes,pitch=w*stride;
        unsigned char pixel[8]{};
        if(i==0||i==3) {
            std::uint16_t rgba[4]{0x3800,0x3400,0x3000,0x3c00};
            if(i==3)for(unsigned k=0;k<3;++k)rgba[k]=static_cast<std::uint16_t>(0x7e10+frame);
            std::memcpy(pixel,rgba,8);
        } else if(i==1) {
            const float depth=0.5f; std::memcpy(pixel,&depth,4);
        }
        for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x) {
            auto* dst=upload.data()+size_t(y)*pitch+size_t(x)*stride;
            if(i==0&&chain!=Chain11::independent)probePixel(ProbeImage::color,x,y,frame,dst,w,!ldrChain(chain));
            else if(i==1&&chain!=Chain11::independent)probePixel(ProbeImage::depth,x,y,frame,dst,w);
            else std::memcpy(dst,pixel,stride);
        }
        context->UpdateSubresource(sr.surfaces[i].texture.Get(),0,nullptr,upload.data(),pitch,0);
    }
    NVSDK_NGX_D3D11_DLSS_Eval_Params eval{};
    eval.Feature.pInColor=chainColor?chainColor:sr.surfaces[0].texture.Get();
    eval.pInDepth=sr.surfaces[1].texture.Get();
    eval.pInMotionVectors=sr.surfaces[2].texture.Get();
    eval.Feature.pInOutput=sr.surfaces[3].texture.Get();
    eval.InRenderSubrectDimensions.Width=srWidth; eval.InRenderSubrectDimensions.Height=srHeight;
    eval.InMVScaleX=eval.InMVScaleY=1.f;
    eval.InPreExposure=eval.InExposureScale=1.f;
    eval.InFrameTimeDeltaInMsec=16.6667f; eval.InReset=(frame==0||chain!=Chain11::independent)?1:0;
    const auto result=NGX_D3D11_EVALUATE_DLSS_EXT(context,sr.feature,sr.params,&eval);
    std::printf("coexist_sr_eval frame=%u chain=%s nr_output_consumed=%d result=0x%08x\n",frame,chainName(chain),chainColor?1:0,static_cast<unsigned>(result));
    if(result!=NVSDK_NGX_Result_Success)creationAbort("coexist_sr_evaluation_refused");
    context->ClearState();
    auto& output=sr.surfaces[3];
    context->CopyResource(output.readback.Get(),output.texture.Get());
    retire11(device,context,event);
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(context->Map(output.readback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped)))
        creationAbort("coexist_sr_readback_failed");
    if(!mapped.pData||mapped.RowPitch<nrWidth*8u) {
        context->Unmap(output.readback.Get(),0); return false;
    }
    UINT64 invalid=0,nonzero=0,variation=0;
    const auto* bytes=static_cast<const unsigned char*>(mapped.pData);
    for(UINT y=0;y<nrHeight;++y)for(UINT x=0;x<nrWidth;++x) {
        std::uint16_t rgb[3]{};
        std::memcpy(rgb,bytes+size_t(y)*mapped.RowPitch+size_t(x)*8,sizeof(rgb));
        bool bad=false,lit=false;
        for(auto v:rgb) {
            bad|=(v&0x7c00)==0x7c00;
            lit|=(v&0x7fff)!=0;
        }
        invalid+=bad; nonzero+=lit;
        variation+=std::memcmp(rgb,bytes,sizeof(rgb))!=0;
    }
    context->Unmap(output.readback.Get(),0);
    std::printf("coexist_sr_readback frame=%u invalid_rgb=%llu nonzero_rgb=%llu variation_rgb=%llu\n",
        frame,static_cast<unsigned long long>(invalid),static_cast<unsigned long long>(nonzero),static_cast<unsigned long long>(variation));
    // RGB only: do not require DLSS to reconstruct alpha or differ from input.
    return invalid==0&&nonzero==UINT64(nrWidth)*nrHeight&&
        (chain==Chain11::independent||variation>UINT64(nrWidth)*nrHeight/100u);
}
void releaseSr11(ID3D11Device* device,ID3D11DeviceContext* context,ID3D11Query* event,SrControl11& sr) {
    context->ClearState();
    retire11(device,context,event);
    if(NVSDK_NGX_D3D11_ReleaseFeature(sr.feature)!=NVSDK_NGX_Result_Success)
        creationAbort("coexist_sr_release_failed");
    sr.feature=nullptr;
    if(NVSDK_NGX_D3D11_DestroyParameters(sr.params)!=NVSDK_NGX_Result_Success)
        creationAbort("coexist_sr_destroy_failed");
    sr.params=nullptr;
    retire11(device,context,event);
}
bool createNr11(ID3D11Device* device,ID3D11DeviceContext* context,
    const fs::path& sr,const fs::path& nr,bool evaluate,bool coexist,bool publicTrial,Chain11 chain) {
    if(!device||!context||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
       module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)return false;
    // Created from the same isolated device, never a game context.
    D3D11_QUERY_DESC desc{}; desc.Query=D3D11_QUERY_EVENT;
    ComPtr<ID3D11Query> event;
    if(FAILED(device->CreateQuery(&desc,event.GetAddressOf())))return false;
    std::array<ProbeSurface11,4> surfaces{};
    SrControl11 srControl{};
    if(coexist&&(!evaluate||!allocateSr11(device,srControl)))return false;
    const bool chained=chain!=Chain11::independent,pre=preChain(chain),post=postChain(chain);
    if(chained&&(!publicTrial||!coexist||!evaluate))return false;
    const UINT width=pre?srWidth:nrWidth,height=pre?srHeight:nrHeight;
    std::vector<unsigned char> upload,snapshot,after;
    if(evaluate) {
        if(!probeSurface11(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,false,surfaces[0],width,height)||
           !probeSurface11(device,DXGI_FORMAT_R32_FLOAT,4,false,surfaces[1],width,height)||
           !probeSurface11(device,DXGI_FORMAT_R32G32_FLOAT,8,false,surfaces[2],width,height)||
           !probeSurface11(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,true,surfaces[3],width,height))return false;
        upload.resize(size_t(nrWidth)*nrHeight*8);
        if(chained){snapshot.resize(size_t(width)*height*8);after.resize(snapshot.size());}
    }
    std::printf("nr_d3d11_chain mode=%s nr_extent=%ux%u sr_extent=%ux%u->%ux%u\n",chainName(chain),width,height,srWidth,srHeight,nrWidth,nrHeight);
    // T16: NR Create returned NotInitialized despite global Init/caps.
    // Establish a real SR feature and retired evaluation first.
    const bool srFirst=publicTrial&&coexist;
    if(srFirst) {
        std::puts("nr_d3d11_order=sr_create_evaluate_before_nr");
        makeSr11(device,context,event.Get(),srControl,nullptr,nullptr,chain);
        if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("coexist_modules_changed_after_sr_create");
        if(!evaluateSr11(device,context,event.Get(),srControl,upload,0,chain)||
           module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("coexist_sr_baseline_inconclusive");
        std::puts("nr_d3d11_sr_baseline_retired_before_nr_create");
    }
    NVSDK_NGX_Parameter* p=nullptr;
    const auto map=NVSDK_NGX_D3D11_GetCapabilityParameters(&p);
    std::printf("nr_d3d11_create_map result=0x%08x nonnull=%d\n",static_cast<unsigned>(map),p?1:0);
    if((map!=NVSDK_NGX_Result_Success&&p)||(srFirst&&p&&p==srControl.params))
        creationAbort("nr_d3d11_map_ownership_unconfirmed");
    if(map!=NVSDK_NGX_Result_Success||!p) {
        if(srFirst)creationAbort("nr_d3d11_map_refused_or_partial");
        return false;
    }
    // Hypothesis, NOT a verified D3D11 NR recipe: same NR dimensions,
    // enable and preset as E41, without D3D12-specific node masks.
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",width);
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",height);
#ifdef FC4_NR_CAPABILITY_DEFS
    if(!publicTrial) NVSDK_NGX_Parameter_SetI(p,NVSDK_NGX_Parameter_DLSSNR_Hint_Render_Preset,
        NVSDK_NGX_DLSSNR_Hint_Render_Preset_B);
#endif
    if(publicTrial) std::puts("nr_public_candidate_runtime_default_preset; no private capability or model claim");
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_d3d11_module_changed_before_create");
    NVSDK_NGX_Handle* feature=nullptr;
    const auto made=NVSDK_NGX_D3D11_CreateFeature(context,NVSDK_NGX_Feature_Reserved18,p,&feature);
    std::printf("nr_d3d11_create result=0x%08x nonnull=%d\n",static_cast<unsigned>(made),feature?1:0);
    if(made==NVSDK_NGX_Result_FAIL_NotInitialized)
        std::printf("nr_d3d11_create_not_initialized sr_baseline_retired=%d handle_nonnull=%d\n",srFirst?1:0,feature?1:0);
    if(made!=NVSDK_NGX_Result_Success||!feature||(srFirst&&feature==srControl.feature))
        creationAbort("nr_d3d11_create_refused_or_partial; inconclusive recipe");
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_d3d11_module_changed_after_create");
    retire11(device,context,event.Get());
    const auto pinnedPair=[&](){
        return module(L"nvngx_dlss.dll",sr)==ModuleState::pinned&&
            module(L"nvngx_dlssnr.dll",nr)==ModuleState::pinned;
    };
    if(coexist&&!srFirst) {
        makeSr11(device,context,event.Get(),srControl,p,feature,chain);
        if(!pinnedPair())creationAbort("coexist_modules_changed_after_sr_create");
        if(!evaluateSr11(device,context,event.Get(),srControl,upload,0,chain)||!pinnedPair())
            creationAbort("coexist_sr_baseline_inconclusive");
    }
    bool evaluationPositive=evaluate;
    for(unsigned frame=0;evaluate&&frame<nrFrames;++frame) {
        // State mutation is permitted only in this private immediate context.
        context->ClearState();
        if(post) {
            if(!evaluateSr11(device,context,event.Get(),srControl,upload,frame+1,chain)||!pinnedPair())
                creationAbort("post_nr_sr_input_inconclusive");
            // Copy the real same-frame GPU output without touching SR history.
            context->CopyResource(surfaces[0].texture.Get(),srControl.surfaces[3].texture.Get());
            context->CopyResource(surfaces[0].readback.Get(),surfaces[0].texture.Get());
            retire11(device,context,event.Get());
            if(!snapshot11(context,surfaces[0],snapshot))creationAbort("post_nr_sr_snapshot_failed");
            std::puts("post_nr_color_from_actual_sr_output");
        }
        for(unsigned i=0;i<surfaces.size();++i) {
            if(post&&i==0)continue;
            const UINT pitch=width*surfaces[i].pixelBytes;
            for(UINT y=0;y<height;++y)for(UINT x=0;x<width;++x)
                probePixel(static_cast<ProbeImage>(i),x,y,frame,
                    upload.data()+size_t(y)*pitch+size_t(x)*surfaces[i].pixelBytes,width,chained&&!ldrChain(chain));
            context->UpdateSubresource(surfaces[i].texture.Get(),0,nullptr,upload.data(),pitch,0);
        }
        NVSDK_NGX_Parameter_SetD3d11Resource(p,"DLSSNR.Color",surfaces[0].texture.Get());
        NVSDK_NGX_Parameter_SetD3d11Resource(p,"DLSSNR.Depth",surfaces[1].texture.Get());
        NVSDK_NGX_Parameter_SetD3d11Resource(p,"DLSSNR.MVec",surfaces[2].texture.Get());
        NVSDK_NGX_Parameter_SetD3d11Resource(p,"DLSSNR.Output",surfaces[3].texture.Get());
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.DepthInverted",0u);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Reset",1u);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleX",1.0f);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleY",1.0f);
        probeRegions(p,width,height);
        if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("nr_d3d11_module_changed_before_eval");
        const auto result=NVSDK_NGX_D3D11_EvaluateFeature(context,feature,p,nullptr);
        std::printf("nr_d3d11_eval frame=%u result=0x%08x\n",frame,static_cast<unsigned>(result));
        if(result!=NVSDK_NGX_Result_Success)
            creationAbort("nr_d3d11_eval_refused; inconclusive recipe");
        if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("nr_d3d11_module_changed_after_eval");
        context->ClearState();
        for(auto& surface:surfaces)context->CopyResource(surface.readback.Get(),surface.texture.Get());
        retire11(device,context,event.Get());
        ProbeResult counts{};
        for(unsigned i=0;i<surfaces.size();++i)
            if(!probeRead11(context,surfaces[i],static_cast<ProbeImage>(i),frame,counts,chained&&!ldrChain(chain),chained,
                post&&(i==0||i==3)?&snapshot:nullptr))
                creationAbort("nr_d3d11_readback_failed");
        std::printf("nr_d3d11_eval frame=%u pixels=%llu invalid=%llu poison=%llu rgb_different=%llu modified_inputs=%llu\n",
            frame,static_cast<unsigned long long>(UINT64(width)*height),
            static_cast<unsigned long long>(counts.invalid),static_cast<unsigned long long>(counts.poison),
            static_cast<unsigned long long>(counts.rgbDifferent),static_cast<unsigned long long>(counts.modified));
        if(chained)std::printf("nr_chain_rgb_nonzero=%llu variation=%llu\n",
            static_cast<unsigned long long>(counts.rgbNonzero),static_cast<unsigned long long>(counts.rgbVariation));
        if(counts.invalid||counts.poison||counts.modified||!counts.rgbDifferent||
           (chained&&(counts.rgbNonzero!=UINT64(width)*height||counts.rgbVariation<=UINT64(width)*height/100u))) {
            evaluationPositive=false;break;
        }
        if(pre) {
            if(!snapshot11(context,surfaces[3],snapshot))creationAbort("pre_nr_output_snapshot_failed");
            if(!evaluateSr11(device,context,event.Get(),srControl,upload,frame+1,chain,surfaces[3].texture.Get())||!pinnedPair())
                {evaluationPositive=false;break;}
            context->CopyResource(surfaces[3].readback.Get(),surfaces[3].texture.Get());
            retire11(device,context,event.Get());
            if(!snapshot11(context,surfaces[3],after)||after!=snapshot){evaluationPositive=false;break;}
            std::puts("pre_nr_output_consumed_by_actual_sr_and_preserved");
        } else if(coexist&&!post) {
            if(!evaluateSr11(device,context,event.Get(),srControl,upload,frame+1,chain)||!pinnedPair())
                {evaluationPositive=false;break;}
        }
    }
    if(coexist)releaseSr11(device,context,event.Get(),srControl);
    context->ClearState();
    // Creation and any evaluations have retired; no in-flight frame to reuse.
    const auto released=NVSDK_NGX_D3D11_ReleaseFeature(feature);
    std::printf("nr_d3d11_release result=0x%08x\n",static_cast<unsigned>(released));
    if(released!=NVSDK_NGX_Result_Success)creationAbort("nr_d3d11_release_failed");
    const auto destroyed=NVSDK_NGX_D3D11_DestroyParameters(p);
    std::printf("nr_d3d11_destroy_map result=0x%08x\n",static_cast<unsigned>(destroyed));
    if(destroyed!=NVSDK_NGX_Result_Success)creationAbort("nr_d3d11_destroy_map_failed");
    retire11(device,context,event.Get());
    if(module(L"nvngx_dlss.dll",sr)==ModuleState::unexpected||
       module(L"nvngx_dlssnr.dll",nr)==ModuleState::unexpected)
        creationAbort("nr_d3d11_module_changed_after_release");
    if(chained) {
        std::printf("nr_sr_d3d11_chain=%s synthetic=%s; no game, temporal or model proof\n",chainName(chain),evaluationPositive?"positive":"inconclusive");
        return evaluationPositive;
    }
    if(coexist) {
        std::puts(evaluationPositive?"nr_sr_d3d11_same_session_synthetic_coexistence_observed; not chained rendering":
            "nr_sr_d3d11_same_session_inconclusive");
        return evaluationPositive;
    }
    if(evaluate) {
        std::puts(evaluationPositive?"nr_d3d11_synthetic_nonidentity_output_observed; not game/model proof":
            "nr_d3d11_synthetic_output_inconclusive");
        return evaluationPositive;
    }
    std::puts("nr_d3d11_create_and_retire_positive_only; no evaluation or SR coexistence proof");
    return true;
}
#ifndef FC4_NR_NATIVE11_ONLY
// Controlled direct consumer of the exact NR output allocation. No second
// cross-API color copy: the staging copy is solely for offline verification.
// Transport RG16F has already opened on the owner's adapter in Post-SR.
// Keep the proven NR RG32F input contract by expanding on the GPU, not
// by changing the vendor parameter format or copying across the CPU.
struct NrMotionExpand12 {
    ProbeSurface packed;
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    bool open(ID3D12Device* d,ProbeSurface& target) {
        if(!probeSurface(d,DXGI_FORMAT_R16G16_FLOAT,4,false,packed,true,target.width,target.height)) {
            std::puts("nr_motion_transport_allocation_refused");return false;
        }
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;
        ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;
        for(UINT i=0;i<2;++i) {
            ranges[i].NumDescriptors=1;ranges[i].OffsetInDescriptorsFromTableStart=i;
        }
        D3D12_ROOT_PARAMETER param{};
        param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable.NumDescriptorRanges=2;param.DescriptorTable.pDescriptorRanges=ranges;
        param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=1;desc.pParameters=&param;
        ComPtr<ID3DBlob> signature,errors,shader;
        auto hr=D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,
            signature.GetAddressOf(),errors.GetAddressOf());
        if(FAILED(hr)||!signature){std::printf("nr_motion_root_serialize hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        hr=d->CreateRootSignature(1,signature->GetBufferPointer(),signature->GetBufferSize(),IID_PPV_ARGS(root.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_root_create hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        static constexpr char source[]=R"hlsl(
Texture2D<float2> packedMotion : register(t0);
RWTexture2D<float2> nativeMotion : register(u0);
[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w,h; nativeMotion.GetDimensions(w,h);
    if(tid.x<w && tid.y<h)nativeMotion[tid.xy]=packedMotion.Load(int3(tid.xy,0));
}
)hlsl";
        hr=D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,shader.GetAddressOf(),nullptr);
        if(FAILED(hr)||!shader){std::printf("nr_motion_shader_compile hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};pso.pRootSignature=root.Get();
        pso.CS={shader->GetBufferPointer(),shader->GetBufferSize()};pso.NodeMask=1;
        hr=d->CreateComputePipelineState(&pso,IID_PPV_ARGS(pipeline.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_pso hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors=2;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;hd.NodeMask=1;
        hr=d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(heap.GetAddressOf()));
        if(FAILED(hr)){std::printf("nr_motion_heap hr=0x%08lx\n",static_cast<unsigned long>(hr));return false;}
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=DXGI_FORMAT_R16G16_FLOAT;
        sv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;sv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        sv.Texture2D.MipLevels=1;
        d->CreateShaderResourceView(packed.texture.Get(),&sv,cpu);
        cpu.ptr+=d->GetDescriptorHandleIncrementSize(hd.Type);
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=DXGI_FORMAT_R32G32_FLOAT;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        d->CreateUnorderedAccessView(target.texture.Get(),nullptr,&uv,cpu);
        return true;
    }
    void record(ID3D12GraphicsCommandList* list,ProbeSurface& target) {
        if(packed.state!=D3D12_RESOURCE_STATE_COMMON||!heap||!root||!pipeline)
            creationAbort("nr_motion_transport_ownership_unconfirmed");
        probeTransition(list,packed,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        probeTransition(list,target,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};
        list->SetDescriptorHeaps(1,heaps);
        list->SetComputeRootSignature(root.Get());
        list->SetPipelineState(pipeline.Get());
        list->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        list->Dispatch((target.width+7)/8,(target.height+7)/8,1);
        probeTransition(list,target,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        probeTransition(list,packed,D3D12_RESOURCE_STATE_COMMON);
    }
};
struct NrReturn11 {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<ID3D11DeviceContext4> context4;
    ComPtr<ID3D11Fence> producer, retired, inputsReady;
    ComPtr<ID3D12Fence> inputsReady12;
    ComPtr<ID3D11Texture2D> shared, copyOutput, staging, shaderOutput, shaderStaging;
    ComPtr<ID3D11Query> readbackEvent;
    ComPtr<ID3D11ShaderResourceView> sharedView;
    ComPtr<ID3D11UnorderedAccessView> shaderView;
    ComPtr<ID3D11ComputeShader> consumer;
    std::array<ComPtr<ID3D11Texture2D>,3> inputShared, inputPrivate;
    std::vector<unsigned char> upload;
    bool openInputs(ID3D12Device* d12,const std::array<ProbeSurface,4>& surfaces,const ProbeSurface* packedMotion=nullptr) {
        ComPtr<ID3D11Device5> d5;
        if(!d12||!device||FAILED(device.As(&d5)))return false;
        const DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,(packedMotion||surfaces[2].pixelBytes==4)?DXGI_FORMAT_R16G16_FLOAT:DXGI_FORMAT_R32G32_FLOAT};
        for(unsigned i=0;i<inputShared.size();++i) {
            const auto& surface=i==2&&packedMotion?*packedMotion:surfaces[i];
            HANDLE h=nullptr;
            auto hr=d12->CreateSharedHandle(surface.texture.Get(),nullptr,GENERIC_ALL,nullptr,&h);
            std::printf("nr_bridge_input_handle index=%u format=%u hr=0x%08lx\n",i,static_cast<unsigned>(formats[i]),static_cast<unsigned long>(hr));
            if(FAILED(hr)||!h){if(h)CloseHandle(h);return false;}
            hr=d5->OpenSharedResource1(h,IID_PPV_ARGS(inputShared[i].GetAddressOf()));
            CloseHandle(h);
            std::printf("nr_bridge_input_open index=%u hr=0x%08lx\n",i,static_cast<unsigned long>(hr));
            if(FAILED(hr)||!inputShared[i])return false;
            D3D11_TEXTURE2D_DESC desc{}; inputShared[i]->GetDesc(&desc);
            std::printf("nr_bridge_input_desc index=%u format=%u width=%u height=%u usage=%u bind=0x%x misc=0x%x\n",
                i,static_cast<unsigned>(desc.Format),desc.Width,desc.Height,static_cast<unsigned>(desc.Usage),desc.BindFlags,desc.MiscFlags);
            if(desc.Width!=surfaces[i].width||desc.Height!=surfaces[i].height||desc.Format!=formats[i]||
               desc.MipLevels!=1||desc.ArraySize!=1||desc.SampleDesc.Count!=1||
               desc.Usage!=D3D11_USAGE_DEFAULT||!(desc.BindFlags&D3D11_BIND_SHADER_RESOURCE))return false;
            // Synthetic Dunia producer: copy a private same-format resource
            // into its shared allocation. No CPU crossing between APIs.
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE; desc.MiscFlags=0; desc.CPUAccessFlags=0;
            hr=device->CreateTexture2D(&desc,nullptr,inputPrivate[i].GetAddressOf());
            std::printf("nr_bridge_input_private index=%u hr=0x%08lx\n",i,static_cast<unsigned long>(hr));
            if(FAILED(hr))return false;
        }
        if(FAILED(d12->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(inputsReady12.GetAddressOf()))))return false;
        HANDLE h=nullptr;
        auto hr=d12->CreateSharedHandle(inputsReady12.Get(),nullptr,GENERIC_ALL,nullptr,&h);
        if(FAILED(hr)||!h){if(h)CloseHandle(h);return false;}
        hr=d5->OpenSharedFence(h,IID_PPV_ARGS(inputsReady.GetAddressOf()));
        CloseHandle(h);
        if(FAILED(hr)||!inputsReady)return false;
        upload.resize(size_t(surfaces[0].width)*surfaces[0].height*8);
        return true;
    }
    void produce(ID3D12CommandQueue* queue,const std::array<ProbeSurface,4>& surfaces,unsigned frame,bool hdr=false,bool varyingGuides=true,const ProbeSurface* packedMotion=nullptr) {
        if(!queue||!inputsReady||!inputsReady12)creationAbort("nr_bridge_input_fence_missing");
        // Previous frame was fully retired by verify(), so neither API
        // has outstanding ownership when the next private input is written.
        context->ClearState();
        for(unsigned i=0;i<inputShared.size();++i) {
            const auto& surface=i==2&&packedMotion?*packedMotion:surfaces[i];
            const UINT stride=surface.pixelBytes,pitch=surface.width*stride;
            if(size_t(pitch)*surface.height>upload.size())creationAbort("nr_bridge_input_extent_failed");
            for(UINT y=0;y<surface.height;++y)for(UINT x=0;x<surface.width;++x) {
                auto* dst=upload.data()+size_t(y)*pitch+size_t(x)*stride;
                if(i==2&&stride==4) {
                    // Exact representable 0 and 0.25 for the roundtrip
                    // freshness fixture. Combined reset chains remain zero.
                    const std::uint16_t mv[2]{static_cast<std::uint16_t>(varyingGuides&&frame%2?0x3400:0),0};
                    std::memcpy(dst,mv,4);
                } else probePixel(static_cast<ProbeImage>(i),x,y,frame,dst,surface.width,hdr,varyingGuides);
            }
            context->UpdateSubresource(inputPrivate[i].Get(),0,nullptr,upload.data(),pitch,0);
            context->CopyResource(inputShared[i].Get(),inputPrivate[i].Get());
        }
        const UINT64 value=UINT64(frame)+1;
        if(FAILED(context4->Signal(inputsReady.Get(),value)))creationAbort("nr_bridge_input_signal_failed");
        context->Flush();
        if(FAILED(device->GetDeviceRemovedReason())||FAILED(queue->Wait(inputsReady12.Get(),value)))
            creationAbort("nr_bridge_input_wait_failed");
        std::printf("nr_bridge_input_submit frame=%u fence=%llu resources=3\n",frame,
            static_cast<unsigned long long>(value));
    }
    bool open(IDXGIAdapter* adapter,ID3D12Device* d12,ID3D12Resource* output,ID3D12Fence* fence) {
        if(!adapter||!d12||!output||!fence)return false;
        DXGI_ADAPTER_DESC ad{};
        if(FAILED(adapter->GetDesc(&ad)))return false;
        const auto luid=d12->GetAdapterLuid();
        if(ad.AdapterLuid.LowPart!=luid.LowPart||ad.AdapterLuid.HighPart!=luid.HighPart)return false;
        if(FAILED(D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf())))return false;
        ComPtr<ID3D11Device5> d5;
        if(FAILED(device.As(&d5))||FAILED(context.As(&context4)))return false;
        HANDLE h=nullptr;
        auto hr=d12->CreateSharedHandle(output,nullptr,GENERIC_ALL,nullptr,&h);
        if(FAILED(hr)||!h){if(h)CloseHandle(h);return false;}
        hr=d5->OpenSharedResource1(h,IID_PPV_ARGS(shared.GetAddressOf()));
        CloseHandle(h);
        if(FAILED(hr)||!shared)return false;
        D3D11_TEXTURE2D_DESC desc{}; shared->GetDesc(&desc);
        if(desc.Width!=nrWidth||desc.Height!=nrHeight||desc.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
           desc.MipLevels!=1||desc.ArraySize!=1||desc.SampleDesc.Count!=1||
           !(desc.BindFlags&D3D11_BIND_SHADER_RESOURCE))return false;
        // Read the exact shared allocation as an SRV in a real shader.
        if(FAILED(device->CreateShaderResourceView(shared.Get(),nullptr,sharedView.GetAddressOf()))||
           !fc4nr::createSharedConsumer11(device.Get(),consumer))return false;
        desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
        desc.MiscFlags=0;desc.CPUAccessFlags=0;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,shaderOutput.GetAddressOf()))||
           FAILED(device->CreateUnorderedAccessView(shaderOutput.Get(),nullptr,shaderView.GetAddressOf())))return false;
        // Diagnostic copy path uses ordinary private storage before staging.
        // The shader path still consumes the shared allocation directly.
        desc.BindFlags=0;
        if(FAILED(device->CreateTexture2D(&desc,nullptr,copyOutput.GetAddressOf())))return false;
        D3D11_TEXTURE2D_DESC stage{};
        stage.Width=nrWidth;stage.Height=nrHeight;stage.MipLevels=1;stage.ArraySize=1;
        stage.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;stage.SampleDesc.Count=1;
        stage.Usage=D3D11_USAGE_STAGING;stage.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        D3D11_QUERY_DESC query{};query.Query=D3D11_QUERY_EVENT;
        if(FAILED(device->CreateTexture2D(&stage,nullptr,staging.GetAddressOf()))||
           FAILED(device->CreateTexture2D(&stage,nullptr,shaderStaging.GetAddressOf()))||
           FAILED(device->CreateQuery(&query,readbackEvent.GetAddressOf())))return false;
        h=nullptr;
        hr=d12->CreateSharedHandle(fence,nullptr,GENERIC_ALL,nullptr,&h);
        if(FAILED(hr)||!h){if(h)CloseHandle(h);return false;}
        hr=d5->OpenSharedFence(h,IID_PPV_ARGS(producer.GetAddressOf()));
        CloseHandle(h);
        return SUCCEEDED(hr)&&producer&&
            SUCCEEDED(d5->CreateFence(0,D3D11_FENCE_FLAG_NONE,IID_PPV_ARGS(retired.GetAddressOf())));
    }
    void mapReady(ID3D11Texture2D* texture,D3D11_MAPPED_SUBRESOURCE& mapped,const char* label) {
        const auto deadline=GetTickCount64()+5000;
        HRESULT hr;
        unsigned retries=0;
        do {
            hr=context->Map(texture,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mapped);
            if(hr!=DXGI_ERROR_WAS_STILL_DRAWING)break;
            ++retries;Sleep(1);
        } while(GetTickCount64()<deadline&&SUCCEEDED(device->GetDeviceRemovedReason()));
        std::printf("nr_bridge_map label=%s hr=0x%08lx retries=%u removed=0x%08lx\n",label,
            static_cast<unsigned long>(hr),retries,static_cast<unsigned long>(device->GetDeviceRemovedReason()));
        if(FAILED(hr))creationAbort("nr_bridge_map11_failed");
        if(!mapped.pData||mapped.RowPitch<nrWidth*8u)creationAbort("nr_bridge_map11_pitch_failed");
    }
    void verify(ProbeSurface& output,UINT64 value,HANDLE event) {
        if(FAILED(context4->Wait(producer.Get(),value)))creationAbort("nr_bridge_wait_failed");
        context->CopyResource(copyOutput.Get(),shared.Get());
        context->CopyResource(staging.Get(),copyOutput.Get());
        const float poison[]{-65504.f,-65504.f,-65504.f,-65504.f};
        context->ClearUnorderedAccessViewFloat(shaderView.Get(),poison);
        fc4nr::dispatchSharedConsumer11(context.Get(),consumer.Get(),sharedView.Get(),shaderView.Get(),nrWidth,nrHeight);
        context->CopyResource(shaderStaging.Get(),shaderOutput.Get());
        context->End(readbackEvent.Get());
        if(FAILED(context4->Signal(retired.Get(),value)))creationAbort("nr_bridge_signal_failed");
        context->Flush();
        if(!ResetEvent(event)||FAILED(retired->SetEventOnCompletion(value,event))||
           WaitForSingleObject(event,30000)!=WAIT_OBJECT_0||
           retired->GetCompletedValue()!=value||FAILED(device->GetDeviceRemovedReason()))
            creationAbort("nr_bridge_retirement_unproven");
        // An event query additionally proves D3D11 copy/shader retirement.
        const auto deadline=GetTickCount64()+5000;
        HRESULT queryResult;BOOL done=FALSE;
        do {
            queryResult=context->GetData(readbackEvent.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
            if(queryResult!=S_FALSE)break;
            Sleep(1);
        } while(GetTickCount64()<deadline&&SUCCEEDED(device->GetDeviceRemovedReason()));
        std::printf("nr_bridge_event hr=0x%08lx done=%d\n",static_cast<unsigned long>(queryResult),done?1:0);
        if(queryResult!=S_OK||!done)creationAbort("nr_bridge_event_retirement_unproven");
        D3D11_MAPPED_SUBRESOURCE m{},shaderMap{};
        mapReady(staging.Get(),m,"copy");
        mapReady(shaderStaging.Get(),shaderMap,"shader");
        void* reference=nullptr;
        const D3D12_RANGE range{0,static_cast<SIZE_T>(output.total)};
        if(FAILED(output.readback->Map(0,&range,&reference))||!reference||!m.pData||m.RowPitch<nrWidth*8u)
            creationAbort("nr_bridge_map12_or_pitch_failed");
        UINT64 mismatches=0,shaderMismatches=0,shaderPoison=0;
        for(UINT y=0;y<nrHeight;++y) {
            const auto* a=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
            const auto* b=static_cast<const unsigned char*>(reference)+output.footprint.Offset+
                UINT64(y)*output.footprint.Footprint.RowPitch;
            const auto* c=static_cast<const unsigned char*>(shaderMap.pData)+size_t(y)*shaderMap.RowPitch;
            for(UINT x=0;x<nrWidth;++x) {
                const size_t offset=size_t(x)*8;
                mismatches+=std::memcmp(a+offset,b+offset,8)!=0;
                // RGB only: alpha semantics are not established for NR/SR.
                shaderMismatches+=std::memcmp(c+offset,b+offset,6)!=0;
                std::uint16_t rgb[3]{};std::memcpy(rgb,c+offset,6);
                shaderPoison+=rgb[0]==0xfbff&&rgb[1]==0xfbff&&rgb[2]==0xfbff;
            }
        }
        const D3D12_RANGE noWrite{0,0};
        output.readback->Unmap(0,&noWrite);
        context->Unmap(shaderStaging.Get(),0);
        context->Unmap(staging.Get(),0);
        std::printf("nr_bridge_return pixels=%llu mismatches=%llu retired=%llu\n",
            static_cast<unsigned long long>(UINT64(nrWidth)*nrHeight),
            static_cast<unsigned long long>(mismatches),static_cast<unsigned long long>(value));
        std::printf("nr_bridge_shader_consumer rgb_mismatches=%llu poison=%llu\n",
            static_cast<unsigned long long>(shaderMismatches),static_cast<unsigned long long>(shaderPoison));
        if(mismatches||shaderMismatches||shaderPoison)creationAbort("nr_bridge_pixels_mismatch");
    }
};
// Only controlled reset-frame chains; no claim about the game's temporal guides.
struct SrControl12 {
    std::array<ProbeSurface,4> surfaces{};
    NVSDK_NGX_Parameter* params{};
    NVSDK_NGX_Handle* feature{};
};
bool allocateSr12(ID3D12Device* device,SrControl12& sr,bool sharedInputs=false,bool sharedOutput=false) {
    return probeSurface(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,false,sr.surfaces[0],sharedInputs,srWidth,srHeight)&&
        probeSurface(device,DXGI_FORMAT_R32_FLOAT,4,false,sr.surfaces[1],sharedInputs,srWidth,srHeight)&&
        probeSurface(device,DXGI_FORMAT_R16G16_FLOAT,4,false,sr.surfaces[2],sharedInputs,srWidth,srHeight)&&
        probeSurface(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,true,sr.surfaces[3],sharedOutput);
}
void makeSr12(ID3D12GraphicsCommandList* list,SrControl12& sr,NVSDK_NGX_Parameter* nrMap,
    NVSDK_NGX_Handle* nrFeature,Chain11 chain) {
    NVSDK_NGX_Parameter* cap=nullptr;
    if(NVSDK_NGX_D3D12_GetCapabilityParameters(&cap)!=NVSDK_NGX_Result_Success||!cap||cap==nrMap)
        creationAbort("chain12_sr_capability_refused_or_alias");
    UINT w=0,h=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
    const auto optimal=NGX_DLSS_GET_OPTIMAL_SETTINGS(cap,nrWidth,nrHeight,
        NVSDK_NGX_PerfQuality_Value_MaxQuality,&w,&h,&maxw,&maxh,&minw,&minh,&sharp);
    if(NVSDK_NGX_D3D12_DestroyParameters(cap)!=NVSDK_NGX_Result_Success)
        creationAbort("chain12_sr_cap_destroy_failed");
    if(optimal!=NVSDK_NGX_Result_Success||w!=srWidth||h!=srHeight||minw>w||minh>h||maxw<w||maxh<h)
        creationAbort("chain12_sr_geometry_refused");
    if(NVSDK_NGX_D3D12_AllocateParameters(&sr.params)!=NVSDK_NGX_Result_Success||!sr.params||sr.params==nrMap)
        creationAbort("chain12_sr_map_refused_or_alias");
    NVSDK_NGX_DLSS_Create_Params create{};
    create.Feature.InWidth=srWidth;create.Feature.InHeight=srHeight;
    create.Feature.InTargetWidth=nrWidth;create.Feature.InTargetHeight=nrHeight;
    create.Feature.InPerfQualityValue=NVSDK_NGX_PerfQuality_Value_MaxQuality;
    create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes;
    if(!ldrChain(chain))create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
    NVSDK_NGX_Parameter_SetUI(sr.params,NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality,
        NVSDK_NGX_DLSS_Hint_Render_Preset_M);
    const auto made=NGX_D3D12_CREATE_DLSS_EXT(list,1,1,&sr.feature,sr.params,&create);
    std::printf("chain12_sr_create result=0x%08x nonnull=%d preset_requested=M\n",
        static_cast<unsigned>(made),sr.feature?1:0);
    if(made!=NVSDK_NGX_Result_Success||!sr.feature||sr.feature==nrFeature)
        creationAbort("chain12_sr_create_refused_or_alias");
}
void recordSr12(ID3D12GraphicsCommandList* list,SrControl12& sr,unsigned frame,Chain11 chain,ProbeSurface* source,bool sharedInputs=false,bool sharedOutput=false) {
    for(unsigned i=0;i<sr.surfaces.size();++i) {
        if(i==0&&source)continue;
        if(sharedInputs&&i<3) {
            if(sr.surfaces[i].state!=D3D12_RESOURCE_STATE_COMMON)
                creationAbort("chain12_shared_input_ownership_unconfirmed");
            probeTransition(list,sr.surfaces[i],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            continue;
        }
        if(!probeUpload(list,sr.surfaces[i],static_cast<ProbeImage>(i),frame,!ldrChain(chain)))
            creationAbort("chain12_sr_upload_failed");
    }
    if(source)probeTransition(list,*source,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    NVSDK_NGX_D3D12_DLSS_Eval_Params eval{};
    eval.Feature.pInColor=source?source->texture.Get():sr.surfaces[0].texture.Get();
    eval.Feature.pInOutput=sr.surfaces[3].texture.Get();
    eval.pInDepth=sr.surfaces[1].texture.Get();eval.pInMotionVectors=sr.surfaces[2].texture.Get();
    eval.InRenderSubrectDimensions.Width=srWidth;eval.InRenderSubrectDimensions.Height=srHeight;
    eval.InMVScaleX=eval.InMVScaleY=1.f;eval.InPreExposure=eval.InExposureScale=1.f;
    eval.InFrameTimeDeltaInMsec=16.6667f;eval.InReset=1;
    const auto result=NGX_D3D12_EVALUATE_DLSS_EXT(list,sr.feature,sr.params,&eval);
    std::printf("chain12_sr_eval frame=%u nr_source=%d result=0x%08x\n",frame,source?1:0,static_cast<unsigned>(result));
    if(result!=NVSDK_NGX_Result_Success)creationAbort("chain12_sr_eval_refused");
    for(unsigned i=0;i<sr.surfaces.size();++i) {
        if(i==0&&source)continue;
        probeTransition(list,sr.surfaces[i],D3D12_RESOURCE_STATE_COPY_SOURCE);
        probeCopy(list,sr.surfaces[i],false);
        if((sharedInputs&&i<3)||(sharedOutput&&i==3))
            probeTransition(list,sr.surfaces[i],D3D12_RESOURCE_STATE_COMMON);
    }
    if(source){probeTransition(list,*source,D3D12_RESOURCE_STATE_COPY_SOURCE);probeCopy(list,*source,false);}
}
bool readSr12(SrControl12& sr,unsigned frame,Chain11 chain,bool externalColor) {
    ProbeResult counts{};
    for(unsigned i=0;i<sr.surfaces.size();++i) {
        if(i==0&&externalColor)continue;
        if(!probeRead(sr.surfaces[i],static_cast<ProbeImage>(i),frame,counts,false,!ldrChain(chain),nullptr,true))
            creationAbort("chain12_sr_readback_failed");
    }
    std::printf("chain12_sr_pixels invalid=%llu poison=%llu nonzero=%llu variation=%llu modified=%llu\n",
        counts.invalid,counts.poison,counts.rgbNonzero,counts.rgbVariation,counts.modified);
    return !counts.invalid&&!counts.poison&&!counts.modified&&counts.rgbNonzero==UINT64(nrWidth)*nrHeight&&
        counts.rgbVariation>UINT64(nrWidth)*nrHeight/100;
}
void snapshot12(ProbeSurface& s,std::vector<unsigned char>& bytes,bool compare) {
    if(s.pixelBytes!=8||bytes.size()!=size_t(s.width)*s.height*8)creationAbort("chain12_snapshot_geometry");
    void* mapped=nullptr;const D3D12_RANGE read{0,static_cast<SIZE_T>(s.total)};
    if(FAILED(s.readback->Map(0,&read,&mapped))||!mapped)creationAbort("chain12_snapshot_map_failed");
    bool equal=true;
    for(UINT y=0;y<s.height;++y) {
        const auto* src=static_cast<const unsigned char*>(mapped)+s.footprint.Offset+UINT64(y)*s.footprint.Footprint.RowPitch;
        auto* dst=bytes.data()+size_t(y)*s.width*8;
        if(compare)equal&=std::memcmp(dst,src,size_t(s.width)*8)==0;
        else std::memcpy(dst,src,size_t(s.width)*8);
    }
    const D3D12_RANGE noWrite{0,0};s.readback->Unmap(0,&noWrite);
    if(!equal)creationAbort("chain12_producer_output_modified");
}
bool createNr12(ID3D12Device* device,const fs::path& sr,const fs::path& nr,bool evaluate,bool publicTrial,
    IDXGIAdapter* adapter,bool bridgeReturn,bool roundTrip,Chain11 chain) {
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
       FAILED(device->CreateFence(0,bridgeReturn?D3D12_FENCE_FLAG_SHARED:D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(fence.GetAddressOf()))))
        return false;
    // Establish a bounded retirement mechanism before calling the runtime.
    HANDLE event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event)return false;
    struct EventOwner {
        HANDLE h;
        ~EventOwner(){CloseHandle(h);}
    } eventOwner{event};
    // Keep every test allocation alive until after feature/map retirement.
    std::array<ProbeSurface,4> surfaces{};
    const bool chained=chain!=Chain11::independent,pre=preChain(chain),post=postChain(chain);
    const bool combined=chained&&roundTrip;
    const bool nrSharedInputs=roundTrip&&!post;
    const bool nrSharedOutput=bridgeReturn&&!pre;
    if((roundTrip&&!bridgeReturn)||(chained&&(!publicTrial||!evaluate||(bridgeReturn&&!combined))))return false;
    const UINT width=pre?srWidth:nrWidth,height=pre?srHeight:nrHeight;
    SrControl12 srControl;
    std::vector<unsigned char> snapshot;
    if(chained) {
        if(!allocateSr12(device,srControl,combined&&post,combined&&pre))return false;
        snapshot.resize(size_t(width)*height*8);
    }
    if(evaluate&&(!probeSurface(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,false,surfaces[0],nrSharedInputs,width,height)||
        !probeSurface(device,DXGI_FORMAT_R32_FLOAT,4,false,surfaces[1],nrSharedInputs,width,height)||
        !probeSurface(device,DXGI_FORMAT_R32G32_FLOAT,8,nrSharedInputs,surfaces[2],false,width,height)||
        !probeSurface(device,DXGI_FORMAT_R16G16B16A16_FLOAT,8,true,surfaces[3],nrSharedOutput,width,height)))return false;
    NrMotionExpand12 motionExpand;
    if(nrSharedInputs&&!motionExpand.open(device,surfaces[2]))return false;
    NrReturn11 bridge;
    auto& finalOutput=pre?srControl.surfaces[3]:surfaces[3];
    auto& initialInputs=post?srControl.surfaces:surfaces;
    if(bridgeReturn&&(!evaluate||!bridge.open(adapter,device,finalOutput.texture.Get(),fence.Get()))) {
        std::puts("nr_bridge_preflight_refused");return false;
    }
    if(roundTrip&&!bridge.openInputs(device,initialInputs,nrSharedInputs?&motionExpand.packed:nullptr)) {
        std::puts("nr_bridge_input_preflight_refused");return false;
    }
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
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",width);
    NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",height);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_CreationNodeMask,1u);
    NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_VisibilityNodeMask,1u);
#ifdef FC4_NR_CAPABILITY_DEFS
    if(!publicTrial) NVSDK_NGX_Parameter_SetI(p,NVSDK_NGX_Parameter_DLSSNR_Hint_Render_Preset,
        NVSDK_NGX_DLSSNR_Hint_Render_Preset_B);
#endif
    if(publicTrial) std::puts("nr_d3d12_public_candidate_runtime_default_preset; isolated comparison only");
    // Scratch-size result is NOT an admission criterion: the observed
    // community direct CreateFeature route does not require that query.
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_create_module_changed_before_call");
    NVSDK_NGX_Handle* feature=nullptr;
    // Start a fresh bounded log budget for the discriminating Create call.
    if(publicTrial)ngxLogLines.store(0,std::memory_order_relaxed);
    const auto result=NVSDK_NGX_D3D12_CreateFeature(list.Get(),
        NVSDK_NGX_Feature_Reserved18,p,&feature);
    std::printf("nr_create result=0x%08x nonnull=%d\n",static_cast<unsigned>(result),feature?1:0);
    if(result==NVSDK_NGX_Result_FAIL_NotInitialized)
        std::puts("nr_d3d12_create_not_initialized");
    if(result!=NVSDK_NGX_Result_Success||!feature)
        creationAbort("nr_create_refused_or_partial; no command submission; inconclusive recipe");
    if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
       module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
        creationAbort("nr_create_module_changed_after_call");
    const auto submitAndRetire=[&](UINT64 target) {
        if(FAILED(list->Close())||FAILED(device->GetDeviceRemovedReason()))
            creationAbort("nr_command_close_or_device_failure");
        ID3D12CommandList* lists[]{list.Get()};
        queue->ExecuteCommandLists(1,lists);
        if(FAILED(queue->Signal(fence.Get(),target))||
           FAILED(fence->SetEventOnCompletion(target,event)))
            creationAbort("nr_retirement_signal_failed");
        if(WaitForSingleObject(event,30000)!=WAIT_OBJECT_0)
            creationAbort("nr_retirement_timeout_or_wait_failure");
        const auto completed=fence->GetCompletedValue();
        if(completed==(std::numeric_limits<UINT64>::max)()||completed<target||
           FAILED(device->GetDeviceRemovedReason()))
            creationAbort("nr_retirement_unproven");
    };
    UINT64 tick=1;
    submitAndRetire(tick);
    const auto resetList=[&]() {
        if(FAILED(allocator->Reset())||FAILED(list->Reset(allocator.Get(),nullptr)))
            creationAbort("nr_eval_recording_reset_failed");
    };
    const auto pinnedPair=[&]() {
        return module(L"nvngx_dlss.dll",sr)==ModuleState::pinned&&module(L"nvngx_dlssnr.dll",nr)==ModuleState::pinned;
    };
    if(chained) {
        resetList();
        makeSr12(list.Get(),srControl,p,feature,chain);
        if(!pinnedPair())creationAbort("chain12_modules_changed_after_sr_create");
        submitAndRetire(++tick);
    }
    bool evaluationPositive=evaluate;
    for(unsigned frame=0;evaluate&&frame<nrFrames;++frame) {
        // Creation has reached the GPU; reset command recording only after fence.
        if(post) {
            resetList();
            recordSr12(list.Get(),srControl,frame,chain,nullptr,combined,false);
            if(!pinnedPair())creationAbort("chain12_modules_changed_after_sr_eval");
            if(combined)bridge.produce(queue.Get(),initialInputs,frame,!ldrChain(chain),false);
            submitAndRetire(++tick);
            if(combined&&bridge.inputsReady12->GetCompletedValue()!=UINT64(frame)+1)
                creationAbort("nr_bridge_input_retirement_unproven");
            if(!readSr12(srControl,frame,chain,false)){evaluationPositive=false;break;}
            snapshot12(srControl.surfaces[3],snapshot,false);
        }
        resetList();
        if(nrSharedInputs) {
            for(unsigned i=0;i<2;++i) {
                if(surfaces[i].state!=D3D12_RESOURCE_STATE_COMMON)
                    creationAbort("nr_bridge_input_ownership_unproven");
                probeTransition(list.Get(),surfaces[i],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            }
            motionExpand.record(list.Get(),surfaces[2]);
        }
        for(unsigned i=nrSharedInputs?3u:0u;i<surfaces.size();++i) {
            if(i==0&&post)continue;
            if(!probeUpload(list.Get(),surfaces[i],static_cast<ProbeImage>(i),frame,chained&&!ldrChain(chain)))
                creationAbort("nr_eval_upload_failed");
        }
        if(post)probeTransition(list.Get(),srControl.surfaces[3],D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Color",post?srControl.surfaces[3].texture.Get():surfaces[0].texture.Get());
        NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Depth",surfaces[1].texture.Get());
        NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.MVec",surfaces[2].texture.Get());
        NVSDK_NGX_Parameter_SetD3d12Resource(p,"DLSSNR.Output",surfaces[3].texture.Get());
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.DepthInverted",0u);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Reset",1u);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleX",1.0f);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.MVecScaleY",1.0f);
        probeRegions(p,width,height);
        if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("nr_eval_module_changed_before_call");
        const auto er=NVSDK_NGX_D3D12_EvaluateFeature(list.Get(),feature,p,nullptr);
        std::printf("nr_eval frame=%u result=0x%08x\n",frame,static_cast<unsigned>(er));
        if(er!=NVSDK_NGX_Result_Success)
            creationAbort("nr_eval_refused; no command submission; inconclusive recipe");
        if(module(L"nvngx_dlss.dll",sr)!=ModuleState::pinned||
           module(L"nvngx_dlssnr.dll",nr)!=ModuleState::pinned)
            creationAbort("nr_eval_module_changed_after_call");
        // Community contract: inputs remain shader-readable, output UAV.
        // Transition orders UAV writes before readback; no CPU read before fence.
        for(unsigned i=0;i<surfaces.size();++i) {
            if(i==0&&post)continue;
            probeTransition(list.Get(),surfaces[i],D3D12_RESOURCE_STATE_COPY_SOURCE);
            probeCopy(list.Get(),surfaces[i],false);
        }
        if(post) {
            probeTransition(list.Get(),srControl.surfaces[3],D3D12_RESOURCE_STATE_COPY_SOURCE);
            probeCopy(list.Get(),srControl.surfaces[3],false);
        }
        // Release the simultaneous-access allocation in COMMON before D3D11 reads it.
        if(nrSharedOutput)probeTransition(list.Get(),surfaces[3],D3D12_RESOURCE_STATE_COMMON);
        if(nrSharedInputs) {
            for(unsigned i=0;i<2;++i)probeTransition(list.Get(),surfaces[i],D3D12_RESOURCE_STATE_COMMON);
            // Submit the D3D11 producer and queue wait only after successful
            // NR command recording. Do not submit a refused NR evaluation.
            bridge.produce(queue.Get(),initialInputs,frame,chained&&!ldrChain(chain),!chained,&motionExpand.packed);
        }
        submitAndRetire(++tick);
        if(nrSharedInputs&&bridge.inputsReady12->GetCompletedValue()!=UINT64(frame)+1)
            creationAbort("nr_bridge_input_retirement_unproven");
        if(nrSharedOutput)bridge.verify(finalOutput,tick,event);
        if(post)snapshot12(srControl.surfaces[3],snapshot,true);
        ProbeResult counts{};
        for(unsigned i=0;i<surfaces.size();++i) {
            if(i==0&&post)continue;
            if(!probeRead(surfaces[i],static_cast<ProbeImage>(i),frame,counts,roundTrip&&!chained,
                chained&&!ldrChain(chain),post&&i==3?&snapshot:nullptr,chained))
                creationAbort("nr_eval_readback_failed");
        }
        std::printf("nr_eval frame=%u pixels=%llu invalid=%llu poison=%llu rgb_different=%llu modified_inputs=%llu\n",
            frame,static_cast<unsigned long long>(UINT64(width)*height),
            static_cast<unsigned long long>(counts.invalid),static_cast<unsigned long long>(counts.poison),
            static_cast<unsigned long long>(counts.rgbDifferent),static_cast<unsigned long long>(counts.modified));
        // An identity output is inconclusive; byte differences are not proof
        // of visual quality or of a particular model executing.
        if(counts.invalid||counts.poison||counts.modified||!counts.rgbDifferent||
           (chained&&(counts.rgbNonzero!=UINT64(width)*height||counts.rgbVariation<=UINT64(width)*height/100))) {
            evaluationPositive=false; break;
        }
        if(pre) {
            snapshot12(surfaces[3],snapshot,false);
            resetList();
            recordSr12(list.Get(),srControl,frame,chain,&surfaces[3],false,combined);
            if(!pinnedPair())creationAbort("chain12_modules_changed_after_sr_eval");
            submitAndRetire(++tick);
            if(combined)bridge.verify(finalOutput,tick,event);
            snapshot12(surfaces[3],snapshot,true);
            if(!readSr12(srControl,frame,chain,true)){evaluationPositive=false;break;}
        }
    }
    if(chained) {
        if(NVSDK_NGX_D3D12_ReleaseFeature(srControl.feature)!=NVSDK_NGX_Result_Success)
            creationAbort("chain12_sr_release_failed");
        if(NVSDK_NGX_D3D12_DestroyParameters(srControl.params)!=NVSDK_NGX_Result_Success)
            creationAbort("chain12_sr_destroy_failed");
    }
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
    if(evaluate) {
        std::puts(evaluationPositive?"nr_eval_synthetic_nonidentity_output_observed; not game/model proof":
            "nr_eval_synthetic_output_inconclusive");
        return evaluationPositive;
    }
    std::puts("nr_create_and_retire_positive_only; no evaluation, no SR coexistence proof");
    return true;
}
#endif
int initializedCapabilities(bool d12,IDXGIAdapter* adapter,const std::string& project,
    const wchar_t* data,NVSDK_NGX_FeatureCommonInfo& common,
    const fs::path& sr,const fs::path& nr,bool scratch,bool create,bool evaluate,bool coexist,bool publicTrial,Chain11 chain,bool roundTrip) {
    ComPtr<ID3D11Device> d11;
    ComPtr<ID3D11DeviceContext> c11;
    HRESULT hr;
#ifdef FC4_NR_NATIVE11_ONLY
    if(d12||roundTrip)return 2;
    {
#else
    ComPtr<ID3D12Device> device12;
    if(d12) hr=D3D12CreateDevice(adapter,D3D_FEATURE_LEVEL_11_0,
        IID_PPV_ARGS(device12.GetAddressOf()));
    else {
#endif
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        hr=D3D11CreateDevice(adapter,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
            D3D11_SDK_VERSION,d11.GetAddressOf(),nullptr,c11.GetAddressOf());
    }
    std::printf("isolated_device result=0x%08lx\n",static_cast<unsigned long>(hr));
    if(FAILED(hr))return 7;
#ifdef FC4_NR_NATIVE11_ONLY
    const auto init=NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-NR-discovery",data,d11.Get(),&common);
#else
    const auto init=d12
        ? NVSDK_NGX_D3D12_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-NR-discovery",data,device12.Get(),&common)
        : NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-NR-discovery",data,d11.Get(),&common);
#endif
    std::printf("init result=0x%08x\n",static_cast<unsigned>(init));
    if(init!=NVSDK_NGX_Result_Success)return 8;
    NVSDK_NGX_Parameter* params=nullptr;
#ifdef FC4_NR_NATIVE11_ONLY
    const auto caps=NVSDK_NGX_D3D11_GetCapabilityParameters(&params);
#else
    const auto caps=d12?NVSDK_NGX_D3D12_GetCapabilityParameters(&params):
        NVSDK_NGX_D3D11_GetCapabilityParameters(&params);
#endif
    std::printf("capability_map result=0x%08x nonnull=%d\n",
        static_cast<unsigned>(caps),params?1:0);
    bool positive=false,control=false;
    if(caps==NVSDK_NGX_Result_Success&&params) {
        int srAvailable=0,srNeedsDriver=1;
        control=capInt(params,NVSDK_NGX_Parameter_SuperSampling_Available,
            "sr_available",srAvailable)&&srAvailable==1;
        if(publicTrial) {
            // Caller required positive generic Reserved18 discovery first.
            // This is only admission to an isolated experimental Create/Evaluate,
            // never an NR capability-positive result. No invented capability keys.
            control=control&&capInt(params,NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver,
                "sr_needs_updated_driver",srNeedsDriver)&&srNeedsDriver==0;
            positive=control;
        }
#ifdef FC4_NR_CAPABILITY_DEFS
        else {
            int needsDriver=0,nrAvailable=0,featureInit=0;
            const bool driverKnown=capInt(params,NVSDK_NGX_Parameter_DLSSNR_NeedsUpdatedDriver,
                "nr_needs_updated_driver",needsDriver);
            const bool availabilityKnown=capInt(params,NVSDK_NGX_Parameter_DLSSNR_Available,
                "nr_available",nrAvailable);
            capInt(params,NVSDK_NGX_Parameter_DLSSNR_FeatureInitResult,
                "nr_feature_init_result",featureInit);
            positive=driverKnown&&needsDriver==0&&availabilityKnown&&nrAvailable==1;
        }
#endif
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
#ifdef FC4_NR_NATIVE11_ONLY
        const auto r=NVSDK_NGX_D3D11_DestroyParameters(params);
#else
        const auto r=d12?NVSDK_NGX_D3D12_DestroyParameters(params):
            NVSDK_NGX_D3D11_DestroyParameters(params);
#endif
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
    if(create&&control&&positive&&srState==ModuleState::pinned&&nrState==ModuleState::pinned) {
#ifdef FC4_NR_NATIVE11_ONLY
        createPositive=createNr11(d11.Get(),c11.Get(),sr,nr,evaluate,coexist,publicTrial,chain);
#else
        createPositive=d12?createNr12(device12.Get(),sr,nr,evaluate,publicTrial,adapter,coexist,roundTrip,chain):
            createNr11(d11.Get(),c11.Get(),sr,nr,evaluate,coexist,publicTrial,chain);
#endif
    }
#ifdef FC4_NR_NATIVE11_ONLY
    const auto shutdown=NVSDK_NGX_D3D11_Shutdown1(d11.Get());
#else
    const auto shutdown=d12?NVSDK_NGX_D3D12_Shutdown1(device12.Get()):
        NVSDK_NGX_D3D11_Shutdown1(d11.Get());
#endif
    std::printf("shutdown result=0x%08x\n",static_cast<unsigned>(shutdown));
    if(shutdown!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    if(srState==ModuleState::unexpected||nrState==ModuleState::unexpected||unexpectedScratchModule)return 4;
    if(!control){std::puts("initialized_sr_control_failed");return 5;}
    if(!positive){std::puts("initialized_nr_capability_not_positive");return 10;}
    if(publicTrial) std::puts("public_nr_candidate_admission_only; see actual create/evaluate/readback results; no private capability claim");
    else std::puts(create?"initialized_nr_capability_positive; see separate creation result":"initialized_nr_capability_positive_only; no creation or evaluation");
    // Lack of residency is not proof of refusal, but is insufficient to
    // attribute this capability result to the reviewed runtime.
    if(nrState!=ModuleState::pinned)return 11;
    if(scratch&&!scratchPositive)return 12;
    if(create&&!createPositive)return evaluate?14:13;
#ifndef FC4_NR_NATIVE11_ONLY
    if(d12&&publicTrial&&createPositive) {
        if(FAILED(device12->GetDeviceRemovedReason())||
           module(L"nvngx_dlss.dll",sr)==ModuleState::unexpected||
           module(L"nvngx_dlssnr.dll",nr)==ModuleState::unexpected)return 4;
        if(chain!=Chain11::independent)
            std::printf(roundTrip?"nr_sr_hybrid_chain=%s synthetic=positive; no game or temporal proof\n":
                "nr_sr_d3d12_chain=%s synthetic=positive; no game or temporal proof\n",chainName(chain));
        else std::puts(roundTrip?"nr_d3d12_shared_roundtrip_positive_only; synthetic inputs and readback, no SR or game proof":
            coexist?"nr_d3d12_shared_return_positive_only; synthetic readback, no SR or game proof":
            "nr_d3d12_public_comparison_positive_only; no D3D11 interop or game proof");
    }
#endif
    return 0;
}
#endif
int run(int argc,wchar_t** argv) {
    const bool scratch=argc==7&&std::wstring_view(argv[6])==L"--generic-scratch";
    const std::wstring_view mode=argc==7?std::wstring_view(argv[6]):std::wstring_view{};
    Chain11 chain=Chain11::independent;
    if(mode==L"--chain-pre-hdr-d3d11")chain=Chain11::preHDR;
    else if(mode==L"--chain-post-hdr-d3d11")chain=Chain11::postHDR;
    else if(mode==L"--chain-pre-ldr-d3d11")chain=Chain11::preLDR;
    else if(mode==L"--chain-post-ldr-d3d11")chain=Chain11::postLDR;
    const bool nativeChain=chain!=Chain11::independent;
    if(mode==L"--chain-pre-hdr-d3d12")chain=Chain11::preHDR;
    else if(mode==L"--chain-post-hdr-d3d12")chain=Chain11::postHDR;
    else if(mode==L"--chain-pre-ldr-d3d12")chain=Chain11::preLDR;
    else if(mode==L"--chain-post-ldr-d3d12")chain=Chain11::postLDR;
    const bool hybridChain=mode==L"--hybrid-pre-hdr"||mode==L"--hybrid-post-hdr"||
        mode==L"--hybrid-pre-ldr"||mode==L"--hybrid-post-ldr";
    if(mode==L"--hybrid-pre-hdr")chain=Chain11::preHDR;
    else if(mode==L"--hybrid-post-hdr")chain=Chain11::postHDR;
    else if(mode==L"--hybrid-pre-ldr")chain=Chain11::preLDR;
    else if(mode==L"--hybrid-post-ldr")chain=Chain11::postLDR;
    const bool chain12=!nativeChain&&chain!=Chain11::independent;
    const bool publicNative=mode==L"--evaluate-nr-sr-public-d3d11"||nativeChain;
    const bool roundTrip=mode==L"--nr-shared-roundtrip-d3d12"||hybridChain;
    const bool bridgeReturn=mode==L"--nr-shared-return-d3d12"||roundTrip;
    const bool publicCompare=mode==L"--compare-nr-public-d3d12"||bridgeReturn||chain12;
    const bool publicTrial=publicNative||publicCompare;
#ifndef FC4_NR_PUBLIC_EXECUTION
    if(publicNative){std::puts("public_nr_execution_not_built; explicit experimental opt-in required");return 2;}
#endif
#ifndef FC4_NR_PUBLIC_D3D12_COMPARISON
    if(publicCompare){std::puts("public_nr_d3d12_comparison_not_built");return 2;}
#endif
    const bool nativeCoexist=publicNative||mode==L"--coexist-nr-sr-d3d11";
    const bool coexist=nativeCoexist||bridgeReturn;
    const bool nativeMode=nativeCoexist||mode==L"--create-nr-d3d11"||mode==L"--evaluate-nr-d3d11";
    const bool bridgeMode=publicCompare||mode==L"--create-nr-d3d12"||mode==L"--evaluate-nr-d3d12";
    const bool evaluate=publicCompare||coexist||mode==L"--evaluate-nr-d3d11"||mode==L"--evaluate-nr-d3d12";
    const bool create=nativeMode||bridgeMode;
    const bool publicPreflight=mode==L"--native-public-preflight";
    const bool initialized=create||scratch||mode==L"--initialized-capabilities";
    if((argc!=6&&!initialized&&!publicPreflight)||std::wstring_view(argv[1])!=L"--confirm-authorized-nr-use"){
        std::puts("Usage: fc4_private_nr_discovery --confirm-authorized-nr-use d3d11|d3d12 <own-project-guid> <trusted-private-runtime-dir> <private-data-dir> [--native-public-preflight|--initialized-capabilities|--generic-scratch|--create-nr-d3d11|--evaluate-nr-d3d11|--coexist-nr-sr-d3d11|--evaluate-nr-sr-public-d3d11|--chain-pre-hdr-d3d11|--chain-post-hdr-d3d11|--chain-pre-ldr-d3d11|--chain-post-ldr-d3d11|--create-nr-d3d12|--evaluate-nr-d3d12|--compare-nr-public-d3d12|--nr-shared-return-d3d12|--nr-shared-roundtrip-d3d12|--chain-pre-hdr-d3d12|--chain-post-hdr-d3d12|--chain-pre-ldr-d3d12|--chain-post-ldr-d3d12|--hybrid-pre-hdr|--hybrid-post-hdr|--hybrid-pre-ldr|--hybrid-post-ldr]");
        return 2;
    }
#ifndef FC4_NR_CAPABILITY_DEFS
    if(initialized&&!publicTrial){std::puts("initialized_capabilities_not_built; local NR definitions required");return 2;}
#endif
    const std::wstring_view api=argv[2];
    if(api!=L"d3d11"&&api!=L"d3d12")return 2;
    if(((nativeMode||publicPreflight)&&api!=L"d3d11")||(bridgeMode&&api!=L"d3d12"))return 2;
#ifdef FC4_NR_NATIVE11_ONLY
    if(api!=L"d3d11"){std::puts("native11_only_build; D3D12 disabled");return 2;}
    std::puts("native11_only_build; no explicit D3D12 host calls");
#endif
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
    if(publicTrial) {
        common.LoggingInfo.LoggingCallback=&ngxLog;
        common.LoggingInfo.MinimumLoggingLevel=NVSDK_NGX_LOGGING_LEVEL_VERBOSE;
        common.LoggingInfo.DisableOtherLoggingSinks=false;
    }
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
    std::puts("discovery_phase_only; not NR availability or execution evidence");
    if(!control){std::puts("sr_control_failed_result_inconclusive");return 5;}
    if(publicPreflight)
        return publicNativePreflight(a.Get(),project,app.c_str(),common,sr,nr,nrSupport);
    if(!nrSupport){std::puts("reserved18_not_admitted_by_discovery");return 6;}
    std::puts("reserved18_discovery_positive_only");
#if defined(FC4_NR_CAPABILITY_DEFS) || defined(FC4_NR_PUBLIC_EXECUTION) || defined(FC4_NR_PUBLIC_D3D12_COMPARISON)
    if(initialized)return initializedCapabilities(d12,a.Get(),project,app.c_str(),common,sr,nr,scratch,create,evaluate,coexist,publicTrial,chain,roundTrip);
#endif
    return 0;
}
}
int wmain(int argc,wchar_t** argv) {
    // Preserve the last stage/HRESULT even if an isolated NGX call terminates the process.
    std::setvbuf(stdout,nullptr,_IONBF,0);
    std::setvbuf(stderr,nullptr,_IONBF,0);
    try{return run(argc,argv);}
    catch(const std::exception&){std::puts("private_discovery_environment_refused");return 2;}
}
