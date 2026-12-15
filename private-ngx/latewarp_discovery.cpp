// Standalone D3D11-only Latewarp discovery. No game hooks, direct snippet
// load or private NR definitions. Optional public-SDK execution is isolated,
// explicitly requested, and uses a community D3D12 recipe as a D3D11 candidate.
// Existing FC4 NR diagnostic file guards reused; new signature verification.
// Runtime reference hash from chasmlol/reflex2-warp-lab c29f1c27, not
// proof of compatibility or permission to use NVIDIA's runtime.
#include <windows.h>
#include <d3d11.h>
#include <dxgi1_2.h>
#include <bcrypt.h>
#include <wintrust.h>
#include <softpub.h>
#include <wincrypt.h>
#include <wrl/client.h>
#include <nvsdk_ngx.h>
#include <nvsdk_ngx_params.h>
#ifdef FC4_LATEWARP_PUBLIC_EXECUTION
#include <DirectXMath.h>
#include "latewarp_d3d11_feature.hpp"
#include "synthetic_sr_d3d11.hpp"
#include "../direct-dlaa/latewarp_hud_composite.hpp"
#include <vector>
#include <cstdint>
#include <cmath>
#endif
#include <array>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
namespace {
constexpr char warpHash[]="4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2";
constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
static_assert(NVSDK_NGX_Feature_Reserved15==15,"Pinned SDK feature changed");
struct PinnedFile {
    HANDLE h{INVALID_HANDLE_VALUE};
    PinnedFile()=default;
    PinnedFile(const PinnedFile&)=delete;
    PinnedFile& operator=(const PinnedFile&)=delete;
    ~PinnedFile(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    bool open(const fs::path& path,LONGLONG expectedLength,const char* digest) {
        if(h!=INVALID_HANDLE_VALUE)return false;
        h=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                      FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(h==INVALID_HANDLE_VALUE)return false;
        BY_HANDLE_FILE_INFORMATION info{};
        LARGE_INTEGER size{};
        if(!GetFileInformationByHandle(h,&info) ||
           (info.dwFileAttributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)) ||
           !GetFileSizeEx(h,&size)||size.QuadPart<=0||size.QuadPart>256ll*1024*1024||
           (expectedLength>0&&size.QuadPart!=expectedLength))return false;
        const LONGLONG length=size.QuadPart;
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

// Validate Windows Authenticode trust on the same pinned file handle,
// including the signer subject name. Cache-only chain checks deliberately
// fail closed if required revocation evidence is unavailable.
bool signedNvidia(const fs::path& path,const PinnedFile& pinned,const char* label) {
    WINTRUST_FILE_INFO file{};
    file.cbStruct=sizeof(file); file.pcwszFilePath=path.c_str(); file.hFile=pinned.h;
    WINTRUST_DATA trust{};
    trust.cbStruct=sizeof(trust); trust.dwUIChoice=WTD_UI_NONE;
    trust.fdwRevocationChecks=WTD_REVOKE_WHOLECHAIN;
    trust.dwUnionChoice=WTD_CHOICE_FILE; trust.pFile=&file;
    trust.dwStateAction=WTD_STATEACTION_VERIFY;
    trust.dwProvFlags=WTD_CACHE_ONLY_URL_RETRIEVAL|WTD_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT;
    GUID policy=WINTRUST_ACTION_GENERIC_VERIFY_V2;
    const LONG result=WinVerifyTrust(nullptr,&policy,&trust);
    bool signerOk=false;
    if(result==ERROR_SUCCESS&&trust.hWVTStateData) {
        auto* provider=WTHelperProvDataFromStateData(trust.hWVTStateData);
        auto* signer=provider?WTHelperGetProvSignerFromChain(provider,0,FALSE,0):nullptr;
        auto* certificate=signer?WTHelperGetProvCertFromChain(signer,0):nullptr;
        if(certificate&&certificate->pCert) {
            wchar_t name[256]{};
            const DWORD n=CertGetNameStringW(certificate->pCert,CERT_NAME_ATTR_TYPE,0,
                const_cast<char*>(szOID_COMMON_NAME),name,static_cast<DWORD>((sizeof(name)/sizeof(name[0]))));
            signerOk=n>1&&n<=(sizeof(name)/sizeof(name[0]))&&_wcsicmp(name,L"NVIDIA Corporation")==0;
        }
    }
    trust.dwStateAction=WTD_STATEACTION_CLOSE;
    const LONG closed=WinVerifyTrust(nullptr,&policy,&trust);
    std::printf("%s authenticode=0x%08lx nvidia_signer=%d close=0x%08lx\n",label,
        static_cast<unsigned long>(result),signerOk?1:0,static_cast<unsigned long>(closed));
    return result==ERROR_SUCCESS&&signerOk&&closed==ERROR_SUCCESS;
}
bool query11(IDXGIAdapter* adapter,NVSDK_NGX_FeatureDiscoveryInfo& info,
    NVSDK_NGX_Feature feature,const char* label) {
    info.FeatureID=feature;
    NVSDK_NGX_FeatureRequirement req{};
    req.FeatureSupported=NVSDK_NGX_FeatureSupportResult_NotImplemented;
    const auto result=NVSDK_NGX_D3D11_GetFeatureRequirements(adapter,&info,&req);
    std::printf("%s feature=%u result=0x%08x",label,static_cast<unsigned>(feature),
        static_cast<unsigned>(result));
    if(result!=NVSDK_NGX_Result_Success){std::puts(" support_mask=unavailable");return false;}
    std::printf(" support_mask=0x%08x minimum_hw=%u\n",static_cast<unsigned>(req.FeatureSupported),req.MinHWArchitecture);
    return req.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported;
}
bool modules(const fs::path& sr,const fs::path& warp,bool& exact) {
    const auto s=module(L"nvngx_dlss.dll",sr),w=module(L"nvngx_latewarp.dll",warp);
    std::printf("modules sr=%s latewarp=%s d3d12_resident=%d\n",
        moduleName(s),moduleName(w),GetModuleHandleW(L"d3d12.dll")?1:0);
    exact=s==ModuleState::pinned&&w==ModuleState::pinned;
    return s!=ModuleState::unexpected&&w!=ModuleState::unexpected;
}
#ifdef FC4_LATEWARP_PUBLIC_EXECUTION
// An original, standalone candidate using the public general NGX API and
// documented community D3D12 parameter names (chasmlol/reflex2-warp-lab,
// c29f1c27d216b9abbae4af7fc57222e38c81eeb3). Native D3D11 is unverified.
// No borrowed app ID, private SDK ABI guessing, game resources or direct DLL calls.
constexpr UINT testW=1280,testH=720;
[[noreturn]] void warpAbort(const char* why) {
    std::puts(why); std::fflush(stdout); ExitProcess(13);
}
void warpRetire(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Query* q) {
    c->End(q); c->Flush();
    const ULONGLONG start=GetTickCount64();
    for(;;) {
        BOOL done=FALSE;
        const HRESULT hr=c->GetData(q,&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK&&done&&SUCCEEDED(d->GetDeviceRemovedReason()))return;
        if(FAILED(hr)||FAILED(d->GetDeviceRemovedReason())||GetTickCount64()-start>=30000)
            warpAbort("latewarp_retire_failed_or_timeout");
        Sleep(1);
    }
}
struct WarpSurface {
    ComPtr<ID3D11Texture2D> tex,read;
};
bool warpSurface(ID3D11Device* d,DXGI_FORMAT format,bool output,WarpSurface& s,UINT w=testW,UINT h=testH) {
    UINT flags=0;
    if(FAILED(d->CheckFormatSupport(format,&flags))||!(flags&D3D11_FORMAT_SUPPORT_TEXTURE2D)||
        !(flags&D3D11_FORMAT_SUPPORT_SHADER_LOAD)||
        (output&&!(flags&D3D11_FORMAT_SUPPORT_TYPED_UNORDERED_ACCESS_VIEW)))return false;
    D3D11_TEXTURE2D_DESC td{};
    td.Width=w; td.Height=h; td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=format; td.Usage=D3D11_USAGE_DEFAULT;
    td.BindFlags=D3D11_BIND_SHADER_RESOURCE|(output?D3D11_BIND_UNORDERED_ACCESS:0u);
    if(FAILED(d->CreateTexture2D(&td,nullptr,s.tex.GetAddressOf())))return false;
    td.BindFlags=0; td.Usage=D3D11_USAGE_STAGING; td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    return SUCCEEDED(d->CreateTexture2D(&td,nullptr,s.read.GetAddressOf()));
}
bool warpRead(ID3D11DeviceContext* c,WarpSurface& s,std::vector<uint32_t>& pixels) {
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(s.read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return false;
    if(!m.pData||m.RowPitch<testW*4u){c->Unmap(s.read.Get(),0);return false;}
    const auto* data=static_cast<const unsigned char*>(m.pData);
    for(UINT y=0;y<testH;++y)std::memcpy(pixels.data()+size_t(y)*testW,data+size_t(y)*m.RowPitch,testW*4u);
    c->Unmap(s.read.Get(),0);
    return true;
}
bool rgbNear(uint32_t a,uint32_t b) {
    for(unsigned shift=0;shift<24;shift+=8) {
        const int delta=int((a>>shift)&255u)-int((b>>shift)&255u);
        if(delta<-3||delta>3)return false;
    }
    return true;
}
// Independent analytical reference for pure rotation at fixed camera position.
// Invert target view rotation, project ray into rendered identity camera.
// Score only stable four-neighbor regions where identity is wrong.
struct RotationScore {size_t eligible{},matched{};};
RotationScore rotationScore(const std::vector<uint32_t>& scene,const std::vector<uint32_t>& output,
                            const DirectX::XMFLOAT4X4& view,const DirectX::XMFLOAT4X4& projection) {
    using namespace DirectX;
    RotationScore score{};
    const auto inv=XMMatrixTranspose(XMLoadFloat4x4(&view));
    for(UINT y=8;y+8<testH;++y)for(UINT x=8;x+8<testW;++x){
        const float nx=2.f*(float(x)+.5f)/float(testW)-1.f,ny=1.f-2.f*(float(y)+.5f)/float(testH);
        const auto ray=XMVector3TransformNormal(XMVectorSet(nx/projection._11,ny/projection._22,-1.f,0.f),inv);
        const float z=-XMVectorGetZ(ray);if(!(z>0.f))continue;
        const float sx=(XMVectorGetX(ray)*projection._11/z+1.f)*.5f*testW-.5f;
        const float sy=(1.f-XMVectorGetY(ray)*projection._22/z)*.5f*testH-.5f;
        if(!std::isfinite(sx)||!std::isfinite(sy)||sx<2||sy<2||sx>testW-3||sy>testH-3)continue;
        const auto ix=static_cast<UINT>(sx),iy=static_cast<UINT>(sy);
        const auto k=size_t(iy)*testW+ix;
        const auto expected=scene[k];
        if(!rgbNear(expected,scene[k+1])||!rgbNear(expected,scene[k+testW])||!rgbNear(expected,scene[k+testW+1]))continue;
        const auto current=size_t(y)*testW+x;
        if(rgbNear(expected,scene[current]))continue;
        ++score.eligible;if(rgbNear(output[current],expected))++score.matched;
    }
    return score;
}
// Same validated NR-bench SR recipe, independent textures and parameter
// map. SR remains alive over all warp evaluations; no second NGX Init.
// This proves coexistence only, not SR output feeding the warp feature.
struct WarpSrControl {
    std::array<WarpSurface,4> s{};
    NVSDK_NGX_Parameter* params{};NVSDK_NGX_Handle* feature{};
    static constexpr UINT ow=1920,oh=1080;
    void create(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Query* q){
        NVSDK_NGX_Parameter* cap=nullptr;
        if(NVSDK_NGX_D3D11_GetCapabilityParameters(&cap)!=NVSDK_NGX_Result_Success||!cap)warpAbort("warp_sr_capability_refused_or_partial");
        UINT w=0,h=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
        const auto optimal=NGX_DLSS_GET_OPTIMAL_SETTINGS(cap,ow,oh,NVSDK_NGX_PerfQuality_Value_MaxQuality,&w,&h,&maxw,&maxh,&minw,&minh,&sharp);
        if(NVSDK_NGX_D3D11_DestroyParameters(cap)!=NVSDK_NGX_Result_Success)warpAbort("warp_sr_destroy_failed");
        if(optimal!=NVSDK_NGX_Result_Success||w!=testW||h!=testH||minw>w||minh>h||maxw<w||maxh<h)warpAbort("warp_sr_geometry_refused");
        const DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(unsigned i=0;i<4;++i)if(!warpSurface(d,formats[i],i==3,s[i],i==3?ow:w,i==3?oh:h))warpAbort("warp_sr_surface_refused");
        if(NVSDK_NGX_D3D11_AllocateParameters(&params)!=NVSDK_NGX_Result_Success||!params)warpAbort("warp_sr_map_refused_or_partial");
        const auto made=fc4probe::createSr11(c,params,&feature,w,h,ow,oh,true);
        std::printf("warp_sr_create result=0x%08x nonnull=%d\n",unsigned(made),feature?1:0);
        if(made!=NVSDK_NGX_Result_Success||!feature)warpAbort("warp_sr_create_refused_or_partial");
        warpRetire(d,c,q);
    }
    bool evaluate(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Query* q,unsigned index){
        c->ClearState();
        const size_t n=size_t(testW)*testH;
        std::vector<uint16_t> color(n*4),poison(size_t(ow)*oh*4,0x7e01);
        std::vector<float> depth(n,.5f);std::vector<uint32_t> motion(n,0);
        for(UINT y=0;y<testH;++y)for(UINT x=0;x<testW;++x){
            const size_t i=(size_t(y)*testW+x)*4;
            color[i]=((x/32+y/32)&1)?0x3800:0x3400;color[i+1]=0x3400;color[i+2]=0x3000;color[i+3]=0x3c00;
        }
        c->UpdateSubresource(s[0].tex.Get(),0,nullptr,color.data(),testW*8,0);
        c->UpdateSubresource(s[1].tex.Get(),0,nullptr,depth.data(),testW*4,0);
        c->UpdateSubresource(s[2].tex.Get(),0,nullptr,motion.data(),testW*4,0);
        c->UpdateSubresource(s[3].tex.Get(),0,nullptr,poison.data(),ow*8,0);
        const auto er=fc4probe::evalSr11(c,params,feature,s[0].tex.Get(),s[1].tex.Get(),s[2].tex.Get(),s[3].tex.Get(),testW,testH,true);
        std::printf("warp_sr_eval phase=%u result=0x%08x\n",index,unsigned(er));
        if(er!=NVSDK_NGX_Result_Success)warpAbort("warp_sr_evaluation_refused");
        c->ClearState();c->CopyResource(s[3].read.Get(),s[3].tex.Get());warpRetire(d,c,q);
        D3D11_MAPPED_SUBRESOURCE mp{};
        if(FAILED(c->Map(s[3].read.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mp)))warpAbort("warp_sr_readback_failed");
        size_t bad=0,lit=0,variation=0;
        if(!mp.pData||mp.RowPitch<ow*8){c->Unmap(s[3].read.Get(),0);return false;}
        const auto* bytes=static_cast<const unsigned char*>(mp.pData);
        for(UINT y=0;y<oh;++y)for(UINT x=0;x<ow;++x){
            uint16_t rgb[3]{};std::memcpy(rgb,bytes+size_t(y)*mp.RowPitch+x*8,6);
            bool invalid=false,nonzero=false;for(auto v:rgb){invalid|=(v&0x7c00)==0x7c00;nonzero|=(v&0x7fff)!=0;}
            bad+=invalid;lit+=nonzero;variation+=std::memcmp(rgb,bytes,6)!=0;
        }
        c->Unmap(s[3].read.Get(),0);
        std::printf("warp_sr_pixels phase=%u bad=%zu nonzero=%zu variation=%zu\n",index,bad,lit,variation);
        return !bad&&lit==size_t(ow)*oh&&variation>size_t(ow)*oh/100;
    }
    void release(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Query* q){
        c->ClearState();warpRetire(d,c,q);
        if(NVSDK_NGX_D3D11_ReleaseFeature(feature)!=NVSDK_NGX_Result_Success)warpAbort("warp_sr_release_failed");
        feature=nullptr;
        if(NVSDK_NGX_D3D11_DestroyParameters(params)!=NVSDK_NGX_Result_Success)warpAbort("warp_sr_destroy_failed");
        params=nullptr;warpRetire(d,c,q);
    }
};
// Two frontoparallel planes at physical distances 2 and 8, split by Y.
// Pure X translation: source pixel displacement depends on actual depth.
// Score stable regions and exclude boundary pixels and identity matches.
RotationScore translationScore(const std::vector<uint32_t>& scene,const std::vector<uint32_t>& output,
    float tx,const DirectX::XMFLOAT4X4& p,bool farPlane){
    RotationScore result{};
    const float z=farPlane?8.f:2.f,shift=tx*p._11*float(testW)/(2.f*z);
    const UINT y0=farPlane?testH/2+8:8,y1=farPlane?testH-8:testH/2-8;
    for(UINT y=y0;y<y1;++y)for(UINT x=8;x+8<testW;++x){
        const float sx=float(x)-shift;if(sx<2||sx>testW-3)continue;
        const auto ix=static_cast<UINT>(sx);
        const size_t k=size_t(y)*testW+ix,i=size_t(y)*testW+x;
        const auto expected=scene[k];
        if(!rgbNear(expected,scene[k+1])||!rgbNear(expected,scene[k+testW])||!rgbNear(expected,scene[k+testW+1])||rgbNear(expected,scene[i]))continue;
        ++result.eligible;if(rgbNear(expected,output[i]))++result.matched;
    }
    return result;
}
// Run on the exact authored scene before feature allocation. Reject an
// uninformative periodic pattern or an ineffective analytical oracle.
// This CPU preflight is not an NGX result or another RTX campaign.
bool translationPreflight(const std::vector<uint32_t>& scene,float tx,const DirectX::XMFLOAT4X4& p){
    std::vector<uint32_t> candidate(scene.size());
    for(unsigned mode=0;mode<4;++mode){
        for(UINT y=0;y<testH;++y){
            float z=y<testH/2?2.f:8.f;if(mode==3)z=10.f-z;
            const float shift=mode==1?0.f:tx*p._11*float(testW)/(2.f*z)*(mode==2?-1.f:1.f);
            for(UINT x=0;x<testW;++x){
                const float sx=float(x)-shift;
                const auto ix=sx<0.f?0u:sx>=float(testW)?testW-1:static_cast<UINT>(sx);
                candidate[size_t(y)*testW+x]=scene[size_t(y)*testW+ix];
            }
        }
        const auto nearScore=translationScore(scene,candidate,tx,p,false),farScore=translationScore(scene,candidate,tx,p,true);
        const auto accept=[&](RotationScore score){return score.eligible>scene.size()/100&&score.matched*100>=score.eligible*80;};
        const bool n=accept(nearScore),f=accept(farScore);
        std::printf("latewarp_translation_cpu_control mode=%u near_eligible=%zu near_matched=%zu far_eligible=%zu far_matched=%zu\n",
            mode,nearScore.eligible,nearScore.matched,farScore.eligible,farScore.matched);
        if(mode==0?(!n||!f):(n||f))return false;
    }
    return true;
}
uint32_t blendReference(uint32_t scene,uint32_t ui){
    const unsigned a=ui>>24;uint32_t out=0xff000000u;
    for(unsigned shift=0;shift<24;shift+=8)out|=(((((ui>>shift)&255u)*a+((scene>>shift)&255u)*(255-a)+127)/255)<<shift);
    return out;
}
// Qualify the existing T41 compositor on an actual NGX output, never on
// the previously failed nontransparent NGX UI path. The real UI is not
// passed to NGX; only the proven transparent input recipe is used.
bool externalHudCheck(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Query* q,WarpSurface& warped,
    const std::vector<uint32_t>& sceneOutput){
    const size_t count=size_t(testW)*testH;
    WarpSurface ui{},composite{};
    if(!warpSurface(d,DXGI_FORMAT_R8G8B8A8_UNORM,false,ui)||
       !warpSurface(d,DXGI_FORMAT_R8G8B8A8_UNORM,true,composite))return false;
    std::vector<uint32_t> fixed(count,0),actual(count),check(count);
    for(UINT y=40;y<120;++y)for(UINT x=40;x<160;++x)
        fixed[size_t(y)*testW+x]=x<100?0xff19e95bu:0x8019e95bu;
    c->ClearState();
    c->UpdateSubresource(ui.tex.Get(),0,nullptr,fixed.data(),testW*4u,0);
    fc4direct::LatewarpHudComposite pass;
    ComPtr<ID3D11Texture2D> composed;
    if(!pass.submit(c,warped.tex.Get(),ui.tex.Get(),false,composed))return false;
    // The compositor returns a different private texture; preserve both inputs.
    if(!composed||composed.Get()==warped.tex.Get()||composed.Get()==ui.tex.Get())warpAbort("latewarp_hud_ownership_unconfirmed");
    c->CopyResource(composite.read.Get(),composed.Get());
    c->CopyResource(ui.read.Get(),ui.tex.Get());
    c->CopyResource(warped.read.Get(),warped.tex.Get());
    warpRetire(d,c,q);
    if(!warpRead(c,composite,actual)||!warpRead(c,ui,check))warpAbort("latewarp_hud_read_failed");
    const bool uiPreserved=check==fixed;
    if(!warpRead(c,warped,check))warpAbort("latewarp_hud_scene_read_failed");
    if(!uiPreserved||check!=sceneOutput)warpAbort("latewarp_hud_input_ownership_unconfirmed");
    size_t opaque=0,partial=0,clear=0,opaqueOk=0,partialOk=0,clearOk=0,alphaOk=0;
    for(size_t i=0;i<count;++i){
        const auto a=fixed[i]>>24;
        const bool matched=rgbNear(actual[i],blendReference(sceneOutput[i],fixed[i]));
        alphaOk+=(actual[i]>>24)==255u;
        if(a==255){++opaque;opaqueOk+=matched;}
        else if(a){++partial;partialOk+=matched;}
        else{++clear;clearOk+=matched;}
    }
    std::printf("latewarp_external_hud opaque=%zu matched=%zu partial=%zu matched=%zu clear=%zu matched=%zu alpha_ok=%zu inputs_preserved=1\n",
        opaque,opaqueOk,partial,partialOk,clear,clearOk,alphaOk);
    // All output pixels must match within the existing RGB tolerance.
    return opaque&&partial&&clear&&opaque==opaqueOk&&partial==partialOk&&clear==clearOk&&alphaOk==count;
}
bool warpExecute(ID3D11Device* d,ID3D11DeviceContext* c,const fs::path& sr,const fs::path& warp,bool reverseZ,bool grouped=false,bool externalHud=false) {
    // Same geometry, no HUD, static depth, a high-contrast deterministic scene.
    // Only the target camera changes between the two evaluations.
    std::array<WarpSurface,5> s{}; // scene, transparent UI, depth, motion, output
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM,
        DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R8G8B8A8_UNORM};
    for(unsigned i=0;i<s.size();++i)if(!warpSurface(d,formats[i],i==4,s[i]))return false;
    D3D11_QUERY_DESC qd{}; qd.Query=D3D11_QUERY_EVENT;
    ComPtr<ID3D11Query> q;
    if(FAILED(d->CreateQuery(&qd,q.GetAddressOf())))return false;
    const size_t count=size_t(testW)*testH;
    constexpr uint32_t poison=0x13579bdfu;
    std::vector<uint32_t> scene(count),zero(count,0u),marker(count,poison),baseline(count),output(count),check(count);
    std::vector<float> depth(count,reverseZ?0.05f:0.95f);
    std::printf("latewarp_projection_candidate=%s depth_inverted=%d\n",reverseZ?"dunia_rh_reverse_z":"legacy_lh_forward_z",reverseZ?1:0);
    for(UINT y=0;y<testH;++y)for(UINT x=0;x<testW;++x) {
        const UINT stripe=((x/23u)+(y/31u))&1u;
        scene[size_t(y)*testW+x]=0xff000000u|(stripe?0x002030d0u:0x00d0a030u)|((x/16u)&15u);
    }
    c->UpdateSubresource(s[0].tex.Get(),0,nullptr,scene.data(),testW*4u,0);
    c->UpdateSubresource(s[1].tex.Get(),0,nullptr,zero.data(),testW*4u,0);
    c->UpdateSubresource(s[2].tex.Get(),0,nullptr,depth.data(),testW*4u,0);
    c->UpdateSubresource(s[3].tex.Get(),0,nullptr,zero.data(),testW*4u,0);
    using namespace DirectX;
    XMFLOAT4X4 rendered{},projection{},target{};
    XMStoreFloat4x4(&rendered,XMMatrixIdentity());
    const auto fov=XMConvertToRadians(65.f),aspect=float(testW)/float(testH);
    XMStoreFloat4x4(&projection,reverseZ?XMMatrixPerspectiveFovRH(fov,aspect,100.f,0.1f):
        XMMatrixPerspectiveFovLH(fov,aspect,0.1f,100.f));
    constexpr float tx=.12f;
    std::vector<uint32_t> ui(count,0),motion(count,0),translation(count);
    if((grouped||externalHud)&&!translationPreflight(scene,tx,projection)){std::puts("latewarp_translation_cpu_control_refused");return false;}
    auto pinned=[&](){bool exact=false;return modules(sr,warp,exact)&&exact;};
    if(!pinned())return false;
    fc4warp::D3D11Feature feature;
    WarpSrControl srControl;
    if(grouped){
        srControl.create(d,c,q.Get());if(!pinned())warpAbort("warp_sr_modules_changed");
        const bool before=srControl.evaluate(d,c,q.Get(),0);
        if(!pinned())warpAbort("warp_sr_modules_changed");
        std::printf("latewarp_grouped_sr phase=0 passed=%d\n",before?1:0);
        if(!before)warpAbort("warp_sr_baseline_inconclusive");
    }
    if(!feature.bindInitialized(c,srControl.params,srControl.feature))warpAbort("latewarp_session_owner_refused");
    NVSDK_NGX_Result alloc{},created{};
    const bool allocated=feature.allocate(c,pinned(),alloc);
    std::printf("latewarp_public_alloc result=0x%08x nonnull=%d\n",unsigned(alloc),feature.hasMap()?1:0);
    if(!allocated)warpAbort("latewarp_map_refused_or_partial");
    const bool made=feature.create(c,testW,testH,pinned(),created);
    std::printf("latewarp_public_create result=0x%08x nonnull=%d\n",unsigned(created),feature.hasFeature()?1:0);
    if(!made||!pinned())warpAbort("latewarp_create_inconclusive");
    warpRetire(d,c,q.Get());
    bool good=true;
    if(grouped||externalHud){
        for(UINT y=0;y<testH;++y)for(UINT x=0;x<testW;++x){
            const float z=y<testH/2?2.f:8.f;
            depth[size_t(y)*testW+x]=-projection._33+projection._43/z;
        }
        c->UpdateSubresource(s[2].tex.Get(),0,nullptr,depth.data(),testW*4u,0);
    }
    for(unsigned frame=externalHud?2u:0u;frame<(externalHud?3u:grouped?5u:2u);++frame) {
        c->ClearState();
        c->UpdateSubresource(s[4].tex.Get(),0,nullptr,marker.data(),testW*4u,0);
        XMStoreFloat4x4(&target,(externalHud||(grouped&&frame>=2))?XMMatrixTranslation(tx,0.f,0.f):
            XMMatrixRotationY(frame?XMConvertToRadians(3.f):0.f));
        if(grouped){
            for(UINT y=0;y<testH;++y)for(UINT x=0;x<testW;++x){
                const auto i=size_t(y)*testW+x;
                // Fixed opaque and partially transparent screen-space patch.
                ui[i]=frame==3&&x>=40&&x<160&&y>=40&&y<120?(x<100?0xff19e95bu:0x8019e95bu):0u;
                // Exact signed, nonzero FP16 normalized U motion (+1/64 or
                // -1/64). Separate from the HUD case. No convention claim.
                motion[i]=frame==4&&x>=testW/3&&x<2*testW/3?(y<testH/2?0x2400u:0xa400u):0u;
            }
            c->UpdateSubresource(s[1].tex.Get(),0,nullptr,ui.data(),testW*4u,0);
            c->UpdateSubresource(s[3].tex.Get(),0,nullptr,motion.data(),testW*4u,0);
        }
        fc4warp::D3D11Feature::Input input{s[0].tex.Get(),s[1].tex.Get(),s[2].tex.Get(),s[3].tex.Get(),s[4].tex.Get(),
            &target,&projection,&rendered,&projection,testW,testH,frame+1u};
        if(reverseZ)input.depthConvention=fc4warp::DepthConvention::reverseZ;
        if(!pinned())warpAbort("latewarp_module_changed_before_eval");
        NVSDK_NGX_Result er{};
        const bool evaluated=feature.evaluate(c,input,true,er);
        std::printf("latewarp_public_eval frame=%u result=0x%08x\n",frame,unsigned(er));
        if(!evaluated||!pinned())warpAbort("latewarp_eval_inconclusive");
        c->ClearState();
        for(auto& surface:s)c->CopyResource(surface.read.Get(),surface.tex.Get());
        warpRetire(d,c,q.Get());
        if(!warpRead(c,s[4],output))warpAbort("latewarp_output_read_failed");
        size_t unchanged=0,unwritten=0,changed=0;
        for(size_t i=0;i<count;++i) {
            unchanged+=rgbNear(output[i],scene[i]); unwritten+=output[i]==poison;
            if(frame)changed+=!rgbNear(output[i],baseline[i]);
        }
        bool inputsOk=true;
        for(unsigned i=0;i<4;++i) {
            if(!warpRead(c,s[i],check))warpAbort("latewarp_input_read_failed");
            const void* expected=i==0?static_cast<const void*>(scene.data()):i==2?static_cast<const void*>(depth.data()):grouped?static_cast<const void*>(i==1?ui.data():motion.data()):static_cast<const void*>(zero.data());
            inputsOk=inputsOk&&std::memcmp(check.data(),expected,count*4u)==0;
        }
        std::printf("latewarp_public_pixels frame=%u total=%zu same_scene=%zu changed_camera=%zu poison=%zu inputs_preserved=%d\n",
            frame,count,unchanged,changed,unwritten,inputsOk?1:0);
        // A changed read-only input is an ownership/contract violation,
        // not a merely inconclusive geometric result. Stop immediately.
        if((grouped||externalHud)&&!inputsOk)warpAbort("latewarp_input_ownership_unconfirmed");
        bool frameGood=inputsOk&&!unwritten&&(externalHud?unchanged<count*99/100:frame?changed>count/100:unchanged>count*95/100);
        if(reverseZ&&frame==1){
            const auto score=rotationScore(scene,output,target,projection);
            std::printf("latewarp_dunia_rotation_reference eligible=%zu matched=%zu\n",score.eligible,score.matched);
            frameGood=frameGood&&score.eligible>count/100&&score.matched*100>=score.eligible*80;
        }
        if((grouped||externalHud)&&frame==2){
            const auto nearScore=translationScore(scene,output,tx,projection,false),farScore=translationScore(scene,output,tx,projection,true);
            std::printf("latewarp_dunia_depth_translation near_eligible=%zu near_matched=%zu far_eligible=%zu far_matched=%zu\n",
                nearScore.eligible,nearScore.matched,farScore.eligible,farScore.matched);
            frameGood=frameGood&&nearScore.eligible>count/100&&farScore.eligible>count/100&&nearScore.matched*100>=nearScore.eligible*80&&farScore.matched*100>=farScore.eligible*80;
            translation=output;
            if(externalHud){
                const bool composed=frameGood&&externalHudCheck(d,c,q.Get(),s[4],output);
                std::printf("latewarp_external_hud_case passed=%d\n",composed?1:0);
                frameGood=frameGood&&composed;
            }
        }
        if(grouped&&frame==3){
            size_t opaque=0,opaqueOk=0,partial=0,partialOk=0,clear=0,clearOk=0;
            for(size_t i=0;i<count;++i){
                const unsigned a=ui[i]>>24;
                if(a==255){++opaque;opaqueOk+=rgbNear(output[i],ui[i]);}
                else if(a){++partial;partialOk+=rgbNear(output[i],blendReference(translation[i],ui[i]));}
                else{++clear;clearOk+=rgbNear(output[i],translation[i]);}
            }
            std::printf("latewarp_dunia_hud opaque=%zu matched=%zu partial=%zu matched=%zu clear=%zu matched=%zu\n",opaque,opaqueOk,partial,partialOk,clear,clearOk);
            // Deliberately requires actual composed output. If the SDK
            // returns scene-only, this case is inconclusive; do not
            // automatically double-compose or change the ABI.
            frameGood=frameGood&&opaque&&partial&&clear&&opaqueOk*100>=opaque*95&&partialOk*100>=partial*90&&clearOk*100>=clear*95;
        }
        if(grouped&&frame==4){
            size_t active=0,changedActive=0,changedInactive=0;
            for(size_t i=0;i<count;++i)if(motion[i]){++active;changedActive+=!rgbNear(output[i],translation[i]);}
            else changedInactive+=!rgbNear(output[i],translation[i]);
            std::printf("latewarp_dunia_motion nonzero=%zu changed_active=%zu changed_inactive=%zu response_only_no_direction_proof\n",active,changedActive,changedInactive);
            // This is execution/preservation with nonzero motion only.
            // Response may be zero; no inferred units/direction claim.
            frameGood=frameGood&&active>count/100;
        }
        if(grouped)std::printf("latewarp_grouped_case frame=%u passed=%d\n",frame,frameGood?1:0);
        good=good&&frameGood;
        if(!frame)baseline=output;
        if(!good&&!grouped)break;
    }
    c->ClearState();
    // SR is evaluated while Latewarp feature and map still exist.
    if(grouped){
        if(!pinned())warpAbort("warp_sr_modules_changed");
        const bool after=srControl.evaluate(d,c,q.Get(),1);
        if(!pinned())warpAbort("warp_sr_modules_changed");
        std::printf("latewarp_grouped_sr phase=1 passed=%d\n",after?1:0);
        good=good&&after;
    }
    if(!feature.releaseRetired(c,pinned(),true))warpAbort("latewarp_release_failed");
    warpRetire(d,c,q.Get());
    if(grouped){
        srControl.release(d,c,q.Get());
        if(!pinned())warpAbort("warp_sr_modules_changed");
        std::puts(good?"latewarp_dunia_grouped_retired_candidate":"latewarp_dunia_grouped_synthetic_inconclusive");
        return good;
    }
    if(externalHud){
        std::puts(good?"latewarp_external_hud_retired_candidate":"latewarp_external_hud_inconclusive");
        return good;
    }
    std::puts(reverseZ?(good?"latewarp_dunia_reverse_z_rotation_positive_only":"latewarp_dunia_reverse_z_rotation_inconclusive"):
        (good?"latewarp_public_synthetic_camera_response_positive_only":"latewarp_public_synthetic_camera_response_inconclusive"));
    return good;
}
#endif
int run(int argc,wchar_t** argv) {
    const bool grouped=argc==6&&std::wstring_view(argv[5])==L"--evaluate-dunia-grouped";
    const bool externalHud=argc==6&&std::wstring_view(argv[5])==L"--evaluate-dunia-external-hud";
    const bool reverseZ=grouped||externalHud||(argc==6&&std::wstring_view(argv[5])==L"--evaluate-dunia-reverse-z");
    const bool execute=reverseZ||(argc==6&&std::wstring_view(argv[5])==L"--evaluate-public-d3d11");
#ifndef FC4_LATEWARP_PUBLIC_EXECUTION
    if(execute){std::puts("latewarp_public_execution_not_built");return 2;}
#endif
    const bool initialized=execute||(argc==6&&std::wstring_view(argv[5])==L"--initialized-discovery");
    if((argc!=5&&!initialized)||std::wstring_view(argv[1])!=L"--confirm-authorized-latewarp-use") {
        std::puts("Usage: fc4_private_latewarp_discovery --confirm-authorized-latewarp-use <own-project-guid> <trusted-runtime-dir> <empty-private-data-dir> [--initialized-discovery|--evaluate-public-d3d11|--evaluate-dunia-reverse-z|--evaluate-dunia-grouped|--evaluate-dunia-external-hud]");
        return 2;
    }
    std::string project;
    const fs::path runtime=argv[3],data=argv[4];
    if(!guid(argv[2],project)||!ordinaryDirectory(runtime)||!ordinaryDirectory(data)||
       fs::equivalent(runtime,data)||!fs::is_empty(data))return 2;
    unsigned count=0;
    for(const auto& entry:fs::directory_iterator(runtime)) {
        if(++count>2)return 2;
        const auto name=entry.path().filename().native();
        if(name!=L"nvngx_dlss.dll"&&name!=L"nvngx_latewarp.dll")return 2;
    }
    const auto sr=runtime/L"nvngx_dlss.dll",warp=runtime/L"nvngx_latewarp.dll";
    PinnedFile srPin,warpPin;
    if(count!=2||!srPin.open(sr,58956912,srHash)||!warpPin.open(warp,931952,warpHash)) {
        std::puts("reviewed_runtime_pair_refused");return 2;
    }
    if(!signedNvidia(sr,srPin,"sr")||!signedNvidia(warp,warpPin,"latewarp"))return 2;
    if(GetModuleHandleW(L"nvngx_dlss.dll")||GetModuleHandleW(L"nvngx_latewarp.dll")||
       GetModuleHandleW(L"nvngx_dlssnr.dll")||GetModuleHandleW(L"sl.interposer.dll"))return 2;
    if(!SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32|LOAD_LIBRARY_SEARCH_APPLICATION_DIR))return 2;
    ComPtr<IDXGIAdapter1> a;
    if(!adapter(a))return 3;
    DXGI_ADAPTER_DESC1 desc{};
    if(FAILED(a->GetDesc1(&desc)))return 3;
    std::printf("d3d11_only adapter_vendor=0x%04x device=0x%04x luid=%08lx:%08lx sdk=0x%x\n",
        desc.VendorId,desc.DeviceId,static_cast<unsigned long>(desc.AdapterLuid.HighPart),
        static_cast<unsigned long>(desc.AdapterLuid.LowPart),static_cast<unsigned>(NVSDK_NGX_Version_API));
    const auto dir=runtime.wstring(),app=data.wstring();
    const wchar_t* paths[]{dir.c_str()};
    NVSDK_NGX_FeatureCommonInfo common{};
    common.PathListInfo.Path=paths; common.PathListInfo.Length=1;
    NVSDK_NGX_FeatureDiscoveryInfo info{};
    info.SDKVersion=NVSDK_NGX_Version_API;
    info.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
    info.Identifier.v.ProjectDesc.ProjectId=project.c_str();
    info.Identifier.v.ProjectDesc.EngineType=NVSDK_NGX_ENGINE_TYPE_CUSTOM;
    info.Identifier.v.ProjectDesc.EngineVersion="FC4Enhanced-Latewarp-discovery";
    info.ApplicationDataPath=app.c_str(); info.FeatureInfo=&common;
    const bool srBefore=query11(a.Get(),info,NVSDK_NGX_Feature_SuperSampling,"sr_preinit");
    bool exact=false;
    if(!modules(sr,warp,exact))return 4;
    if(!srBefore){std::puts("sr_control_failed");return 5;}
    const bool warpBefore=query11(a.Get(),info,NVSDK_NGX_Feature_Reserved15,"latewarp_preinit_candidate");
    if(!modules(sr,warp,exact))return 4;
    if(!initialized) {
        std::puts("preinit_discovery_only; no feature creation or execution");
        return warpBefore&&exact?0:6;
    }
    // Isolated native D3D11 session, no swapchain or game.
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
    const auto hr=D3D11CreateDevice(a.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,
        D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,context.GetAddressOf());
    if(FAILED(hr)||!device||!context||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return 7;
    const auto init=NVSDK_NGX_D3D11_Init_with_ProjectID(project.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
        "FC4Enhanced-Latewarp-discovery",app.c_str(),device.Get(),&common);
    std::printf("init result=0x%08x\n",static_cast<unsigned>(init));
    if(init!=NVSDK_NGX_Result_Success)return 8;
    if(!modules(sr,warp,exact)){std::fflush(stdout);ExitProcess(4);}
    const bool srAfter=query11(a.Get(),info,NVSDK_NGX_Feature_SuperSampling,"sr_initialized");
    if(!modules(sr,warp,exact)){std::fflush(stdout);ExitProcess(4);}
    const bool warpAfter=srAfter&&query11(a.Get(),info,NVSDK_NGX_Feature_Reserved15,"latewarp_initialized_candidate");
    if(!modules(sr,warp,exact)){std::fflush(stdout);ExitProcess(4);}
    const bool exactAfterDiscovery=exact;
    NVSDK_NGX_Parameter* caps=nullptr;
    const auto capResult=NVSDK_NGX_D3D11_GetCapabilityParameters(&caps);
    std::printf("capability_map result=0x%08x nonnull=%d\n",static_cast<unsigned>(capResult),caps?1:0);
    if(capResult!=NVSDK_NGX_Result_Success&&caps){std::fflush(stdout);ExitProcess(9);}
    bool srCap=false;
    if(capResult==NVSDK_NGX_Result_Success&&caps) {
        int available=0,driver=1;
        const auto ar=NVSDK_NGX_Parameter_GetI(caps,NVSDK_NGX_Parameter_SuperSampling_Available,&available);
        const auto dr=NVSDK_NGX_Parameter_GetI(caps,NVSDK_NGX_Parameter_SuperSampling_NeedsUpdatedDriver,&driver);
        srCap=ar==NVSDK_NGX_Result_Success&&available==1&&dr==NVSDK_NGX_Result_Success&&driver==0;
        std::printf("sr_capability_positive=%d\n",srCap?1:0);
        if(NVSDK_NGX_D3D11_DestroyParameters(caps)!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    }
    if(!modules(sr,warp,exact)){std::fflush(stdout);ExitProcess(4);}
    bool executed=false;
#ifdef FC4_LATEWARP_PUBLIC_EXECUTION
    if(execute&&srAfter&&srCap&&warpBefore&&warpAfter&&exactAfterDiscovery&&exact){
        // Once initialized, an exception in the isolated feature path
        // must not unwind COM/SDK owners with uncertain retirement.
        try{executed=warpExecute(device.Get(),context.Get(),sr,warp,reverseZ,grouped,externalHud);}
        catch(...){warpAbort("latewarp_execution_ownership_unconfirmed");}
    }
#endif
    const bool deviceHealthy=SUCCEEDED(device->GetDeviceRemovedReason());
    const auto shutdown=NVSDK_NGX_D3D11_Shutdown1(device.Get());
    std::printf("shutdown result=0x%08x\n",static_cast<unsigned>(shutdown));
    if(shutdown!=NVSDK_NGX_Result_Success){std::fflush(stdout);ExitProcess(9);}
    if(!modules(sr,warp,exact))return 4;
    if(execute) {
        // Global positive marker only after successful release, shutdown,
        // device check and final module verification. Never on partial log.
        if(grouped&&executed&&deviceHealthy)std::puts("latewarp_dunia_grouped_synthetic_positive_only");
        if(externalHud&&executed&&deviceHealthy)std::puts("latewarp_dunia_external_hud_positive_only");
        std::puts("public_d3d11_execution_candidate; no FC4 game, late input sampling or latency validation");
        return executed&&deviceHealthy?0:14;
    }
    std::puts("initialized_discovery_only; no Latewarp capability keys, creation, evaluation or support proof");
    return srAfter&&srCap&&warpAfter&&exactAfterDiscovery&&deviceHealthy?0:10;
}
}
int wmain(int argc,wchar_t** argv) {
    // Preserve the last stage/HRESULT even if an isolated NGX call terminates the process.
    std::setvbuf(stdout,nullptr,_IONBF,0);
    std::setvbuf(stderr,nullptr,_IONBF,0);
    try{return run(argc,argv);}
    catch(const std::exception&){std::puts("private_latewarp_environment_refused");return 2;}
}
