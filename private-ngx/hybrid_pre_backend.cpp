// Private experimental Pre/Post-SR backend. Compiled only by explicit local
// target; never selected by createBackend() or the live menu. Reuses T24
// Reserved18 recipe, not an official NR ABI or temporal-quality guarantee.
#include "../direct-dlaa/hybrid_transport.hpp"
#include "../direct-dlaa/hybrid_backend_factory.hpp"
#include "../direct-dlaa/hybrid_guide_policy.hpp"
#include "../direct-dlaa/nr_hdr_guard_policy.hpp"
#include "../direct-dlaa/nr_photometric_shader.hpp"
#include "../direct-dlaa/nr_model_policy.hpp"
#include "../direct-dlaa/nr_reduced_shader.hpp"
#include "../direct-dlaa/nr_temporal_metrics.hpp"
#include "../src/streamline_loader.hpp"
#include "../src/dunia_latewarp.hpp"
#include "latewarp_parameter_contract.hpp"
#include "nr_temporal_trace.hpp"
#include <nvsdk_ngx_helpers.h>
#include <d3dcompiler.h>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>
#include <cstdio>
#include <cwchar>
#include <cstring>
#include <new>

namespace fc4direct {
namespace {
using Microsoft::WRL::ComPtr;
namespace fs=std::filesystem;
constexpr char srHash[]="d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e";
constexpr char nrHash[]="2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f";
constexpr char warpHash[]="4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2";
static_assert(NVSDK_NGX_Feature_Reserved18==18,"Pinned SDK Reserved18 changed");
static_assert(NVSDK_NGX_Feature_Reserved15==15,"Pinned SDK Reserved15 changed");
struct WarpSink12 {
    NVSDK_NGX_Parameter* map;
    void resource(const char* k,ID3D12Resource* v)noexcept {NVSDK_NGX_Parameter_SetD3d12Resource(map,k,v);}
    void pointer(const char* k,void* v)noexcept {NVSDK_NGX_Parameter_SetVoidPointer(map,k,v);}
    void ui(const char* k,unsigned v)noexcept {NVSDK_NGX_Parameter_SetUI(map,k,v);}
};
bool ok(NVSDK_NGX_Result r) noexcept {return r==NVSDK_NGX_Result_Success;}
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

std::wstring env(const wchar_t* name) {
    wchar_t buf[1024]{};const DWORD n=GetEnvironmentVariableW(name,buf,1024);
    return n&&n<1024?std::wstring(buf,n):std::wstring{};
}
bool pinnedModule(const wchar_t* name,const fs::path& expected,bool required) {
    HMODULE h=GetModuleHandleW(name);if(!h)return !required;
    // Most runtime paths fit in a small buffer. Preserve long-path and
    // file-identity checks without zeroing 64 KiB on every module check.
    wchar_t local[512];
    auto n=GetModuleFileNameW(h,local,512);
    std::error_code ec;
    if(n<512)return n&&fs::equivalent(expected,local,ec)&&!ec;
    std::vector<wchar_t> path(32768);
    n=GetModuleFileNameW(h,path.data(),static_cast<DWORD>(path.size()));
    return n&&n<path.size()&&fs::equivalent(expected,path.data(),ec)&&!ec;
}
bool featureSupport(IDXGIAdapter* a,NVSDK_NGX_FeatureDiscoveryInfo& info,NVSDK_NGX_Feature feature) {
    info.FeatureID=feature;NVSDK_NGX_FeatureRequirement req{};
    req.FeatureSupported=NVSDK_NGX_FeatureSupportResult_NotImplemented;
    return ok(NVSDK_NGX_D3D12_GetFeatureRequirements(a,&info,&req))&&
        req.FeatureSupported==NVSDK_NGX_FeatureSupportResult_Supported;
}
void transition(ID3D12GraphicsCommandList* l,ID3D12Resource* r,D3D12_RESOURCE_STATES before,D3D12_RESOURCE_STATES after) noexcept {
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource=r;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore=before;b.Transition.StateAfter=after;l->ResourceBarrier(1,&b);
}
bool privateTexture(ID3D12Device* d,DXGI_FORMAT f,UINT w,UINT h,ComPtr<ID3D12Resource>& out) {
    D3D12_FEATURE_DATA_FORMAT_SUPPORT support{};support.Format=f;
    if(FAILED(d->CheckFeatureSupport(D3D12_FEATURE_FORMAT_SUPPORT,&support,sizeof(support)))||
       !(support.Support1&D3D12_FORMAT_SUPPORT1_TYPED_UNORDERED_ACCESS_VIEW)||
       !(support.Support2&D3D12_FORMAT_SUPPORT2_UAV_TYPED_STORE))return false;
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC desc{};desc.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;desc.Width=w;desc.Height=h;
    desc.DepthOrArraySize=1;desc.MipLevels=1;desc.Format=f;desc.SampleDesc.Count=1;
    desc.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    return SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&desc,
        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(out.GetAddressOf())));
}
void probeRegions(NVSDK_NGX_Parameter* p,UINT width,UINT height) {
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

struct NrMotionExpand12 {
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    bool open(ID3D12Device* d,ID3D12Resource* packed,ID3D12Resource* target) {
        if(!d||!packed||!target)return false;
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
        d->CreateShaderResourceView(packed,&sv,cpu);
        cpu.ptr+=d->GetDescriptorHandleIncrementSize(hd.Type);
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=DXGI_FORMAT_R32G32_FLOAT;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        d->CreateUnorderedAccessView(target,nullptr,&uv,cpu);
        return true;
    }
    bool record(ID3D12GraphicsCommandList* list,ID3D12Resource* target,UINT w,UINT h) noexcept {
        if(!list||!target||!heap||!root||!pipeline)return false;
        transition(list,target,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};
        list->SetDescriptorHeaps(1,heaps);list->SetComputeRootSignature(root.Get());
        list->SetPipelineState(pipeline.Get());
        list->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        list->Dispatch((w+7)/8,(h+7)/8,1);
        transition(list,target,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        return true;
    }
};

struct PostGuides12 {
    ComPtr<ID3D12DescriptorHeap> heap;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    bool open(ID3D12Device* d,ID3D12Resource* depth,ID3D12Resource* motion,
              ID3D12Resource* outDepth,ID3D12Resource* outMotion) noexcept {
        if(!d||!depth||!motion||!outDepth||!outMotion)return false;
        const auto a=depth->GetDesc(),b=motion->GetDesc(),c=outDepth->GetDesc(),e=outMotion->GetDesc();
        if(a.Format!=DXGI_FORMAT_R32_FLOAT||b.Format!=DXGI_FORMAT_R16G16_FLOAT||
           c.Format!=DXGI_FORMAT_R32_FLOAT||e.Format!=DXGI_FORMAT_R32G32_FLOAT||
           a.Width!=b.Width||a.Height!=b.Height||c.Width!=e.Width||c.Height!=e.Height||
           a.Width>c.Width||a.Height>c.Height)return false;
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;ranges[0].NumDescriptors=2;
        ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;ranges[1].NumDescriptors=2;
        ranges[1].OffsetInDescriptorsFromTableStart=2;
        D3D12_ROOT_PARAMETER param{};param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable={2,ranges};param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_PARAMETER params[2]{param,{}};
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,2};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC desc{};desc.NumParameters=2;desc.pParameters=params;
        const D3D_SHADER_MACRO defines[]={{"POST_RASTER","1"},{nullptr,nullptr}};
        ComPtr<ID3DBlob> sig,shader;
        if(FAILED(D3D12SerializeRootSignature(&desc,D3D_ROOT_SIGNATURE_VERSION_1,sig.GetAddressOf(),nullptr))||!sig||
           FAILED(d->CreateRootSignature(1,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(root.GetAddressOf())))||
           FAILED(D3DCompile(postGuideShader,sizeof(postGuideShader)-1,nullptr,defines,nullptr,"main","cs_5_0",
               D3DCOMPILE_OPTIMIZATION_LEVEL3,0,shader.GetAddressOf(),nullptr))||!shader)return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC pso{};pso.pRootSignature=root.Get();pso.NodeMask=1;
        pso.CS={shader->GetBufferPointer(),shader->GetBufferSize()};
        if(FAILED(d->CreateComputePipelineState(&pso,IID_PPV_ARGS(pipeline.GetAddressOf()))))return false;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors=4;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;hd.NodeMask=1;
        if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(heap.GetAddressOf()))))return false;
        auto cpu=heap->GetCPUDescriptorHandleForHeapStart();const auto step=d->GetDescriptorHandleIncrementSize(hd.Type);
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};sv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;sv.Texture2D.MipLevels=1;
        sv.Format=a.Format;d->CreateShaderResourceView(depth,&sv,cpu);cpu.ptr+=step;
        sv.Format=b.Format;d->CreateShaderResourceView(motion,&sv,cpu);cpu.ptr+=step;
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        uv.Format=c.Format;d->CreateUnorderedAccessView(outDepth,nullptr,&uv,cpu);cpu.ptr+=step;
        uv.Format=e.Format;d->CreateUnorderedAccessView(outMotion,nullptr,&uv,cpu);
        return true;
    }
    bool record(ID3D12GraphicsCommandList* l,ID3D12Resource* depth,ID3D12Resource* motion,UINT w,UINT h,float x,float y) noexcept {
        if(!l||!depth||!motion||!heap||!root||!pipeline)return false;
        transition(l,depth,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        transition(l,motion,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};l->SetDescriptorHeaps(1,heaps);
        l->SetComputeRootSignature(root.Get());l->SetPipelineState(pipeline.Get());
        l->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        const float offsets[]{x,y};l->SetComputeRoot32BitConstants(1,2,offsets,0);
        l->Dispatch((w+7)/8,(h+7)/8,1);
        transition(l,depth,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        transition(l,motion,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        return true;
    }
};

// All resources and descriptors are private to the synchronous hybrid
// queue. Exactly one NR call per frame; transport retires before reuse.
struct NrPhotoConstants {NrGuardParameters guard;float white,detail,color,padding;};
static_assert(sizeof(NrPhotoConstants)==32,"eight root constants");
enum class NrGrid {same,meter,downsample,residual};
struct NrHdrGuard12 {
    ComPtr<ID3D12DescriptorHeap> heap,cpu;
    ComPtr<ID3D12RootSignature> root;
    ComPtr<ID3D12PipelineState> pipeline;
    bool open(ID3D12Device* d,ID3D12Resource* raw,const char* source=guardedNrShader,const char* entry="main") {
        if(!d||!raw)return false;
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_SRV;ranges[0].NumDescriptors=3;
        ranges[1].RangeType=D3D12_DESCRIPTOR_RANGE_TYPE_UAV;ranges[1].NumDescriptors=1;
        ranges[1].OffsetInDescriptorsFromTableStart=3;
        D3D12_ROOT_PARAMETER param{};param.ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        param.DescriptorTable={2,ranges};param.ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_PARAMETER params[2]{};params[0]=param;
        params[1].ParameterType=D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        params[1].Constants={0,0,8};params[1].ShaderVisibility=D3D12_SHADER_VISIBILITY_ALL;
        D3D12_ROOT_SIGNATURE_DESC rd{};rd.NumParameters=2;rd.pParameters=params;
        ComPtr<ID3DBlob> sig,code;
        if(FAILED(D3D12SerializeRootSignature(&rd,D3D_ROOT_SIGNATURE_VERSION_1,sig.GetAddressOf(),nullptr))||!sig||
           FAILED(d->CreateRootSignature(1,sig->GetBufferPointer(),sig->GetBufferSize(),IID_PPV_ARGS(root.GetAddressOf())))||
           FAILED(D3DCompile(source,std::strlen(source),nullptr,nullptr,nullptr,entry,"cs_5_0",
               D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code)return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC pd{};pd.pRootSignature=root.Get();pd.NodeMask=1;
        pd.CS={code->GetBufferPointer(),code->GetBufferSize()};
        if(FAILED(d->CreateComputePipelineState(&pd,IID_PPV_ARGS(pipeline.GetAddressOf()))))return false;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        hd.NumDescriptors=5;hd.NodeMask=1;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(heap.GetAddressOf()))))return false;
        hd.NumDescriptors=1;hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        if(FAILED(d->CreateDescriptorHeap(&hd,IID_PPV_ARGS(cpu.GetAddressOf()))))return false;
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        d->CreateUnorderedAccessView(raw,nullptr,&uv,cpu->GetCPUDescriptorHandleForHeapStart());
        auto slot=heap->GetCPUDescriptorHandleForHeapStart();slot.ptr+=4ull*d->GetDescriptorHandleIncrementSize(hd.Type);
        d->CopyDescriptorsSimple(1,slot,cpu->GetCPUDescriptorHandleForHeapStart(),hd.Type);return true;
    }
    bool poison(ID3D12Device* d,ID3D12GraphicsCommandList* l,ID3D12Resource* raw) noexcept {
        if(!d||!l||!raw||!heap||!cpu)return false;
        auto gpu=heap->GetGPUDescriptorHandleForHeapStart();gpu.ptr+=4ull*d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};l->SetDescriptorHeaps(1,heaps);
        const float bad[]{-65504.f,-65504.f,-65504.f,-65504.f};
        l->ClearUnorderedAccessViewFloat(gpu,cpu->GetCPUDescriptorHandleForHeapStart(),raw,bad,0,nullptr);
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;b.UAV.pResource=raw;l->ResourceBarrier(1,&b);return true;
    }
    bool record(ID3D12Device* d,ID3D12GraphicsCommandList* l,ID3D12Resource* ref,ID3D12Resource* raw,ID3D12Resource* out,NrGuardParameters settings,ID3D12Resource* white=nullptr,NrPhotoControls photo=nrPhotoControls(),NrGrid grid=NrGrid::same,float historyValid=0.f) noexcept {
        if(!d||!l||!ref||!raw||!out||ref==raw||ref==out||raw==out||!heap||!pipeline||!root)return false;
        const auto a=ref->GetDesc(),b=raw->GetDesc(),c=out->GetDesc();
        const bool meter=grid==NrGrid::meter,down=grid==NrGrid::downsample,residual=grid==NrGrid::residual;
        if(down||residual){
            if(a.Width>16384||b.Width>16384||!nrReducedExtent(UINT(b.Width),b.Height,UINT(a.Width),a.Height)||
                (down?(c.Width!=b.Width||c.Height!=b.Height):(c.Width!=a.Width||c.Height!=a.Height)))return false;
        }else if(a.Width!=b.Width||a.Height!=b.Height||(meter?(c.Width!=1||c.Height!=1):(c.Width!=a.Width||c.Height!=a.Height)))return false;
        for(const auto& v:{a,b,c})if(v.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||
            v.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
            !v.Width||!v.Height||v.Width>16384||v.Height>16384||v.MipLevels!=1||v.DepthOrArraySize!=1||
            v.SampleDesc.Count!=1||v.SampleDesc.Quality)return false;
        if(!(c.Flags&D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))return false;
        if(residual&&!white)return false;
        if(white){const auto q=white->GetDesc();if(white==out||white==raw||white==ref||q.Dimension!=D3D12_RESOURCE_DIMENSION_TEXTURE2D||
            q.Width!=(residual?b.Width:1)||q.Height!=(residual?b.Height:1)||q.Format!=a.Format||q.MipLevels!=1||q.DepthOrArraySize!=1||q.SampleDesc.Count!=1||q.SampleDesc.Quality)return false;}
        auto slot=heap->GetCPUDescriptorHandleForHeapStart();const auto step=d->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=a.Format;sv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;
        sv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;sv.Texture2D.MipLevels=1;
        d->CreateShaderResourceView(ref,&sv,slot);slot.ptr+=step;d->CreateShaderResourceView(raw,&sv,slot);slot.ptr+=step;
        d->CreateShaderResourceView(white?white:ref,&sv,slot);slot.ptr+=step;
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=a.Format;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        d->CreateUnorderedAccessView(out,nullptr,&uv,slot);
        ID3D12DescriptorHeap* heaps[]{heap.Get()};l->SetDescriptorHeaps(1,heaps);
        l->SetComputeRootSignature(root.Get());l->SetPipelineState(pipeline.Get());
        l->SetComputeRootDescriptorTable(0,heap->GetGPUDescriptorHandleForHeapStart());
        const NrPhotoConstants constants{settings,photo.white,photo.detail,photo.color,historyValid};
        l->SetComputeRoot32BitConstants(1,8,&constants,0);
        l->Dispatch(meter?1u:(UINT(c.Width)+7)/8,meter?1u:(c.Height+7)/8,1);return true;
    }
};

