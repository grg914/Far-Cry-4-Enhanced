#pragma once
#include "shader_reflection_scope.hpp"
#include <d3d11_1.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <cstdint>
#include <memory>
#include <mutex>
#include <new>
#include <cstring>
#include <string_view>

namespace fc4native {
// Structural signature compatibility only: never a motion, raster math,
// topology or coverage attestation. No original bytecode is retained.
struct StageSignature {
    struct Parameter {
        // Preserve the full 32-character packed tree semantic plus NUL.
        // Keep exact comparison, never truncate or hash semantic names.
        std::array<char,36> name{};
        UINT semantic{},reg{},type{},system{},mask{};
    };
    std::array<Parameter,16> parameters{};
    UINT count{};
    bool valid{},resourceFree{},cameraOriginOnly{},readOnlyResources{};
    bool upstreamIndependent() const noexcept {return resourceFree||readOnlyResources;}
};
inline bool readStageSignature(ID3D11ShaderReflection* ref,UINT count,bool output,
                               bool allowPosition,StageSignature& result,bool routingOnly=false,bool trianglePatch=false,bool pixelInput=false) noexcept {
    result={};
    if(!ref||count>result.parameters.size())return false;
    StageSignature next{};bool facingSeen=false;
    for(UINT i=0;i<count;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        const auto hr=trianglePatch?ref->GetPatchConstantParameterDesc(i,&p):
            output?ref->GetOutputParameterDesc(i,&p):ref->GetInputParameterDesc(i,&p);
        if(FAILED(hr)||!p.SemanticName||p.Stream||p.Register>=32||!p.Mask||(p.Mask&~15u)||
           (p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32&&p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32&&
            p.ComponentType!=D3D_REGISTER_COMPONENT_SINT32))return false;
        // Rasterizer-provided face orientation is not an upstream
        // interpolant. Only the PS input registry may omit it from the
        // interstage linkage comparison. Reject duplicate/malformed input.
        if(pixelInput&&!output&&p.SystemValueType==D3D_NAME_IS_FRONT_FACE){
            if(facingSeen||p.SemanticIndex||p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32||
               (p.Mask&(p.Mask-1))||_stricmp(p.SemanticName,"SV_IsFrontFace"))return false;
            facingSeen=true;continue;
        }
        auto& q=next.parameters[next.count];
        size_t n=0;
        for(;n<q.name.size()-1&&p.SemanticName[n];++n){
            char ch=p.SemanticName[n];
            if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch-'A'+'a');
            if(!((ch>='a'&&ch<='z')||(ch>='0'&&ch<='9')||ch=='_'))return false;
            q.name[n]=ch;
        }
        if(!n||p.SemanticName[n])return false;
        const bool systemName=n>=3&&q.name[0]=='s'&&q.name[1]=='v'&&q.name[2]=='_';
        if(trianglePatch&&(p.SystemValueType==D3D_NAME_FINAL_TRI_EDGE_TESSFACTOR||
                           p.SystemValueType==D3D_NAME_FINAL_TRI_INSIDE_TESSFACTOR)){
            if(!systemName||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||
               (p.Mask&(p.Mask-1)))return false;
        }else if(p.SystemValueType==D3D_NAME_POSITION){
            if(!allowPosition||!systemName||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32)return false;
        }else if(pixelInput&&!output&&p.SystemValueType==D3D_NAME_CLIP_DISTANCE){
            // A declared but unused clip input still participates in the
            // exact VS/PS linkage. Producer clip invariance is separately
            // proved by the final-stage dependency analyzer.
            if(!systemName||std::strcmp(q.name.data(),"sv_clipdistance")||p.SemanticIndex>1||
               p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||p.ReadWriteMask)return false;
        }else if(routingOnly&&systemName&&
            (p.SystemValueType==D3D_NAME_CLIP_DISTANCE||p.SystemValueType==D3D_NAME_CULL_DISTANCE)){
            if(!output||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32)return false;
        }else if(routingOnly&&systemName&&p.SystemValueType==D3D_NAME_PRIMITIVE_ID){
            if(!output||p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32)return false;
        }else if(p.SystemValueType!=D3D_NAME_UNDEFINED||systemName)return false;
        q.semantic=p.SemanticIndex;q.reg=p.Register;q.type=p.ComponentType;
        q.system=p.SystemValueType;q.mask=p.Mask;
        for(UINT j=0;j<next.count;++j){
            const auto& prior=next.parameters[j];
            if((prior.name==q.name&&prior.semantic==q.semantic)||
               (prior.reg==q.reg&&(prior.mask&q.mask)))return false;
        }
        ++next.count;
    }
    next.valid=true;result=next;return true;
}
// Routing-only reflection is deliberately independent of the 16-entry
// material linkage table. Multiple scalar semantics may share a register.
// The bounded scan covers all 32 four-component output registers, without
// retaining names or widening the much larger stage-link registries.
inline bool reflectDefaultViewportOutput(ID3D11ShaderReflection* ref,UINT count) noexcept {
    if(!ref||!count||count>128)return false;
    std::array<UINT,32> masks{};
    unsigned positions=0;
    for(UINT i=0;i<count;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(ref->GetOutputParameterDesc(i,&p))||!p.SemanticName||!*p.SemanticName||
           p.Stream||p.Register>=masks.size()||!p.Mask||(p.Mask&~15u)||
           (masks[p.Register]&p.Mask))return false;
        masks[p.Register]|=p.Mask;
        const auto* n=p.SemanticName;
        const bool systemName=(n[0]=='s'||n[0]=='S')&&(n[1]=='v'||n[1]=='V')&&n[2]=='_';
        switch(p.SystemValueType){
        case D3D_NAME_POSITION:
            if(!systemName||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||p.Mask!=15||p.SemanticIndex)return false;
            ++positions;break;
        case D3D_NAME_CLIP_DISTANCE:case D3D_NAME_CULL_DISTANCE:
            if(!systemName||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32)return false;
            break;
        case D3D_NAME_PRIMITIVE_ID:
            if(!systemName||p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32)return false;
            break;
        case D3D_NAME_UNDEFINED:
            if(systemName||(p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32&&
               p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32&&p.ComponentType!=D3D_REGISTER_COMPONENT_SINT32))return false;
            break;
        default:return false; // including explicit viewport/RT array routing
        }
    }
    return positions==1;
}
inline bool stageLinkCompatible(const StageSignature& producer,const StageSignature& consumer) noexcept {
    if(!producer.valid||!consumer.valid||!producer.count||
       producer.count>producer.parameters.size()||consumer.count>consumer.parameters.size())return false;
    for(UINT i=0;i<consumer.count;++i){
        const auto& in=consumer.parameters[i];bool found=false;
        for(UINT j=0;j<producer.count;++j){
            const auto& out=producer.parameters[j];
            if(out.name==in.name&&out.semantic==in.semantic&&out.reg==in.reg&&
               out.type==in.type&&out.system==in.system&&(out.mask&in.mask)==in.mask){found=true;break;}
        }
        if(!found)return false;
    }
    return true;
}
// Only exact named FC4 origin/scale fields already permitted by DS
// projection analysis. Additional bounded read-only SRVs and ordinary
// samplers remain bound natively; no other constant buffer or UAV.
// This is a binding/dependency contract, not proof of texture contents.
// Only the three archived tree VS identities may use the separately
// audited auxiliary constant providers. This is upstream metadata,
// never proof of the actual final geometry/domain stage.
inline bool archivedTreeUpstream(std::string_view sha) noexcept {
    return sha=="6e89ae8344e69d72b06031d69406cfaa6051d1af9676996c4cb8d05e270edef2"||
           sha=="3e1c8132e3f4079b21f309bf419f6ededa906d3e495c5fdd26d1997f5f6b957b"||
           sha=="82ff90fa0d9fda3e568fef232fc5c9183df4211c322f546aee30cb4d0c76df3d";
}
inline bool archivedTreeHull(std::string_view sha) noexcept {
    return sha=="dc9e132af911da158f07091a2cd256d6a21cefa475ffc6a126b72ab4b6f81cde"||
           sha=="91a66ea990c060461f1be52d3e69217803fdfa281faf27dcf95a6c5388df2fc4";
}
inline unsigned treeAuxiliaryProvider(ID3D11ShaderReflection* r,const D3D11_SHADER_INPUT_BIND_DESC& binding,bool hull=false) noexcept {
    if(!r||!binding.Name||binding.Type!=D3D_SIT_CBUFFER||binding.BindCount!=1)return 0;
    const char* field=nullptr;unsigned bytes=0,offset=0,words=0,bit=0;
    D3D_SHADER_VARIABLE_TYPE type=D3D_SVT_FLOAT;
    if(hull){
        if(std::strcmp(binding.Name,"Vegetation")||binding.BindPoint!=1)return 0;
        field="_DisplaceModifier";bytes=256;offset=80;words=4;bit=8;
    }else if(!std::strcmp(binding.Name,"CSceneGeometry")&&binding.BindPoint==1){
        field="_MeshDecompression";bytes=48;offset=16;words=4;bit=1;
    }else if(!std::strcmp(binding.Name,"Vegetation")&&binding.BindPoint==2){
        field="_GlobalNrm_ReflOcc_SelfShadow";bytes=256;offset=180;words=3;bit=2;
    }else if(!std::strcmp(binding.Name,"CTreeBatchRenderProvider_CS")&&(binding.BindPoint==2||binding.BindPoint==3)){
        field="_TreeAttachmentStart";bytes=16;offset=0;words=1;bit=4;type=D3D_SVT_INT;
    }else return 0;
    auto* cb=r->GetConstantBufferByName(binding.Name);D3D11_SHADER_BUFFER_DESC d{};
    if(!cb||FAILED(cb->GetDesc(&d))||d.Type!=D3D_CT_CBUFFER||d.Size!=bytes||!d.Variables||d.Variables>128)return 0;
    bool found=false;
    for(UINT i=0;i<d.Variables;++i){
        auto* var=cb->GetVariableByIndex(i);D3D11_SHADER_VARIABLE_DESC v{};
        if(!var||FAILED(var->GetDesc(&v))||!v.Name||!v.Size||v.StartOffset>d.Size||v.Size>d.Size-v.StartOffset)return 0;
        if(!(v.uFlags&D3D_SVF_USED))continue;
        auto* t=var->GetType();D3D11_SHADER_TYPE_DESC td{};
        if(found||std::strcmp(v.Name,field)||v.StartOffset!=offset||v.Size!=words*4||
           !t||FAILED(t->GetDesc(&td))||td.Type!=type||td.Elements||td.Members||
           td.Rows!=1||td.Columns!=words||td.Class!=(words==1?D3D_SVC_SCALAR:D3D_SVC_VECTOR))return 0;
        found=true;
    }
    return found?bit:0;
}
inline bool reflectUpstreamResources(ID3D11ShaderReflection* r,const D3D11_SHADER_DESC& d,bool requireCamera,bool treeAuxiliary=false,bool treeHull=false) noexcept {
    constexpr char provider[]="CViewportShaderParameterProvider";
    if(!r||d.ConstantBuffers>129||!d.BoundResources||d.BoundResources>145||
       D3D11_SHVER_GET_MAJOR(d.Version)!=5||D3D11_SHVER_GET_MINOR(d.Version)!=0)return false;
    if(treeHull&&(treeAuxiliary||!requireCamera||D3D11_SHVER_GET_TYPE(d.Version)!=D3D11_SHVER_HULL_SHADER||d.BoundResources!=2))return false;
    bool camera=false;unsigned treeMask=0,treeSlots=0,attachmentSlot=0;
    std::array<bool,128> srvs{};
    std::array<bool,16> samplers{};
    for(UINT i=0;i<d.BoundResources;++i){
        D3D11_SHADER_INPUT_BIND_DESC binding{};
        if(FAILED(r->GetResourceBindingDesc(i,&binding))||!binding.Name||!*binding.Name||
           binding.BindCount!=1)return false;
        if(binding.Type==D3D_SIT_CBUFFER){
            if(requireCamera&&!std::strcmp(binding.Name,provider)){
                if(camera||binding.BindPoint)return false;
                camera=true;continue;
            }
            if(!requireCamera||(!treeAuxiliary&&!treeHull))return false;
            const unsigned bit=treeAuxiliaryProvider(r,binding,treeHull);
            if(!bit||(treeMask&bit)||(treeSlots&(1u<<binding.BindPoint)))return false;
            treeMask|=bit;treeSlots|=1u<<binding.BindPoint;
            if(bit==4)attachmentSlot=binding.BindPoint;
            continue;
        }
        if(binding.Type==D3D_SIT_SAMPLER){
            if(binding.BindPoint>=samplers.size()||samplers[binding.BindPoint]||
               (binding.uFlags&D3D_SIF_COMPARISON_SAMPLER))return false;
            samplers[binding.BindPoint]=true;continue;
        }
        if(binding.BindPoint>=srvs.size()||srvs[binding.BindPoint])return false;
        if(binding.Type==D3D_SIT_TEXTURE){
            if(binding.Dimension!=D3D_SRV_DIMENSION_TEXTURE2D&&
               binding.Dimension!=D3D_SRV_DIMENSION_TEXTURE3D)return false;
        }else if(binding.Type==D3D_SIT_STRUCTURED||binding.Type==D3D_SIT_BYTEADDRESS){
            if(binding.Dimension!=D3D_SRV_DIMENSION_BUFFER&&
               binding.Dimension!=D3D_SRV_DIMENSION_BUFFEREX)return false;
        }else return false; // unknown, tbuffer, UAV, or writable resources
        srvs[binding.BindPoint]=true;
    }
    if(camera!=requireCamera)return false;
    if(treeHull){if(treeMask!=8||treeSlots!=2)return false;}
    else if(treeMask&&((treeMask!=5&&treeMask!=7)||attachmentSlot!=((treeMask&2)?3u:2u)))return false;
    // Reflection may include resource element layout records in the
    // ConstantBuffers enumeration. Count real cbuffers separately and
    // allow only layout metadata for an already admitted read-only SRV.
    unsigned realBuffers=0,reflectedTree=0;
    for(UINT i=0;i<d.ConstantBuffers;++i){
        auto* entry=r->GetConstantBufferByIndex(i);D3D11_SHADER_BUFFER_DESC desc{};
        if(!entry||FAILED(entry->GetDesc(&desc))||!desc.Name||!*desc.Name)return false;
        if(desc.Type==D3D_CT_CBUFFER){
            if(!std::strcmp(desc.Name,provider)){if(++realBuffers!=1)return false;}
            else{
                D3D11_SHADER_INPUT_BIND_DESC binding{};
                if(!treeMask||FAILED(r->GetResourceBindingDescByName(desc.Name,&binding)))return false;
                const unsigned bit=treeAuxiliaryProvider(r,binding,treeHull);
                if(!bit||!(treeMask&bit)||(reflectedTree&bit))return false;
                reflectedTree|=bit;
            }
        }else if(desc.Type==D3D_CT_RESOURCE_BIND_INFO){
            D3D11_SHADER_INPUT_BIND_DESC binding{};
            if(FAILED(r->GetResourceBindingDescByName(desc.Name,&binding))||
               (binding.Type!=D3D_SIT_STRUCTURED&&binding.Type!=D3D_SIT_BYTEADDRESS)||
               binding.BindCount!=1||binding.BindPoint>=srvs.size()||!srvs[binding.BindPoint])return false;
        }else return false;
    }
    if(reflectedTree!=treeMask)return false;
    if(!requireCamera)return realBuffers==0;
    if(realBuffers!=1)return false;
    auto* cb=r->GetConstantBufferByName(provider);D3D11_SHADER_BUFFER_DESC buffer{};
    if(!cb||FAILED(cb->GetDesc(&buffer))||buffer.Type!=D3D_CT_CBUFFER||buffer.Size!=928||
       !buffer.Variables||buffer.Variables>128)return false;
    unsigned used=0;
    for(UINT i=0;i<buffer.Variables;++i){
        auto* var=cb->GetVariableByIndex(i);D3D11_SHADER_VARIABLE_DESC v{};
        if(!var||FAILED(var->GetDesc(&v))||!v.Name||!v.Size||
           v.StartOffset>buffer.Size||v.Size>buffer.Size-v.StartOffset)return false;
        if(!(v.uFlags&D3D_SVF_USED))continue;
        unsigned bit=0;
        if(!std::strcmp(v.Name,"_CameraPositionFractions_ZOffsetWS")&&v.StartOffset==96)bit=1;
        else if(!std::strcmp(v.Name,"_CameraPosition_DistanceScale")&&v.StartOffset==128)bit=2;
        auto* type=var->GetType();D3D11_SHADER_TYPE_DESC t{};
        if(!bit||(used&bit)||v.Size!=16||!type||FAILED(type->GetDesc(&t))||
           t.Class!=D3D_SVC_VECTOR||t.Type!=D3D_SVT_FLOAT||t.Rows!=1||t.Columns!=4||t.Elements||t.Members)return false;
        used|=bit;
    }
    return used!=0;
}
// Offline structural HS->DS contract. Never authorizes a draw: the
// VS/HS dependencies, actual binding identities and IA topology still need
// independent checks. Separate patch and control-point namespaces.
struct TessellationStageSignature {
    StageSignature points,patch,hullInput,domainOutput;
    UINT controlPoints{},inputControlPoints{};
    bool valid{},isHull{},resourceFree{},cameraOriginOnly{},readOnlyResources{};
    bool upstreamIndependent() const noexcept {return resourceFree||readOnlyResources;}
};
inline bool reflectTessellationStage(const void* bytes,SIZE_T size,bool hull,
                                     TessellationStageSignature& result,bool treeHull=false,bool stableDomainClip=false,ShaderReflectionScope* shared=nullptr) noexcept {
    result={};
    ShaderReflectionScope local(bytes,size);
    auto* r=shaderReflection(bytes,size,1024*1024,shared,local);
    D3D11_SHADER_DESC d{};
    if(!r||
       FAILED(r->GetDesc(&d))||r->GetNumInterfaceSlots()||
       D3D11_SHVER_GET_TYPE(d.Version)!=(hull?D3D11_SHVER_HULL_SHADER:D3D11_SHVER_DOMAIN_SHADER)||
       D3D11_SHVER_GET_MAJOR(d.Version)!=5||D3D11_SHVER_GET_MINOR(d.Version)!=0||
       d.TessellatorDomain!=D3D_TESSELLATOR_DOMAIN_TRI||!d.cControlPoints||d.cControlPoints>32)return false;
    if(hull&&d.HSOutputPrimitive!=D3D_TESSELLATOR_OUTPUT_TRIANGLE_CW&&
       d.HSOutputPrimitive!=D3D_TESSELLATOR_OUTPUT_TRIANGLE_CCW)return false;
    TessellationStageSignature next{};
    if(!readStageSignature(r,hull?d.OutputParameters:d.InputParameters,hull,false,next.points)||
       !readStageSignature(r,d.PatchConstantParameters,hull,false,next.patch,false,true))return false;
    if(hull){
        const UINT primitive=static_cast<UINT>(d.InputPrimitive);
        constexpr UINT first=static_cast<UINT>(D3D_PRIMITIVE_1_CONTROL_POINT_PATCH);
        constexpr UINT last=static_cast<UINT>(D3D_PRIMITIVE_32_CONTROL_POINT_PATCH);
        if(primitive<first||primitive>last||
           !readStageSignature(r,d.InputParameters,false,false,next.hullInput)||
           !next.hullInput.count)return false;
        next.inputControlPoints=primitive-first+1;
        unsigned edge=0,inside=0;
        for(UINT i=0;i<next.patch.count;++i){
            const auto& p=next.patch.parameters[i];
            if(p.system==D3D_NAME_FINAL_TRI_EDGE_TESSFACTOR)++edge;
            if(p.system==D3D_NAME_FINAL_TRI_INSIDE_TESSFACTOR)++inside;
        }
        if(!next.points.count||edge!=3||inside!=1)return false;
    }
    if(!hull){
        // Keep structural-only candidates even if material output reflection
        // fails; only the separate material route requires this signature.
        if(readStageSignature(r,d.OutputParameters,true,true,next.domainOutput,stableDomainClip)){
            for(UINT i=0;i<next.domainOutput.count;++i){
                const auto& p=next.domainOutput.parameters[i];
                if(p.system!=D3D_NAME_UNDEFINED&&p.system!=D3D_NAME_POSITION&&
                   !(stableDomainClip&&p.system==D3D_NAME_CLIP_DISTANCE&&p.semantic<=1&&
                     !std::strcmp(p.name.data(),"sv_clipdistance"))){
                    next.domainOutput={};break;
                }
            }
        }
    }
    next.controlPoints=d.cControlPoints;next.isHull=hull;next.valid=true;
    next.resourceFree=!d.ConstantBuffers&&!d.BoundResources;
    next.cameraOriginOnly=reflectUpstreamResources(r,d,true,false,hull&&treeHull);
    next.readOnlyResources=!next.resourceFree&&!next.cameraOriginOnly&&reflectUpstreamResources(r,d,false);
    result=next;return true;
}
inline bool tessellationLinkCompatible(const TessellationStageSignature& hull,
                                       const TessellationStageSignature& domain) noexcept {
    return hull.valid&&hull.isHull&&domain.valid&&!domain.isHull&&hull.controlPoints&&hull.controlPoints<=32&&
        hull.controlPoints==domain.controlPoints&&
        stageLinkCompatible(hull.points,domain.points)&&stageLinkCompatible(hull.patch,domain.patch);
}
// Offline input assembly/VS->HS check. The HS input patch count and
// output control-point count are independent; the IA must match the former.
inline bool reflectTessellationVertex(const void* bytes,SIZE_T size,StageSignature& result) noexcept {
    result={};
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> r;
    D3D11_SHADER_DESC d{};
    return bytes&&size>=32&&size<=1024*1024&&
        SUCCEEDED(D3DReflect(bytes,size,IID_PPV_ARGS(r.GetAddressOf())))&&r&&
        SUCCEEDED(r->GetDesc(&d))&&!r->GetNumInterfaceSlots()&&
        D3D11_SHVER_GET_TYPE(d.Version)==D3D11_SHVER_VERTEX_SHADER&&
        D3D11_SHVER_GET_MAJOR(d.Version)==5&&D3D11_SHVER_GET_MINOR(d.Version)==0&&
        d.OutputParameters&&readStageSignature(r.Get(),d.OutputParameters,true,false,result);
}
inline bool tessellationInputCompatible(const StageSignature& vertex,
                                        const TessellationStageSignature& hull,
                                        D3D11_PRIMITIVE_TOPOLOGY topology) noexcept {
    constexpr UINT first=static_cast<UINT>(D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST);
    constexpr UINT last=static_cast<UINT>(D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST);
    const UINT value=static_cast<UINT>(topology);
    return hull.valid&&hull.isHull&&value>=first&&value<=last&&
        hull.inputControlPoints==value-first+1&&hull.hullInput.count&&
        stageLinkCompatible(vertex,hull.hullInput);
}
// A reflected VS projection is not necessarily the raster producer.
inline bool finalVertexProjectionStage(ID3D11DeviceContext* c) noexcept {
    if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
    Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
    c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    if(gs)return false;
    Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;
    c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
    if(ds)return false;
    Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
    c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
    return !hs;
}
class GeometryStageLinks {
    struct GeometrySignatures {StageSignature input,output;bool triangleInput{};};
    template<class Shader,class Metadata,size_t Capacity> class Registry {
        struct Entry {Microsoft::WRL::ComPtr<Shader> shader;Metadata value;};
        using Entries=std::array<Entry,Capacity>;
        std::unique_ptr<Entries> entries_;
        std::mutex mutex_;
        static size_t bucket(Shader* s) noexcept {
            auto x=reinterpret_cast<std::uintptr_t>(s)>>4;x^=x>>12;x^=x>>24;
            return static_cast<size_t>(x)&(Capacity-1);
        }
    public:
        bool add(Shader* s,const Metadata& value) noexcept {
            if(!s)return false;
            std::lock_guard<std::mutex> lock(mutex_);
            if(!entries_)entries_.reset(new(std::nothrow) Entries{});
            if(!entries_)return false;
            const auto start=bucket(s);
            for(size_t i=0;i<Capacity;++i){
                auto& e=(*entries_)[(start+i)&(Capacity-1)];
                if(e.shader.Get()==s)return true; // immutable creation metadata
                if(!e.shader){e.shader=s;e.value=value;return true;}
            }
            return false;
        }
        bool get(Shader* s,Metadata& value) noexcept {
            value={};if(!s)return false;
            std::lock_guard<std::mutex> lock(mutex_);
            if(!entries_)return false;
            const auto start=bucket(s);
            for(size_t i=0;i<Capacity;++i){
                const auto& e=(*entries_)[(start+i)&(Capacity-1)];
                if(!e.shader)return false;
                if(e.shader.Get()==s){value=e.value;return true;}
            }
            return false;
        }
        void reset() noexcept {std::lock_guard<std::mutex> lock(mutex_);entries_.reset();}
    };
    Registry<ID3D11VertexShader,StageSignature,8192> vertices_;
    Registry<ID3D11VertexShader,StageSignature,8192> projectionVertices_;
    Registry<ID3D11GeometryShader,GeometrySignatures,2048> geometries_;
    Registry<ID3D11GeometryShader,bool,2048> viewportZeroGeometries_;
    Registry<ID3D11DomainShader,bool,2048> viewportZeroDomains_;
    Registry<ID3D11HullShader,TessellationStageSignature,2048> hulls_;
    Registry<ID3D11DomainShader,TessellationStageSignature,2048> domains_;
    Registry<ID3D11DomainShader,TessellationStageSignature,2048> upstreamDomains_;
    Registry<ID3D11PixelShader,StageSignature,4096> pixels_;
    static bool reflect(ID3D11ShaderReflection* ref,UINT stage,D3D11_SHADER_DESC& desc) noexcept {
        return ref&&SUCCEEDED(ref->GetDesc(&desc))&&D3D11_SHVER_GET_TYPE(desc.Version)==stage&&
            !ref->GetNumInterfaceSlots();
    }
public:
    bool addVertex(ID3D11VertexShader* shader,const void* bytes,SIZE_T size,bool treeAuxiliary=false,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};StageSignature s{};
        // Only non-projecting VS output candidates; system outputs refused.
        if(!shader||!reflect(ref,D3D11_SHVER_VERTEX_SHADER,d)||!d.OutputParameters||
           !readStageSignature(ref,d.OutputParameters,true,false,s))return false;
        // Resource-free and guarded camera-provider paths stay separate.
        // Neither establishes the semantics of CPU-supplied vertices.
        s.resourceFree=!d.ConstantBuffers&&!d.BoundResources&&
            D3D11_SHVER_GET_MAJOR(d.Version)==5&&D3D11_SHVER_GET_MINOR(d.Version)==0;
        s.cameraOriginOnly=reflectUpstreamResources(ref,d,true,treeAuxiliary);
        s.readOnlyResources=!s.resourceFree&&!s.cameraOriginOnly&&reflectUpstreamResources(ref,d,false);
        return vertices_.add(shader,s);
    }
    // Separate registry: do not weaken non-projecting VS->GS admission.
    // A clip-distance output may affect coverage, so require the caller's
    // independent dependency proof that ALL non-position outputs are
    // unchanged by the projection patch. No cull/viewport/primitive route
    // is admitted by this exception.
    bool addProjectionVertex(ID3D11VertexShader* shader,const void* bytes,SIZE_T size,bool stableClipDistance=false,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};StageSignature s{};
        if(!shader||!reflect(ref,D3D11_SHVER_VERTEX_SHADER,d)||
           !readStageSignature(ref,d.OutputParameters,true,true,s,stableClipDistance))return false;
        unsigned positions=0;
        for(UINT i=0;i<s.count;++i){
            const auto& p=s.parameters[i];
            if(p.system==D3D_NAME_POSITION&&p.mask==15)++positions;
            else if(p.system==D3D_NAME_CLIP_DISTANCE){
                if(!stableClipDistance||p.semantic>1||std::strcmp(p.name.data(),"sv_clipdistance"))return false;
            }else if(p.system!=D3D_NAME_UNDEFINED)return false;
        }
        return positions==1&&projectionVertices_.add(shader,s);
    }
    bool matchesProjectionMaterial(ID3D11VertexShader* vs,ID3D11PixelShader* ps) noexcept {
        StageSignature v{},p{};
        return projectionVertices_.get(vs,v)&&pixels_.get(ps,p)&&stageLinkCompatible(v,p);
    }
    // Raster routing is independent of the GS camera constants or its
    // upstream/downstream user-varying signature compatibility. Register
    // only standard, non-dynamic-linkage GS objects at the creation hook.
    // Require stream zero and position. Clip/cull distances and primitive
    // ID do not route viewports; they are allowed only in this proof.
    // Viewport/RT array indices and other system outputs remain refused.
    bool addViewportGeometry(ID3D11GeometryShader* shader,const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};
        return shader&&reflect(ref,D3D11_SHVER_GEOMETRY_SHADER,d)&&
            reflectDefaultViewportOutput(ref,d.OutputParameters)&&viewportZeroGeometries_.add(shader,true);
    }
    bool viewportZero(ID3D11GeometryShader* shader) noexcept {
        bool verified=false;return viewportZeroGeometries_.get(shader,verified)&&verified;
    }
    // A final DS can feed the rasterizer directly without a GS. Its
    // own reflected output signature, not an upstream VS, proves slot zero.
    bool addViewportDomain(ID3D11DomainShader* shader,const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};
        return shader&&reflect(ref,D3D11_SHVER_DOMAIN_SHADER,d)&&
            reflectDefaultViewportOutput(ref,d.OutputParameters)&&viewportZeroDomains_.add(shader,true);
    }
    bool viewportZeroDomain(ID3D11DomainShader* shader) noexcept {
        bool verified=false;return viewportZeroDomains_.get(shader,verified)&&verified;
    }
    bool addGeometry(ID3D11GeometryShader* shader,const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};GeometrySignatures s{};
        if(!shader||!reflect(ref,D3D11_SHVER_GEOMETRY_SHADER,d)||!d.InputParameters||
           !readStageSignature(ref,d.InputParameters,false,false,s.input)||
           !readStageSignature(ref,d.OutputParameters,true,true,s.output))return false;
        unsigned positions=0;
        for(UINT i=0;i<s.output.count;++i)
            if(s.output.parameters[i].system==D3D_NAME_POSITION&&s.output.parameters[i].mask==15)++positions;
        s.triangleInput=d.InputPrimitive==D3D_PRIMITIVE_TRIANGLE;
        return positions==1&&geometries_.add(shader,s);
    }
    // Exact creation-time linkage metadata, separate from viewport routing
    // and camera reflection. Caller excludes dynamic class linkage.
    bool addHull(ID3D11HullShader* shader,const void* bytes,SIZE_T size,bool treeHull=false,ShaderReflectionScope* shared=nullptr) noexcept {
        TessellationStageSignature sig{};
        return shader&&reflectTessellationStage(bytes,size,true,sig,treeHull,false,shared)&&hulls_.add(shader,sig);
    }
    bool addDomain(ID3D11DomainShader* shader,const void* bytes,SIZE_T size,bool stableClip=false,ShaderReflectionScope* shared=nullptr) noexcept {
        TessellationStageSignature sig{};
        return shader&&reflectTessellationStage(bytes,size,false,sig,false,stableClip,shared)&&domains_.add(shader,sig);
    }
    // An intermediate DS has no raster system outputs. It can be
    // resource-free, use bounded read-only SRVs without a cbuffer,
    // or consume the narrowly reflected origin/scale
    // provider; the latter requires a separate live shared-buffer proof.
    // It is not a final camera or viewport candidate.
    bool addUpstreamDomain(ID3D11DomainShader* shader,const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
        TessellationStageSignature sig{};
        if(!shader||!reflectTessellationStage(bytes,size,false,sig,false,false,shared)||
           (!sig.upstreamIndependent()&&!sig.cameraOriginOnly)||
           !sig.domainOutput.valid||!sig.domainOutput.count)return false;
        for(UINT i=0;i<sig.domainOutput.count;++i)
            if(sig.domainOutput.parameters[i].system!=D3D_NAME_UNDEFINED)return false;
        return upstreamDomains_.add(shader,sig);
    }
    // Separate structural proof for a final GS after triangle tessellation.
    // No permission to patch buffers or to count raster coverage. Retain
    // exact upstream identities only on success for a later guarded caller.
    bool matchesTessellatedGeometry(ID3D11DeviceContext* c,ID3D11GeometryShader* expected,
        Microsoft::WRL::ComPtr<ID3D11HullShader>* exactHull=nullptr,
        Microsoft::WRL::ComPtr<ID3D11DomainShader>* exactDomain=nullptr,
        D3D11_PRIMITIVE_TOPOLOGY* exactTopology=nullptr,ID3D11Buffer* sharedCamera=nullptr) noexcept {
        if(exactHull)exactHull->Reset();
        if(exactDomain)exactDomain->Reset();
        if(exactTopology)*exactTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        if(!c||!expected||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
        Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
        Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        if(gs.Get()!=expected)return false;
        StageSignature v{},p{};TessellationStageSignature h{},d{};GeometrySignatures g{};
        if(!vertices_.get(vs.Get(),v)||!hulls_.get(hs.Get(),h)||
           !upstreamDomains_.get(ds.Get(),d)||
           !geometries_.get(gs.Get(),g)||!g.triangleInput)return false;
        // GS b0 alone is substituted. Each upstream cbuffer consumer
        // must use only reflected origin/scale camera fields from the
        // same original allocation. Resource-free and SRV-only stages
        // need no camera binding. All upstream bindings remain native.
        if(!v.upstreamIndependent()||!h.upstreamIndependent()||!d.upstreamIndependent()){
            if(!sharedCamera||(!v.upstreamIndependent()&&!v.cameraOriginOnly)||
               (!h.upstreamIndependent()&&!h.cameraOriginOnly)||
               (!d.upstreamIndependent()&&!d.cameraOriginOnly))return false;
            D3D11_BUFFER_DESC bd{};sharedCamera->GetDesc(&bd);
            if(bd.ByteWidth!=960||!(bd.BindFlags&D3D11_BIND_CONSTANT_BUFFER))return false;
            Microsoft::WRL::ComPtr<ID3D11DeviceContext1> c1;
            if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))||!c1)return false;
            auto full=[&](ID3D11Buffer* b,UINT first,UINT count) noexcept {
                return b==sharedCamera&&!first&&count>=60;
            };
            Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;UINT first{},count{};
            c1->GSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
            if(!full(buffer.Get(),first,count))return false;
            if(!v.upstreamIndependent()){
                buffer.Reset();first=count=0;
                c1->VSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
                if(!full(buffer.Get(),first,count))return false;
            }
            if(!h.upstreamIndependent()){
                buffer.Reset();first=count=0;
                c1->HSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
                if(!full(buffer.Get(),first,count))return false;
            }
            if(!d.upstreamIndependent()){
                buffer.Reset();first=count=0;
                c1->DSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
                if(!full(buffer.Get(),first,count))return false;
            }
        }
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        if(!tessellationInputCompatible(v,h,topology)||!tessellationLinkCompatible(h,d)||
           !stageLinkCompatible(d.domainOutput,g.input)||
           (ps&&(!pixels_.get(ps.Get(),p)||!stageLinkCompatible(g.output,p))))return false;
        if(exactHull)*exactHull=hs;
        if(exactDomain)*exactDomain=ds;
        if(exactTopology)*exactTopology=topology;
        return true;
    }
    // Structural check for the exact currently bound final DS. This is
    // neither camera freshness, depth coverage nor permission to jitter.
    bool matchesTessellation(ID3D11DeviceContext* c,ID3D11DomainShader* expected,
                            Microsoft::WRL::ComPtr<ID3D11HullShader>* exactHull=nullptr,
                            D3D11_PRIMITIVE_TOPOLOGY* exactTopology=nullptr,
                            bool requireResourceFreeUpstream=false,ID3D11Buffer* sharedCamera=nullptr) noexcept {
        if(exactHull)exactHull->Reset();
        if(exactTopology)*exactTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
        if(!c||!expected||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
        Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
        Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        if(gs||ds.Get()!=expected||!viewportZeroDomain(expected))return false;
        StageSignature v{};TessellationStageSignature h{},d{};
        if(!vertices_.get(vs.Get(),v)||!hulls_.get(hs.Get(),h)||!domains_.get(ds.Get(),d))return false;
        if(requireResourceFreeUpstream&&(!v.upstreamIndependent()||!h.upstreamIndependent())){
            // Upstream b0 remains bound; substitute only DS b0. Require
            // the same full original allocation, not merely layout/name.
            if(!sharedCamera||(!v.upstreamIndependent()&&!v.cameraOriginOnly)||
               (!h.upstreamIndependent()&&!h.cameraOriginOnly))return false;
            D3D11_BUFFER_DESC bd{};sharedCamera->GetDesc(&bd);
            if(bd.ByteWidth!=960||!(bd.BindFlags&D3D11_BIND_CONSTANT_BUFFER))return false;
            Microsoft::WRL::ComPtr<ID3D11DeviceContext1> c1;
            if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))))return false;
            auto full=[&](ID3D11Buffer* b,UINT first,UINT count) noexcept {
                return b==sharedCamera&&!first&&count>=60;
            };
            Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;UINT first{},count{};
            c1->DSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
            if(!full(buffer.Get(),first,count))return false;
            if(!v.upstreamIndependent()){
                buffer.Reset();first=count=0;
                c1->VSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
                if(!full(buffer.Get(),first,count))return false;
            }
            if(!h.upstreamIndependent()){
                buffer.Reset();first=count=0;
                c1->HSGetConstantBuffers1(0,1,buffer.GetAddressOf(),&first,&count);
                if(!full(buffer.Get(),first,count))return false;
            }
        }
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        if(!tessellationInputCompatible(v,h,topology)||!tessellationLinkCompatible(h,d))return false;
        if(exactHull)*exactHull=hs;
        if(exactTopology)*exactTopology=topology;
        return true;
    }
    bool matchesDomainMaterial(ID3D11DomainShader* ds,ID3D11PixelShader* ps) noexcept {
        TessellationStageSignature d{};StageSignature p{};
        return domains_.get(ds,d)&&pixels_.get(ps,p)&&stageLinkCompatible(d.domainOutput,p);
    }
    bool addPixel(ID3D11PixelShader* shader,const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!shader)return false;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
        D3D11_SHADER_DESC d{};StageSignature s{};
        return ref&&SUCCEEDED(ref->GetDesc(&d))&&D3D11_SHVER_GET_TYPE(d.Version)==D3D11_SHVER_PIXEL_SHADER&&
            !ref->GetNumInterfaceSlots()&&!ref->IsSampleFrequencyShader()&&
            readStageSignature(ref,d.InputParameters,false,true,s,false,false,true)&&pixels_.add(shader,s);
    }
    bool matches(ID3D11DeviceContext* c) noexcept {
        if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;
        Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
        Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        StageSignature v{},p{};GeometrySignatures g{};
        if(hs||ds||!vertices_.get(vs.Get(),v)||!geometries_.get(gs.Get(),g)||
           !stageLinkCompatible(v,g.input))return false;
        return !ps||(pixels_.get(ps.Get(),p)&&stageLinkCompatible(g.output,p));
    }
    void reset() noexcept {vertices_.reset();projectionVertices_.reset();geometries_.reset();viewportZeroGeometries_.reset();viewportZeroDomains_.reset();hulls_.reset();domains_.reset();upstreamDomains_.reset();pixels_.reset();}
};
}
