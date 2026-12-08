#include "camera_capture.hpp"
#include "native_upload_mirror.hpp"
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <dxgi.h>
#include <cstring>
#include <cmath>
#include <cstdio>
#include <string>
#include <new>
#include <type_traits>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
bool reflectCameraProjectionStage(const void* data,SIZE_T bytes,CameraLayout& out,bool geometry,bool domain,ShaderReflectionScope* shared) noexcept {
    ShaderReflectionScope local(data,bytes);
    auto* r=shaderReflection(data,bytes,16*1024*1024,shared,local);
    if(!r)return false;
    D3D11_SHADER_DESC sd{};D3D11_SHADER_INPUT_BIND_DESC bd{};
    constexpr char provider[]="CViewportShaderParameterProvider";
    if(FAILED(r->GetDesc(&sd))||D3D11_SHVER_GET_TYPE(sd.Version)!=(domain?D3D11_SHVER_DOMAIN_SHADER:geometry?D3D11_SHVER_GEOMETRY_SHADER:D3D11_SHVER_VERTEX_SHADER)||
       FAILED(r->GetResourceBindingDescByName(provider,&bd))||bd.Type!=D3D_SIT_CBUFFER||
       bd.BindCount!=1||bd.BindPoint>=D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT)return false;
    auto* cb=r->GetConstantBufferByName(provider);D3D11_SHADER_BUFFER_DESC desc{};
    if(!cb||FAILED(cb->GetDesc(&desc))||desc.Type!=D3D_CT_CBUFFER||desc.Size<64||desc.Size>65536)return false;
    // Capture only explicitly named, used 4x4 float variables. Optional
    // variables must have independent valid reflected ranges; never guess offsets.
    auto field=[&](const char* name,UINT& offset,UINT& storage,bool requireUsed=true){
        auto* var=cb->GetVariableByName(name);D3D11_SHADER_VARIABLE_DESC vd{};
        if(!var||FAILED(var->GetDesc(&vd))||vd.Size!=64||vd.StartOffset%16||vd.StartOffset>desc.Size-64||(requireUsed&&!(vd.uFlags&D3D_SVF_USED)))return false;
        auto* type=var->GetType();D3D11_SHADER_TYPE_DESC td{};
        if(!type||FAILED(type->GetDesc(&td))||td.Type!=D3D_SVT_FLOAT||td.Rows!=4||td.Columns!=4||td.Elements||td.Members||
           (td.Class!=D3D_SVC_MATRIX_ROWS&&td.Class!=D3D_SVC_MATRIX_COLUMNS))return false;
        offset=vd.StartOffset;storage=td.Class==D3D_SVC_MATRIX_ROWS?2u:3u;return true;
    };
    CameraLayout proposed{};proposed.slot=bd.BindPoint;proposed.bytes=desc.Size;
    // FC4's audited b0 layout, distinct from the legacy synthetic/FC5-like
    // convention. A declared field may be uninitialized when not USED.
    if(desc.Size==928&&bd.BindPoint==0){
        UINT vpOff=0,vpStorage=0;
        bool currentUsed=field("_ViewRotProjectionMatrix",vpOff,vpStorage)&&vpOff==704&&vpStorage==3;
        bool viewProjUsed=field("_ViewProjectionMatrix",vpOff,vpStorage)&&vpOff==640&&vpStorage==3;
        if((geometry||domain)?!currentUsed:(!currentUsed&&!viewProjUsed))return false;
        if(!field("_ProjectionMatrix",proposed.offset,proposed.storage,false)||proposed.offset!=480||proposed.storage!=3)return false;
        const char* exactNames[]{"_InvProjectionMatrix","_ViewRotProjectionMatrix","_ViewRotProjectionMatrix_Previous"};
        constexpr UINT expected[]{352,704,768};
        for(unsigned i=0;i<3;++i){
            if(!field(exactNames[i],proposed.extraOffset[i],proposed.extraStorage[i],false)||proposed.extraOffset[i]!=expected[i]||proposed.extraStorage[i]!=3)return false;
            UINT off=0,storage=0;if(field(exactNames[i],off,storage))proposed.usedMask|=1u<<(i+1);
        }
        UINT off=0,storage=0;if(field("_ProjectionMatrix",off,storage))proposed.usedMask|=1;
        // Each optional field is independently checked against exact RDEF.
        // A missing ancillary vector must not suppress the valid matrices.
        for(unsigned i=0;i<fullCameraFieldCount;++i){
            const auto& f=fullCameraFields[i];auto* var=cb->GetVariableByName(f.name);
            D3D11_SHADER_VARIABLE_DESC vd{};D3D11_SHADER_TYPE_DESC td{};
            if(!var||FAILED(var->GetDesc(&vd))||vd.StartOffset!=f.offset||vd.Size!=f.words*4||
               !var->GetType()||FAILED(var->GetType()->GetDesc(&td))||td.Type!=D3D_SVT_FLOAT||td.Elements||td.Members||
               (i<3?(td.Class!=D3D_SVC_MATRIX_COLUMNS||td.Rows!=4||td.Columns!=4):
                     (td.Class!=D3D_SVC_VECTOR||td.Rows!=1||td.Columns!=f.words))){
                continue;
            }
            proposed.fullPresentMask|=1u<<i;
            if(vd.uFlags&D3D_SVF_USED)proposed.fullUsedMask|=1u<<i;
        }
        proposed.fullLayout=proposed.fullPresentMask!=0;
        // Reflect the exact position output; never assume o0. Disassemble
        // only matching FC4-layout vertex shaders, retaining a small bitset.
        proposed.positionDependencies.failure=PositionFailure::limit;
        if(bytes<=1024*1024){
            unsigned position=32,found=0,previous=32,previousFound=0;
            for(UINT i=0;i<sd.OutputParameters;++i){
                D3D11_SIGNATURE_PARAMETER_DESC sig{};
                if(FAILED(r->GetOutputParameterDesc(i,&sig))){if(geometry||domain)return false;continue;}
                // The narrow GS route must not emit to another stream,
                // select a viewport/array slice or alter clipping outputs.
                if((geometry||domain)&&(sig.Stream!=0||
                   (sig.SystemValueType!=D3D_NAME_POSITION&&sig.SystemValueType!=D3D_NAME_UNDEFINED&&
                    !(domain&&sig.SystemValueType==D3D_NAME_CLIP_DISTANCE&&sig.SemanticName&&
                      !_stricmp(sig.SemanticName,"SV_ClipDistance")&&sig.SemanticIndex<=1&&
                      sig.ComponentType==D3D_REGISTER_COMPONENT_FLOAT32))||
                   (sig.SystemValueType==D3D_NAME_POSITION&&
                    (sig.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||sig.Mask!=15))))return false;
                if(sig.SystemValueType==D3D_NAME_POSITION&&sig.Mask==15){
                    position=sig.Register;++found;
                }
                if(sig.SemanticName&&std::string_view(sig.SemanticName)=="TEXCOORD"&&sig.SemanticIndex==3&&
                   sig.SystemValueType==D3D_NAME_UNDEFINED&&sig.ComponentType==D3D_REGISTER_COMPONENT_FLOAT32&&
                   (sig.Mask&7)==7){previous=sig.Register;++previousFound;}
            }
            proposed.positionDependencies.failure=(found==1&&position<32)?PositionFailure::disassembly:PositionFailure::signature;
            ComPtr<ID3DBlob> assembly;
            if(found==1&&position<32&&SUCCEEDED(D3DDisassemble(data,bytes,0,nullptr,assembly.GetAddressOf()))&&assembly&&assembly->GetBufferSize()<=1024*1024){
                std::string_view code(static_cast<const char*>(assembly->GetBufferPointer()),assembly->GetBufferSize());
                if(!code.empty()&&code.back()=='\0')code.remove_suffix(1);
                proposed.positionDependencies=analyzePositionDependencies(code,position,previousFound==1?previous:32,geometry,domain);
                proposed.motionVaryingCandidate=previousMotionVaryingCandidate(proposed.positionDependencies);
                proposed.positionDependencies.headerClass=position_detail::headerClass(code);
            }
        }
        proposed.positionDependencies.reflectedMajor=D3D11_SHVER_GET_MAJOR(sd.Version);
        proposed.positionDependencies.reflectedMinor=D3D11_SHVER_GET_MINOR(sd.Version);
        if(geometry||domain){
            constexpr auto rows=std::uint64_t(15)<<44;
            constexpr auto allowed=rows|(std::uint64_t(1)<<6)|(std::uint64_t(1)<<8);
            constexpr auto changed=rows|(std::uint64_t(1)<<53);
            constexpr unsigned fields=(1u<<0)|(1u<<1)|(1u<<8)|(1u<<9)|(1u<<11);
            const auto& deps=proposed.positionDependencies;
            if((proposed.fullPresentMask&fields)!=fields||!deps.available||
               (geometry&&(!deps.emittedVertices||(deps.commonEmittedRows&rows)!=rows))||
               (deps.cb0Rows&rows)!=rows||(deps.cb0Rows&~allowed)||
               (domain?!invariantDomainOutputs(deps):bool(deps.otherOutputRows&changed)))return false;
        }
        proposed.layoutKind=1;out=proposed;return true;
    }
    if(geometry||domain||!field("ProjectionMatrix",proposed.offset,proposed.storage))return false;
    proposed.usedMask=1;
    const char* names[]{"InvProjectionMatrix","ViewRotProjectionMatrix","ViewRotProjectionMatrix_Previous"};
    for(unsigned i=0;i<3;++i){
        UINT off=0,storage=0;if(!field(names[i],off,storage))continue;
        auto overlaps=[&](UINT x){return off<x+64&&x<off+64;};
        if(overlaps(proposed.offset))return false;
        for(unsigned j=0;j<i;++j)if(proposed.extraStorage[j]&&overlaps(proposed.extraOffset[j]))return false;
        proposed.extraOffset[i]=off;proposed.extraStorage[i]=storage;proposed.usedMask|=1u<<(i+1);
    }
    out=proposed;return true;
}
}
bool reflectCameraProjection(const void* data,SIZE_T bytes,CameraLayout& out,ShaderReflectionScope* shared) noexcept {
    return reflectCameraProjectionStage(data,bytes,out,false,false,shared);
}
bool reflectGeometryCameraProjection(const void* data,SIZE_T bytes,CameraLayout& out,ShaderReflectionScope* shared) noexcept {
    // Never leave stale positive metadata on a failed stage analysis.
    out={};
    return reflectCameraProjectionStage(data,bytes,out,true,false,shared);
}
bool reflectDomainCameraProjection(const void* data,SIZE_T bytes,CameraLayout& out,ShaderReflectionScope* shared) noexcept {
    out={};
    return reflectCameraProjectionStage(data,bytes,out,false,true,shared);
}
template<class Shader>
size_t RasterCameraRegistry<Shader>::bucket(Shader* shader) noexcept {
    auto x=reinterpret_cast<std::uintptr_t>(shader)>>4;
    x^=x>>12;x^=x>>24;
    return static_cast<size_t>(x)&(capacity-1);
}
template<class Shader>
bool RasterCameraRegistry<Shader>::registerShader(Shader* shader,const void* bytes,SIZE_T size,const Digest& digest,ShaderReflectionScope* shared) noexcept {
    if(!shader||digest[64])return false;
    for(unsigned i=0;i<64;++i)if(!((digest[i]>='0'&&digest[i]<='9')||
        (digest[i]>='a'&&digest[i]<='f')))return false;
    CameraLayout layout{};
    if constexpr(std::is_same_v<Shader,ID3D11DomainShader>){
        if(!reflectDomainCameraProjection(bytes,size,layout,shared))return false;
    }else if(!reflectGeometryCameraProjection(bytes,size,layout,shared))return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if(!entries_)entries_.reset(new(std::nothrow) Registry{});
    if(!entries_)return false;
    const auto start=bucket(shader);
    for(size_t i=0;i<capacity;++i){
        auto& e=(*entries_)[(start+i)&(capacity-1)];
        if(e.shader.Get()==shader)return e.digest==digest;
        if(!e.shader){e.shader=shader;e.layout=layout;e.digest=digest;return true;}
    }
    return false;
}
template<class Shader>
bool RasterCameraRegistry<Shader>::lookup(Shader* shader,CameraLayout& layout,Digest& digest) noexcept {
    layout={};digest={};
    if(!shader)return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if(!entries_)return false;
    const auto start=bucket(shader);
    for(size_t i=0;i<capacity;++i){
        const auto& e=(*entries_)[(start+i)&(capacity-1)];
        if(!e.shader)return false;
        if(e.shader.Get()==shader){layout=e.layout;digest=e.digest;return true;}
    }
    return false;
}
template<class Shader>
ComPtr<ID3D11Buffer> RasterCameraRegistry<Shader>::boundSource(ID3D11DeviceContext* c,Digest& digest,ComPtr<Shader>* exactShader) noexcept {
    digest={};if(exactShader)exactShader->Reset();
    if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return {};
    ComPtr<Shader> shader;
    if constexpr(std::is_same_v<Shader,ID3D11DomainShader>){
        // A DS source is relevant to this candidate route only when it
        // is the final raster stage, with an actual paired HS.
        ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11GeometryShader> gs;
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        if(!hs||gs)return {};
        c->DSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    }else c->GSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    CameraLayout layout{};Digest identity{};
    if(!lookup(shader.Get(),layout,identity))return {};
    ComPtr<ID3D11DeviceContext1> c1;
    if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return {};
    ComPtr<ID3D11Buffer> cb;UINT first{},count{};
    if constexpr(std::is_same_v<Shader,ID3D11DomainShader>)
        c1->DSGetConstantBuffers1(0,1,cb.GetAddressOf(),&first,&count);
    else c1->GSGetConstantBuffers1(0,1,cb.GetAddressOf(),&first,&count);
    if(!cb||first||count<60)return {};
    D3D11_BUFFER_DESC d{};cb->GetDesc(&d);
    // A reflected raster source is only a candidate. The private CPU mirror
    // must independently attest its fresh full upload before substitution.
    if(!nativeUploadDescriptor(d,960,true))return {};
    digest=identity;if(exactShader)*exactShader=shader;return cb;
}
template<class Shader>
void RasterCameraRegistry<Shader>::reset() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);entries_.reset();
}
template class RasterCameraRegistry<ID3D11GeometryShader>;
template class RasterCameraRegistry<ID3D11DomainShader>;
size_t CameraCapture::bucket(ID3D11VertexShader* shader) noexcept {
    auto x=reinterpret_cast<std::uintptr_t>(shader)>>4;
    x^=x>>12;x^=x>>24;
    return static_cast<size_t>(x)&(registryCapacity-1);
}
const CameraCapture::Entry* CameraCapture::findLocked(ID3D11VertexShader* shader) const noexcept {
    if(!shader||!registry_)return nullptr;
    const auto start=bucket(shader);
    for(size_t i=0;i<registryCapacity;++i){
        const auto& e=(*registry_)[(start+i)&(registryCapacity-1)];
        if(!e.shader)return nullptr;
        if(e.shader.Get()==shader)return &e;
    }
    return nullptr;
}
void CameraCapture::registerShader(ID3D11VertexShader* shader,CameraLayout layout,const Digest& digest) noexcept {
    if(!shader||!digest[0])return;
    std::lock_guard<std::mutex> lock(mutex_);
    if(!registry_)registry_.reset(new(std::nothrow) Registry{});
    if(!registry_){++registryDropped_;return;}
    const auto start=bucket(shader);
    for(size_t i=0;i<registryCapacity;++i){
        auto& e=(*registry_)[(start+i)&(registryCapacity-1)];
        if(e.shader.Get()==shader)return;
        if(!e.shader){e.shader=shader;e.layout=layout;e.digest=digest;++registered_;return;}
    }
    ++registryDropped_;
}
bool CameraCapture::matchesLiveCamera(ID3D11DeviceContext* c) noexcept {
    if(!c)return false;
    ComPtr<ID3D11VertexShader> shader;c->VSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    if(!shader)return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if(const auto* found=findLocked(shader.Get())){
        const auto& e=*found;
        constexpr auto rows=(std::uint64_t(15)<<44)|(std::uint64_t(1)<<6)|(std::uint64_t(1)<<8);
        constexpr unsigned fields=(1u<<0)|(1u<<1)|(1u<<8)|(1u<<9)|(1u<<11);
        return std::string_view(e.digest.data(),64)=="79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586"&&
            e.layout.layoutKind==1&&e.layout.bytes==928&&e.layout.slot==0&&
            (e.layout.fullPresentMask&fields)==fields&&e.layout.positionDependencies.available&&e.layout.positionDependencies.cb0Rows==rows;
    }
    return false;
}
unsigned CameraCapture::geometryCandidate(ID3D11DeviceContext* c,char (&sha)[65]) noexcept {
    if(!c){std::memset(sha,0,sizeof(sha));return 0;}
    ComPtr<ID3D11VertexShader> shader;c->VSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    return geometryCandidateForShader(shader.Get(),sha);
}
unsigned CameraCapture::geometryCandidateForShader(ID3D11VertexShader* shader,char (&sha)[65],bool* stableVaryings,GeometryRefusal* refusal) noexcept {
    if(stableVaryings)*stableVaryings=false;
    if(refusal)*refusal=GeometryRefusal::none;
    auto refuse=[&](GeometryRefusal reason) noexcept {if(refusal)*refusal=reason;return 0u;};
    std::memset(sha,0,sizeof(sha));
    if(!shader)return refuse(GeometryRefusal::missingShader);
    std::lock_guard<std::mutex> lock(mutex_);
    constexpr auto rotRows=std::uint64_t(15)<<44;
    constexpr auto allowed=rotRows|(std::uint64_t(1)<<6)|(std::uint64_t(1)<<8);
    constexpr unsigned fields=(1u<<0)|(1u<<1)|(1u<<8)|(1u<<9)|(1u<<11);
    if(const auto* found=findLocked(shader)){
        const auto& e=*found;
        const auto& l=e.layout;const auto& p=l.positionDependencies;
        if(l.layoutKind!=1||l.slot||l.bytes!=928||(l.fullPresentMask&fields)!=fields)return refuse(GeometryRefusal::layout);
        if(!p.available)return refuse(GeometryRefusal::dependencyAnalysis);
        if((p.cb0Rows&rotRows)!=rotRows)return refuse(GeometryRefusal::missingProjectionRows);
        // Exact CI434 water candidate: row 3 is camera direction/FOV,
        // not a projection coefficient. The jitter upload changes only
        // rows 44/45 and 53; row 3 and all other source fields stay intact.
        // Require the complete audited row set and digest. Other shaders
        // with additional dependencies still fail closed. This only
        // admits a VS candidate, not a new motion-pair or raster policy.
        constexpr auto waterRows=rotRows|(std::uint64_t(1)<<3)|(std::uint64_t(1)<<8);
        const bool water=std::string_view(e.digest.data(),64)=="131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c"&&
            p.cb0Rows==waterRows;
        // Exact grass variants from the private blocking-shader audit:
        // cb0[39].xyz is the unmodified world-space viewpoint used for
        // deformation fade. Both finish with the same four projection
        // dot products. Retain complete parser and digest checks.
        constexpr auto grassRows=rotRows|(std::uint64_t(1)<<8)|(std::uint64_t(1)<<39);
        const auto digest=std::string_view(e.digest.data(),64);
        const bool grass=(digest=="3f49c39d252c2ce56947d3644c59bb2f38905466753c51776deec07ba0902c3a"||
                          digest=="e843e8366e02bd75610eeacee9ef1f136ba272e52b4aaea71e4ccbe8347c1889")&&
            p.cb0Rows==grassRows;
        if((p.cb0Rows&~allowed)&&!water&&!grass)return refuse(GeometryRefusal::additionalRows);
        const bool exact=std::string_view(e.digest.data(),64)=="79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586"&&p.cb0Rows==allowed;
        std::memcpy(sha,e.digest.data(),65);
        constexpr auto patchedRows=(std::uint64_t(15)<<44)|(std::uint64_t(1)<<53);
        if(stableVaryings)*stableVaryings=(p.otherOutputRows&patchedRows)==0;
        return exact?1u:(l.motionVaryingCandidate?3u:2u);
    }
    return refuse(GeometryRefusal::unregistered);
}
HRESULT CameraCapture::arm(UINT width,UINT height,bool nativeExtent,UINT sampleStride,bool compareUploads) noexcept {
    if(everArmed_)return E_UNEXPECTED;
    if(!sampleStride||sampleStride>120||(!nativeExtent&&sampleStride!=1)||(width==0)!=(height==0)||width>16384||height>16384||(nativeExtent&&(!width||width<64||height<64)))return E_INVALIDARG;
    expectedWidth_=width;expectedHeight_=height;nativeExtent_=nativeExtent;sampleStride_=sampleStride;nextSampleInterval_=1;
    compareUploads_=compareUploads;armed_=everArmed_=true;interval_=1;return S_OK;
}
void CameraCapture::watchUpload(ID3D11Buffer* buffer,const D3D11_BUFFER_DESC& desc,UINT first,Sample& sample) noexcept {
    if(!compareUploads_||sample.row.layoutKind!=1||sample.row.bufferBytes<928||
       desc.Usage!=D3D11_USAGE_DYNAMIC||desc.BindFlags!=D3D11_BIND_CONSTANT_BUFFER||
       desc.CPUAccessFlags!=D3D11_CPU_ACCESS_WRITE||desc.MiscFlags)return;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    UploadWatch* empty=nullptr;
    for(auto& w:uploadWatches_){
        if(!w.buffer){if(!empty)empty=&w;continue;}
        if(w.buffer.Get()!=buffer)continue;
        if(w.snapshot.offset!=UINT64(first)*16||w.bytes!=desc.ByteWidth){
            w.snapshot.Invalidate();w.snapshot.offset=UINT64(first)*16;w.bytes=desc.ByteWidth;
        }else if(w.snapshot.Fresh(interval_,GetCurrentThreadId())){
            std::memcpy(sample.uploadBytes.data(),w.snapshot.rows.data(),sample.uploadBytes.size());
            sample.uploadComparison=1;
        }
        return;
    }
    if(empty){empty->buffer=buffer;empty->bytes=desc.ByteWidth;empty->snapshot.offset=UINT64(first)*16;watchingUploads_=true;}
}
void CameraCapture::uploadMap(ID3D11Resource* resource,UINT sub,D3D11_MAP type,const D3D11_MAPPED_SUBRESOURCE* data,bool owner) noexcept {
    if(!watchingUploads_.load()||!resource||sub)return;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    for(auto& w:uploadWatches_)if(w.buffer&&static_cast<ID3D11Resource*>(w.buffer.Get())==resource){
        if(uploadMaps_<1000000)++uploadMaps_;
        if(!owner||!armed_||interval_<nextSampleInterval_||count_>=samples_.size()||
           inInterval_>=2||type!=D3D11_MAP_WRITE_DISCARD||!data||!data->pData){
            w.snapshot.Invalidate();if(uploadRejected_<1000000)++uploadRejected_;return;
        }
        // Diagnostic only: compare the exact 928-byte reflected range with
        // the existing GPU readback. Do not assume every byte was initialized.
        w.snapshot.Begin(data->pData,0,w.bytes,w.bytes,true,GetCurrentThreadId(),interval_,true);
        return;
    }
}
void CameraCapture::uploadBeforeUnmap(ID3D11Resource* resource,UINT sub,bool owner) noexcept {
    if(!watchingUploads_.load()||!resource||sub)return;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    for(auto& w:uploadWatches_)if(w.buffer&&static_cast<ID3D11Resource*>(w.buffer.Get())==resource){
        if(!owner||!armed_){w.snapshot.Invalidate();return;}
        if(w.snapshot.End(GetCurrentThreadId(),interval_)&&uploadCopies_<1000000)++uploadCopies_;
        return;
    }
}
void CameraCapture::uploadAfterUnmap(ID3D11Resource* resource,UINT sub,bool owner) noexcept {
    if(!watchingUploads_.load()||!resource||sub)return;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    for(auto& w:uploadWatches_)if(w.buffer&&static_cast<ID3D11Resource*>(w.buffer.Get())==resource){
        if(!owner||!armed_){w.snapshot.Invalidate();return;}
        if(w.snapshot.Publish(GetCurrentThreadId(),interval_)&&uploadPublished_<1000000)++uploadPublished_;
        return;
    }
}
void CameraCapture::clearUploads() noexcept {
    watchingUploads_=false;
    std::lock_guard<std::mutex> lock(uploadMutex_);
    for(auto& w:uploadWatches_)w={};
}
void CameraCapture::observe(ID3D11DeviceContext* c,UINT64 ordinal) noexcept {
    if(!armed_||count_>=samples_.size()||inInterval_>=2||interval_<nextSampleInterval_||inspected_>=100000)return;
    ++inspected_;
    ComPtr<ID3D11VertexShader> shader;c->VSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    if(!shader)return;
    CameraLayout layout{};Digest digest{};
    {std::lock_guard<std::mutex> lock(mutex_);
        if(const auto* e=findLocked(shader.Get())){layout=e->layout;digest=e->digest;}
    }
    if(!layout.bytes)return;
    ++matched_;
    // Focused game capture: select the actual depth surface extent, not the
    // first vertex shader or viewport encountered in shadow-map rendering.
    ComPtr<IUnknown> depthIdentity;
    D3D11_TEXTURE2D_DESC depthDesc{};
    if(expectedWidth_){
        ComPtr<ID3D11DepthStencilView> dsv;c->OMGetRenderTargets(0,nullptr,dsv.GetAddressOf());
        if(!dsv){++depthRejected_;return;}
        D3D11_DEPTH_STENCIL_VIEW_DESC view{};dsv->GetDesc(&view);
        ComPtr<ID3D11Resource> res;dsv->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;
        const bool singleView=view.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2D&&view.Texture2D.MipSlice==0;
        const bool multiView=nativeExtent_&&view.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2DMS;
        if((!singleView&&!multiView)||view.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||
           !res||FAILED(res.As(&tex))||FAILED(res.As(&depthIdentity))){++depthRejected_;return;}
        tex->GetDesc(&depthDesc);
        const bool single=singleView&&depthDesc.SampleDesc.Count==1&&!depthDesc.SampleDesc.Quality;
        const bool multi=multiView&&(depthDesc.SampleDesc.Count==2||depthDesc.SampleDesc.Count==4);
        if(depthDesc.Width!=expectedWidth_||depthDesc.Height!=expectedHeight_||
           depthDesc.Format!=DXGI_FORMAT_R32G8X24_TYPELESS||depthDesc.ArraySize!=1||
           depthDesc.MipLevels!=1||(!single&&!multi)){++depthRejected_;return;}
    }
    UINT n=16;D3D11_VIEWPORT viewports[16]{};c->RSGetViewports(&n,viewports);
    if(n>16){++viewportRejected_;return;}
    // Viewport geometry is not required to read an audited constant buffer.
    // Prefer matching RTV0; otherwise record largest finite viewport as a
    // diagnostic candidate. Never infer which index a shader actually uses.
    UINT index=0,selection=2;double largest=0;
    auto valid=[](const D3D11_VIEWPORT& p){
        return std::isfinite(p.TopLeftX)&&std::isfinite(p.TopLeftY)&&std::isfinite(p.Width)&&std::isfinite(p.Height)&&
               std::isfinite(p.MinDepth)&&std::isfinite(p.MaxDepth)&&p.Width>=64&&p.Height>=64&&p.Width<=32768&&p.Height<=32768&&
               p.MinDepth>=0&&p.MaxDepth<=1&&p.MinDepth<=p.MaxDepth;
    };
    for(UINT i=0;i<n;++i)if(valid(viewports[i])){
        double area=double(viewports[i].Width)*viewports[i].Height;
        if(area>largest){largest=area;index=i;selection=1;}
    }
    if(n==1&&selection==1&&viewports[0].MinDepth==0&&viewports[0].MaxDepth==1)selection=0;
    if(n>1&&selection==1){
        ComPtr<ID3D11RenderTargetView> rt;c->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
        if(rt){
            D3D11_RENDER_TARGET_VIEW_DESC vd{};rt->GetDesc(&vd);
            ComPtr<ID3D11Resource> res;rt->GetResource(res.GetAddressOf());ComPtr<ID3D11Texture2D> tex;
            if(((vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&!vd.Texture2D.MipSlice)||vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS)&&res&&SUCCEEDED(res.As(&tex))){
                D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);UINT found=0,match=0;
                for(UINT i=0;i<n;++i){const auto& p=viewports[i];if(valid(p)&&p.TopLeftX==0&&p.TopLeftY==0&&p.Width==td.Width&&p.Height==td.Height&&p.MinDepth==0&&p.MaxDepth==1){match=i;++found;}}
                if(found==1){index=match;selection=0;}
                else if(found>1){index=match;selection=1;}
            }
        }
    }
    if(expectedWidth_){
        UINT found=0,match=0;
        for(UINT i=0;i<n;++i){const auto& p=viewports[i];if(valid(p)&&p.TopLeftX==0&&p.TopLeftY==0&&p.Width==expectedWidth_&&p.Height==expectedHeight_&&p.MinDepth==0&&p.MaxDepth==1){match=i;++found;}}
        if(nativeExtent_){
            if(!found){++nativeViewportNoMatch_;++viewportRejected_;return;}
            if(found>1){
                // CI283 compose has two identical full-size viewports and
                // three zero slots. Preserve geometry as a candidate only,
                // never assert which index the geometry shader actually uses.
                // Refuse any other nonempty slot, even if it fails valid().
                for(UINT i=0;i<n;++i){const auto& p=viewports[i];
                    const bool same=valid(p)&&p.TopLeftX==0&&p.TopLeftY==0&&p.Width==expectedWidth_&&p.Height==expectedHeight_&&p.MinDepth==0&&p.MaxDepth==1;
                    const bool empty=p.TopLeftX==0&&p.TopLeftY==0&&p.Width==0&&p.Height==0&&p.MinDepth==0&&p.MaxDepth==0;
                    if(!same&&!empty){++nativeViewportMixed_;++viewportRejected_;return;}
                }
                ++nativeViewportDuplicate_;
            }
        }
        if(found){index=match;selection=found==1?0:1;}
    }
    // The all-zero sentinel denotes no usable viewport, not zero-sized rendering.
    const D3D11_VIEWPORT vp=selection==2?D3D11_VIEWPORT{}:viewports[index];
    const float viewport[]{vp.TopLeftX,vp.TopLeftY,vp.Width,vp.Height,vp.MinDepth,vp.MaxDepth};
    for(UINT i=0;i<count_;++i)if(samples_[i].row.interval==interval_&&
        std::memcmp(samples_[i].row.sha256,digest.data(),65)==0&&
        std::memcmp(samples_[i].row.viewport,viewport,sizeof(viewport))==0)return;
    ComPtr<ID3D11Buffer> cb;c->VSGetConstantBuffers(layout.slot,1,cb.GetAddressOf());
    if(!cb){++bufferRejected_;return;}
    D3D11_BUFFER_DESC desc{};cb->GetDesc(&desc);
    if(!(desc.BindFlags&D3D11_BIND_CONSTANT_BUFFER)||desc.ByteWidth>65536||desc.ByteWidth<layout.bytes){++bufferRejected_;return;}
    UINT first=0,range=desc.ByteWidth/16;
    ComPtr<ID3D11DeviceContext1> c1;
    if(SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))){
        ComPtr<ID3D11Buffer> ranged;
        c1->VSGetConstantBuffers1(layout.slot,1,ranged.GetAddressOf(),&first,&range);
        if(ranged.Get()!=cb.Get()){++bufferRejected_;return;}
    }
    if(UINT64(first)*16+layout.bytes>desc.ByteWidth||UINT64(range)*16<layout.bytes){++bufferRejected_;return;}
    // Bounded whole-buffer copy avoids partial constant buffer copy limitations.
    // Only the reflected projection bytes are ever read into CPU storage.
    auto& sample=samples_[count_++];++inInterval_;
    if(sampleStride_>1)nextSampleInterval_=interval_+sampleStride_;
    sample.positionDependencies=layout.positionDependencies;
    auto& row=sample.row;std::memcpy(row.sha256,digest.data(),65);
    row.commandOrdinal=ordinal;row.interval=interval_;row.slot=layout.slot;row.offset=layout.offset;row.storage=layout.storage;
    row.viewportCount=n;row.viewportIndex=index;row.layoutKind=layout.layoutKind;row.usedMask=layout.usedMask;row.viewportSelection=selection;
    row.fullLayout=layout.fullLayout?1u:0u;row.fullUsedMask=layout.fullUsedMask;row.fullPresentMask=layout.fullPresentMask;
    if(depthIdentity){sample.depthTarget=depthIdentity;row.depthWidth=depthDesc.Width;row.depthHeight=depthDesc.Height;row.depthFormat=depthDesc.Format;row.depthSamples=depthDesc.SampleDesc.Count;}
    row.bufferBytes=desc.ByteWidth;row.firstConstant=first;row.constantCount=range;row.state=FC4ConstantsFailed;
    watchUpload(cb.Get(),desc,first,sample);
    std::memcpy(row.extraOffset,layout.extraOffset,sizeof(row.extraOffset));
    std::memcpy(row.extraStorage,layout.extraStorage,sizeof(row.extraStorage));
    row.viewport[0]=vp.TopLeftX;row.viewport[1]=vp.TopLeftY;row.viewport[2]=vp.Width;row.viewport[3]=vp.Height;
    row.viewport[4]=vp.MinDepth;row.viewport[5]=vp.MaxDepth;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    D3D11_BUFFER_DESC st{};st.ByteWidth=desc.ByteWidth;st.Usage=D3D11_USAGE_STAGING;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};
    if(FAILED(d->CreateBuffer(&st,nullptr,sample.staging.GetAddressOf()))||
       FAILED(d->CreateQuery(&q,sample.event.GetAddressOf()))){sample.staging.Reset();sample.event.Reset();return;}
    // A narrow positive identity lead: sole full-extent, mip-zero, single-
    // sample RTV. Never retain a swapchain buffer or unknown DXGI usage.
    if(selection==0&&n==1&&vp.TopLeftX==0&&vp.TopLeftY==0){
        ID3D11RenderTargetView* raw[8]{};c->OMGetRenderTargets(8,raw,nullptr);
        std::array<ComPtr<ID3D11RenderTargetView>,8> rt;
        UINT used=0;for(UINT i=0;i<8;++i){rt[i].Attach(raw[i]);if(rt[i])++used;}
        if(used==1&&rt[0]){
            D3D11_RENDER_TARGET_VIEW_DESC vd{};rt[0]->GetDesc(&vd);
            ComPtr<ID3D11Resource> resource;rt[0]->GetResource(resource.GetAddressOf());
            ComPtr<ID3D11Texture2D> tex;ComPtr<IDXGIResource> dxgi;DXGI_USAGE usage=0;
            if(vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&vd.Texture2D.MipSlice==0&&resource&&
               SUCCEEDED(resource.As(&tex))&&SUCCEEDED(resource.As(&dxgi))&&
               SUCCEEDED(dxgi->GetUsage(&usage))&&!(usage&DXGI_USAGE_BACK_BUFFER)){
                D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);
                if(td.MipLevels==1&&td.ArraySize==1&&td.SampleDesc.Count==1&&!td.SampleDesc.Quality&&
                   vp.Width==td.Width&&vp.Height==td.Height)resource.As(&sample.target);
            }
        }
    }
    context_=c;c->CopyResource(sample.staging.Get(),cb.Get());c->End(sample.event.Get());row.state=FC4ConstantsPending;
}
void CameraCapture::poll() noexcept {
    if(!context_)return;
    for(UINT i=0;i<count_;++i){
        auto& s=samples_[i];if(s.row.state!=FC4ConstantsPending)continue;
        BOOL complete=FALSE;
        auto hr=context_->GetData(s.event.Get(),&complete,sizeof(complete),D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_FALSE||(hr==S_OK&&!complete))continue;
        if(FAILED(hr)){s.row.state=FC4ConstantsFailed;s.staging.Reset();s.event.Reset();continue;}
        D3D11_MAPPED_SUBRESOURCE map{};
        hr=context_->Map(s.staging.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)continue;
        if(FAILED(hr))s.row.state=FC4ConstantsFailed;
        else{
            std::memcpy(s.row.words,static_cast<const unsigned char*>(map.pData)+size_t(s.row.firstConstant)*16+s.row.offset,64);
            for(unsigned j=0;j<3;++j)if(s.row.extraStorage[j])
                std::memcpy(s.row.extraWords[j],static_cast<const unsigned char*>(map.pData)+size_t(s.row.firstConstant)*16+s.row.extraOffset[j],64);
            if(s.row.fullLayout){
                unsigned cursor=0;
                static_assert(sizeof(s.row.fullWords)==fullCameraWordCount*4);
                for(unsigned i=0;i<fullCameraFieldCount;++i){
                    const auto& f=fullCameraFields[i];
                    if(s.row.fullPresentMask&(1u<<i))std::memcpy(s.row.fullWords+cursor,static_cast<const unsigned char*>(map.pData)+size_t(s.row.firstConstant)*16+f.offset,f.words*4);
                    cursor+=f.words;
                }
            }
            if(s.uploadComparison==1){
                s.uploadComparison=std::memcmp(s.uploadBytes.data(),static_cast<const unsigned char*>(map.pData)+size_t(s.row.firstConstant)*16,s.uploadBytes.size())?3u:2u;
                s.uploadBytes.fill(0);
            }
            context_->Unmap(s.staging.Get(),0);s.row.state=FC4ConstantsReady;
        }
        s.staging.Reset();s.event.Reset();
    }
}
bool CameraCapture::hasTargets() const noexcept {
    if(!armed_)return false;
    for(UINT i=0;i<count_;++i)if(samples_[i].target)return true;
    return false;
}
void CameraCapture::linkScene(IUnknown* source,UINT64 ordinal) noexcept {
    if(!armed_||!source)return;
    for(UINT i=0;i<count_;++i){
        auto& s=samples_[i];
        if(s.target.Get()==source&&s.row.interval==interval_&&s.row.commandOrdinal<ordinal&&!s.row.sceneConsumerOrdinal){
            s.row.sceneConsumerOrdinal=ordinal;s.target.Reset();
        }
    }
}
void CameraCapture::linkDepth(IUnknown* source,UINT64 ordinal) noexcept {
    if(!armed_||!source)return;
    for(UINT i=0;i<count_;++i){auto& s=samples_[i];
        if(s.depthTarget.Get()==source&&s.row.interval==interval_&&s.row.commandOrdinal<ordinal&&!s.row.depthConsumerOrdinal){s.row.depthConsumerOrdinal=ordinal;s.depthTarget.Reset();}
    }
}
void CameraCapture::invalidateLinks() noexcept {
    for(auto& s:samples_){s.target.Reset();s.depthTarget.Reset();}
}
void CameraCapture::pause() noexcept {
    armed_=false;invalidateLinks();clearUploads();
}
void CameraCapture::present() noexcept {
    poll();invalidateLinks();
    if(armed_){
        std::lock_guard<std::mutex> lock(uploadMutex_);
        ++interval_;inInterval_=0;
        for(auto& w:uploadWatches_)w.snapshot.Invalidate();
    }
}
bool CameraCapture::read(UINT i,FC4CameraSample& out) const noexcept {
    if(i>=count_)return false;out=samples_[i].row;return true;
}
HRESULT CameraCapture::write(const wchar_t* path) noexcept {
    try{
        std::wstring dest(path);
        if(dest.size()<4||dest.size()>1000||dest[1]!=L':'||dest[2]!=L'\\')return E_INVALIDARG;
        dest+=L".camera.csv";poll();
        std::string data="sha256,command_ordinal,interval,slot,offset,storage,buffer_bytes,first_constant,constant_count,state,viewport_x,viewport_y,viewport_w,viewport_h,min_depth,max_depth,words_hex,inv_offset,inv_storage,inv_words_hex,viewrot_offset,viewrot_storage,viewrot_words_hex,previous_offset,previous_storage,previous_words_hex,scene_consumer_ordinal,viewport_count,viewport_index,layout_kind,used_mask,viewport_selection,depth_width,depth_height,depth_format,depth_samples,depth_consumer_ordinal,full_layout,full_used_mask,full_words_hex,full_present_mask\n";
        for(UINT i=0;i<count_;++i){
            const auto& r=samples_[i].row;char line[512]{};
            int n=std::snprintf(line,sizeof(line),"%s,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,",
                r.sha256,static_cast<unsigned long long>(r.commandOrdinal),r.interval,r.slot,r.offset,r.storage,r.bufferBytes,r.firstConstant,r.constantCount,r.state,
                r.viewport[0],r.viewport[1],r.viewport[2],r.viewport[3],r.viewport[4],r.viewport[5]);
            if(n<=0||n>=sizeof(line))return E_FAIL;
            data.append(line,n);
            if(r.state==FC4ConstantsReady)for(UINT word:r.words){char hex[9]{};std::snprintf(hex,sizeof(hex),"%08x",word);data+=hex;}
            for(unsigned j=0;j<3;++j){
                data+=',';data+=std::to_string(r.extraOffset[j]);data+=',';data+=std::to_string(r.extraStorage[j]);data+=',';
                if(r.state==FC4ConstantsReady&&r.extraStorage[j])for(UINT word:r.extraWords[j]){
                    char hex[9]{};std::snprintf(hex,sizeof(hex),"%08x",word);data+=hex;
                }
            }
            data+=',';data+=std::to_string(r.sceneConsumerOrdinal);data+=',';data+=std::to_string(r.viewportCount);data+=',';data+=std::to_string(r.viewportIndex);data+=',';data+=std::to_string(r.layoutKind);data+=',';data+=std::to_string(r.usedMask);data+=',';data+=std::to_string(r.viewportSelection);for(UINT value:{r.depthWidth,r.depthHeight,r.depthFormat,r.depthSamples}){data+=',';data+=std::to_string(value);}data+=',';data+=std::to_string(r.depthConsumerOrdinal);data+=',';data+=std::to_string(r.fullLayout);data+=',';data+=std::to_string(r.fullUsedMask);data+=',';
            if(r.fullLayout&&r.state==FC4ConstantsReady)for(UINT word:r.fullWords){char hex[9]{};std::snprintf(hex,sizeof(hex),"%08x",word);data+=hex;}
            data+=',';data+=std::to_string(r.fullPresentMask);data+='\n';
        }
        HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;BOOL ok=WriteFile(f,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
        const DWORD err=ok?ERROR_WRITE_FAULT:GetLastError();CloseHandle(f);
        if(!ok||written!=data.size()){DeleteFileW(dest.c_str());return HRESULT_FROM_WIN32(err);}
        return S_OK;
    }catch(...){return E_FAIL;}
}
std::string CameraCapture::diagnosticStats(){
    std::lock_guard<std::mutex> lock(mutex_);
    std::string stats="{\"registered\":"+std::to_string(registered_)+",\"registry_dropped\":"+std::to_string(registryDropped_)+",\"inspected\":"+std::to_string(inspected_)+",\"matched\":"+std::to_string(matched_)+",\"viewport_rejected\":"+std::to_string(viewportRejected_)+",\"buffer_rejected\":"+std::to_string(bufferRejected_)+",\"samples\":"+std::to_string(count_)+",\"expected_depth_width\":"+std::to_string(expectedWidth_)+",\"expected_depth_height\":"+std::to_string(expectedHeight_)+",\"depth_rejected\":"+std::to_string(depthRejected_)+",\"native_extent_focus\":"+(nativeExtent_?"true":"false")+",\"native_viewport_no_match\":"+std::to_string(nativeViewportNoMatch_)+",\"native_viewport_mixed\":"+std::to_string(nativeViewportMixed_)+",\"native_viewport_duplicate\":"+std::to_string(nativeViewportDuplicate_)+",\"sample_stride\":"+std::to_string(sampleStride_)+",\"position_dependencies\":[";
    for(UINT i=0;i<count_;++i){
        if(i)stats+=',';
        const auto& s=samples_[i];const auto& d=s.positionDependencies;
        stats+="{\"sha256\":\""+std::string(s.row.sha256)+"\",\"command_ordinal\":"+std::to_string(s.row.commandOrdinal)+
            ",\"available\":"+(d.available?"true":"false")+",\"cb0_rows\":[";
        bool comma=false;
        for(unsigned j=0;j<58;++j)if(d.cb0Rows&(std::uint64_t(1)<<j)){
            if(comma)stats+=',';comma=true;stats+=std::to_string(j);
        }
        stats+="],\"failure\":"+std::to_string(static_cast<unsigned>(d.failure))+
            ",\"reflected_major\":"+std::to_string(d.reflectedMajor)+",\"reflected_minor\":"+std::to_string(d.reflectedMinor)+",\"header_class\":"+std::to_string(d.headerClass)+"}";
    }
    stats+="],\"upload_comparison\":{\"enabled\":"+std::string(compareUploads_?"true":"false");
    {
        std::lock_guard<std::mutex> uploads(uploadMutex_);
        stats+=",\"maps\":"+std::to_string(uploadMaps_)+",\"copies\":"+std::to_string(uploadCopies_)+",\"published\":"+std::to_string(uploadPublished_)+",\"rejected\":"+std::to_string(uploadRejected_);
    }
    stats+=",\"samples\":[";
    for(UINT i=0;i<count_;++i){if(i)stats+=',';const auto& s=samples_[i];
        stats+="{\"command_ordinal\":"+std::to_string(s.row.commandOrdinal)+",\"state\":"+std::to_string(s.uploadComparison)+"}";}
    return stats+"],\"write_coverage_verified\":false,\"activation_allowed\":false}}";
}
void CameraCapture::reset() noexcept {
    std::lock_guard<std::mutex> lock(mutex_);
    registry_.reset();for(auto& s:samples_)s={};
    clearUploads();compareUploads_=false;uploadMaps_=uploadCopies_=uploadPublished_=uploadRejected_=0;
    context_.Reset();expectedWidth_=expectedHeight_=depthRejected_=0;
    nativeViewportNoMatch_=nativeViewportMixed_=nativeViewportDuplicate_=0;registered_=registryDropped_=matched_=viewportRejected_=bufferRejected_=0;count_=inspected_=interval_=inInterval_=0;armed_=everArmed_=nativeExtent_=false;sampleStride_=nextSampleInterval_=1;
}
}