class HybridPreBackend final:public Backend {
public:
    explicit HybridPreBackend(bool ldr,bool post=false,bool nr=true,bool qualify=false,bool continuous=false,bool photo=false,bool reduced=false,unsigned modelPreset=0,bool deferred=false,unsigned passes=1) noexcept:
        qualifyNr_(qualify),continuousNr_(qualify&&continuous),photometric_(photo&&!ldr&&nr),reduced_(reduced&&photo&&!ldr&&nr&&post&&!qualify),deferred_(deferred&&photo&&!ldr&&nr&&!post),modelPreset_(nrModelPresetValue(int(modelPreset),nr)),passes_(photo&&!ldr&&nr&&passes==2?2u:1u),ldr_(ldr),post_(post),nrEnabled_(nr){}
    // Process-lifetime owner. Never switch to the native backend or re-init
    // another NGX session after uncertain create/evaluate/retirement.
    HRESULT prepare(ID3D11DeviceContext* c,UINT w,UINT h,UINT ow,UINT oh) noexcept override {
        // Pass 276: DLAA (render == output) is admitted like the native backend.
        if(broken_||!c||w<64||h<36||ow<w||oh<h)return E_INVALIDARG;
        try {
            if(attempted_) {
                if(!session_||!transport_||!fc4nr::sameObject(c,context_.Get())||!modules(true))
                    return stop(E_FAIL);
                const auto retirement=transport_->pollWarp();
                if(retirement==S_FALSE)return E_PENDING;
                if(retirement!=S_OK||!transport_->retired())return stop(E_FAIL);
                if(ready_&&w==w_&&h==h_&&ow==ow_&&oh==oh_)return changePreset();
                if(ready_&&!releaseFeatures())return stop(E_FAIL);
                const auto resized=transport_->resize(c,w,h,ow,oh);
                if(FAILED(resized))return stop(resized);
            } else {
                attempted_=true;context_=c;
                transport_=HybridTransport::create();if(!transport_)return stop(E_OUTOFMEMORY);
                const auto opened=transport_->open(c,w,h,ow,oh);if(FAILED(opened))return stop(opened);
                // Pass 281: no per-frame CPU wait (qualification stays synchronous).
                transport_->setDeferredRetirement(!qualifyNr_);
                if(!init(c))return stop(E_FAIL);
                session_=true;
            }
            w_=w;h_=h;ow_=ow;oh_=oh;
            // Reduced / deferred NR need an output 1x..2x the render size. In
            // DLAA or Ultra Performance keep NR at its full extent instead of
            // stopping the whole backend (no picture, no native fallback).
            if((reduced_||deferred_)&&!nrReducedExtent(w_,h_,ow_,oh_)) {
                char line[160]{};std::snprintf(line,sizeof(line),"hybrid_nr_extent_full reduced=%d deferred=%d render=%ux%u output=%ux%u\r\n",
                    int(reduced_),int(deferred_),w_,h_,ow_,oh_);note(line);
                reduced_=deferred_=false;
            }
            if(!allocateFeatures())return stop(E_FAIL);
            HRESULT hr=S_OK;
            if(nrEnabled_) {hr=transport_->setup(&createNR,this);if(FAILED(hr))return stop(hr);
                if(passes_==2){hr=transport_->setup(&createNR2,this);if(FAILED(hr))return stop(hr);}}
            if(deferred_)note("hybrid_nr_deferred_pre original_sr=1 paired_residual=1 experimental\r\n");
            hr=transport_->setup(&createSR,this);if(FAILED(hr))return stop(hr);
            if(!modules(true))return stop(E_FAIL);
            first_=true;ready_=true;
            if(nrEnabled_)note(qualifyNr_&&!continuousNr_?"hybrid_nr_hdr_guard active configurable=1 alpha_preserved=1 reset_only=1\r\n":
                "hybrid_nr_hdr_guard active configurable=1 alpha_preserved=1 history=continuous\r\n");
            if(photometric_)note(qualifyNr_?"hybrid_nr_photometric fixed_white=1 srgb_proxy=1 private_qualification_only\r\n":
                "hybrid_nr_photometric fixed_white=1 srgb_proxy=1 live_experimental_reset_only\r\n");
            if(reduced_){char line[160];std::snprintf(line,sizeof(line),"hybrid_nr_reduced_post model=%ux%u display=%ux%u paired_residual=1\r\n",w_,h_,ow_,oh_);note(line);}
            note(!nrEnabled_?"hybrid_backend_ready sr_only\r\n":post_?"hybrid_backend_ready post\r\n":"hybrid_backend_ready pre\r\n");return S_OK;
        }catch(...){return stop(E_FAIL);}
    }
    HRESULT evaluate(ID3D11DeviceContext* c,const BackendInputs& in) noexcept override {
        if(!ready_||broken_||!transport_||!fc4nr::sameObject(c,context_.Get()))return E_FAIL;
        try {
            if(!modules(true))return stop(E_FAIL);
            // Input metadata has a synchronous lifetime through run().
            BackendInputs effective=in;
            const auto snapshot=nrGuardSnapshot();
            if(nrEnabled_&&snapshot!=guardSnapshot_){
                effective.reset=true;guardSnapshot_=snapshot;
                const auto p=nrGuardParameters(snapshot);
                char line[180];std::snprintf(line,sizeof(line),"hybrid_nr_guard strength=%.2f limit=%.2f fade=%.2f..%.2f sr_reset=1\r\n",
                    double(p.strength),double(p.limit),double(p.fadeStart),double(p.fadeEnd));note(line);
            }
            // Model settings are captured at feature creation, not changed
            // on an existing feature. The menu requests a restart.
            if(photometric_){
                const auto photo=qualifyNr_?nrPhotoPack(0,4,4):nrPhotoSnapshot();
                if(photo!=photoSnapshot_){photoSnapshot_=photo;effective.reset=true;
                    const auto p=nrPhotoControls(photo);char line[160];
                    std::snprintf(line,sizeof(line),"hybrid_nr_photo white=%.2f detail=%.2f color=%.2f sr_reset=1\r\n",double(p.white),double(p.detail),double(p.color));note(line);}
            }
            if(first_||effective.reset||!runNr())whiteHistoryValid_=false;
            current_=&effective;
            const bool audit=first_||effective.reset;
            // A zero mix is exactly SR-only, even for the post route. Keep
            // features allocated for live re-enable but skip the second
            // submission, guide expansion, copy and intermediate fence.
            const auto hr=transport_->run(c,effective,&recordFirst,this,runNr()?&recordSecond:nullptr,audit);
            current_=nullptr;
            if(FAILED(hr)||!modules(true))return stop(FAILED(hr)?hr:E_FAIL);
            // The existing SR roundtrip follows the queued warp return.
            // Retire its separate slot before the next warp preparation.
            if(transport_->pollWarp()!=S_OK)return stop(E_FAIL);
            if(photometric_&&runNr()){
                // Pass 281: a CPU pointer swap. The next frame records its
                // meter only after this frame has retired (transport settle).
                if(transport_->terminal()||!nrWhite_||!nrWhiteHistory_)return stop(E_FAIL);
                nrWhite_.Swap(nrWhiteHistory_);whiteHistoryValid_=true;
            }
            if(qualifyNr_&&(!transport_->retired()||!auditRawNr(effective.reset||first_)))return stop(E_FAIL);
            if(audit) {char line[128]{};std::snprintf(line,sizeof(line),"hybrid_output_rgb_audit pixels=%llu invalid_or_poison=0\r\n",static_cast<unsigned long long>(transport_->auditedPixels()));note(line);}
            if(first_)note(!nrEnabled_?"hybrid_backend_first_evaluation_retired sr_only\r\n":post_?"hybrid_backend_first_evaluation_retired post\r\n":"hybrid_backend_first_evaluation_retired pre\r\n");
            first_=false;return S_OK;
        }catch(...){current_=nullptr;return stop(E_FAIL);}
    }
    bool inspectLatewarpCamera(const WarpCameraObservation& observation) noexcept override {
        QualifiedWarpMatrices pair{};
        // Use the existing camera decoder through fc4_adapter. No SL runtime
        // calls, no NGX parameter writes and no new session.
        return fc4::packDuniaLatewarp(observation.rendered,observation.target,observation.width,observation.height,pair);
    }
    // Dormant until a qualified producer supplies the boundary. Same
    // already-initialized D3D12 session; no dependency on nrEnabled_.
    bool prepareLatewarp(ID3D11DeviceContext* c,UINT w,UINT h,const WarpLiveBoundary& b)noexcept override {
        if(!b.verified()||b.nativeWithoutSr||!ready_||broken_||!warpDiscovered_||
           !transport_||!fc4nr::sameObject(c,context_.Get())||w!=ow_||h!=oh_)return false;
        const auto retirement=transport_->pollWarp();
        if(retirement!=S_OK||!transport_->retired())return false;
        try {
            if(!warpModules())return false;
            const auto format=b.fp16Qualification?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
            if(warp_)return transport_->warpColorFormat()==format&&warpMap_&&warpMap_!=srMap_&&warpMap_!=nrMap_&&warpMap_!=nrMap2_&&warp_!=sr_&&warp_!=nr_&&warp_!=nr2_;
            if(warpMap_||FAILED(transport_->prepareWarp(c,w,h,format)))return false;
            if(FAILED(transport_->setup(&createWarp,this))||!warpModules()){stop(E_FAIL);return false;}
            return true;
        }catch(...){stop(E_FAIL);return false;}
    }
    bool evaluateLatewarp(ID3D11DeviceContext* c,const fc4warp::Inputs<ID3D11Texture2D>& in,
                         const WarpLiveBoundary& b)noexcept override {
        if(!b.verified()||b.nativeWithoutSr||b.frame!=in.frame||!fc4warp::newerFrame(warpFrame_,in.frame)||
           !ready_||broken_||!warp_||!warpMap_||warp_==sr_||warp_==nr_||warp_==nr2_||warpMap_==srMap_||warpMap_==nrMap_||warpMap_==nrMap2_||
           !transport_||!fc4nr::sameObject(c,context_.Get())||
           in.width!=ow_||in.height!=oh_||in.depthConvention!=fc4warp::DepthConvention::reverseZ||
           transport_->warpColorFormat()!=(b.fp16Qualification?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM))return false;
        // Do not overwrite the retained CPU matrices while a vendor call
        // or GPU consumer from the preceding warp may still use them.
        if(transport_->pollWarp()!=S_OK||!transport_->retired())return false;
        const void* matrices[]{in.targetView,in.targetProjection,in.renderedView,in.renderedProjection};
        for(unsigned i=0;i<4;++i){
            if(!matrices[i])return false;
            std::memcpy(warpMatrices_[i].data(),matrices[i],sizeof(warpMatrices_[i]));
            for(float x:warpMatrices_[i])if(!std::isfinite(x))return false;
        }
        try {
            if(!warpModules())return false;
            warpPendingFrame_=in.frame;
            const auto hr=b.synchronousQualification?transport_->runWarp(c,in,&recordWarp,this,b.poisonQualification):
                transport_->submitWarp(c,in,&recordWarp,this,b.poisonQualification);
            warpPendingFrame_=0;
            if((hr==E_INVALIDARG||hr==DXGI_ERROR_WAS_STILL_DRAWING)&&!transport_->terminal())return false;
            if(FAILED(hr)||!warpModules()){stop(E_FAIL);return false;}
            warpFrame_=in.frame;
            return true; // ordered private result, async path is not yet retired
        }catch(...){stop(E_FAIL);return false;}
    }
    bool retireLatewarp(ID3D11DeviceContext* c,bool retired)noexcept override {
        if(!retired||!transport_||broken_||!fc4nr::sameObject(c,context_.Get())||
           transport_->pollWarp()!=S_OK||!transport_->retired())return false;
        try {
            if(!releaseWarp()){stop(E_FAIL);return false;}return true;
        }catch(...){stop(E_FAIL);return false;}
    }
    // Only the separate, explicit private qualification executable calls
    // this. The game proxy never shuts down/re-initializes the session.
    bool finishQualification(ID3D11DeviceContext* c) noexcept {
        try {
            if(broken_||!ready_||!session_||!transport_||!fc4nr::sameObject(c,context_.Get())||
               transport_->pollWarp()!=S_OK||!transport_->retired()||!modules(true))return false;
            auto* d=transport_->device12();
            if(!d||!releaseFeatures()||!ok(NVSDK_NGX_D3D12_Shutdown1(d)))return false;
            session_=false;broken_=true;
            HybridTransport::destroy(transport_);context_.Reset();
            return true;
        }catch(...){return false;}
    }
    void release(ID3D11DeviceContext* c) noexcept override {
        // Runtime invokes this for scene invalidation and ResizeBuffers.
        // Repeated release and pre-initialization release are benign.
        if(broken_||!attempted_)return;
        try {
            if(!session_||!transport_||!fc4nr::sameObject(c,context_.Get())||!modules(true)||
               transport_->pollWarp()!=S_OK||!transport_->retired()){stop(E_FAIL);return;}
            if(ready_&&!releaseFeatures())stop(E_FAIL);
        }catch(...){stop(E_FAIL);}
    }
private:
    bool warpModules() {return warpDiscovered_&&modules(true)&&pinnedModule(L"nvngx_latewarp.dll",warpPath_,true);}
    bool releaseWarp() {
        if(!transport_||!transport_->retired())return false;
        if(warp_||warpMap_){
            if(!warpModules()||!warp_||!warpMap_||warp_==sr_||warp_==nr_||warp_==nr2_||
               warpMap_==srMap_||warpMap_==nrMap_||warpMap_==nrMap2_)return false;
            if(!ok(NVSDK_NGX_D3D12_ReleaseFeature(warp_)))return false;
            warp_=nullptr;
            if(!ok(NVSDK_NGX_D3D12_DestroyParameters(warpMap_)))return false;
            warpMap_=nullptr;
        }
        return transport_->releaseWarp();
    }
    static HRESULT createWarp(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources&)noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.warpModules()||b.warp_||b.warpMap_||!ok(NVSDK_NGX_D3D12_AllocateParameters(&b.warpMap_))||
               !b.warpMap_||b.warpMap_==b.srMap_||b.warpMap_==b.nrMap_||b.warpMap_==b.nrMap2_)return E_FAIL;
            WarpSink12 sink{b.warpMap_};
            if(!fc4warp::writeCreation(sink,b.ow_,b.oh_))return E_FAIL;
            return ok(NVSDK_NGX_D3D12_CreateFeature(list,NVSDK_NGX_Feature_Reserved15,b.warpMap_,&b.warp_))&&
                b.warp_&&b.warp_!=b.sr_&&b.warp_!=b.nr_&&b.warp_!=b.nr2_&&b.warpModules()?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    static HRESULT recordWarp(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::WarpResources& r)noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.warpModules()||!b.warp_||!b.warpMap_||!b.warpPendingFrame_)return E_FAIL;
            fc4warp::Inputs<ID3D12Resource> in{r.scene,r.ui,r.depth,r.motion,r.output,
                b.warpMatrices_[0].data(),b.warpMatrices_[1].data(),b.warpMatrices_[2].data(),b.warpMatrices_[3].data(),
                b.ow_,b.oh_,b.warpPendingFrame_,fc4warp::DepthConvention::reverseZ};
            WarpSink12 sink{b.warpMap_};
            return fc4warp::writeEvaluation(sink,in)&&ok(NVSDK_NGX_D3D12_EvaluateFeature(list,b.warp_,b.warpMap_,nullptr))&&
                b.warpModules()?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    bool releaseFeatures() {
        if(!ready_||!transport_||!transport_->retired()||!modules(true)||
           !sr_||(nrEnabled_&&!nr_)||!srMap_||!nrMap_||sr_==nr_||srMap_==nrMap_)return false;
        ready_=false;
        if(!releaseWarp())return false;
        if(passes_==2&&(!nr2_||!nrMap2_||nr2_==nr_||nr2_==sr_||nrMap2_==nrMap_||nrMap2_==srMap_))return false;
        if(nr2_&&!ok(NVSDK_NGX_D3D12_ReleaseFeature(nr2_)))return false;
        nr2_=nullptr;
        if(nrMap2_&&!ok(NVSDK_NGX_D3D12_DestroyParameters(nrMap2_)))return false;
        nrMap2_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_ReleaseFeature(sr_)))return false;
        sr_=nullptr;
        if(nr_&&!ok(NVSDK_NGX_D3D12_ReleaseFeature(nr_)))return false;
        nr_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_DestroyParameters(srMap_)))return false;
        srMap_=nullptr;
        if(!ok(NVSDK_NGX_D3D12_DestroyParameters(nrMap_)))return false;
        nrMap_=nullptr;
        // Feature retirement precedes destruction of referenced resources
        // and descriptor heaps. Same NGX session/device remains resident.
        expansion_=NrMotionExpand12{};
        postGuides_=PostGuides12{};
        motion_.Reset();intermediate_.Reset();postDepth_.Reset();nrRaw_.Reset();nrProxy_.Reset();nrWhite_.Reset();nrWhiteHistory_.Reset();whiteHistoryValid_=false;nrSmallBase_.Reset();nrSmallAnswer_.Reset();nrRaw2_.Reset();nrPassInput_.Reset();nrSecond_=NrHdrGuard12{};nrPassClamp_=NrHdrGuard12{};nrGuard_=NrHdrGuard12{};nrEncoder_=NrHdrGuard12{};nrMeter_=NrHdrGuard12{};nrDown_=NrHdrGuard12{};nrResidual_=NrHdrGuard12{};
        nrReadback_.Reset();nrFirstReadback_.Reset();nrPrior_.clear();nrAuditFrame_=0;nrLayout_={};nrReadbackBytes_=0;
        first_=true;return modules(true);
    }
    static void note(const char* line) noexcept {
        wchar_t path[260]{};
        const DWORD n=GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG",path,260);
        if(!n||n>=260||path[1]!=L':')return;
        HANDLE file=CreateFileW(path,FILE_APPEND_DATA,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return;
        DWORD written=0;WriteFile(file,line,static_cast<DWORD>(std::strlen(line)),&written,nullptr);CloseHandle(file);
    }
    HRESULT stop(HRESULT hr) noexcept {
        if(!broken_) {char line[120]{};std::snprintf(line,sizeof(line),"hybrid_backend_terminal hr=0x%08lx\r\n",static_cast<unsigned long>(hr));note(line);}
        ready_=false;broken_=true;return hr;
    }
    // Same default as the native backend: K, or L in Ultra Performance.
    char requestedPreset() const {
        const auto value=env(L"FC4_DIRECT_DLAA_PRESET");
        if(value.empty())return perf_==NVSDK_NGX_PerfQuality_Value_UltraPerformance?'L':qualityPreset(0);
        return value.size()==1?qualityPreset(value[0]):0;
    }
    // Pass 276: DLSS mode from the runtime's render scale, as in direct_ngx_backend.cpp.
    static NVSDK_NGX_PerfQuality_Value perfFor(UINT w,UINT h,UINT ow,UINT oh) noexcept {
        if(ow==w&&oh==h)return NVSDK_NGX_PerfQuality_Value_DLAA;
        const double ratio=double(ow)/double(w);
        return ratio<1.62?NVSDK_NGX_PerfQuality_Value_MaxQuality:ratio<1.86?NVSDK_NGX_PerfQuality_Value_Balanced:
            ratio<2.5?NVSDK_NGX_PerfQuality_Value_MaxPerf:NVSDK_NGX_PerfQuality_Value_UltraPerformance;
    }
    const char* presetHint() const noexcept {
        return perf_==NVSDK_NGX_PerfQuality_Value_DLAA?NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_DLAA:
            perf_==NVSDK_NGX_PerfQuality_Value_MaxQuality?NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Quality:
            perf_==NVSDK_NGX_PerfQuality_Value_Balanced?NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Balanced:
            perf_==NVSDK_NGX_PerfQuality_Value_MaxPerf?NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_Performance:
            NVSDK_NGX_Parameter_DLSS_Hint_Render_Preset_UltraPerformance;
    }
    HRESULT changePreset() noexcept {
        try {
            const char requested=requestedPreset();
            if(!requested||!transport_||!transport_->retired()||!modules(true))return stop(E_FAIL);
            if(requested==preset_)return S_OK;
            if(!releaseWarp())return stop(E_FAIL);
            // No NR recreation or session change. Retire the old SR feature
            // before recording its replacement; reset SR history on success.
            if(!sr_||!ok(NVSDK_NGX_D3D12_ReleaseFeature(sr_)))return stop(E_FAIL);
            sr_=nullptr;
            if(!srMap_||!ok(NVSDK_NGX_D3D12_DestroyParameters(srMap_)))return stop(E_FAIL);
            srMap_=nullptr;preset_=requested;
            const auto hr=transport_->setup(&createSR,this);
            if(FAILED(hr)||!modules(true))return stop(FAILED(hr)?hr:E_FAIL);
            first_=true;return S_OK;
        }catch(...){return stop(E_FAIL);}
    }
    bool modules(bool required) {
        return !GetModuleHandleW(L"sl.interposer.dll")&&!GetModuleHandleW(L"sl.dlss_nr.dll")&&
            pinnedModule(L"nvngx_dlss.dll",srPath_,required)&&
            (nrStaged_?pinnedModule(L"nvngx_dlssnr.dll",nrPath_,required&&nrEnabled_):!GetModuleHandleW(L"nvngx_dlssnr.dll"))&&
            (warpStaged_?pinnedModule(L"nvngx_latewarp.dll",warpPath_,false):!GetModuleHandleW(L"nvngx_latewarp.dll"));
    }
    bool init(ID3D11DeviceContext* c) {
        // Dedicated exact runtime pair, independent of SDK's ordinary lib dir.
        const fs::path runtime=env(L"FC4_ENHANCED_NGX_HYBRID_RUNTIME"),data=env(L"FC4_ENHANCED_NGX_DATA");
        if(!ordinaryDirectory(runtime)||!ordinaryDirectory(data)||fs::equivalent(runtime,data)||
           !guid(env(L"FC4_ENHANCED_NGX_PROJECT_GUID"),project_))return false;
        unsigned entries=0;bool srStaged=false;
        for(const auto& entry:fs::directory_iterator(runtime)){
            const auto name=entry.path().filename().native();
            const auto attributes=GetFileAttributesW(entry.path().c_str());
            if(++entries>3||attributes==INVALID_FILE_ATTRIBUTES||(attributes&(FILE_ATTRIBUTE_REPARSE_POINT|FILE_ATTRIBUTE_DIRECTORY)))return false;
            if(name==L"nvngx_dlss.dll")srStaged=true;
            else if(name==L"nvngx_dlssnr.dll")nrStaged_=true;
            else if(name==L"nvngx_latewarp.dll")warpStaged_=true;
            else return false;
        }
        srPath_=runtime/L"nvngx_dlss.dll";nrPath_=runtime/L"nvngx_dlssnr.dll";warpPath_=runtime/L"nvngx_latewarp.dll";
        if(!srStaged||(nrEnabled_&&!nrStaged_)||srPin_.open(srPath_.c_str(),srHash)!=S_OK||
           (nrStaged_&&nrPin_.open(nrPath_.c_str(),nrHash)!=S_OK)||
           (warpStaged_&&(env(L"FC4_DIRECT_LATEWARP_CAPTURE")!=L"1"||warpPin_.open(warpPath_.c_str(),warpHash)!=S_OK))||
           GetModuleHandleW(L"nvngx_dlss.dll")||GetModuleHandleW(L"nvngx_dlssnr.dll")||
           GetModuleHandleW(L"nvngx_latewarp.dll")||GetModuleHandleW(L"sl.interposer.dll")||GetModuleHandleW(L"sl.dlss_nr.dll"))return false;
        ComPtr<ID3D11Device> d11;ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC ad{};
        c->GetDevice(d11.GetAddressOf());
        if(!d11||FAILED(d11.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||
           FAILED(adapter->GetDesc(&ad))||ad.VendorId!=0x10de)return false;
        directory_=runtime.wstring();data_=data.wstring();paths_[0]=directory_.c_str();
        common_.PathListInfo.Path=paths_;common_.PathListInfo.Length=1;
        common_.LoggingInfo.MinimumLoggingLevel=NVSDK_NGX_LOGGING_LEVEL_ON;
        NVSDK_NGX_FeatureDiscoveryInfo info{};
        info.SDKVersion=NVSDK_NGX_Version_API;info.Identifier.IdentifierType=NVSDK_NGX_Application_Identifier_Type_Project_Id;
        info.Identifier.v.ProjectDesc.ProjectId=project_.c_str();info.Identifier.v.ProjectDesc.EngineType=NVSDK_NGX_ENGINE_TYPE_CUSTOM;
        info.Identifier.v.ProjectDesc.EngineVersion="FC4Enhanced-HybridPre";info.ApplicationDataPath=data_.c_str();info.FeatureInfo=&common_;
        if(!featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_SuperSampling)||!modules(false)||
           (nrEnabled_&&!featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_Reserved18))||!modules(false))return false;
        // The pinned official sample has D3D12 Latewarp helpers, but the
        // general SDK parameter ABI is not yet validated on this adapter.
        // Discover only on explicit capture opt-in; no feature allocation,
        // no separate D3D11 session, and no change to SR/NR recipe.
        const bool warpBefore=warpStaged_&&featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_Reserved15);
        if(!modules(false))return false;
        auto* d12=transport_->device12();if(!d12)return false;
        if(!ok(NVSDK_NGX_D3D12_Init_with_ProjectID(project_.c_str(),NVSDK_NGX_ENGINE_TYPE_CUSTOM,
            "FC4Enhanced-HybridPre",data_.c_str(),d12,&common_))||!modules(true))return false;
        if(warpStaged_){
            const bool warpAfter=featureSupport(adapter.Get(),info,NVSDK_NGX_Feature_Reserved15);
            if(!modules(true)||d12->GetDeviceRemovedReason()!=S_OK)return false;
            warpDiscovered_=warpAfter&&pinnedModule(L"nvngx_latewarp.dll",warpPath_,true);
            note(warpDiscovered_?(warpBefore?"hybrid_latewarp_d3d12_requirements_supported candidate\r\n":
                "hybrid_latewarp_d3d12_postinit_supported candidate\r\n"):
                "hybrid_latewarp_d3d12_requirements_unproven discovery_only\r\n");
        }
        return true;
    }
    UINT modelWidth()const noexcept{return post_&&!reduced_?ow_:w_;}
    UINT modelHeight()const noexcept{return post_&&!reduced_?oh_:h_;}
    bool allocateFeatures() {
        auto* d12=transport_->device12();
        if(!d12||nrMap_||srMap_||nr_||sr_||motion_||intermediate_||postDepth_||nrRaw_||nrProxy_||nrWhite_||nrWhiteHistory_||nrSmallBase_||nrSmallAnswer_||nrRaw2_||nrPassInput_||nrMap2_||nr2_)return false;
        if(!ok(NVSDK_NGX_D3D12_GetCapabilityParameters(&nrMap_))||!nrMap_)return false;
        int srAvailable=0;
        if(!ok(NVSDK_NGX_Parameter_GetI(nrMap_,NVSDK_NGX_Parameter_SuperSampling_Available,&srAvailable))||srAvailable!=1)return false;
        // Pass 276: every DLSS mode. DLAA needs the exact optimal size; an
        // upscaling mode needs the render size inside NGX's dynamic range
        // (same rule as the native D3D11 backend, so both admit the same sizes).
        perf_=perfFor(w_,h_,ow_,oh_);
        UINT rw=0,rh=0,maxw=0,maxh=0,minw=0,minh=0;float sharp=0;
        if(!ok(NGX_DLSS_GET_OPTIMAL_SETTINGS(nrMap_,ow_,oh_,perf_,&rw,&rh,&maxw,&maxh,&minw,&minh,&sharp)))return false;
        if(perf_==NVSDK_NGX_PerfQuality_Value_DLAA?(rw!=w_||rh!=h_):(w_<minw||h_<minh||w_>maxw||h_>maxh)) {
            char line[192]{};std::snprintf(line,sizeof(line),"hybrid_render_size_refused %ux%u optimal=%ux%u min=%ux%u max=%ux%u perf=%d\r\n",
                w_,h_,rw,rh,minw,minh,maxw,maxh,int(perf_));note(line);return false;
        }
        preset_=requestedPreset();if(!preset_)return false;
        if(!nrEnabled_)return true;
        modelSnapshot_=qualifyNr_?nrModelPack(4,4,0,0):nrModelSnapshot();
        const UINT nw=modelWidth(),nh=modelHeight();
        return privateTexture(d12,DXGI_FORMAT_R32G32_FLOAT,nw,nh,motion_)&&
            privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,(post_||deferred_)?ow_:w_,(post_||deferred_)?oh_:h_,intermediate_)&&
            (!post_||privateTexture(d12,DXGI_FORMAT_R32_FLOAT,nw,nh,postDepth_))&&
            privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrRaw_)&&
            nrGuard_.open(d12,nrRaw_.Get(),photometric_?nrPhotometricShader:guardedNrShader,photometric_?"resolve":"main")&&
            (!photometric_||(privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrProxy_)&&
                nrEncoder_.open(d12,nrRaw_.Get(),nrPhotometricShader,"encode")&&
                privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,1,1,nrWhite_)&&
                privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,1,1,nrWhiteHistory_)&&
                nrMeter_.open(d12,nrRaw_.Get(),nrPhotometricShader,"meter")))&&
            (!reduced_||(privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrSmallBase_)&&
                nrDown_.open(d12,nrRaw_.Get(),nrReducedShader,"downsample")))&&
            (!(reduced_||deferred_)||(privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrSmallAnswer_)&&
                nrResidual_.open(d12,nrRaw_.Get(),nrReducedShader,deferred_?"deferred":"residual")))&&
            (passes_!=2||(privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrRaw2_)&&
                privateTexture(d12,DXGI_FORMAT_R16G16B16A16_FLOAT,nw,nh,nrPassInput_)&&
                nrSecond_.open(d12,nrRaw2_.Get())&&nrPassClamp_.open(d12,nrRaw_.Get(),nrPhotometricShader,"clampPass")))&&
            (!qualifyNr_||openNrAudit(d12));
    }
    void setModelTuning(NVSDK_NGX_Parameter* p) const noexcept {
        const auto tuning=nrModelTuning(modelSnapshot_);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.Intensity",tuning.intensity);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Style",0u);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.LocalStructureStrength",tuning.structure);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.LocalToneStrength",tuning.tone);
        NVSDK_NGX_Parameter_SetF(p,"DLSSNR.SkinStructureStrength",tuning.skin);
        NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.UseAutoMask",1u);
    }
    static HRESULT createNR2(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources&) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.photometric_||!b.nr_||!b.nrMap_||b.nr2_||b.nrMap2_||!b.modules(true)||
               !ok(NVSDK_NGX_D3D12_AllocateParameters(&b.nrMap2_))||!b.nrMap2_||b.nrMap2_==b.nrMap_)return E_FAIL;
            auto* p=b.nrMap2_;
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",b.modelWidth());
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",b.modelHeight());
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_CreationNodeMask,1u);
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_VisibilityNodeMask,1u);
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Hint.Render.Preset",b.modelPreset_);
            b.setModelTuning(p);
            const auto result=NVSDK_NGX_D3D12_CreateFeature(list,NVSDK_NGX_Feature_Reserved18,p,&b.nr2_);
            char line[160];std::snprintf(line,sizeof(line),"hybrid_nr_model_create preset_requested=%u pass=2 result=0x%08x\r\n",b.modelPreset_,unsigned(result));note(line);
            return ok(result)&&b.nr2_&&b.nr2_!=b.nr_&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    static HRESULT createNR(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.modules(true))return E_FAIL;
            auto* d=b.transport_->device12();
            if(b.post_?!b.postGuides_.open(d,r.depth,r.motion,b.postDepth_.Get(),b.motion_.Get()):
                !b.expansion_.open(d,r.motion,b.motion_.Get()))return E_FAIL;
            auto* p=b.nrMap_;
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Enabled",1u);
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Width",b.modelWidth());NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Height",b.modelHeight());
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_CreationNodeMask,1u);
            NVSDK_NGX_Parameter_SetUI(p,NVSDK_NGX_Parameter_VisibilityNodeMask,1u);
            // Pass 281: tuning on every NR method. Classic (Moteur) had none, so the
            // driver ran with its own defaults whatever the menu showed.
            NVSDK_NGX_Parameter_SetUI(p,"DLSSNR.Hint.Render.Preset",b.modelPreset_);
            b.setModelTuning(p);
            const auto result=NVSDK_NGX_D3D12_CreateFeature(list,NVSDK_NGX_Feature_Reserved18,p,&b.nr_);
            const auto t=nrModelTuning(b.modelSnapshot_);
            char line[240];std::snprintf(line,sizeof(line),"hybrid_nr_model_create preset_requested=%u result=0x%08x creation_tuning=1 intensity=%.2f structure=%.2f tone=%.2f skin=%.2f photometric=%d model=%ux%u\r\n",
                b.modelPreset_,unsigned(result),double(t.intensity),double(t.structure),double(t.tone),double(t.skin),int(b.photometric_),b.modelWidth(),b.modelHeight());note(line);
            return ok(result)&&b.nr_&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    static HRESULT createSR(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources&) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.modules(true)||!ok(NVSDK_NGX_D3D12_AllocateParameters(&b.srMap_))||!b.srMap_||b.srMap_==b.nrMap_||(b.nrMap2_&&b.srMap_==b.nrMap2_))return E_FAIL;
            NVSDK_NGX_DLSS_Create_Params create{};
            create.Feature.InWidth=b.w_;create.Feature.InHeight=b.h_;
            create.Feature.InTargetWidth=b.ow_;create.Feature.InTargetHeight=b.oh_;
            create.Feature.InPerfQualityValue=b.perf_;
            create.InFeatureCreateFlags=NVSDK_NGX_DLSS_Feature_Flags_MVLowRes|NVSDK_NGX_DLSS_Feature_Flags_DepthInverted;
            if(!b.ldr_)create.InFeatureCreateFlags|=NVSDK_NGX_DLSS_Feature_Flags_IsHDR|NVSDK_NGX_DLSS_Feature_Flags_AutoExposure;
            NVSDK_NGX_Parameter_SetUI(b.srMap_,b.presetHint(),
                b.preset_=='K'?NVSDK_NGX_DLSS_Hint_Render_Preset_K:b.preset_=='L'?NVSDK_NGX_DLSS_Hint_Render_Preset_L:NVSDK_NGX_DLSS_Hint_Render_Preset_M);
            return ok(NGX_D3D12_CREATE_DLSS_EXT(list,1,1,&b.sr_,b.srMap_,&create))&&b.sr_&&b.sr_!=b.nr_&&(!b.nr2_||b.sr_!=b.nr2_)&&b.modules(true)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    bool recordSR(ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r,
                  ID3D12Resource* color,ID3D12Resource* out,const BackendInputs& in) {
        NVSDK_NGX_D3D12_DLSS_Eval_Params eval{};
        eval.Feature.pInColor=color;eval.Feature.pInOutput=out;
        eval.pInDepth=r.depth;eval.pInMotionVectors=r.motion;
        eval.InRenderSubrectDimensions.Width=in.width;eval.InRenderSubrectDimensions.Height=in.height;
        eval.InJitterOffsetX=in.jitterX;eval.InJitterOffsetY=in.jitterY;
        eval.InMVScaleX=in.mvScaleX;eval.InMVScaleY=in.mvScaleY;
        eval.InReset=first_||in.reset?1:0;eval.InPreExposure=eval.InExposureScale=1.f;
        eval.InFrameTimeDeltaInMsec=in.frameTimeMs;
        return ok(NGX_D3D12_EVALUATE_DLSS_EXT(list,sr_,srMap_,&eval))&&modules(true);
    }
    // Raw readback is allocated only in the standalone qualification.
    bool openNrAudit(ID3D12Device* d) noexcept {
        if(!d||!nrRaw_||nrReadback_)return false;
        const auto desc=nrRaw_->GetDesc();UINT rows=0;UINT64 rowBytes=0;
        d->GetCopyableFootprints(&desc,0,1,0,&nrLayout_,&rows,&rowBytes,&nrReadbackBytes_);
        if(rows!=desc.Height||rowBytes!=desc.Width*8||!nrReadbackBytes_||nrReadbackBytes_>64ull*1024*1024)return false;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=nrReadbackBytes_;
        b.Height=b.DepthOrArraySize=b.MipLevels=b.SampleDesc.Count=1;b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        return SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(nrReadback_.GetAddressOf())))&&
            (passes_!=2||SUCCEEDED(d->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_COPY_DEST,
                nullptr,IID_PPV_ARGS(nrFirstReadback_.GetAddressOf()))));
    }
    bool copyRawNr(ID3D12GraphicsCommandList* l,ID3D12Resource* raw,bool firstPass=false) noexcept {
        if(!qualifyNr_)return true;
        auto* readback=firstPass?nrFirstReadback_.Get():nrReadback_.Get();
        if(!l||!raw||!readback)return false;
        D3D12_TEXTURE_COPY_LOCATION src{},dst{};src.pResource=raw;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
        dst.pResource=readback;dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=nrLayout_;
        transition(l,raw,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
        l->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
        transition(l,raw,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        return true;
    }
    bool auditRawNr(bool reset) {
        if(!nrReadback_||!nrRaw_||nrAuditFrame_>=12)return false;
        const auto desc=nrRaw_->GetDesc();const size_t count=size_t(desc.Width)*desc.Height;
        std::vector<std::uint16_t> current(count*4);
        auto readPixels=[&](ID3D12Resource* buffer){
            if(!buffer)return false;
            void* mapped=nullptr;D3D12_RANGE read{0,SIZE_T(nrReadbackBytes_)},written{0,0};
            if(FAILED(buffer->Map(0,&read,&mapped)))return false;
            if(!mapped){buffer->Unmap(0,&written);return false;}
            for(UINT y=0;y<desc.Height;++y)std::memcpy(current.data()+size_t(y)*size_t(desc.Width)*4,
                static_cast<const unsigned char*>(mapped)+nrLayout_.Offset+size_t(y)*nrLayout_.Footprint.RowPitch,size_t(desc.Width)*8);
            buffer->Unmap(0,&written);return true;
        };
        if(passes_==2){
            NrMetrics first{};
            if(!readPixels(nrFirstReadback_.Get())||!nrMetrics(current,{},unsigned(desc.Width),desc.Height,0,false,true,first)||!first.lit)return false;
        }
        if(!readPixels(nrReadback_.Get()))return false;
        const bool compare=nrAuditFrame_%3!=0;
        const unsigned shift=nrAuditFrame_>=10?(post_?15u:10u):0u;
        NrMetrics m{};
        if(!nrMetrics(current,nrPrior_,unsigned(desc.Width),desc.Height,shift,compare,true,m)||!m.lit)return false;
        if(!writeNrTemporalTrace("hybrid_nr_temporal_raw frame=%u reset=%u pixels=%zu invalid=0 nonzero=%zu bright=%zu compare=%u changed=%zu mean_micro=%llu max_micro=%llu\n",
            nrAuditFrame_,(!continuousNr_||reset)?1u:0u,count,m.lit,m.bright,compare?1u:0u,m.changed,m.meanMicro,m.maxMicro))return false;
        nrPrior_.swap(current);++nrAuditFrame_;return true;
    }
    bool recordNR(ID3D12GraphicsCommandList* list,ID3D12Resource* color,ID3D12Resource* depth,
                  ID3D12Resource* out,const BackendInputs& in) {
        const UINT nw=modelWidth(),nh=modelHeight();
        const float sx=guideScale(in.mvScaleX,w_,nw),sy=guideScale(in.mvScaleY,h_,nh);
        if(!std::isfinite(sx)||!std::isfinite(sy))return false;
        auto* p=nrMap_;
        ID3D12Resource* modelInput=color;
        // Keep raw NR pixels out of the SR history / presented image.
        const auto settings=nrGuardParameters(guardSnapshot_);
        if(!runNr())return false;
        auto* raw=nrRaw_.Get();
        auto* device=transport_->device12();
        if(!raw||raw==color||raw==out)return false;
        if(photometric_){
            auto* proxy=nrProxy_.Get();
            if(!proxy||proxy==raw||proxy==color||proxy==out)return false;
            auto* white=nrWhite_.Get();if(!white)return false;
            const auto photo=nrPhotoControls(photoSnapshot_);
            transition(list,white,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            if(!nrMeter_.record(device,list,color,raw,white,settings,whiteHistoryValid_?nrWhiteHistory_.Get():nullptr,
                                photo,NrGrid::meter,whiteHistoryValid_?1.f:0.f))return false;
            transition(list,white,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            transition(list,proxy,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            // A separate descriptor heap/PSO prevents CPU overwriting
            // descriptors still needed by the queued encode dispatch.
            if(!nrEncoder_.record(device,list,color,raw,proxy,settings,white,photo))return false;
            transition(list,proxy,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            modelInput=proxy;
            // Exact keys/types seen in the pinned community implementation.
            // Explicit experimental defaults; no speculative exposure ABI.
        }
        auto evaluateModel=[&](NVSDK_NGX_Parameter* map,NVSDK_NGX_Handle* feature,ID3D12Resource* input,
                                  ID3D12Resource* result,NrHdrGuard12& poison){
            if(!map||!feature||!input||!result||input==result)return false;
            transition(list,result,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            if(!poison.poison(device,list,result))return false;
            NVSDK_NGX_Parameter_SetD3d12Resource(map,"DLSSNR.Color",input);
            NVSDK_NGX_Parameter_SetD3d12Resource(map,"DLSSNR.Depth",depth);
            NVSDK_NGX_Parameter_SetD3d12Resource(map,"DLSSNR.MVec",motion_.Get());
            NVSDK_NGX_Parameter_SetD3d12Resource(map,"DLSSNR.Output",result);
            NVSDK_NGX_Parameter_SetUI(map,"DLSSNR.Enabled",1u);
            NVSDK_NGX_Parameter_SetUI(map,"DLSSNR.DepthInverted",1u);
            // Pass 278: live NR keeps its temporal history (reset on the first frame,
            // camera cuts, pauses and setting changes). Resetting every frame made
            // colours flicker in the 2026-12-15 trial. The private qualification
            // keeps its reset-only mode unless it asks for continuous history.
            NVSDK_NGX_Parameter_SetUI(map,"DLSSNR.Reset",((qualifyNr_&&!continuousNr_)||first_||in.reset)?1u:0u);
            NVSDK_NGX_Parameter_SetF(map,"DLSSNR.MVecScaleX",sx);
            NVSDK_NGX_Parameter_SetF(map,"DLSSNR.MVecScaleY",sy);
            setModelTuning(map);
            probeRegions(map,nw,nh);
            if(!ok(NVSDK_NGX_D3D12_EvaluateFeature(list,feature,map,nullptr))||!modules(true))return false;
            transition(list,result,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            return true;
        };
        if(!evaluateModel(p,nr_,modelInput,raw,nrGuard_))return false;
        if(passes_==2){
            if(!copyRawNr(list,raw,true))return false;
            auto* next=nrPassInput_.Get();auto* answer=nrRaw2_.Get();
            if(!next||!answer||!photometric_||!nr2_||nr2_==nr_||!nrMap2_||nrMap2_==p)return false;
            transition(list,next,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            if(!nrPassClamp_.record(device,list,modelInput,raw,next,settings))return false;
            transition(list,next,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            if(!evaluateModel(nrMap2_,nr2_,next,answer,nrSecond_))return false;
            raw=answer;
        }
        return copyRawNr(list,raw)&&nrGuard_.record(device,list,color,raw,out,settings,photometric_?nrWhite_.Get():nullptr,nrPhotoControls(photoSnapshot_));
    }
    bool runNr() const noexcept {
        return nrEnabled_ && nrGuardParameters(guardSnapshot_).strength!=0.f&&nrTransferActive(photometric_,photoSnapshot_);
    }
    static HRESULT recordFirst(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.current_||(b.nrEnabled_&&!b.nr_)||!b.sr_||!b.modules(true))return E_FAIL;
            const auto& in=*b.current_;
            if(!b.runNr())return b.recordSR(list,r,r.color,r.output,in)?S_OK:E_FAIL;
            auto* mid=b.deferred_?b.nrSmallAnswer_.Get():b.intermediate_.Get();
            transition(list,mid,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
            const bool good=b.post_?b.recordSR(list,r,r.color,mid,in):
                b.expansion_.record(list,b.motion_.Get(),b.w_,b.h_)&&b.recordNR(list,r.color,r.depth,mid,in);
            if(!good)return E_FAIL;
            transition(list,mid,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
            return S_OK;
        }catch(...){return E_FAIL;}
    }
    static HRESULT recordSecond(void* self,ID3D12GraphicsCommandList* list,const HybridTransport::Resources& r) noexcept {
        auto& b=*static_cast<HybridPreBackend*>(self);
        try {
            if(!b.current_||!b.nr_||!b.sr_||!b.modules(true))return E_FAIL;
            const auto& in=*b.current_;auto* mid=b.intermediate_.Get();
            if(b.deferred_){
                auto* d=b.transport_->device12();auto* answer=b.nrSmallAnswer_.Get();
                if(!d||!answer||!std::isfinite(in.rasterX)||!std::isfinite(in.rasterY)||std::abs(in.rasterX)>.5f||std::abs(in.rasterY)>.5f)return E_FAIL;
                transition(list,mid,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                if(!b.recordSR(list,r,r.color,mid,in))return E_FAIL;
                transition(list,mid,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                return b.nrResidual_.record(d,list,mid,r.color,r.output,nrGuardParameters(b.guardSnapshot_),answer,
                    NrPhotoControls{in.rasterX,in.rasterY,0.f},NrGrid::residual)?S_OK:E_FAIL;
            }
            if(b.reduced_){
                auto* d=b.transport_->device12();auto* base=b.nrSmallBase_.Get();auto* answer=b.nrSmallAnswer_.Get();
                const auto settings=nrGuardParameters(b.guardSnapshot_);
                if(!d||!base||!answer)return E_FAIL;
                transition(list,base,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                if(!b.nrDown_.record(d,list,mid,b.nrRaw_.Get(),base,settings,nullptr,nrPhotoControls(),NrGrid::downsample))return E_FAIL;
                transition(list,base,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                if(!b.postGuides_.record(list,b.postDepth_.Get(),b.motion_.Get(),b.modelWidth(),b.modelHeight(),in.rasterX,in.rasterY))return E_FAIL;
                transition(list,answer,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
                if(!b.recordNR(list,base,b.postDepth_.Get(),answer,in))return E_FAIL;
                transition(list,answer,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
                return b.nrResidual_.record(d,list,mid,base,r.output,settings,answer,nrPhotoControls(),NrGrid::residual)?S_OK:E_FAIL;
            }
            if(b.post_)return b.postGuides_.record(list,b.postDepth_.Get(),b.motion_.Get(),b.ow_,b.oh_,in.rasterX,in.rasterY)&&
                b.recordNR(list,mid,b.postDepth_.Get(),r.output,in)?S_OK:E_FAIL;
            return b.recordSR(list,r,mid,r.output,in)?S_OK:E_FAIL;
        }catch(...){return E_FAIL;}
    }
    HybridTransport* transport_{};ComPtr<ID3D11DeviceContext> context_;
    ComPtr<ID3D12Resource> motion_,intermediate_,postDepth_,nrRaw_,nrProxy_,nrWhite_,nrWhiteHistory_,nrSmallBase_,nrSmallAnswer_,nrRaw2_,nrPassInput_;NrMotionExpand12 expansion_;PostGuides12 postGuides_;NrHdrGuard12 nrGuard_,nrEncoder_,nrMeter_,nrDown_,nrResidual_,nrSecond_,nrPassClamp_;
    fc4::VerifiedFile srPin_,nrPin_,warpPin_;fs::path srPath_,nrPath_,warpPath_;std::wstring directory_,data_;
    std::string project_;const wchar_t* paths_[1]{};NVSDK_NGX_FeatureCommonInfo common_{};
    NVSDK_NGX_Parameter* nrMap_{},*srMap_{},*warpMap_{},*nrMap2_{};NVSDK_NGX_Handle* nr_{},*sr_{},*warp_{},*nr2_{};
    alignas(16) std::array<std::array<float,16>,4> warpMatrices_{};
    unsigned warpFrame_{},warpPendingFrame_{};bool warpDiscovered_{};
    ComPtr<ID3D12Resource> nrReadback_,nrFirstReadback_;D3D12_PLACED_SUBRESOURCE_FOOTPRINT nrLayout_{};
    UINT64 nrReadbackBytes_{};unsigned nrAuditFrame_{};std::vector<std::uint16_t> nrPrior_;
    bool qualifyNr_{},continuousNr_{},photometric_{},reduced_{},deferred_{},whiteHistoryValid_{};
    NVSDK_NGX_PerfQuality_Value perf_{NVSDK_NGX_PerfQuality_Value_MaxQuality};
    unsigned modelPreset_{},passes_{1};
    std::uint32_t guardSnapshot_{UINT32_MAX},modelSnapshot_{UINT32_MAX},photoSnapshot_{UINT32_MAX};
    const BackendInputs* current_{};UINT w_{},h_{},ow_{},oh_{};
    char preset_{};bool ldr_{},post_{},nrEnabled_{true},nrStaged_{},warpStaged_{},attempted_{},session_{},ready_{},broken_{},first_{true};
};
}
// Only the explicit experimental proxy selects these. Ownership is process lifetime,
// same convention as createBackend in the established direct route.
Backend* createHybridPreBackend(bool ldr,bool photometric,unsigned modelPreset,bool deferred,unsigned passes) noexcept {return new(std::nothrow) HybridPreBackend(ldr,false,true,false,false,photometric,false,modelPreset,deferred,passes);}
Backend* createHybridPostBackend(bool ldr,bool photometric,bool reduced,unsigned modelPreset,unsigned passes) noexcept {return new(std::nothrow) HybridPreBackend(ldr,true,true,false,false,photometric,reduced,modelPreset,false,passes);}
Backend* createHybridSrBackend(bool ldr) noexcept {return new(std::nothrow) HybridPreBackend(ldr,false,false);}
Backend* createHybridNrTemporalQualification(bool post,bool continuous,bool photometric,unsigned modelPreset,unsigned passes,bool deferred) noexcept {
    return new(std::nothrow) HybridPreBackend(false,post,true,true,continuous,photometric,false,modelPreset,deferred,passes);
}
bool finishHybridQualification(Backend* backend,ID3D11DeviceContext* c) noexcept {
    auto* candidate=dynamic_cast<HybridPreBackend*>(backend);
    return candidate&&candidate->finishQualification(c);
}
}
