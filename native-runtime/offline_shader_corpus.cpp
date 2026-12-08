// Offline metadata only. No device creation, original code output or hooks.
#include "camera_capture.hpp"
#include "geometry_stage_links.hpp"
#include "native_geometry_frame.hpp"
#include <iostream>
#include <vector>
#include <string>
#include <stdexcept>
#include <io.h>
#include <fcntl.h>
using namespace fc4native;
using Microsoft::WRL::ComPtr;
namespace {
void quoted(std::ostream& o,const char* s){
    o<<'"';
    if(s)for(unsigned i=0;i<256&&s[i];++i){
        unsigned char c=static_cast<unsigned char>(s[i]);
        if(c=='"'||c=='\\')o<<'\\'<<char(c);
        else if(c<32||c>=127){constexpr char hex[]="0123456789abcdef";o<<"\\u00"<<hex[c>>4]<<hex[c&15];}
        else o<<char(c);
    }
    o<<'"';
}
void signature(ID3D11ShaderReflection* ref,UINT count,bool output){
    std::cout<<'[';
    for(UINT i=0;i<count;++i){
        D3D11_SIGNATURE_PARAMETER_DESC d{};
        if(FAILED(output?ref->GetOutputParameterDesc(i,&d):ref->GetInputParameterDesc(i,&d)))throw std::runtime_error("signature");
        if(i)std::cout<<',';
        std::cout<<"{\"name\":";quoted(std::cout,d.SemanticName);
        std::cout<<",\"index\":"<<d.SemanticIndex<<",\"register\":"<<d.Register
            <<",\"system\":"<<unsigned(d.SystemValueType)<<",\"type\":"<<unsigned(d.ComponentType)
            <<",\"mask\":"<<unsigned(d.Mask)<<",\"read_write_mask\":"<<unsigned(d.ReadWriteMask)<<",\"stream\":"<<d.Stream<<'}';
    }
    std::cout<<']';
}
bool inspect(const void* bytes,SIZE_T size,std::string_view digest){
    ComPtr<ID3D11ShaderReflection> ref;D3D11_SHADER_DESC d{};
    if(FAILED(D3DReflect(bytes,size,IID_PPV_ARGS(ref.GetAddressOf())))||!ref||FAILED(ref->GetDesc(&d))||
       d.InputParameters>128||d.OutputParameters>128||d.ConstantBuffers>64||d.BoundResources>1024){
        std::cout<<"{\"class\":\"unknown\",\"reflection\":false}\n";return false;
    }
    const auto stage=D3D11_SHVER_GET_TYPE(d.Version);
    CameraLayout layout{};
    bool camera=false,tess=false,material=false,materialExact=false,cameraB0=false,xy=false;
    bool position=false,scenePrimitive=false,nativeParity=false,parityAttempted=false;
    NativeParityDiagnostic parityDiagnostic{};
    unsigned materialReason=0,exactReason=0;
    for(UINT i=0;i<d.OutputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(SUCCEEDED(ref->GetOutputParameterDesc(i,&p))&&p.SystemValueType==D3D_NAME_POSITION)position=true;
    }
    D3D11_SHADER_INPUT_BIND_DESC b{};
    scenePrimitive=SUCCEEDED(ref->GetResourceBindingDescByName("CScenePrimitiveParameterProvider",&b))&&b.Type==D3D_SIT_CBUFFER;
    const char* cls="unknown";
    if(stage==D3D11_SHVER_VERTEX_SHADER){
        camera=reflectCameraProjection(bytes,size,layout);
        StageSignature sig{};tess=!position&&reflectTessellationVertex(bytes,size,sig);
        if(tess)cls="tessellation_upstream_candidate";
        else if(scenePrimitive&&!camera)cls="primitive_2d_candidate";
    }else if(stage==D3D11_SHVER_GEOMETRY_SHADER)camera=reflectGeometryCameraProjection(bytes,size,layout);
    else if(stage==D3D11_SHVER_DOMAIN_SHADER||stage==D3D11_SHVER_HULL_SHADER){
        TessellationStageSignature sig{};
        tess=reflectTessellationStage(bytes,size,stage==D3D11_SHVER_HULL_SHADER,sig);
        if(stage==D3D11_SHVER_DOMAIN_SHADER)camera=reflectDomainCameraProjection(bytes,size,layout);
        if(tess)cls="tessellation_candidate";
    }else if(stage==D3D11_SHVER_PIXEL_SHADER){
        // Independent generic diagnostic: never infer runtime material
        // admission from the parity proof alone.
        for(UINT i=0;i<d.InputParameters;++i){
            D3D11_SIGNATURE_PARAMETER_DESC p{};
            if(SUCCEEDED(ref->GetInputParameterDesc(i,&p))&&p.SystemValueType==D3D_NAME_POSITION&&
               p.ComponentType==D3D_REGISTER_COMPONENT_FLOAT32&&p.ReadWriteMask==3u&&!ref->IsSampleFrequencyShader()){
                ComPtr<ID3DBlob> text;
                parityAttempted=true;
                if(SUCCEEDED(D3DDisassemble(bytes,size,0,nullptr,text.GetAddressOf()))&&text)
                    nativeParity=materialNativeParity(std::string_view(static_cast<const char*>(text->GetBufferPointer()),text->GetBufferSize()),p.Register,&parityDiagnostic);
            }
        }
        MaterialReflectionRefusal reason{},exact{};
        material=reflectProjectionMaterialPixel(bytes,size,&cameraB0,&xy,&reason);
        bool exactB0=false,exactXY=false;
        materialExact=reflectProjectionMaterialPixel(bytes,size,&exactB0,&exactXY,&exact,digest);
        materialReason=unsigned(reason);exactReason=unsigned(exact);
        bool color=false,depth=false;
        for(UINT i=0;i<d.OutputParameters;++i){
            D3D11_SIGNATURE_PARAMETER_DESC p{};
            if(FAILED(ref->GetOutputParameterDesc(i,&p)))continue;
            color|=p.SystemValueType==D3D_NAME_TARGET;
            depth|=p.SystemValueType==D3D_NAME_DEPTH;
        }
        if(material)cls=xy?"compensated_xy_material_candidate":"invariant_material_candidate";
        else if(materialExact)cls="hash_dependent_material_candidate";
        else if(!color&&!depth)cls="no_color_output_candidate";
        else if(archivedMotionPixel(digest))cls="hash_dependent_motion_candidate";
    }else if(stage==D3D11_SHVER_COMPUTE_SHADER)cls="compute_not_raster";
    const auto& dep=layout.positionDependencies;
    constexpr auto rot=std::uint64_t(15)<<44;
    constexpr auto allowed=rot|(std::uint64_t(1)<<6)|(std::uint64_t(1)<<8);
    constexpr unsigned fields=(1u<<0)|(1u<<1)|(1u<<8)|(1u<<9)|(1u<<11);
    const bool genericCamera=camera&&layout.layoutKind==1&&!layout.slot&&layout.bytes==928&&
        (layout.fullPresentMask&fields)==fields&&dep.available&&(dep.cb0Rows&rot)==rot&&!(dep.cb0Rows&~allowed);
    if(genericCamera)cls="camera_projection_candidate";
    else if(camera&&std::string_view(cls)=="unknown")cls="camera_layout_unproven";
    std::cout<<"{\"class\":\""<<cls<<"\",\"reflection\":true,\"stage\":"<<unsigned(stage)
        <<",\"major\":"<<D3D11_SHVER_GET_MAJOR(d.Version)<<",\"minor\":"<<D3D11_SHVER_GET_MINOR(d.Version)
        <<",\"camera_layout\":"<<(camera?"true":"false")<<",\"generic_camera_rows\":"<<(genericCamera?"true":"false")
        <<",\"dependency_failure\":"<<unsigned(dep.failure)<<",\"position_rows\":"<<dep.cb0Rows<<",\"other_rows\":"<<dep.otherOutputRows
        <<",\"tessellation_reflection\":"<<(tess?"true":"false")<<",\"material_generic\":"<<(material?"true":"false")
        <<",\"native_parity_structural_candidate\":"<<(nativeParity?"true":"false")
        <<",\"native_parity_attempted\":"<<(parityAttempted?"true":"false")
        <<",\"native_parity_requires_single_sample\":"<<(nativeParity?"true":"false")
        <<",\"native_parity_centroid\":"<<(parityDiagnostic.centroid?"true":"false")
        <<",\"native_parity_dither\":"<<(parityDiagnostic.dither?"true":"false")
        <<",\"native_parity_structured_loop\":"<<(parityDiagnostic.structuredLoop?"true":"false")
        <<",\"native_parity_failure_line\":"<<parityDiagnostic.line
        <<",\"native_parity_failure_opcode\":";
    quoted(std::cout,parityDiagnostic.opcode.data());
    std::cout<<",\"material_with_digest\":"<<(materialExact?"true":"false")<<",\"material_refusal\":"<<materialReason
        <<",\"material_refusal_with_digest\":"<<exactReason<<",\"inputs\":";
    signature(ref.Get(),d.InputParameters,false);std::cout<<",\"outputs\":";
    signature(ref.Get(),d.OutputParameters,true);std::cout<<",\"buffers\":[";
    for(UINT i=0;i<d.ConstantBuffers;++i){
        auto* cb=ref->GetConstantBufferByIndex(i);D3D11_SHADER_BUFFER_DESC bd{};
        if(!cb||FAILED(cb->GetDesc(&bd))||bd.Variables>1024)throw std::runtime_error("buffer");
        if(i)std::cout<<',';
        D3D11_SHADER_INPUT_BIND_DESC bind{};const bool bound=bd.Name&&SUCCEEDED(ref->GetResourceBindingDescByName(bd.Name,&bind));
        std::cout<<"{\"name\":";quoted(std::cout,bd.Name);
        std::cout<<",\"bytes\":"<<bd.Size<<",\"kind\":"<<unsigned(bd.Type)<<",\"slot\":"<<(bound?int(bind.BindPoint):-1)<<",\"variables\":[";
        for(UINT j=0;j<bd.Variables;++j){
            auto* v=cb->GetVariableByIndex(j);D3D11_SHADER_VARIABLE_DESC vd{};
            if(!v||FAILED(v->GetDesc(&vd)))throw std::runtime_error("variable");
            if(j)std::cout<<',';
            std::cout<<"{\"name\":";quoted(std::cout,vd.Name);
            std::cout<<",\"offset\":"<<vd.StartOffset<<",\"bytes\":"<<vd.Size<<",\"used\":"<<((vd.uFlags&D3D_SVF_USED)?"true":"false")<<'}';
        }
        std::cout<<"]}";
    }
    std::cout<<"]}\n";return true;
}
int selfTest(){
    constexpr char shader[]="float4 main():SV_Target{return float4(1,0,0,1);}";
    ComPtr<ID3DBlob> blob;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_4_0",0,0,blob.GetAddressOf(),nullptr)))return 1;
    return inspect(blob->GetBufferPointer(),blob->GetBufferSize(),{})?0:2;
}
}
int main(int argc,char** argv){
    if(argc==2&&std::string_view(argv[1])=="--self-test")return selfTest();
    if(argc!=1)return 2;
    _setmode(_fileno(stdin),_O_BINARY);
    _setmode(_fileno(stdout),_O_BINARY);
    try{
        for(;;){
            std::uint32_t size{};std::cin.read(reinterpret_cast<char*>(&size),sizeof(size));
            if(std::cin.eof()&&!std::cin.gcount())return 0;
            if(!std::cin||size<32||size>16*1024*1024)return 3;
            char sha[64]{};std::cin.read(sha,sizeof(sha));
            if(!std::cin)return 3;
            for(char c:sha)if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return 3;
            std::vector<char> bytes(size);std::cin.read(bytes.data(),size);
            if(!std::cin)return 3;
            inspect(bytes.data(),bytes.size(),std::string_view(sha,64));std::cout.flush();
            if(!std::cout)return 4;
        }
    }catch(...){return 5;} // no original data in errors
}
