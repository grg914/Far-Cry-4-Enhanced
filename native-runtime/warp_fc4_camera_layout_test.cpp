#include "native_geometry_frame.hpp"
#include "camera_capture.hpp"
#include "geometry_stage_links.hpp"
#include "native_upload_mirror.hpp"
#include <d3dcompiler.h>
#include <cstring>
#include <cstdio>
#include <string>
#include <memory>
using Microsoft::WRL::ComPtr;
using namespace fc4native;
int runTest(){
    {
        unsigned plain=0,dither=0;
        for(const auto& entry:nativeChromaShaders){
            if(nativeChromaProof(entry.sha)!=&entry||entry.sha.size()!=64||!entry.material||!entry.bytes)return 626;
            if(entry.dither)++dither;else ++plain;
        }
        if(plain!=14||dither!=5||nativeChromaProof("d4b8beca58a0")||nativeChromaProof("unknown"))return 627;
    }
    {
        NativeJitterOnlyGate gate;
        for(unsigned i=0;i<599;++i)gate.present(true,false,false);
        if(gate.armed())return 619;
        gate.present(false,false,false);
        if(gate.nativeFrames()!=0||gate.armed())return 620;
        for(unsigned i=0;i<600;++i)gate.present(true,false,false);
        if(!gate.armed()||gate.completed())return 621;
        gate.present(true,true,true);
        if(!gate.failed()||gate.armed())return 622;
        for(unsigned i=0;i<1200;++i)gate.present(true,false,false);
        if(gate.armed()||!gate.failed())return 623;
        gate.reset();
        for(unsigned i=0;i<600;++i)gate.present(true,false,false);
        for(unsigned i=0;i<600;++i)gate.present(true,true,false);
        if(!gate.completed()||gate.armed()||gate.shiftedFrames()!=600)return 624;
        gate.reset();gate.present(true,true,false);
        if(!gate.failed())return 625;
    }
    const std::string source=R"(
cbuffer CViewportShaderParameterProvider:register(b0){
float4 _CameraDirection_FOVDeg:packoffset(c3);
float4 _CameraDistances:packoffset(c4);
float4 _CameraNearPlaneSize:packoffset(c5);
float4 _CameraPositionFractions_ZOffsetWS:packoffset(c6);
float4 _CameraPositionFractions_ZOffsetWS_Previous:packoffset(c7);
float4 _CameraPosition_DistanceScale:packoffset(c8);
float4 _CameraPosition_DistanceScale_Previous:packoffset(c9);
float4 _DepthScale:packoffset(c14);
column_major float4x4 _InvViewMatrix:packoffset(c26);
column_major float4x4 _ViewMatrix:packoffset(c35);
float4 _ViewportSize:packoffset(c52);
float2 _MotionVectorOffsets:packoffset(c53);
column_major float4x4 _InvProjectionMatrix:packoffset(c22);
column_major float4x4 _ProjectionMatrix:packoffset(c30);
column_major float4x4 _ViewProjectionMatrix:packoffset(c40);
column_major float4x4 _ViewRotProjectionMatrix:packoffset(c44);
column_major float4x4 _ViewRotProjectionMatrix_Previous:packoffset(c48);
float4 tail:packoffset(c57);
};
float4 main(uint i:SV_VertexID):SV_Position{return mul(float4(float(i),0,0,1),_ViewRotProjectionMatrix)+tail+_ViewportSize;}
)";
    auto compile=[](const std::string& s,ComPtr<ID3DBlob>& blob){
        return D3DCompile(s.data(),s.size(),nullptr,nullptr,nullptr,"main","vs_5_0",0,0,blob.ReleaseAndGetAddressOf(),nullptr);
    };
    ComPtr<ID3DBlob> blob;
    if(FAILED(compile(source,blob)))return 1;
    CameraLayout layout{};
    if(!reflectCameraProjection(blob->GetBufferPointer(),blob->GetBufferSize(),layout)||layout.layoutKind!=1||layout.bytes!=928||
       layout.slot!=0||layout.offset!=480||layout.storage!=3||layout.usedMask!=4||layout.extraOffset[0]!=352||layout.extraOffset[1]!=704||layout.extraOffset[2]!=768||!layout.fullLayout||layout.fullUsedMask!=(1u<<11)||layout.fullPresentMask!=fullCameraMask)return 2;
    {
        const auto* bytes=blob->GetBufferPointer();const auto size=blob->GetBufferSize();
        ShaderReflectionScope scope(bytes,size);CameraLayout shared{};
        if(!reflectCameraProjection(bytes,size,shared,&scope)||shared.bytes!=layout.bytes||
           shared.offset!=layout.offset||shared.usedMask!=layout.usedMask||
           shared.fullPresentMask!=layout.fullPresentMask||
           shared.positionDependencies.cb0Rows!=layout.positionDependencies.cb0Rows)return 745;
        if(reflectGeometryCameraProjection(bytes,size,shared,&scope)||shared.layoutKind)return 746;
    }
    // Actual compiler/disassembler integration. Projection and inverse
    // are declared but not in the synthetic position dependency chain.
    const auto rotRows=(std::uint64_t(15)<<44);
    if(!layout.positionDependencies.available||layout.positionDependencies.reflectedMajor!=5||layout.positionDependencies.reflectedMinor!=0||layout.positionDependencies.headerClass!=1||
       (layout.positionDependencies.cb0Rows&rotRows)!=rotRows||
       (layout.positionDependencies.cb0Rows&(std::uint64_t(15)<<30))||
       !(layout.positionDependencies.cb0Rows&(std::uint64_t(1)<<52)))return 23;
    // Compile a real, unrolled single-stream GS: every emitted vertex
    // must carry the projection dependency, with no stream aliasing.
    const std::string gsSource=R"(
cbuffer Camera:register(b0) { column_major float4x4 projection:packoffset(c44); };
struct In { float4 position:POSITION; };
struct Out { float4 position:SV_Position; };
[maxvertexcount(3)]
void main(triangle In input[3],inout TriangleStream<Out> output) {
    Out v;
    v.position=mul(input[0].position,projection);output.Append(v);
    v.position=mul(input[1].position,projection);output.Append(v);
    v.position=mul(input[2].position,projection);output.Append(v);
}
)";
    ComPtr<ID3DBlob> gsBlob,gsText;
    if(FAILED(D3DCompile(gsSource.data(),gsSource.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,
       gsBlob.GetAddressOf(),nullptr))||FAILED(D3DDisassemble(gsBlob->GetBufferPointer(),gsBlob->GetBufferSize(),0,nullptr,gsText.GetAddressOf())))return 76;
    std::string_view gsCode(static_cast<const char*>(gsText->GetBufferPointer()),gsText->GetBufferSize());
    if(!gsCode.empty()&&gsCode.back()=='\0')gsCode.remove_suffix(1);
    const auto gsDeps=analyzePositionDependencies(gsCode,0,32,true);
    if(!gsDeps.available||gsDeps.emittedVertices!=3||gsDeps.commonEmittedRows!=rotRows||
       gsDeps.cb0Rows!=rotRows||gsDeps.otherOutputRows)return 77;
    // Real reflected FC4-shaped camera in a geometry stage; the same
    // bytes cannot be registered as a vertex-stage camera.
    const auto cameraEnd=source.find("};");
    // Compile actual texture-driven vertex displacement with explicit LOD.
    // This exercises Microsoft's emitted DXBC rather than only text fixtures.
    const auto textureCamera=source.substr(0,cameraEnd+2)+R"(
Texture2D<float4> displacement:register(t0);
SamplerState linearSampler:register(s0);
float4 main(float2 uv:TEXCOORD0):SV_Position {
    float3 p=displacement.SampleLevel(linearSampler,uv,0).xyz;
    return mul(float4(p,1),_ViewRotProjectionMatrix);
}
)";
    ComPtr<ID3DBlob> textureCode;
    if(FAILED(compile(textureCamera,textureCode)))return 390;
    CameraLayout textureLayout{};
    if(!reflectCameraProjection(textureCode->GetBufferPointer(),textureCode->GetBufferSize(),textureLayout)||
       !textureLayout.positionDependencies.available||
       textureLayout.positionDependencies.cb0Rows!=rotRows)return 391;
    const auto gsBody=gsSource.find("struct In");
    if(cameraEnd==std::string::npos||gsBody==std::string::npos)return 178;
    std::string gsCamera=source.substr(0,cameraEnd+2)+"\n"+gsSource.substr(gsBody);
    const std::string oldProjection=",projection)",newProjection=",_ViewRotProjectionMatrix)";
    for(std::size_t pos=0;(pos=gsCamera.find(oldProjection,pos))!=std::string::npos;pos+=newProjection.size())
        gsCamera.replace(pos,oldProjection.size(),newProjection);
    ComPtr<ID3DBlob> gsCameraBlob;
    if(FAILED(D3DCompile(gsCamera.data(),gsCamera.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,
       gsCameraBlob.GetAddressOf(),nullptr)))return 179;
    CameraLayout gsLayout{};
    if(!reflectGeometryCameraProjection(gsCameraBlob->GetBufferPointer(),gsCameraBlob->GetBufferSize(),gsLayout)||
       gsLayout.layoutKind!=1||gsLayout.bytes!=928||gsLayout.slot||
       gsLayout.motionVaryingCandidate||gsLayout.positionDependencies.emittedVertices!=3||
       gsLayout.positionDependencies.commonEmittedRows!=rotRows)return 180;
    {
        const auto* bytes=gsCameraBlob->GetBufferPointer();const auto size=gsCameraBlob->GetBufferSize();
        ShaderReflectionScope scope(bytes,size);
        CameraLayout shared{};
        if(!reflectGeometryCameraProjection(bytes,size,shared,&scope)||
           shared.layoutKind!=gsLayout.layoutKind||shared.bytes!=gsLayout.bytes||
           shared.positionDependencies.emittedVertices!=gsLayout.positionDependencies.emittedVertices||
           shared.positionDependencies.commonEmittedRows!=gsLayout.positionDependencies.commonEmittedRows)return 740;
        if(reflectDomainCameraProjection(bytes,size,shared,&scope)||shared.layoutKind||
           reflectGeometryCameraProjection(blob->GetBufferPointer(),blob->GetBufferSize(),shared,&scope))return 741;
    }
    auto acceptedGsCode=gsCameraBlob;
    // Actual compiled DS: location-only triangle projection. This
    // establishes the parser/reflection contract, NOT live tessellation.
    const std::string dsBody=R"(
struct CP{float4 p:POSITION;};
struct Factors{float e[3]:SV_TessFactor;float inside:SV_InsideTessFactor;};
[domain("tri")]
float4 main(Factors f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p):SV_Position{
    return mul(float4(uv.xy,-1,1),_ViewRotProjectionMatrix);
}
)";
    const auto dsCamera=source.substr(0,cameraEnd+2)+"\n"+dsBody;
    ComPtr<ID3DBlob> dsCode,dsText;
    if(FAILED(D3DCompile(dsCamera.data(),dsCamera.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,dsCode.GetAddressOf(),nullptr))||
       FAILED(D3DDisassemble(dsCode->GetBufferPointer(),dsCode->GetBufferSize(),0,nullptr,dsText.GetAddressOf())))return 260;
    std::string_view dsAsm(static_cast<const char*>(dsText->GetBufferPointer()),dsText->GetBufferSize());
    if(!dsAsm.empty()&&dsAsm.back()=='\0')dsAsm.remove_suffix(1);
    auto dsDeps=analyzePositionDependencies(dsAsm,0,32,false,true);
    if(!dsDeps.available||dsDeps.cb0Rows!=rotRows||dsDeps.otherOutputRows||dsDeps.emittedVertices||
       analyzePositionDependencies(dsAsm,0).available||analyzePositionDependencies(dsAsm,0,32,true).available)return 261;
    CameraLayout dsLayout{};
    if(!reflectDomainCameraProjection(dsCode->GetBufferPointer(),dsCode->GetBufferSize(),dsLayout)||
       dsLayout.layoutKind!=1||dsLayout.bytes!=928||dsLayout.slot||dsLayout.positionDependencies.cb0Rows!=rotRows)return 262;
    if(reflectDomainCameraProjection(acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize(),dsLayout)||dsLayout.layoutKind)return 263;
    auto cpBody=dsBody;
    const auto locationOnly=cpBody.find("float4(uv.xy,-1,1)");
    if(locationOnly==std::string::npos)return 264;
    cpBody.replace(locationOnly,std::strlen("float4(uv.xy,-1,1)"),"p[0].p+float4(uv.xy,0,0)");
    const auto cpCamera=source.substr(0,cameraEnd+2)+"\n"+cpBody;
    ComPtr<ID3DBlob> cpDs;
    if(FAILED(D3DCompile(cpCamera.data(),cpCamera.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,cpDs.GetAddressOf(),nullptr))||
       !reflectDomainCameraProjection(cpDs->GetBufferPointer(),cpDs->GetBufferSize(),dsLayout)||
       dsLayout.layoutKind!=1||dsLayout.positionDependencies.cb0Rows!=rotRows||
       dsLayout.positionDependencies.otherOutputRows)return 265;
    // Actual compiler-reflected DS with invariant clip and a depth
    // varying that consumes only unchanged Z/W projection rows.
    const std::string clippedDsBody=R"(
struct CP{float4 p:POSITION;};
struct Factors{float e[3]:SV_TessFactor;float inside:SV_InsideTessFactor;};
struct O{float4 p:SV_Position;float clip:SV_ClipDistance0;float depth:TEXCOORD0;};
cbuffer SUserClipPlaneParameterProvider:register(b1){float4 _UserClipPlane;};
[domain("tri")]
O main(Factors f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p){
    float4 world=p[0].p+float4(uv.xy,0,0);
    O o;o.p=mul(world,_ViewRotProjectionMatrix);
    o.clip=dot(world,_UserClipPlane);o.depth=o.p.z/o.p.w;return o;
}
)";
    const auto clipDsText=source.substr(0,cameraEnd+2)+"\n"+clippedDsBody;
    ComPtr<ID3DBlob> clipDsCode;TessellationStageSignature clipDsSig{};
    if(FAILED(D3DCompile(clipDsText.data(),clipDsText.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,clipDsCode.GetAddressOf(),nullptr))||
       !reflectDomainCameraProjection(clipDsCode->GetBufferPointer(),clipDsCode->GetBufferSize(),dsLayout)||
       dsLayout.positionDependencies.otherOutputRows!=(3ull<<46)||
       !reflectTessellationStage(clipDsCode->GetBufferPointer(),clipDsCode->GetBufferSize(),false,clipDsSig,false,true)||
       !clipDsSig.domainOutput.valid)return 319;
    // Reuse one reflection across different policies. The stable-clip
    // result must never be cached as admission to the stricter route.
    {
        const auto* bytes=clipDsCode->GetBufferPointer();const auto size=clipDsCode->GetBufferSize();
        ShaderReflectionScope scope(bytes,size);
        CameraLayout shared{};
        if(!reflectDomainCameraProjection(bytes,size,shared,&scope)||
           shared.positionDependencies.otherOutputRows!=dsLayout.positionDependencies.otherOutputRows||
           !reflectTessellationStage(bytes,size,false,clipDsSig,false,true,&scope)||
           !clipDsSig.domainOutput.valid)return 742;
        if(!reflectTessellationStage(bytes,size,false,clipDsSig,false,false,&scope)||
           clipDsSig.domainOutput.valid)return 743;
        if(reflectTessellationStage(bytes,size,true,clipDsSig,false,false,&scope)||clipDsSig.valid)return 744;
    }
    if(!reflectTessellationStage(clipDsCode->GetBufferPointer(),clipDsCode->GetBufferSize(),false,clipDsSig)||
       clipDsSig.domainOutput.valid)return 320;
    auto badClipDs=clipDsText;
    const auto clipExpr=badClipDs.find("dot(world,_UserClipPlane)");
    if(clipExpr==std::string::npos)return 321;
    badClipDs.replace(clipExpr,std::strlen("dot(world,_UserClipPlane)"),"o.p.x");
    ComPtr<ID3DBlob> badClipDsCode;
    if(FAILED(D3DCompile(badClipDs.data(),badClipDs.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,badClipDsCode.GetAddressOf(),nullptr))||
       reflectDomainCameraProjection(badClipDsCode->GetBufferPointer(),badClipDsCode->GetBufferSize(),dsLayout))return 322;
    // Isolate declaration/operand limits independently of the compiler's
    // register allocation. These are parser fixtures, not live HS/DS links.
    const std::string cpDecl="ds_5_0\ndcl_input_control_point_count 3\n"
        "dcl_tessellator_domain domain_tri\ndcl_input vDomain.xyz\n";
    const std::string cpOutput="dcl_output_siv o0.xyzw, position\n";
    auto cpAvailable=[&](const std::string& decl,const std::string& code){
        return analyzePositionDependencies(cpDecl+decl+cpOutput+code+"\nret\n",0,32,false,true).available;
    };
    if(!cpAvailable("dcl_input vicp[3][0].xyzw\n","mov o0.xyzw, vicp[2][0].xyzw")||
       !cpAvailable("dcl_input vcp[3][0].xyzw\n","mov o0.xyzw, vcp[0][0].xyzw"))return 266;
    if(cpAvailable("dcl_input vicp[3][0].xyzw\n","mov o0.xyzw, vicp[3][0].xyzw")||
       cpAvailable("dcl_input vicp[4][0].xyzw\n","mov o0.xyzw, vicp[0][0].xyzw")||
       cpAvailable("dcl_input vicp[3][0].xyz\n","mov o0.xyzw, vicp[0][0].xyzw")||
       cpAvailable("dcl_input vicp[3][0].xyzw\n","mov o0.xyzw, vicp[0][1].xyzw")||
       cpAvailable("dcl_input vicp[3][0].xyzw\n","mov o0.xyzw, vicp[r0.x][0].xyzw")||
       cpAvailable("dcl_input vicp[2][0].xyzw\n","mov o0.xyzw, vicp[2][0].xyzw")||
       cpAvailable("dcl_input vicp[0][0].xyzw\n","mov o0.xyzw, vicp[0][0].xyzw")||
       cpAvailable("dcl_input vicp[3][0].xyzw\ndcl_input vicp[3][0].x\n","mov o0.xyzw, vicp[0][0].xyzw")||
       cpAvailable("dcl_input vpc[0].xyz\n","mov o0.xyzw, vpc[0].xyzw"))return 267;
    // Ordinary user patch constants are distinct from control points and
    // system tessellation factors. Compile a DS with a real patch varying.
    auto patchBody=dsBody;
    const std::string factorsEnd="float inside:SV_InsideTessFactor;";
    const auto factorsPos=patchBody.find(factorsEnd);
    if(factorsPos==std::string::npos)return 268;
    patchBody.insert(factorsPos+factorsEnd.size(),"float4 offset:TEXCOORD0;");
    const auto patchLocation=patchBody.find("float4(uv.xy,-1,1)");
    if(patchLocation==std::string::npos)return 268;
    patchBody.replace(patchLocation,std::strlen("float4(uv.xy,-1,1)"),
        "float4(uv.xy,-1,1)+f.offset");
    const auto patchCamera=source.substr(0,cameraEnd+2)+"\n"+patchBody;
    ComPtr<ID3DBlob> patchDs,patchErrors;
    const auto patchHr=D3DCompile(patchCamera.data(),patchCamera.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,patchDs.GetAddressOf(),patchErrors.GetAddressOf());
    if(FAILED(patchHr)||!patchDs){
        std::fprintf(stderr,"synthetic patch DS compilation failed: %08lx\n",static_cast<unsigned long>(patchHr));
        if(patchErrors)std::fwrite(patchErrors->GetBufferPointer(),1,patchErrors->GetBufferSize(),stderr);
        return 269;
    }
    if(!reflectDomainCameraProjection(patchDs->GetBufferPointer(),patchDs->GetBufferSize(),dsLayout)||
       dsLayout.layoutKind!=1||dsLayout.positionDependencies.cb0Rows!=rotRows||
       dsLayout.positionDependencies.otherOutputRows){
        // Print only this fixture's generated assembly, never game data.
        ComPtr<ID3DBlob> patchAsm;
        if(SUCCEEDED(D3DDisassemble(patchDs->GetBufferPointer(),patchDs->GetBufferSize(),0,nullptr,patchAsm.GetAddressOf()))&&patchAsm){
            std::string_view text(static_cast<const char*>(patchAsm->GetBufferPointer()),patchAsm->GetBufferSize());
            if(!text.empty()&&text.back()=='\0')text.remove_suffix(1);
            const auto deps=analyzePositionDependencies(text,0,32,false,true);
            std::fprintf(stderr,"synthetic patch DS parser available=%d failure=%u rows=%llx other=%llx\n",int(deps.available),
                static_cast<unsigned>(deps.failure),static_cast<unsigned long long>(deps.cb0Rows),static_cast<unsigned long long>(deps.otherOutputRows));
            std::fwrite(text.data(),1,text.size(),stderr);
        }
        return 269;
    }
    if(!cpAvailable("dcl_input vpc0.xyzw\n","mov o0.xyzw, vpc0.xyzw")||
       !cpAvailable("dcl_input vpc31.xyzw\n","mov o0.xyzw, vpc[31].xyzw")||
       !cpAvailable("dcl_input vpc[0].xyzw\n","mov o0.xyzw, vpc[0].xyzw")||
       !cpAvailable("dcl_input vpc[31].xyzw\n","mov o0.xyzw, vpc[31].xyzw")||
       !cpAvailable("dcl_input vpc[0].xyzw\n","if_nz vpc[0].x\nmov o0.xyzw, l(1,1,1,1)\nelse\nmov o0.xyzw, l(0,0,0,0)\nendif"))return 270;
    if(cpAvailable("dcl_input vpc32.xyzw\n","mov o0.xyzw, vpc32.xyzw")||
       cpAvailable("dcl_input vpc0.xyzw\n","mov o0.xyzw, vpc0[1].xyzw")||
       cpAvailable("dcl_input vpc0.xyzw\ndcl_input vpc[0].x\n","mov o0.xyzw, vpc0.xyzw")||
       cpAvailable("","mov o0.xyzw, vpc[0].xyzw")||
       cpAvailable("dcl_input vpc[32].xyzw\n","mov o0.xyzw, vpc[32].xyzw")||
       cpAvailable("dcl_input vpc[0].xyzw\n","mov o0.xyzw, vpc[r0.x].xyzw")||
       cpAvailable("dcl_input vpc[0].xyzw\ndcl_input vpc[0].x\n","mov o0.xyzw, vpc[0].xyzw")||
       cpAvailable("dcl_input vicp[3][0].xyzw\n","mov o0.xyzw, vpc[0].xyzw")||
       cpAvailable("dcl_input_siv vpc[0].x, finalTriUEq0EdgeTessFactor\n","mov o0.xyzw, vpc[0].xxxx")||
       cpAvailable("dcl_input vpc[0].x\n","if_nz vpc[0].y\nmov o0.xyzw, l(1,1,1,1)\nelse\nmov o0.xyzw, l(0,0,0,0)\nendif"))return 271;
    // Real compiled final DS previous-clip proof. A current projection
    // in the previous varying must not be accepted as a motion candidate.
    const auto motionDsBody=std::string(R"(
struct CP{float4 p:POSITION;};
struct Factors{float e[3]:SV_TessFactor;float inside:SV_InsideTessFactor;};
struct Out{float4 position:SV_Position;float3 previous:TEXCOORD3;};
[domain("tri")]
Out main(Factors f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p){
    Out o;float4 v=p[0].p+float4(uv.xy,0,0);
    o.position=mul(v,_ViewRotProjectionMatrix);
    o.previous=mul(v,_ViewRotProjectionMatrix_Previous).xyw;return o;
}
)");
    auto motionDsSource=source.substr(0,cameraEnd+2)+"\n"+motionDsBody;
    ComPtr<ID3DBlob> motionDsCode;CameraLayout motionDsLayout{};
    auto compileMotionDs=[&](){return D3DCompile(motionDsSource.data(),motionDsSource.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,motionDsCode.ReleaseAndGetAddressOf(),nullptr);};
    if(FAILED(compileMotionDs())||!reflectDomainCameraProjection(motionDsCode->GetBufferPointer(),motionDsCode->GetBufferSize(),motionDsLayout)||
       !motionDsLayout.motionVaryingCandidate)return 344;
    const std::string previousExpr="mul(v,_ViewRotProjectionMatrix_Previous).xyw";
    const auto previousPos=motionDsSource.find(previousExpr);
    if(previousPos==std::string::npos)return 345;
    motionDsSource.replace(previousPos,previousExpr.size(),"float3(0,0,1)");
    if(FAILED(compileMotionDs())||!reflectDomainCameraProjection(motionDsCode->GetBufferPointer(),motionDsCode->GetBufferSize(),motionDsLayout)||
       motionDsLayout.motionVaryingCandidate)return 346;
    motionDsSource.replace(previousPos,std::strlen("float3(0,0,1)"),"mul(v,_ViewRotProjectionMatrix).xyw");
    if(FAILED(compileMotionDs())||reflectDomainCameraProjection(motionDsCode->GetBufferPointer(),motionDsCode->GetBufferSize(),motionDsLayout))return 347;
    // Compile a matched HS/DS pair, with both point and ordinary patch
    // varyings. Structural reflection alone cannot establish invariance.
    const std::string linkedHs=R"(
struct CP{float4 p:POSITION;};
struct Factors{float e[3]:SV_TessFactor;float inside:SV_InsideTessFactor;float4 offset:TEXCOORD0;};
Factors constants(InputPatch<CP,3> p){
    Factors f; f.e[0]=f.e[1]=f.e[2]=f.inside=1;f.offset=p[0].p;return f;
}
[domain("tri")][partitioning("integer")][outputtopology("triangle_cw")]
[outputcontrolpoints(3)][patchconstantfunc("constants")]
CP main(InputPatch<CP,3> p,uint i:SV_OutputControlPointID){return p[i];}
)";
    auto linkedBody=patchBody;
    const auto linkedPos=linkedBody.find("float4(uv.xy,-1,1)+f.offset");
    if(linkedPos==std::string::npos)return 272;
    linkedBody.replace(linkedPos,std::strlen("float4(uv.xy,-1,1)+f.offset"),
        "p[0].p+float4(uv.xy,0,0)+f.offset");
    const auto linkedCamera=source.substr(0,cameraEnd+2)+"\n"+linkedBody;
    ComPtr<ID3DBlob> linkedHsCode,linkedDsCode;
    if(FAILED(D3DCompile(linkedHs.data(),linkedHs.size(),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,linkedHsCode.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(linkedCamera.data(),linkedCamera.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,linkedDsCode.GetAddressOf(),nullptr)))return 273;
    TessellationStageSignature hsSig{},dsSig{};
    if(!reflectTessellationStage(linkedHsCode->GetBufferPointer(),linkedHsCode->GetBufferSize(),true,hsSig)||
       !reflectTessellationStage(linkedDsCode->GetBufferPointer(),linkedDsCode->GetBufferSize(),false,dsSig)||
       hsSig.controlPoints!=3||dsSig.controlPoints!=3||!dsSig.points.count||
       !tessellationLinkCompatible(hsSig,dsSig))return 274;
    // The VS must produce an ordinary position varying, and IA patch
    // size must match the HS input count, not the DS output count.
    const std::string linkedVs="float4 main(uint i:SV_VertexID):POSITION{return float4(float(i),0,0,1);}";
    ComPtr<ID3DBlob> linkedVsCode;
    StageSignature linkedVertex{};
    if(FAILED(compile(linkedVs,linkedVsCode))||
       !reflectTessellationVertex(linkedVsCode->GetBufferPointer(),linkedVsCode->GetBufferSize(),linkedVertex)||
       hsSig.inputControlPoints!=3||
       !tessellationInputCompatible(linkedVertex,hsSig,D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST))return 279;
    if(tessellationInputCompatible(linkedVertex,hsSig,D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST)||
       tessellationInputCompatible(linkedVertex,hsSig,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST)||
       tessellationInputCompatible(linkedVertex,dsSig,D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST)||
       tessellationLinkCompatible(dsSig,hsSig))return 280;
    auto wrongVertex=linkedVertex;
    ++wrongVertex.parameters[0].semantic;
    if(tessellationInputCompatible(wrongVertex,hsSig,D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST)||
       reflectTessellationVertex(blob->GetBufferPointer(),blob->GetBufferSize(),wrongVertex)||wrongVertex.valid)return 281;
    auto differentOutputCount=hsSig;
    differentOutputCount.controlPoints=4;
    if(!tessellationInputCompatible(linkedVertex,differentOutputCount,D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST)||
       tessellationLinkCompatible(differentOutputCount,dsSig))return 282;
    auto incompatibleDs=dsSig;
    incompatibleDs.controlPoints=4;
    if(tessellationLinkCompatible(hsSig,incompatibleDs))return 275;
    incompatibleDs=dsSig;
    incompatibleDs.points.parameters[0].reg=(incompatibleDs.points.parameters[0].reg+1)%32;
    if(tessellationLinkCompatible(hsSig,incompatibleDs))return 276;
    incompatibleDs=dsSig;
    bool changedPatch=false;
    for(UINT i=0;i<incompatibleDs.patch.count;++i){
        auto& p=incompatibleDs.patch.parameters[i];
        if(p.system==D3D_NAME_UNDEFINED){++p.semantic;changedPatch=true;break;}
    }
    if(!changedPatch||tessellationLinkCompatible(hsSig,incompatibleDs))return 277;
    if(reflectTessellationStage(linkedHsCode->GetBufferPointer(),linkedHsCode->GetBufferSize(),false,dsSig)||
       dsSig.valid||tessellationLinkCompatible(hsSig,dsSig))return 278;
    // Each emitted vertex must carry the stable previous clip x,y,w.
    auto motionGs=gsCamera;
    const std::string outDecl="float4 position:SV_Position;";
    motionGs.replace(motionGs.find(outDecl),outDecl.size(),outDecl+" float3 previous:TEXCOORD3;");
    for(unsigned i=0;i<3;++i){
        const auto append=motionGs.find("output.Append(v);",i?motionGs.find("mul(input["+std::to_string(i)+"].position,_ViewRotProjectionMatrix)"):0);
        if(append==std::string::npos)return 203;
        motionGs.insert(append,"v.previous=mul(input["+std::to_string(i)+"].position,_ViewRotProjectionMatrix_Previous).xyw;");
    }
    ComPtr<ID3DBlob> motionGsBlob;CameraLayout motionGsLayout{};
    auto compileGs=[&](const std::string& code){return D3DCompile(code.data(),code.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,motionGsBlob.ReleaseAndGetAddressOf(),nullptr);};
    if(FAILED(compileGs(motionGs))||!reflectGeometryCameraProjection(motionGsBlob->GetBufferPointer(),motionGsBlob->GetBufferSize(),motionGsLayout)||
       !motionGsLayout.motionVaryingCandidate)return 204;
    const std::string lastPrevious="mul(input[2].position,_ViewRotProjectionMatrix_Previous).xyw";
    const auto lastPreviousPos=motionGs.find(lastPrevious);
    if(lastPreviousPos==std::string::npos)return 205;
    motionGs.replace(lastPreviousPos,lastPrevious.size(),"float3(0,0,1)");
    if(FAILED(compileGs(motionGs))||!reflectGeometryCameraProjection(motionGsBlob->GetBufferPointer(),motionGsBlob->GetBufferSize(),motionGsLayout)||
       motionGsLayout.motionVaryingCandidate)return 206;
    CameraLayout wrongStage{};
    if(reflectCameraProjection(gsCameraBlob->GetBufferPointer(),gsCameraBlob->GetBufferSize(),wrongStage)||
       reflectGeometryCameraProjection(blob->GetBufferPointer(),blob->GetBufferSize(),gsLayout)||
       gsLayout.layoutKind||gsLayout.positionDependencies.available)return 181;
    if(reflectGeometryCameraProjection(gsBlob->GetBufferPointer(),gsBlob->GetBufferSize(),gsLayout)||
       gsLayout.layoutKind)return 182; // unrelated cbuffer layout
    // One emitted vertex uses a different transform. A union-only
    // dependency classifier would incorrectly accept this shader.
    const std::string projected="mul(input[2].position,_ViewRotProjectionMatrix)";
    const auto projectedPos=gsCamera.find(projected);
    if(projectedPos==std::string::npos)return 183;
    gsCamera.replace(projectedPos,projected.size(),"mul(input[2].position,_ViewProjectionMatrix)");
    if(FAILED(D3DCompile(gsCamera.data(),gsCamera.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,
       gsCameraBlob.ReleaseAndGetAddressOf(),nullptr)))return 184;
    if(reflectGeometryCameraProjection(gsCameraBlob->GetBufferPointer(),gsCameraBlob->GetBufferSize(),gsLayout)||
       gsLayout.layoutKind)return 185;
    // Exact synthetic assembly checks: unrelated output and overwritten temp
    // must not leak into the position; unsupported flow must refuse.
    const char* lines="vs_5_0\n"
        "dcl_temps 2\n"
        "mov r0.xyzw, cb0[30].xyzw\n"
        "mov r0.xyzw, v0.xyzw\n"
        "mov o1.xyzw, cb0[40].xyzw\n"
        "dp4 o0.x, r0.xyzw, cb0[44].xyzw\n"
        "dp4 o0.y, r0.xyzw, cb0[45].xyzw\n"
        "dp4 o0.z, r0.xyzw, cb0[46].xyzw\n"
        "dp4 o0.w, r0.xyzw, cb0[47].xyzw\nret\n";
    if(position_detail::headerClass("// comment\nvs_4_0\nret\n")!=2||position_detail::headerClass("vs_4_1\n")!=3||position_detail::headerClass("unknown\n")!=4)return 41;
    std::string sm4lines=lines;sm4lines.replace(0,6,"vs_4_0");
    const auto sm4=analyzePositionDependencies(sm4lines,0);
    if(!sm4.available||sm4.cb0Rows!=rotRows||analyzePositionDependencies("vs_4_1\nret\n",0).failure!=PositionFailure::incomplete)return 46;
    // Exercise the real compiler/disassembler and D3DReflect for SM4.0 too.
    ComPtr<ID3DBlob> sm4blob;CameraLayout sm4layout{};
    if(FAILED(D3DCompile(source.data(),source.size(),nullptr,nullptr,nullptr,"main","vs_4_0",0,0,sm4blob.GetAddressOf(),nullptr))||
       !reflectCameraProjection(sm4blob->GetBufferPointer(),sm4blob->GetBufferSize(),sm4layout)||
       !sm4layout.positionDependencies.available||sm4layout.positionDependencies.reflectedMajor!=4||sm4layout.positionDependencies.headerClass!=2||
       (sm4layout.positionDependencies.cb0Rows&rotRows)!=rotRows)return 47;
    // Compile and reflect the supported SM4.1 profile using the same layout.
    ComPtr<ID3DBlob> sm41blob;CameraLayout sm41layout{};
    if(FAILED(D3DCompile(source.data(),source.size(),nullptr,nullptr,nullptr,"main","vs_4_1",0,0,sm41blob.GetAddressOf(),nullptr))||
       !reflectCameraProjection(sm41blob->GetBufferPointer(),sm41blob->GetBufferSize(),sm41layout)||
       !sm41layout.positionDependencies.available||sm41layout.positionDependencies.reflectedMajor!=4||
       sm41layout.positionDependencies.reflectedMinor!=1||sm41layout.positionDependencies.headerClass!=3||
       (sm41layout.positionDependencies.cb0Rows&rotRows)!=rotRows)return 72;
    // Synthetic skinned-position dependency: relative bone address is
    // derived from cb0 row 8, so it must remain in the conservative union.
    const char* skin="vs_4_0\n"
        "dcl_constantbuffer CB4[192], dynamicIndexed\n"
        "dcl_constantbuffer CB6[192], dynamicIndexed\n"
        "mov r0.x, cb0[8].x\n"
        "mov r1.xyzw, cb4[r0.x + 2].xyzw\n"
        "add r1.xyzw, r1.xyzw, cb6[r0.x].xyzw\n"
        "add o0.xyzw, r1.xyzw, cb0[44].xyzw\nret\n";
    const auto skinDeps=analyzePositionDependencies(skin,0);
    if(!skinDeps.available||skinDeps.cb0Rows!=((std::uint64_t(1)<<8)|(std::uint64_t(1)<<44)))return 48;
    if(analyzePositionDependencies("vs_4_0\nmov r0.x, v0.x\nmov o0.xyzw, cb4[r0.x].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex||
       analyzePositionDependencies("vs_4_0\ndcl_constantbuffer CB4[192], dynamicIndexed\nmov o0.xyzw, cb4[r0.x].xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies("vs_4_0\ndcl_constantbuffer CB4[192], dynamicIndexed\nmov r0.x, v0.x\nmov o0.xyzw, cb4[r0.x + 192].xyzw\nret\n",0).failure!=PositionFailure::dynamicIndex)return 49;
    // Full overwrite of the address removes the earlier cb0 dependency.
    std::string overwritten=skin;
    auto where=overwritten.find("mov r1.xyzw");
    overwritten.insert(where,"mov r0.x, v0.x\n");
    const auto overwrittenDeps=analyzePositionDependencies(overwritten,0);
    if(!overwrittenDeps.available||overwrittenDeps.cb0Rows!=(std::uint64_t(1)<<44))return 50;
    // A full-vector move/multiply must not contaminate the independent
    // position lane with a viewport-only dependency from another lane.
    const char* independent="vs_5_0\n"
        "mov r0.xyzw, cb0[52].xyzw\n"
        "mov r0.x, v0.x\n"
        "mov r1.xyzw, r0.yxxx\n"
        "mul r1.xyzw, r1.xyzw, v1.xyzw\n"
        "add o0.xyzw, r1.yyyy, cb0[44].xyzw\n"
        "mov o1.xyzw, r1.xxxx\nret\n";
    const auto separated=analyzePositionDependencies(independent,0);
    if(!separated.available||separated.cb0Rows!=(std::uint64_t(1)<<44)||
       separated.otherOutputRows!=(std::uint64_t(1)<<52))return 68;
    // Dot products still depend on all participating source components.
    const auto coupled=analyzePositionDependencies(
        "vs_5_0\nmov r0.xyzw, cb0[52].xyzw\nmov r0.x, v0.x\n"
        "dp4 o0.xyzw, r0.xyzw, cb0[44].xyzw\nret\n",0);
    if(!coupled.available||coupled.cb0Rows!=((std::uint64_t(1)<<44)|(std::uint64_t(1)<<52)))return 69;
    // In-place swizzle must read the old vector before any lane is updated.
    const auto alias=analyzePositionDependencies(
        "vs_5_0\nmov r0.xyzw, cb0[44].xyzw\nmov r0.x, cb0[52].x\n"
        "mov r0.xyzw, r0.yxxx\nmov o0.xyzw, r0.xxxx\nret\n",0);
    if(!alias.available||alias.cb0Rows!=(std::uint64_t(1)<<44))return 70;
    const auto uncertain=analyzePositionDependencies(
        "vs_5_0\nmov r0.xyzw, cb0[52].xyzw\nmov r0.x, v0.x\n"
        "mov r1.xy, r0.xy\nmov o0.xyzw, r1.xxxx\nret\n",0);
    if(!uncertain.available||uncertain.cb0Rows!=(std::uint64_t(1)<<52))return 71;
    const auto direct=analyzePositionDependencies(lines,0);
    if(!direct.available||direct.cb0Rows!=rotRows||direct.failure!=PositionFailure::none)return 24;
    if(analyzePositionDependencies("vs_5_0\nif_nz v0.x\nret\n",0).failure!=PositionFailure::opcode||
       analyzePositionDependencies("vs_5_0\nmov o0.xyzw, r0.xyzw\nret\n",0).failure!=PositionFailure::uninitialized||
       analyzePositionDependencies("vs_5_0\nmov o0.x, cb0[44].x\nret\n",0).failure!=PositionFailure::incomplete||
       analyzePositionDependencies("vs_5_0\ndcl_constantbuffer CB0[58], dynamicIndexed\nret\n",0).failure!=PositionFailure::dynamicIndex)return 40;
    if(analyzePositionDependencies("vs_5_0\nmov o0.xyzw, cb0[r0.x+44].xyzw\nret\n",0).available||
       analyzePositionDependencies("vs_5_0\nif_nz v0.x\nmov o0.xyzw, cb0[44].xyzw\nendif\nret\n",0).available||
       analyzePositionDependencies("vs_5_0\nmov o0.x, cb0[44].x\nret\n",0).available)return 25;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<ID3D11VertexShader> vs;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf()))||
       FAILED(d->CreateVertexShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,vs.GetAddressOf())))return 3;
    // Actual GS object and stage-specific source, independent of the
    // vertex registry. Unknown/reset/invalid buffer never inherit proof.
    ComPtr<ID3D11GeometryShader> registeredGs,unregisteredGs;
    if(FAILED(d->CreateGeometryShader(acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize(),nullptr,registeredGs.GetAddressOf()))||
       FAILED(d->CreateGeometryShader(gsBlob->GetBufferPointer(),gsBlob->GetBufferSize(),nullptr,unregisteredGs.GetAddressOf())))return 186;
    GeometryCameraRegistry gsRegistry;
    std::array<char,65> gsDigest{},otherDigest{},foundDigest{};
    gsDigest.fill('a');gsDigest[64]=0;otherDigest=gsDigest;otherDigest[0]='b';
    CameraLayout foundGs{};
    if(gsRegistry.lookup(registeredGs.Get(),foundGs,foundDigest)||foundDigest[0])return 187;
    if(!gsRegistry.registerShader(registeredGs.Get(),acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize(),gsDigest)||
       gsRegistry.registerShader(registeredGs.Get(),acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize(),otherDigest)||
       gsRegistry.registerShader(unregisteredGs.Get(),gsBlob->GetBufferPointer(),gsBlob->GetBufferSize(),otherDigest)||
       !gsRegistry.lookup(registeredGs.Get(),foundGs,foundDigest)||foundDigest!=gsDigest)return 188;
    D3D11_BUFFER_DESC geometryBd{};geometryBd.ByteWidth=960;geometryBd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    geometryBd.Usage=D3D11_USAGE_DYNAMIC;geometryBd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> gsBuffer,wrongGsBuffer;
    if(FAILED(d->CreateBuffer(&geometryBd,nullptr,gsBuffer.GetAddressOf())))return 189;
    geometryBd.ByteWidth=928;
    if(FAILED(d->CreateBuffer(&geometryBd,nullptr,wrongGsBuffer.GetAddressOf())))return 190;
    auto* gsRaw=gsBuffer.Get();auto* wrongRaw=wrongGsBuffer.Get();
    c->GSSetShader(registeredGs.Get(),nullptr,0);c->GSSetConstantBuffers(0,1,&gsRaw);
    if(gsRegistry.boundSource(c.Get(),foundDigest).Get()!=gsBuffer.Get()||foundDigest!=gsDigest)return 191;
    // A DEFAULT allocation is a candidate only, never evidence that a
    // complete upload happened. Exercise the exact same mirror contract
    // used by private VS and GS projection submission.
    auto defaultBd=geometryBd;defaultBd.ByteWidth=960;defaultBd.Usage=D3D11_USAGE_DEFAULT;defaultBd.CPUAccessFlags=0;
    ComPtr<ID3D11Buffer> gsDefault;
    if(FAILED(d->CreateBuffer(&defaultBd,nullptr,gsDefault.GetAddressOf())))return 301;
    if(!nativeUploadDescriptor(defaultBd,960,true)||nativeUploadDescriptor(defaultBd,960,false))return 302;
    auto* defaultRaw=gsDefault.Get();c->GSSetConstantBuffers(0,1,&defaultRaw);
    ComPtr<ID3D11GeometryShader> exactGs;
    if(gsRegistry.boundSource(c.Get(),foundDigest,&exactGs).Get()!=defaultRaw||
       foundDigest!=gsDigest||exactGs.Get()!=registeredGs.Get())return 303;
    NativeUploadMirror upload;
    std::array<float,240> data{},copy{};UINT64 epoch{};
    if(!upload.watch(defaultRaw)||upload.read(defaultRaw,copy.data(),240,&epoch))return 304;
    data[208]=128.f;data[209]=72.f;data[239]=9.f;
    c->UpdateSubresource(defaultRaw,0,nullptr,data.data(),0,0);
    upload.update(defaultRaw,0,nullptr,data.data(),true);
    if(!upload.read(defaultRaw,copy.data(),240,&epoch)||!epoch||copy!=data)return 305;
    upload.invalidate(defaultRaw);
    if(upload.read(defaultRaw,copy.data(),240,&epoch))return 306;
    auto immutableBd=defaultBd;immutableBd.Usage=D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA initial{data.data(),0,0};ComPtr<ID3D11Buffer> immutable;
    if(FAILED(d->CreateBuffer(&immutableBd,&initial,immutable.GetAddressOf())))return 307;
    auto* immutableRaw=immutable.Get();c->GSSetConstantBuffers(0,1,&immutableRaw);
    if(gsRegistry.boundSource(c.Get(),foundDigest,&exactGs)||foundDigest[0]||exactGs||upload.watch(immutableRaw))return 308;
    c->GSSetConstantBuffers(0,1,&wrongRaw);
    if(gsRegistry.boundSource(c.Get(),foundDigest)||foundDigest[0])return 192;
    c->GSSetConstantBuffers(0,1,&gsRaw);c->GSSetShader(unregisteredGs.Get(),nullptr,0);
    if(gsRegistry.boundSource(c.Get(),foundDigest)||foundDigest[0])return 193;
    c->GSSetShader(registeredGs.Get(),nullptr,0);gsRegistry.reset();
    if(gsRegistry.boundSource(c.Get(),foundDigest)||foundDigest[0])return 194;
    c->GSSetShader(nullptr,nullptr,0);ID3D11Buffer* noGsBuffer=nullptr;c->GSSetConstantBuffers(0,1,&noGsBuffer);
    // Exact DS creation identity, independent stage binding and reset.
    // No live draw admission; an upload candidate still needs freshness.
    ComPtr<ID3D11DomainShader> registeredDs,unknownDs;
    ComPtr<ID3D11HullShader> registeredHs;
    if(FAILED(d->CreateDomainShader(cpDs->GetBufferPointer(),cpDs->GetBufferSize(),nullptr,registeredDs.GetAddressOf()))||
       FAILED(d->CreateDomainShader(patchDs->GetBufferPointer(),patchDs->GetBufferSize(),nullptr,unknownDs.GetAddressOf()))||
       FAILED(d->CreateHullShader(linkedHsCode->GetBufferPointer(),linkedHsCode->GetBufferSize(),nullptr,registeredHs.GetAddressOf())))return 310;
    DomainCameraRegistry dsRegistry;
    CameraLayout foundDs{};ComPtr<ID3D11DomainShader> exactDs;
    if(dsRegistry.lookup(registeredDs.Get(),foundDs,foundDigest)||foundDigest[0]||
       !dsRegistry.registerShader(registeredDs.Get(),cpDs->GetBufferPointer(),cpDs->GetBufferSize(),gsDigest)||
       dsRegistry.registerShader(registeredDs.Get(),cpDs->GetBufferPointer(),cpDs->GetBufferSize(),otherDigest)||
       dsRegistry.registerShader(unknownDs.Get(),acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize(),otherDigest)||
       !dsRegistry.lookup(registeredDs.Get(),foundDs,foundDigest)||foundDigest!=gsDigest||
       foundDs.positionDependencies.cb0Rows!=rotRows)return 311;
    c->DSSetShader(registeredDs.Get(),nullptr,0);c->DSSetConstantBuffers(0,1,&gsRaw);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs)||foundDigest[0]||exactDs)return 312;
    c->HSSetShader(registeredHs.Get(),nullptr,0);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs).Get()!=gsRaw||foundDigest!=gsDigest||exactDs.Get()!=registeredDs.Get())return 313;
    c->GSSetShader(registeredGs.Get(),nullptr,0);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs)||foundDigest[0]||exactDs)return 314;
    c->GSSetShader(nullptr,nullptr,0);
    c->DSSetConstantBuffers(0,1,&defaultRaw);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs).Get()!=defaultRaw||exactDs.Get()!=registeredDs.Get())return 315;
    c->DSSetConstantBuffers(0,1,&wrongRaw);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs)||foundDigest[0]||exactDs)return 316;
    c->DSSetConstantBuffers(0,1,&gsRaw);c->DSSetShader(unknownDs.Get(),nullptr,0);
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs)||foundDigest[0]||exactDs)return 317;
    c->DSSetShader(registeredDs.Get(),nullptr,0);dsRegistry.reset();
    if(dsRegistry.boundSource(c.Get(),foundDigest,&exactDs)||foundDigest[0]||exactDs)return 318;
    c->DSSetShader(nullptr,nullptr,0);c->HSSetShader(nullptr,nullptr,0);
    c->DSSetConstantBuffers(0,1,&noGsBuffer);
    // Live structural tessellation linkage with exact retained identities.
    // Use the matched compiler fixture, not the isolated DS camera tests.
    ComPtr<ID3D11VertexShader> tessVs;
    ComPtr<ID3D11DomainShader> tessDs;
    if(FAILED(d->CreateVertexShader(linkedVsCode->GetBufferPointer(),linkedVsCode->GetBufferSize(),nullptr,tessVs.GetAddressOf()))||
       FAILED(d->CreateDomainShader(linkedDsCode->GetBufferPointer(),linkedDsCode->GetBufferSize(),nullptr,tessDs.GetAddressOf())))return 320;
    GeometryStageLinks tessLinks;
    c->VSSetShader(tessVs.Get(),nullptr,0);c->HSSetShader(registeredHs.Get(),nullptr,0);
    c->DSSetShader(tessDs.Get(),nullptr,0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    ComPtr<ID3D11HullShader> exactHull;
    D3D11_PRIMITIVE_TOPOLOGY exactTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;
    auto tessMatch=[&](){return tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology);};
    if(finalVertexProjectionStage(c.Get())||finalVertexProjectionStage(nullptr))return 348;
    if(tessMatch()||!tessLinks.addVertex(tessVs.Get(),linkedVsCode->GetBufferPointer(),linkedVsCode->GetBufferSize())||
       !tessLinks.addHull(registeredHs.Get(),linkedHsCode->GetBufferPointer(),linkedHsCode->GetBufferSize())||
       !tessLinks.addDomain(tessDs.Get(),linkedDsCode->GetBufferPointer(),linkedDsCode->GetBufferSize())||
       tessMatch()||!tessLinks.addViewportDomain(tessDs.Get(),linkedDsCode->GetBufferPointer(),linkedDsCode->GetBufferSize())||
       !tessMatch()||exactHull.Get()!=registeredHs.Get()||exactTopology!=D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST)return 321;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST);
    if(tessMatch()||exactHull||exactTopology!=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)return 322;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    c->GSSetShader(registeredGs.Get(),nullptr,0);
    if(tessMatch())return 323;
    c->GSSetShader(nullptr,nullptr,0);c->DSSetShader(unknownDs.Get(),nullptr,0);
    if(tessMatch())return 324;
    c->DSSetShader(tessDs.Get(),nullptr,0);c->HSSetShader(nullptr,nullptr,0);
    if(tessMatch())return 325;
    c->HSSetShader(registeredHs.Get(),nullptr,0);c->VSSetShader(vs.Get(),nullptr,0);
    if(tessMatch())return 326;
    c->VSSetShader(tessVs.Get(),nullptr,0);
    if(!tessMatch()||!tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology,true))return 327;
    // Structural linkage alone permits camera/resource-dependent upstream
    // stages. The separate private projection gate must refuse them.
    const std::string resourceVs="cbuffer Upstream:register(b0){float4 v;} float4 main(uint i:SV_VertexID):POSITION{return v+float4(float(i),0,0,1);}";
    ComPtr<ID3DBlob> resourceVsCode;ComPtr<ID3D11VertexShader> resourceVertex;
    if(FAILED(compile(resourceVs,resourceVsCode))||
       FAILED(d->CreateVertexShader(resourceVsCode->GetBufferPointer(),resourceVsCode->GetBufferSize(),nullptr,resourceVertex.GetAddressOf()))||
       !tessLinks.addVertex(resourceVertex.Get(),resourceVsCode->GetBufferPointer(),resourceVsCode->GetBufferSize()))return 329;
    c->VSSetShader(resourceVertex.Get(),nullptr,0);
    if(!tessMatch()||tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology,true)||exactHull)return 330;
    c->VSSetShader(tessVs.Get(),nullptr,0);
    auto resourceHs=linkedHs;
    const auto factorPos=resourceHs.find("f.offset=p[0].p;");
    if(factorPos==std::string::npos)return 331;
    resourceHs.replace(factorPos,std::strlen("f.offset=p[0].p;"),"f.offset=p[0].p+shift;");
    resourceHs.insert(0,"cbuffer Upstream:register(b0){float4 shift;};\n");
    ComPtr<ID3DBlob> resourceHsCode;ComPtr<ID3D11HullShader> resourceHull;
    if(FAILED(D3DCompile(resourceHs.data(),resourceHs.size(),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,resourceHsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateHullShader(resourceHsCode->GetBufferPointer(),resourceHsCode->GetBufferSize(),nullptr,resourceHull.GetAddressOf()))||
       !tessLinks.addHull(resourceHull.Get(),resourceHsCode->GetBufferPointer(),resourceHsCode->GetBufferSize()))return 332;
    c->HSSetShader(resourceHull.Get(),nullptr,0);
    if(!tessMatch()||tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology,true)||exactHull)return 333;
    c->HSSetShader(registeredHs.Get(),nullptr,0);
    if(!tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology,true))return 334;
    // The exact Dunia provider may be shared upstream only for origin
    // and scale fields. The DS substitution leaves these bytes unchanged.
    const auto upstreamCamera=source.substr(0,cameraEnd+2)+"\n";
    auto cameraVs=upstreamCamera+"float4 main(uint i:SV_VertexID):POSITION{return float4(float(i),0,0,1)+_CameraPositionFractions_ZOffsetWS;}";
    auto cameraHs=linkedHs;
    cameraHs.replace(factorPos,std::strlen("f.offset=p[0].p;"),"f.offset=p[0].p+_CameraPosition_DistanceScale;");
    cameraHs.insert(0,upstreamCamera);
    ComPtr<ID3DBlob> cameraVsCode,cameraHsCode;ComPtr<ID3D11VertexShader> cameraVertex;
    ComPtr<ID3D11HullShader> cameraHull;
    if(FAILED(compile(cameraVs,cameraVsCode))||
       FAILED(d->CreateVertexShader(cameraVsCode->GetBufferPointer(),cameraVsCode->GetBufferSize(),nullptr,cameraVertex.GetAddressOf()))||
       !tessLinks.addVertex(cameraVertex.Get(),cameraVsCode->GetBufferPointer(),cameraVsCode->GetBufferSize())||
       FAILED(D3DCompile(cameraHs.data(),cameraHs.size(),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,cameraHsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateHullShader(cameraHsCode->GetBufferPointer(),cameraHsCode->GetBufferSize(),nullptr,cameraHull.GetAddressOf()))||
       !tessLinks.addHull(cameraHull.Get(),cameraHsCode->GetBufferPointer(),cameraHsCode->GetBufferSize()))return 335;
    c->VSSetShader(cameraVertex.Get(),nullptr,0);c->HSSetShader(cameraHull.Get(),nullptr,0);
    c->VSSetConstantBuffers(0,1,&gsRaw);c->HSSetConstantBuffers(0,1,&gsRaw);c->DSSetConstantBuffers(0,1,&gsRaw);
    auto sharedMatch=[&](){return tessLinks.matchesTessellation(c.Get(),tessDs.Get(),&exactHull,&exactTopology,true,gsRaw);};
    if(!tessMatch()||!sharedMatch())return 336;
    c->VSSetConstantBuffers(0,1,&defaultRaw);
    if(sharedMatch()||exactHull)return 337;
    c->VSSetConstantBuffers(0,1,&gsRaw);c->HSSetConstantBuffers(0,1,&defaultRaw);
    if(sharedMatch()||exactHull)return 338;
    c->HSSetConstantBuffers(0,1,&gsRaw);c->DSSetConstantBuffers(0,1,&defaultRaw);
    if(sharedMatch()||exactHull)return 339;
    c->DSSetConstantBuffers(0,1,&gsRaw);
    auto projectionVs=upstreamCamera+"float4 main(uint i:SV_VertexID):POSITION{return mul(float4(float(i),0,0,1),_ViewRotProjectionMatrix);}";
    ComPtr<ID3DBlob> projectionVsCode;ComPtr<ID3D11VertexShader> projectionVertex;
    if(FAILED(compile(projectionVs,projectionVsCode))||
       FAILED(d->CreateVertexShader(projectionVsCode->GetBufferPointer(),projectionVsCode->GetBufferSize(),nullptr,projectionVertex.GetAddressOf()))||
       !tessLinks.addVertex(projectionVertex.Get(),projectionVsCode->GetBufferPointer(),projectionVsCode->GetBufferSize()))return 340;
    c->VSSetShader(projectionVertex.Get(),nullptr,0);
    if(!tessMatch()||sharedMatch()||exactHull)return 341;
    c->VSSetShader(resourceVertex.Get(),nullptr,0);
    if(!tessMatch()||sharedMatch()||exactHull)return 342;
    c->VSSetShader(cameraVertex.Get(),nullptr,0);
    if(!sharedMatch())return 343;
    // Exact tree-style auxiliary providers: ordinary nonprojecting VS
    // still requires the same native camera b0 as the final DS. Unknown
    // fields/slots or a caller without the archived identity remain refused.
    const std::string treeAux=
        "cbuffer CSceneGeometry:register(b1){float4 pad0:packoffset(c0);float4 _MeshDecompression:packoffset(c1);float4 pad2:packoffset(c2);};\n"
        "cbuffer CTreeBatchRenderProvider_CS:register(b2){int _TreeAttachmentStart:packoffset(c0.x);};\n";
    const auto treeVs=upstreamCamera+treeAux+
        "float4 main(uint i:SV_VertexID):POSITION{return float4(float(i+_TreeAttachmentStart),0,0,1)+_CameraPositionFractions_ZOffsetWS+_MeshDecompression;}";
    ComPtr<ID3DBlob> treeVsCode;ComPtr<ID3D11VertexShader> treeVertex;
    if(FAILED(compile(treeVs,treeVsCode))||
       FAILED(d->CreateVertexShader(treeVsCode->GetBufferPointer(),treeVsCode->GetBufferSize(),nullptr,treeVertex.GetAddressOf())))return 305;
    ComPtr<ID3D11ShaderReflection> treeReflection;D3D11_SHADER_DESC treeDesc{};
    if(FAILED(D3DReflect(treeVsCode->GetBufferPointer(),treeVsCode->GetBufferSize(),IID_PPV_ARGS(treeReflection.GetAddressOf())))||
       FAILED(treeReflection->GetDesc(&treeDesc))||reflectUpstreamResources(treeReflection.Get(),treeDesc,true)||
       !reflectUpstreamResources(treeReflection.Get(),treeDesc,true,true)||
       !tessLinks.addVertex(treeVertex.Get(),treeVsCode->GetBufferPointer(),treeVsCode->GetBufferSize(),true))return 306;
    c->VSSetShader(treeVertex.Get(),nullptr,0);
    if(!sharedMatch())return 307;
    c->VSSetConstantBuffers(0,1,&defaultRaw);
    if(sharedMatch()||exactHull)return 308;
    c->VSSetConstantBuffers(0,1,&gsRaw);
    auto badTree=treeVs;const auto field=badTree.find("_MeshDecompression");
    if(field==std::string::npos)return 309;
    for(auto pos=badTree.find("_MeshDecompression");pos!=std::string::npos;pos=badTree.find("_MeshDecompression",pos+1))
        badTree.replace(pos,std::strlen("_MeshDecompression"),"_UnknownTreeField");
    ComPtr<ID3DBlob> badTreeCode;
    if(FAILED(compile(badTree,badTreeCode)))return 310;
    treeReflection.Reset();
    if(FAILED(D3DReflect(badTreeCode->GetBufferPointer(),badTreeCode->GetBufferSize(),IID_PPV_ARGS(treeReflection.GetAddressOf())))||
       FAILED(treeReflection->GetDesc(&treeDesc))||reflectUpstreamResources(treeReflection.Get(),treeDesc,true,true))return 311;
    // Archived HS use only native camera origin/scale and Vegetation b1
    // displacement parameters. The fixture uses synthetic equivalent HLSL.
    auto treeHullSource=cameraHs;
    treeHullSource.insert(0,"cbuffer Vegetation:register(b1){float4 _DisplaceModifier:packoffset(c5);float4 unusedEnd:packoffset(c15);};\n");
    const auto hullOffset=treeHullSource.find("f.offset=p[0].p+_CameraPosition_DistanceScale;");
    if(hullOffset==std::string::npos)return 312;
    treeHullSource.replace(hullOffset,std::strlen("f.offset=p[0].p+_CameraPosition_DistanceScale;"),
        "f.offset=p[0].p+_CameraPosition_DistanceScale+_DisplaceModifier;");
    ComPtr<ID3DBlob> treeHullCode;ComPtr<ID3D11HullShader> treeHullObject;
    if(FAILED(D3DCompile(treeHullSource.data(),treeHullSource.size(),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,treeHullCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateHullShader(treeHullCode->GetBufferPointer(),treeHullCode->GetBufferSize(),nullptr,treeHullObject.GetAddressOf())))return 313;
    TessellationStageSignature treeHullSig{};
    if(!reflectTessellationStage(treeHullCode->GetBufferPointer(),treeHullCode->GetBufferSize(),true,treeHullSig)||treeHullSig.cameraOriginOnly||
       !reflectTessellationStage(treeHullCode->GetBufferPointer(),treeHullCode->GetBufferSize(),true,treeHullSig,true)||!treeHullSig.cameraOriginOnly||
       !tessLinks.addHull(treeHullObject.Get(),treeHullCode->GetBufferPointer(),treeHullCode->GetBufferSize(),true))return 314;
    c->HSSetShader(treeHullObject.Get(),nullptr,0);
    if(!sharedMatch())return 315;
    c->HSSetConstantBuffers(0,1,&defaultRaw);
    if(sharedMatch()||exactHull)return 316;
    c->HSSetConstantBuffers(0,1,&gsRaw);
    auto badHull=treeHullSource;
    const auto badOffset=badHull.find("packoffset(c5)");
    if(badOffset==std::string::npos)return 317;
    badHull.replace(badOffset,std::strlen("packoffset(c5)"),"packoffset(c6)");
    ComPtr<ID3DBlob> badHullCode;
    if(FAILED(D3DCompile(badHull.data(),badHull.size(),nullptr,nullptr,nullptr,"main","hs_5_0",0,0,badHullCode.GetAddressOf(),nullptr))||
       !reflectTessellationStage(badHullCode->GetBufferPointer(),badHullCode->GetBufferSize(),true,treeHullSig,true)||treeHullSig.cameraOriginOnly)return 318;
    tessLinks.reset();if(tessMatch()||exactHull)return 328;
    c->VSSetConstantBuffers(0,1,&noGsBuffer);c->HSSetConstantBuffers(0,1,&noGsBuffer);c->DSSetConstantBuffers(0,1,&noGsBuffer);
    c->VSSetShader(nullptr,nullptr,0);c->HSSetShader(nullptr,nullptr,0);c->DSSetShader(nullptr,nullptr,0);
    if(!finalVertexProjectionStage(c.Get()))return 349;
    c->HSSetShader(registeredHs.Get(),nullptr,0);
    if(finalVertexProjectionStage(c.Get()))return 350;
    c->HSSetShader(nullptr,nullptr,0);c->GSSetShader(registeredGs.Get(),nullptr,0);
    if(finalVertexProjectionStage(c.Get()))return 351;
    c->GSSetShader(nullptr,nullptr,0);c->DSSetShader(tessDs.Get(),nullptr,0);
    if(finalVertexProjectionStage(c.Get()))return 352;
    c->DSSetShader(nullptr,nullptr,0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED);
    // Actual compiler-reflected VS -> GS -> PS linkage, including
    // incompatible semantics and missing registration. No draw admission.
    GeometryStageLinks links;
    // The ordinary GS lacks the audited FC4 camera layout, yet its actual
    // output signature proves default viewport routing. Do not promote
    // its camera or stage-link eligibility.
    if(links.viewportZero(unregisteredGs.Get())||
       !links.addViewportGeometry(unregisteredGs.Get(),gsBlob->GetBufferPointer(),gsBlob->GetBufferSize())||
       !links.viewportZero(unregisteredGs.Get())||links.viewportZero(registeredGs.Get())||
       links.addViewportGeometry(registeredGs.Get(),blob->GetBufferPointer(),blob->GetBufferSize()))return 240;
    auto indexedGsSource=gsSource;
    const auto pos=indexedGsSource.find("float4 position:SV_Position;");
    if(pos==std::string::npos)return 241;
    indexedGsSource.insert(pos+std::strlen("float4 position:SV_Position;")," uint viewport:SV_ViewportArrayIndex;");
    const auto initPos=indexedGsSource.find("Out v;");
    if(initPos==std::string::npos)return 241;
    indexedGsSource.insert(initPos+std::strlen("Out v;")," v.viewport=1;");
    ComPtr<ID3DBlob> indexedGsBlob;ComPtr<ID3D11GeometryShader> indexedGs;
    if(FAILED(D3DCompile(indexedGsSource.data(),indexedGsSource.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,indexedGsBlob.GetAddressOf(),nullptr))||
       FAILED(d->CreateGeometryShader(indexedGsBlob->GetBufferPointer(),indexedGsBlob->GetBufferSize(),nullptr,indexedGs.GetAddressOf()))||
       links.addViewportGeometry(indexedGs.Get(),indexedGsBlob->GetBufferPointer(),indexedGsBlob->GetBufferSize())||
       links.viewportZero(indexedGs.Get()))return 242;
    // System outputs independent of viewport routing must not inherit the
    // stricter camera linkage restrictions. Compile an actual GS.
    auto clippedGsSource=gsSource;
    clippedGsSource.insert(pos+std::strlen("float4 position:SV_Position;"),
        " float clip:SV_ClipDistance0; float cull:SV_CullDistance0; uint primitive:SV_PrimitiveID;");
    const auto clippedInit=clippedGsSource.find("Out v;");
    if(clippedInit==std::string::npos)return 243;
    clippedGsSource.insert(clippedInit+std::strlen("Out v;")," v.clip=1.0; v.cull=1.0; v.primitive=0;");
    ComPtr<ID3DBlob> clippedGsBlob;ComPtr<ID3D11GeometryShader> clippedGs;
    if(FAILED(D3DCompile(clippedGsSource.data(),clippedGsSource.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,clippedGsBlob.GetAddressOf(),nullptr))||
       FAILED(d->CreateGeometryShader(clippedGsBlob->GetBufferPointer(),clippedGsBlob->GetBufferSize(),nullptr,clippedGs.GetAddressOf()))||
       !links.addViewportGeometry(clippedGs.Get(),clippedGsBlob->GetBufferPointer(),clippedGsBlob->GetBufferSize())||
       !links.viewportZero(clippedGs.Get())||
       links.addGeometry(clippedGs.Get(),clippedGsBlob->GetBufferPointer(),clippedGsBlob->GetBufferSize()))return 244;

    // Real wide GS and DS output signatures. Their extra ordinary
    // varyings are irrelevant to viewport routing, not to linkage.
    std::string wideFields="float4 position:SV_Position;";
    std::string wideInit="v.position=float4(0,0,0,1);";
    for(unsigned i=0;i<18;++i){
        const auto suffix=std::to_string(i);
        wideFields+="float4 f"+suffix+":TEXCOORD"+suffix+";";
        wideInit+="v.f"+suffix+"=float4("+suffix+",0,0,1);";
    }
    const std::string wideOut="struct Out{"+wideFields+"};";
    const std::string wideGsText=wideOut+
        "struct In{float4 p:POSITION;};[maxvertexcount(3)] void main(triangle In q[3],inout TriangleStream<Out> s){Out v;"+
        wideInit+"for(uint i=0;i<3;++i){v.position=q[i].p;s.Append(v);}}";
    const std::string wideDsText=wideOut+
        "struct CP{float4 p:POSITION;};struct PC{float e[3]:SV_TessFactor;float i:SV_InsideTessFactor;};"
        "[domain(\"tri\")] Out main(PC f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p){Out v;"+
        wideInit+"v.position=p[0].p*uv.x+p[1].p*uv.y+p[2].p*uv.z;return v;}";
    ComPtr<ID3DBlob> wideGsCode,wideDsCode;ComPtr<ID3D11GeometryShader> wideGs;ComPtr<ID3D11DomainShader> wideDs;
    if(FAILED(D3DCompile(wideGsText.data(),wideGsText.size(),nullptr,nullptr,nullptr,"main","gs_5_0",0,0,wideGsCode.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(wideDsText.data(),wideDsText.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,wideDsCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateGeometryShader(wideGsCode->GetBufferPointer(),wideGsCode->GetBufferSize(),nullptr,wideGs.GetAddressOf()))||
       FAILED(d->CreateDomainShader(wideDsCode->GetBufferPointer(),wideDsCode->GetBufferSize(),nullptr,wideDs.GetAddressOf())))return 353;
    ComPtr<ID3D11ShaderReflection> wideRef;D3D11_SHADER_DESC wideDesc{};
    if(FAILED(D3DReflect(wideGsCode->GetBufferPointer(),wideGsCode->GetBufferSize(),IID_PPV_ARGS(wideRef.GetAddressOf())))||
       FAILED(wideRef->GetDesc(&wideDesc))||wideDesc.OutputParameters<=16||
       !links.addViewportGeometry(wideGs.Get(),wideGsCode->GetBufferPointer(),wideGsCode->GetBufferSize())||
       !links.viewportZero(wideGs.Get())||links.addGeometry(wideGs.Get(),wideGsCode->GetBufferPointer(),wideGsCode->GetBufferSize()))return 354;
    wideRef.Reset();
    if(FAILED(D3DReflect(wideDsCode->GetBufferPointer(),wideDsCode->GetBufferSize(),IID_PPV_ARGS(wideRef.GetAddressOf())))||
       FAILED(wideRef->GetDesc(&wideDesc))||wideDesc.OutputParameters<=16||
       !links.addViewportDomain(wideDs.Get(),wideDsCode->GetBufferPointer(),wideDsCode->GetBufferSize())||
       !links.viewportZeroDomain(wideDs.Get()))return 355;

    const std::string worldVs="float4 main(uint i:SV_VertexID):POSITION{return float4(float(i),0,0,1);}";
    const std::string badVs="float4 main(uint i:SV_VertexID):TEXCOORD0{return float4(float(i),0,0,1);}";
    const std::string rasterPs="float4 main(float4 p:SV_Position):SV_Target{return p;}";
    const std::string wrongPs="float4 main(float4 p:TEXCOORD0):SV_Target{return p;}";
    ComPtr<ID3DBlob> worldBlob,badWorldBlob,rasterBlob,badPixelBlob;
    ComPtr<ID3D11VertexShader> world,badWorld;
    ComPtr<ID3D11PixelShader> raster,badPixel;
    auto compilePixel=[](const std::string& s,ComPtr<ID3DBlob>& b){
        return D3DCompile(s.data(),s.size(),nullptr,nullptr,nullptr,"main","ps_5_0",0,0,b.GetAddressOf(),nullptr);
    };
    if(FAILED(compile(worldVs,worldBlob))||FAILED(compile(badVs,badWorldBlob))||
       FAILED(compilePixel(rasterPs,rasterBlob))||FAILED(compilePixel(wrongPs,badPixelBlob))||
       FAILED(d->CreateVertexShader(worldBlob->GetBufferPointer(),worldBlob->GetBufferSize(),nullptr,world.GetAddressOf()))||
       FAILED(d->CreateVertexShader(badWorldBlob->GetBufferPointer(),badWorldBlob->GetBufferSize(),nullptr,badWorld.GetAddressOf()))||
       FAILED(d->CreatePixelShader(rasterBlob->GetBufferPointer(),rasterBlob->GetBufferSize(),nullptr,raster.GetAddressOf()))||
       FAILED(d->CreatePixelShader(badPixelBlob->GetBufferPointer(),badPixelBlob->GetBufferSize(),nullptr,badPixel.GetAddressOf())))return 195;
    if(!links.addVertex(world.Get(),worldBlob->GetBufferPointer(),worldBlob->GetBufferSize())||
       !links.addVertex(badWorld.Get(),badWorldBlob->GetBufferPointer(),badWorldBlob->GetBufferSize())||
       links.addVertex(vs.Get(),blob->GetBufferPointer(),blob->GetBufferSize())||
       !links.addGeometry(registeredGs.Get(),acceptedGsCode->GetBufferPointer(),acceptedGsCode->GetBufferSize())||
       !links.addPixel(raster.Get(),rasterBlob->GetBufferPointer(),rasterBlob->GetBufferSize())||
       !links.addPixel(badPixel.Get(),badPixelBlob->GetBufferPointer(),badPixelBlob->GetBufferSize()))return 196;
    c->VSSetShader(world.Get(),nullptr,0);c->GSSetShader(registeredGs.Get(),nullptr,0);
    c->PSSetShader(raster.Get(),nullptr,0);
    if(!links.matches(c.Get()))return 197;
    c->VSSetShader(badWorld.Get(),nullptr,0);
    if(links.matches(c.Get()))return 198;
    c->VSSetShader(world.Get(),nullptr,0);c->PSSetShader(badPixel.Get(),nullptr,0);
    if(links.matches(c.Get()))return 199;
    c->PSSetShader(nullptr,nullptr,0);
    if(!links.matches(c.Get()))return 200;
    c->GSSetShader(unregisteredGs.Get(),nullptr,0);
    if(links.matches(c.Get()))return 201;
    c->GSSetShader(registeredGs.Get(),nullptr,0);
    // A rasterizer-generated front-face input has no GS output register.
    // Other user varyings still require exact linkage; screen XY reads
    // remain ineligible for the ordinary projection-material policy.
    {
        const std::string facing="float4 main(bool f:SV_IsFrontFace):SV_Target{return f?float4(1,0,0,1):float4(0,1,0,1);}";
        const std::string badFacing="float4 main(float4 v:TEXCOORD0,bool f:SV_IsFrontFace):SV_Target{return f?v:-v;}";
        const std::string screenFacing="float4 main(float4 v:SV_Position,bool f:SV_IsFrontFace):SV_Target{return f?v:-v;}";
        ComPtr<ID3DBlob> faceCode,badFaceCode,screenFaceCode;
        ComPtr<ID3D11PixelShader> face,badFace;
        if(FAILED(compilePixel(facing,faceCode))||FAILED(compilePixel(badFacing,badFaceCode))||
           FAILED(compilePixel(screenFacing,screenFaceCode))||
           FAILED(d->CreatePixelShader(faceCode->GetBufferPointer(),faceCode->GetBufferSize(),nullptr,face.GetAddressOf()))||
           FAILED(d->CreatePixelShader(badFaceCode->GetBufferPointer(),badFaceCode->GetBufferSize(),nullptr,badFace.GetAddressOf())))return 600;
        if(!fc4native::reflectProjectionMaterialPixel(faceCode->GetBufferPointer(),faceCode->GetBufferSize())||
           !fc4native::reflectProjectionMaterialPixel(badFaceCode->GetBufferPointer(),badFaceCode->GetBufferSize())||
           fc4native::reflectProjectionMaterialPixel(screenFaceCode->GetBufferPointer(),screenFaceCode->GetBufferSize()))return 601;
        if(!links.addPixel(face.Get(),faceCode->GetBufferPointer(),faceCode->GetBufferSize())||
           !links.addPixel(badFace.Get(),badFaceCode->GetBufferPointer(),badFaceCode->GetBufferSize()))return 602;
        c->PSSetShader(face.Get(),nullptr,0);if(!links.matches(c.Get()))return 603;
        c->PSSetShader(badFace.Get(),nullptr,0);if(links.matches(c.Get()))return 604;
        c->PSSetShader(nullptr,nullptr,0);
        // MRT reflection requires RT0, float targets, no depth output.
        const auto checkMaterial=[&](const std::string& code,bool expected,unsigned mask) {
            ComPtr<ID3DBlob> blob;
            return SUCCEEDED(compilePixel(code,blob))&&
                fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize())==expected&&
                fc4native::reflectPixelColorSlots(blob->GetBufferPointer(),blob->GetBufferSize())==mask;
        };
        if(!checkMaterial("float4 main(float4 p:SV_Position):SV_Target{return float4(p.z,p.w,0,1);}",true,1u)||
           !checkMaterial("float4 main(float4 p:SV_Position):SV_Target{return p.zzzz;}",true,1u)||
           !checkMaterial("float4 main(float4 p:SV_Position):SV_Target{return p.wwww;}",true,1u)||
           !checkMaterial("float4 main(float4 p:SV_Position):SV_Target{return p.xxxx;}",false,1u)||
           !checkMaterial("float4 main(float4 p:SV_Position):SV_Target{return p.yyyy;}",false,1u)||
           !checkMaterial("float4 main(float4 p:SV_Position,float a:TEXCOORD0):SV_Target{return a>0?p.zzzz:p.xxxx;}",false,1u)||
           !checkMaterial("cbuffer C:register(b0){float4 k;};float4 main(float4 p:SV_Position):SV_Target{return p.zzzz+k;}",false,1u))return 606;
        // SM4 preserves unused signature parameters. Zero read mask is
        // not a screen-position dependency; malformed masks still refuse.
        {
            const std::string unused="float4 main(float4 p:SV_Position,float a:TEXCOORD0):SV_Target{return a.xxxx;}";
            ComPtr<ID3DBlob> ps4;ComPtr<ID3D11ShaderReflection> reflected;
            if(FAILED(D3DCompile(unused.data(),unused.size(),nullptr,nullptr,nullptr,"main","ps_4_0",0,0,ps4.GetAddressOf(),nullptr))||
               FAILED(D3DReflect(ps4->GetBufferPointer(),ps4->GetBufferSize(),IID_PPV_ARGS(reflected.GetAddressOf()))))return 611;
            D3D11_SHADER_DESC desc{};bool unusedPosition=false;
            if(FAILED(reflected->GetDesc(&desc)))return 612;
            for(UINT i=0;i<desc.InputParameters;++i){D3D11_SIGNATURE_PARAMETER_DESC input{};
                if(FAILED(reflected->GetInputParameterDesc(i,&input)))return 612;
                if(input.SystemValueType==D3D_NAME_POSITION)unusedPosition=!input.ReadWriteMask;
            }
            auto reason=MaterialReflectionRefusal::unavailable;
            if(!unusedPosition||!reflectProjectionMaterialPixel(ps4->GetBufferPointer(),ps4->GetBufferSize(),nullptr,nullptr,&reason)||
               reason!=MaterialReflectionRefusal::none)return 613;
            if(reflectProjectionMaterialPixel(screenFaceCode->GetBufferPointer(),screenFaceCode->GetBufferSize(),nullptr,nullptr,&reason)||
               reason!=MaterialReflectionRefusal::screenMask)return 614;
        }
        // Synthetic SM4 reflection/transport contract for the archived
        // checkerboard proof. This is NOT a replay of the original DXBC:
        // pass the proof identity only in this controlled fixture.
        {
            const std::string prefix="cbuffer Metal:register(b0){float4 a:packoffset(c0);float4 tail:packoffset(c16);};";
            const std::string sig="struct O{float4 a:SV_Target0;float4 b:SV_Target1;float4 c:SV_Target2;float4 d:SV_Target3;}; O main(float4 p:SV_Position,float clip:SV_ClipDistance0){O o;";
            const std::string body="int2 xy=int2(p.xy)&1;o.a=float4(a.x,xy.x==xy.y?a.y:a.z,0,1);o.b=tail;o.c=a;o.d=0;return o;}";
            auto code=prefix+sig+body;
            ComPtr<ID3DBlob> blob;bool camera=true,xy=true;
            auto reason=MaterialReflectionRefusal::unavailable;
            if(FAILED(D3DCompile(code.data(),code.size(),nullptr,nullptr,nullptr,"main","ps_4_0",0,0,blob.GetAddressOf(),nullptr)))return 615;
            if(reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&xy,&reason)||
               reason!=MaterialReflectionRefusal::screenProof)return 616;
            if(!reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&xy,&reason,auditedMetalCheckerboard)||
               camera||xy||reason!=MaterialReflectionRefusal::none)return 617;
            ComPtr<ID3D11ShaderReflection> chromaRef;
            if(FAILED(D3DReflect(blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(chromaRef.GetAddressOf())))||
               reflectNativeChromaBuffers(chromaRef.Get(),false)!=ChromaBufferProof::passed||
               reflectNativeChromaBuffers(chromaRef.Get(),true)==ChromaBufferProof::passed||
               reflectNativeChromaBuffers(nullptr,false)!=ChromaBufferProof::descriptor)return 751;
            // Common family metadata is not a bypass of buffer identity.
            if(reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&xy,&reason,nativeChromaShaders[0].sha)||
               reason!=MaterialReflectionRefusal::cameraBuffer)return 628;
            code=prefix+sig+body;
            code.replace(code.find("o.c=a;"),6,"o.c=a+clip;");
            blob.Reset();
            if(FAILED(D3DCompile(code.data(),code.size(),nullptr,nullptr,nullptr,"main","ps_4_0",0,0,blob.GetAddressOf(),nullptr))||
               reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&xy,&reason,auditedMetalCheckerboard))return 618;
        }
        // Compiled reflection fixtures for the independent layout proof.
        // These do not assert that the synthetic shader encodes chroma.
        {
            using R=ChromaBufferProof;
            const std::string sig="struct O{float4 a:SV_Target0;float4 b:SV_Target1;float4 c:SV_Target2;float4 d:SV_Target3;};";
            const std::string material="cbuffer Simple:register(b1){float4 m:packoffset(c0);float4 tailM:packoffset(c5);};";
            const std::string camera="cbuffer CViewportShaderParameterProvider:register(b0){float4 _ViewportSize:packoffset(c52);float2 _MotionVectorOffsets:packoffset(c53);float4 tailC:packoffset(c57);};";
            const std::string dith="cbuffer CDitheringEffect:register(b2){float4 noise;};";
            const std::string body="O main(){O o;o.a=_ViewportSize;o.b=m;o.c=tailM;o.d=noise;return o;}";
            auto check=[&](const std::string& code,bool dither,R expected){
                ComPtr<ID3DBlob> blob;ComPtr<ID3D11ShaderReflection> ref;
                return SUCCEEDED(compilePixel(code,blob))&&
                    SUCCEEDED(D3DReflect(blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(ref.GetAddressOf())))&&
                    reflectNativeChromaBuffers(ref.Get(),dither)==expected;
            };
            if(!check(camera+material+dith+sig+body,true,R::passed))return 752;
            auto changed=body;changed.replace(changed.find("_ViewportSize"),13,"float4(_MotionVectorOffsets,0,1)");
            if(!check(camera+material+dith+sig+changed,true,R::camera))return 753;
            auto wrongCamera=camera;wrongCamera.replace(wrongCamera.find("c52"),3,"c51");
            if(!check(wrongCamera+material+dith+sig+body,true,R::camera))return 754;
            auto wrongMaterial=material;wrongMaterial.replace(wrongMaterial.find("Simple"),6,"OtherMaterial");
            if(!check(camera+wrongMaterial+dith+sig+body,true,R::material))return 755;
            auto wrongDith=dith;wrongDith.replace(wrongDith.find("CDitheringEffect"),16,"UnknownEffect");
            if(!check(camera+material+wrongDith+sig+body,true,R::dither))return 756;
            if(!check(camera+material+sig+"O main(){O o;o.a=_ViewportSize;o.b=m;o.c=tailM;o.d=0;return o;}",true,R::missing))return 757;
            auto wrongSize=material;wrongSize.replace(wrongSize.find("c5"),2,"c6");
            if(!check(camera+wrongSize+dith+sig+body,true,R::material))return 758;
            if(!check("cbuffer OtherMaterial:register(b0){float4 m;};"+sig+
                "O main(){O o;o.a=m;o.b=m;o.c=m;o.d=m;return o;}",false,R::material))return 759;
        }
        const std::string cameraPrefix="cbuffer CViewportShaderParameterProvider:register(b0){float4 _CameraPosition_DistanceScale:packoffset(c8);float4 _ViewportSize:packoffset(c52);float2 _MotionVectorOffsets:packoffset(c53);float4 tail:packoffset(c57);};";
        auto checkCamera=[&](const std::string& expr,bool expected){
            ComPtr<ID3DBlob> blob;bool cameraB0=true;
            if(FAILED(compilePixel(cameraPrefix+"float4 main():SV_Target{return "+expr+";}",blob)))return false;
            return fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&cameraB0)==expected&&cameraB0==expected;
        };
        if(!checkCamera("_CameraPosition_DistanceScale",true)||!checkCamera("_ViewportSize",true)||
           !checkCamera("float4(_MotionVectorOffsets,0,1)",false)||!checkCamera("tail",false)||
           !checkCamera("_CameraPosition_DistanceScale+float4(_MotionVectorOffsets,0,1)",false))return 607;
        // Corpus-driven invariant ancillary fields: check every exact
        // vector shape and reject a displaced, resized or renamed field.
        for(const auto& field:invariantMaterialFields){
            const auto test=[&](unsigned offset,unsigned words,const char* name,bool expected){
                ComPtr<ID3DBlob> blob;bool cameraB0=false;
                const std::string vectorType="float"+std::to_string(words);
                const std::string expr=words==3?"float4("+std::string(name)+",1)":std::string(name);
                const std::string tail=offset==912?(words==3?"float tail:packoffset(c57.w);":""):"float4 tail:packoffset(c57);";
                const std::string code="cbuffer CViewportShaderParameterProvider:register(b0){"+vectorType+" "+name+
                    ":packoffset(c"+std::to_string(offset/16)+");"+tail+"};float4 main():SV_Target{return "+expr+";}";
                return SUCCEEDED(compilePixel(code,blob))&&
                    reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&cameraB0)==expected&&cameraB0==expected;
            };
            if(!test(field.offset,field.words,field.name,true)||
               !test(field.offset==0?16:field.offset-16,field.words,field.name,false)||
               !test(field.offset,field.words==3?4:3,field.name,false)||
               !test(field.offset,field.words,"unknownField",false))return 633;
        }
        // The jitter patch changes neither view nor inverse view. Require
        // the exact name, matrix packing and offset; do not admit a VP.
        auto checkMatrix=[&](const std::string& declaration,bool expected){
            ComPtr<ID3DBlob> blob;bool cameraB0=true;
            const std::string code="cbuffer CViewportShaderParameterProvider:register(b0){"+declaration+
                "float4 tail:packoffset(c57);};float4 main():SV_Target{return mul(float4(1,2,3,1),MATRIX);}";
            if(FAILED(compilePixel(code,blob)))return false;
            return fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&cameraB0)==expected&&cameraB0==expected;
        };
        // Use a preprocessor alias to retain the actual reflected field name.
        if(!checkMatrix("column_major float4x4 _InvViewMatrix:packoffset(c26);\n#define MATRIX _InvViewMatrix\n",true)||
           !checkMatrix("column_major float4x4 _ViewMatrix:packoffset(c35);\n#define MATRIX _ViewMatrix\n",true)||
           !checkMatrix("row_major float4x4 _ViewMatrix:packoffset(c35);\n#define MATRIX _ViewMatrix\n",false)||
           !checkMatrix("column_major float4x4 _ViewMatrix:packoffset(c36);\n#define MATRIX _ViewMatrix\n",false)||
           !checkMatrix("column_major float4x4 _ViewProjectionMatrix:packoffset(c40);\n#define MATRIX _ViewProjectionMatrix\n",false)||
           !checkMatrix("column_major float4x4 _InvProjectionMatrix:packoffset(c22);\n#define MATRIX _InvProjectionMatrix\n",false)||
           !checkMatrix("column_major float4x4 _ViewRotProjectionMatrix:packoffset(c44);\n#define MATRIX _ViewRotProjectionMatrix\n",false))return 608;
        const std::string screenPrefix="cbuffer CViewportShaderParameterProvider:register(b0){float2 _MotionVectorOffsets:packoffset(c53);float4 tail:packoffset(c57);};";
        auto screenProof=[&](const std::string& expr,bool expected){
            ComPtr<ID3DBlob> blob;bool camera=false,compensation=false;
            if(FAILED(compilePixel(screenPrefix+"float4 main(float4 p:SV_Position):SV_Target{return "+expr+";}",blob)))return false;
            const bool valid=fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&compensation);
            return valid==expected&&camera==expected&&compensation==expected&&
                !fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera);
        };
        if(!screenProof("float4(p.xy-_MotionVectorOffsets,0,1)",true)||
           !screenProof("float4(p.xy+_MotionVectorOffsets,0,1)",false)||
           !screenProof("float4(p.xy-_MotionVectorOffsets,p.x,1)",false)||
           !screenProof("float4(p.xy-_MotionVectorOffsets,_MotionVectorOffsets.x,1)",false)||
           !screenProof("float4(p.xy-_MotionVectorOffsets.yx,0,1)",false))return 609;
        // Texture reads using the corrected UV are not independent raw
        // position accesses. Direct raw XY or offset reads remain refused.
        const std::string texturePrefix="Texture2D<float4> tex:register(t0);SamplerState smp:register(s0);";
        auto screenTexture=[&](const std::string& expr,bool expected){
            ComPtr<ID3DBlob> blob;bool camera=false,compensation=false;
            if(FAILED(compilePixel(screenPrefix+texturePrefix+"float4 main(float4 p:SV_Position):SV_Target{return "+expr+";}",blob)))return false;
            const bool valid=fc4native::reflectProjectionMaterialPixel(blob->GetBufferPointer(),blob->GetBufferSize(),&camera,&compensation);
            return valid==expected&&camera==expected&&compensation==expected;
        };
        if(!screenTexture("tex.Sample(smp,(p.xy-_MotionVectorOffsets)*0.01)",true)||
           !screenTexture("tex.SampleLevel(smp,(p.xy-_MotionVectorOffsets)*0.01,0)",true)||
           !screenTexture("tex.Sample(smp,p.xy)+float4(p.xy-_MotionVectorOffsets,0,1)",false)||
           !screenTexture("tex.SampleLevel(smp,(p.xy-_MotionVectorOffsets)*0.01,_MotionVectorOffsets.x)",false))return 610;
        if(!checkMaterial("struct O{float4 a:SV_Target0;float4 b:SV_Target2;};O main(){O o;o.a=1;o.b=2;return o;}",true,5u)||
           !checkMaterial("float4 main():SV_Target2{return 1;}",true,4u)||
           !checkMaterial("struct O{float4 a:SV_Target0;uint4 b:SV_Target2;};O main(){O o;o.a=1;o.b=2;return o;}",false,5u)||
           !checkMaterial("struct O{float4 a:SV_Target0;float b:SV_Depth;};O main(){O o;o.a=1;o.b=0.5;return o;}",false,1u))return 605;
    }
    // Real VS/HS/DS/GS/PS linkage with a nonprojecting resource-free DS.
    // The HS fixture includes an ordinary patch constant.
    {
        const std::string intermediate=R"(
struct CP{float4 p:POSITION;};
struct Factors{float e[3]:SV_TessFactor;float inside:SV_InsideTessFactor;float4 offset:TEXCOORD0;};
[domain("tri")] float4 main(Factors f,float3 uv:SV_DomainLocation,const OutputPatch<CP,3> p):POSITION{
    return p[0].p*uv.x+p[1].p*uv.y+p[2].p*uv.z+f.offset;
})";
        ComPtr<ID3DBlob> intermediateCode;ComPtr<ID3D11DomainShader> intermediateDs;
        if(FAILED(D3DCompile(intermediate.data(),intermediate.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,intermediateCode.GetAddressOf(),nullptr))||
           FAILED(d->CreateDomainShader(intermediateCode->GetBufferPointer(),intermediateCode->GetBufferSize(),nullptr,intermediateDs.GetAddressOf()))||
           !links.addHull(registeredHs.Get(),linkedHsCode->GetBufferPointer(),linkedHsCode->GetBufferSize())||
           !links.addUpstreamDomain(intermediateDs.Get(),intermediateCode->GetBufferPointer(),intermediateCode->GetBufferSize())||
           links.addUpstreamDomain(tessDs.Get(),linkedDsCode->GetBufferPointer(),linkedDsCode->GetBufferSize()))return 362;
        c->HSSetShader(registeredHs.Get(),nullptr,0);c->DSSetShader(intermediateDs.Get(),nullptr,0);
        c->PSSetShader(raster.Get(),nullptr,0);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
        ComPtr<ID3D11HullShader> verifiedHs;ComPtr<ID3D11DomainShader> verifiedDs;
        D3D11_PRIMITIVE_TOPOLOGY verifiedTopology{};
        auto match=[&](){return links.matchesTessellatedGeometry(c.Get(),registeredGs.Get(),&verifiedHs,&verifiedDs,&verifiedTopology);};
        if(links.matches(c.Get())||!match()||verifiedHs.Get()!=registeredHs.Get()||verifiedDs.Get()!=intermediateDs.Get()||
           verifiedTopology!=D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST)return 363;
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST);
        if(match()||verifiedHs||verifiedDs||verifiedTopology!=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)return 364;
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
        c->DSSetShader(tessDs.Get(),nullptr,0);if(match())return 365;
        c->DSSetShader(intermediateDs.Get(),nullptr,0);c->PSSetShader(badPixel.Get(),nullptr,0);if(match())return 366;
        c->PSSetShader(nullptr,nullptr,0);if(!match())return 367;
        // The same reflected origin/scale provider can be consumed by VS
        // and HS without modifying either binding for final GS projection.
        if(!links.addVertex(cameraVertex.Get(),cameraVsCode->GetBufferPointer(),cameraVsCode->GetBufferSize())||
           !links.addHull(cameraHull.Get(),cameraHsCode->GetBufferPointer(),cameraHsCode->GetBufferSize())||
           !links.addVertex(projectionVertex.Get(),projectionVsCode->GetBufferPointer(),projectionVsCode->GetBufferSize())||
           !links.addHull(resourceHull.Get(),resourceHsCode->GetBufferPointer(),resourceHsCode->GetBufferSize()))return 401;
        c->VSSetShader(cameraVertex.Get(),nullptr,0);c->HSSetShader(cameraHull.Get(),nullptr,0);
        c->VSSetConstantBuffers(0,1,&gsRaw);c->HSSetConstantBuffers(0,1,&gsRaw);
        c->GSSetConstantBuffers(0,1,&gsRaw);
        auto sharedGsMatch=[&](){return links.matchesTessellatedGeometry(c.Get(),registeredGs.Get(),&verifiedHs,&verifiedDs,&verifiedTopology,gsRaw);};
        if(match()||!sharedGsMatch()||verifiedHs.Get()!=cameraHull.Get()||verifiedDs.Get()!=intermediateDs.Get())return 402;
        c->VSSetConstantBuffers(0,1,&defaultRaw);
        if(sharedGsMatch()||verifiedHs||verifiedDs||verifiedTopology!=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)return 403;
        c->VSSetConstantBuffers(0,1,&gsRaw);c->HSSetConstantBuffers(0,1,&defaultRaw);
        if(sharedGsMatch())return 404;
        c->HSSetConstantBuffers(0,1,&gsRaw);c->GSSetConstantBuffers(0,1,&defaultRaw);
        if(sharedGsMatch())return 405;
        c->GSSetConstantBuffers(0,1,&gsRaw);
        c->VSSetShader(projectionVertex.Get(),nullptr,0);if(sharedGsMatch())return 406;
        c->VSSetShader(cameraVertex.Get(),nullptr,0);
        c->HSSetShader(resourceHull.Get(),nullptr,0);if(sharedGsMatch())return 407;
        c->HSSetShader(cameraHull.Get(),nullptr,0);
        c->PSSetShader(raster.Get(),nullptr,0);if(!sharedGsMatch())return 408;
        c->PSSetShader(badPixel.Get(),nullptr,0);if(sharedGsMatch())return 409;
        c->PSSetShader(nullptr,nullptr,0);
        // Intermediate DS uses ordinary POSITION, not SV_Position.
        // The exact origin/scale-only provider is accepted; projection
        // and arbitrary resource dependencies are not registered.
        auto originDsText=intermediate;
        const auto offsetPos=originDsText.find("+f.offset;");
        if(offsetPos==std::string::npos)return 411;
        originDsText.replace(offsetPos,std::strlen("+f.offset;"),"+f.offset+_CameraPositionFractions_ZOffsetWS+_CameraPosition_DistanceScale;");
        originDsText.insert(0,upstreamCamera);
        auto projectedDsText=intermediate;
        projectedDsText.replace(offsetPos,std::strlen("+f.offset;"),"+f.offset+mul(p[0].p,_ViewRotProjectionMatrix);");
        projectedDsText.insert(0,upstreamCamera);
        auto arbitraryDsText=intermediate;
        arbitraryDsText.replace(offsetPos,std::strlen("+f.offset;"),"+f.offset+shift;");
        arbitraryDsText.insert(0,"cbuffer Upstream:register(b0){float4 shift;};\n");
        auto createIntermediate=[&](const std::string& text,ComPtr<ID3DBlob>& code,ComPtr<ID3D11DomainShader>& shader){
            return SUCCEEDED(D3DCompile(text.data(),text.size(),nullptr,nullptr,nullptr,"main","ds_5_0",0,0,code.GetAddressOf(),nullptr))&&
                SUCCEEDED(d->CreateDomainShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf()));
        };
        ComPtr<ID3DBlob> originDsCode,projectedDsCode,arbitraryDsCode;
        ComPtr<ID3D11DomainShader> originDs,projectedDs,arbitraryDs;
        if(!createIntermediate(originDsText,originDsCode,originDs)||
           !createIntermediate(projectedDsText,projectedDsCode,projectedDs)||
           !createIntermediate(arbitraryDsText,arbitraryDsCode,arbitraryDs))return 412;
        if(!links.addUpstreamDomain(originDs.Get(),originDsCode->GetBufferPointer(),originDsCode->GetBufferSize())||
           links.addUpstreamDomain(projectedDs.Get(),projectedDsCode->GetBufferPointer(),projectedDsCode->GetBufferSize())||
           links.addUpstreamDomain(arbitraryDs.Get(),arbitraryDsCode->GetBufferPointer(),arbitraryDsCode->GetBufferSize()))return 413;
        c->DSSetShader(originDs.Get(),nullptr,0);c->DSSetConstantBuffers(0,1,&gsRaw);
        if(match()||!sharedGsMatch()||verifiedDs.Get()!=originDs.Get())return 414;
        c->DSSetConstantBuffers(0,1,&defaultRaw);
        if(sharedGsMatch()||verifiedHs||verifiedDs||verifiedTopology!=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED)return 415;
        c->DSSetConstantBuffers(0,1,&noGsBuffer);if(sharedGsMatch())return 416;
        c->DSSetConstantBuffers(0,1,&gsRaw);
        c->DSSetShader(projectedDs.Get(),nullptr,0);if(sharedGsMatch())return 417;
        c->DSSetShader(arbitraryDs.Get(),nullptr,0);if(sharedGsMatch())return 418;
        c->DSSetShader(originDs.Get(),nullptr,0);
        c->VSSetShader(world.Get(),nullptr,0);c->HSSetShader(registeredHs.Get(),nullptr,0);
        if(match()||!sharedGsMatch())return 419;
        // Shader-visible read-only resources do not change the original
        // camera range proof. Use real compiled reflection, no mock flags.
        auto texturedDsText=originDsText;
        const auto tail=texturedDsText.find("+_CameraPosition_DistanceScale;");
        if(tail==std::string::npos)return 420;
        texturedDsText.replace(tail,std::strlen("+_CameraPosition_DistanceScale;"),
            "+_CameraPosition_DistanceScale+heightMap.SampleLevel(heightSampler,uv.xy,0)+weights[0]+asfloat(rawData.Load4(0));");
        texturedDsText.insert(0,"Texture2D<float4> heightMap:register(t0); SamplerState heightSampler:register(s0); StructuredBuffer<float4> weights:register(t1); ByteAddressBuffer rawData:register(t2);\n");
        auto extraCbText=originDsText;
        extraCbText.replace(tail,std::strlen("+_CameraPosition_DistanceScale;"),"+_CameraPosition_DistanceScale+extraShift;");
        extraCbText.insert(0,"cbuffer Extra:register(b1){float4 extraShift;};\n");
        auto texturedProjectionText=texturedDsText;
        const auto texTail=texturedProjectionText.find("+weights[0]");
        if(texTail==std::string::npos)return 421;
        texturedProjectionText.insert(texTail,"+mul(p[0].p,_ViewRotProjectionMatrix)");
        ComPtr<ID3DBlob> texturedCode,extraCbCode,texturedProjectionCode;
        ComPtr<ID3D11DomainShader> texturedDs,extraCbDs,texturedProjectionDs;
        if(!createIntermediate(texturedDsText,texturedCode,texturedDs)||
           !createIntermediate(extraCbText,extraCbCode,extraCbDs)||
           !createIntermediate(texturedProjectionText,texturedProjectionCode,texturedProjectionDs))return 422;
        if(!links.addUpstreamDomain(texturedDs.Get(),texturedCode->GetBufferPointer(),texturedCode->GetBufferSize())||
           links.addUpstreamDomain(extraCbDs.Get(),extraCbCode->GetBufferPointer(),extraCbCode->GetBufferSize())||
           links.addUpstreamDomain(texturedProjectionDs.Get(),texturedProjectionCode->GetBufferPointer(),texturedProjectionCode->GetBufferSize()))return 423;
        c->DSSetShader(texturedDs.Get(),nullptr,0);
        if(match()||!sharedGsMatch()||verifiedDs.Get()!=texturedDs.Get())return 424;
        c->DSSetConstantBuffers(0,1,&defaultRaw);if(sharedGsMatch())return 425;
        c->DSSetConstantBuffers(0,1,&gsRaw);
        c->DSSetShader(extraCbDs.Get(),nullptr,0);if(sharedGsMatch())return 426;
        c->DSSetShader(texturedProjectionDs.Get(),nullptr,0);if(sharedGsMatch())return 427;
        // SRV-only intermediate DS has no camera cbuffer dependency.
        auto srvOnlyText=intermediate;
        srvOnlyText.replace(offsetPos,std::strlen("+f.offset;"),
            "+f.offset+heightMap.SampleLevel(heightSampler,uv.xy,0)+weights[0];");
        srvOnlyText.insert(0,"Texture2D<float4> heightMap:register(t0); SamplerState heightSampler:register(s0); StructuredBuffer<float4> weights:register(t1);\n");
        ComPtr<ID3DBlob> srvOnlyCode;ComPtr<ID3D11DomainShader> srvOnlyDs;
        if(!createIntermediate(srvOnlyText,srvOnlyCode,srvOnlyDs)||
           !links.addUpstreamDomain(srvOnlyDs.Get(),srvOnlyCode->GetBufferPointer(),srvOnlyCode->GetBufferSize()))return 428;
        c->DSSetShader(srvOnlyDs.Get(),nullptr,0);c->DSSetConstantBuffers(0,1,&noGsBuffer);
        if(!match()||verifiedDs.Get()!=srvOnlyDs.Get()||!sharedGsMatch())return 429;
        // With a camera-bearing VS, its exact range remains mandatory,
        // even though the DS does not consume a camera cbuffer.
        c->VSSetShader(cameraVertex.Get(),nullptr,0);
        if(match()||!sharedGsMatch())return 430;
        c->VSSetConstantBuffers(0,1,&defaultRaw);if(sharedGsMatch())return 431;
        c->VSSetConstantBuffers(0,1,&gsRaw);c->VSSetShader(world.Get(),nullptr,0);
        c->DSSetShader(intermediateDs.Get(),nullptr,0);
        c->DSSetConstantBuffers(0,1,&noGsBuffer);
        c->VSSetConstantBuffers(0,1,&noGsBuffer);c->HSSetConstantBuffers(0,1,&noGsBuffer);
        c->GSSetConstantBuffers(0,1,&noGsBuffer);
        if(!match())return 410;
        c->HSSetShader(nullptr,nullptr,0);if(match())return 368;
        c->DSSetShader(nullptr,nullptr,0);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED);
    }
    links.reset();
    if(links.matches(c.Get())||links.viewportZero(unregisteredGs.Get())||
       links.viewportZeroDomain(wideDs.Get()))return 202;
    // Re-register the still-live exact identities after clearing all pages.
    if(!links.addViewportGeometry(wideGs.Get(),wideGsCode->GetBufferPointer(),wideGsCode->GetBufferSize())||
       !links.addViewportDomain(wideDs.Get(),wideDsCode->GetBufferPointer(),wideDsCode->GetBufferSize())||
       !links.viewportZero(wideGs.Get())||!links.viewportZeroDomain(wideDs.Get()))return 747;
    links.reset();
    if(links.viewportZero(wideGs.Get())||links.viewportZeroDomain(wideDs.Get()))return 748;
    c->GSSetShader(nullptr,nullptr,0);
    UINT words[232]{};for(UINT i=0;i<232;++i)words[i]=i+0x3f800000u;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(words);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA init{words,0,0};ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&bd,&init,cb.GetAddressOf())))return 4;
    auto* b=cb.Get();c->VSSetConstantBuffers(0,1,&b);c->VSSetShader(vs.Get(),nullptr,0);
    D3D11_VIEWPORT vp{0,0,128,72,0,1};c->RSSetViewports(1,&vp);
    {
        D3D11_BUFFER_DESC md{};md.ByteWidth=272;md.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        ComPtr<ID3D11Buffer> material;
        if(FAILED(d->CreateBuffer(&md,nullptr,material.GetAddressOf())))return 760;
        ID3D11Buffer* bound=material.Get();c->PSSetConstantBuffers(0,1,&bound);
        if(!plainNativeChromaBinding(c.Get(),cb.Get(),272,128,72)||
           plainNativeChromaBinding(c.Get(),material.Get(),272,128,72)||
           plainNativeChromaBinding(c.Get(),cb.Get(),304,128,72)||
           plainNativeChromaBinding(c.Get(),cb.Get(),272,64,72))return 761;
        D3D11_VIEWPORT two[]{vp,vp};c->RSSetViewports(2,two);
        if(plainNativeChromaBinding(c.Get(),cb.Get(),272,128,72))return 762;
        c->RSSetViewports(1,&vp);bound=nullptr;c->PSSetConstantBuffers(0,1,&bound);
        if(plainNativeChromaBinding(c.Get(),cb.Get(),272,128,72))return 763;
    }
    auto cameraStorage=std::make_unique<CameraCapture>();auto& camera=*cameraStorage;std::array<char,65> digest{};digest.fill('a');digest[64]=0;
    camera.registerShader(vs.Get(),layout,digest);if(FAILED(camera.arm()))return 5;
    char candidateSha[65]{};
    // Synthetic shader uses viewport/tail in position: must be refused.
    if(camera.geometryCandidate(c.Get(),candidateSha)||candidateSha[0])return 53;
    GeometryRefusal refusal{};
    if(camera.geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
       refusal!=GeometryRefusal::additionalRows||candidateSha[0])return 64;
    // Exercise metadata classification independently of shader arithmetic:
    // the fixture supplies the dependency mask, not a real game attestation.
    auto candidateLayout=layout;candidateLayout.positionDependencies.cb0Rows=rotRows;
    auto candidateRegistry=std::make_unique<CameraCapture>();
    candidateRegistry->registerShader(vs.Get(),candidateLayout,digest);
    if(candidateRegistry->geometryCandidate(c.Get(),candidateSha)!=2||
       std::memcmp(candidateSha,digest.data(),65)||candidateRegistry->matchesLiveCamera(c.Get()))return 54;
    // The bound identity and direct lookup agree; null and reset never
    // inherit proof, and duplicate registration cannot replace metadata.
    auto changedDigest=digest;changedDigest[0]='b';
    candidateRegistry->registerShader(vs.Get(),candidateLayout,changedDigest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha)!=2||
       std::memcmp(candidateSha,digest.data(),65))return 60;
    if(candidateRegistry->geometryCandidateForShader(nullptr,candidateSha,nullptr,&refusal)||candidateSha[0]||
       refusal!=GeometryRefusal::missingShader)return 61;
    candidateRegistry->reset();
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||candidateSha[0]||
       refusal!=GeometryRefusal::unregistered)return 62;
    candidateRegistry->registerShader(vs.Get(),candidateLayout,changedDigest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha)!=2||
       std::memcmp(candidateSha,changedDigest.data(),65))return 749;
    candidateRegistry->reset();
    auto badLayout=candidateLayout;badLayout.fullPresentMask=0;
    candidateRegistry->registerShader(vs.Get(),badLayout,digest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||refusal!=GeometryRefusal::layout)return 65;
    candidateRegistry->reset();
    badLayout=candidateLayout;badLayout.positionDependencies.available=false;
    candidateRegistry->registerShader(vs.Get(),badLayout,digest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||refusal!=GeometryRefusal::dependencyAnalysis)return 66;
    candidateRegistry->reset();
    badLayout=candidateLayout;badLayout.positionDependencies.cb0Rows=0;
    candidateRegistry->registerShader(vs.Get(),badLayout,digest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||refusal!=GeometryRefusal::missingProjectionRows)return 67;
    candidateRegistry->reset();
    candidateRegistry->registerShader(vs.Get(),candidateLayout,changedDigest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha)!=2||
       std::memcmp(candidateSha,changedDigest.data(),65))return 63;
    // CI434 water metadata: an exact additional invariant camera row
    // does not authorize any other digest or a dependency on patched rows.
    candidateRegistry->reset();
    auto waterLayout=candidateLayout;
    waterLayout.positionDependencies.cb0Rows=rotRows|(1ull<<3)|(1ull<<8);
    waterLayout.positionDependencies.otherOutputRows=(1ull<<3)|(1ull<<4)|(1ull<<8);
    waterLayout.motionVaryingCandidate=false;
    std::array<char,65> waterDigest{};
    std::memcpy(waterDigest.data(),"131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c",65);
    if(!exactVertexCameraRows(std::string_view(waterDigest.data(),64),waterLayout.positionDependencies.cb0Rows)||
       exactVertexCameraRows(std::string_view(digest.data(),64),waterLayout.positionDependencies.cb0Rows)||
       exactVertexCameraRows(std::string_view(waterDigest.data(),64),waterLayout.positionDependencies.cb0Rows|(1ull<<53))||
       exactVertexCameraRows(std::string_view(waterDigest.data(),64),rotRows))return 750;
    candidateRegistry->registerShader(vs.Get(),waterLayout,waterDigest);
    bool stable=false;
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,&stable,&refusal)!=2||
       !stable||refusal!=GeometryRefusal::none)return 73;
    candidateRegistry->reset();
    candidateRegistry->registerShader(vs.Get(),waterLayout,digest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
       refusal!=GeometryRefusal::additionalRows)return 74;
    candidateRegistry->reset();
    waterLayout.positionDependencies.cb0Rows|=1ull<<53;
    candidateRegistry->registerShader(vs.Get(),waterLayout,waterDigest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
       refusal!=GeometryRefusal::additionalRows)return 75;
    // The two exact grass variants read an extra invariant viewpoint
    // row. Require the full derived mask and never extend unknown shaders.
    auto grassLayout=candidateLayout;
    grassLayout.positionDependencies.cb0Rows=rotRows|(1ull<<8)|(1ull<<39);
    grassLayout.positionDependencies.otherOutputRows=1ull<<39;
    grassLayout.motionVaryingCandidate=false;
    for(const char* sha:{"3f49c39d252c2ce56947d3644c59bb2f38905466753c51776deec07ba0902c3a",
                         "e843e8366e02bd75610eeacee9ef1f136ba272e52b4aaea71e4ccbe8347c1889"}){
        std::array<char,65> grassDigest{};std::memcpy(grassDigest.data(),sha,65);
        candidateRegistry->reset();candidateRegistry->registerShader(vs.Get(),grassLayout,grassDigest);
        stable=false;
        if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,&stable,&refusal)!=2||
           !stable||refusal!=GeometryRefusal::none)return 301;
        auto badGrass=grassLayout;badGrass.positionDependencies.cb0Rows|=1ull<<53;
        candidateRegistry->reset();candidateRegistry->registerShader(vs.Get(),badGrass,grassDigest);
        if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
           refusal!=GeometryRefusal::additionalRows)return 302;
        badGrass=grassLayout;badGrass.positionDependencies.available=false;
        candidateRegistry->reset();candidateRegistry->registerShader(vs.Get(),badGrass,grassDigest);
        if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
           refusal!=GeometryRefusal::dependencyAnalysis)return 303;
    }
    candidateRegistry->reset();candidateRegistry->registerShader(vs.Get(),grassLayout,digest);
    if(candidateRegistry->geometryCandidateForShader(vs.Get(),candidateSha,nullptr,&refusal)||
       refusal!=GeometryRefusal::additionalRows)return 304;
    // Five bound viewports without an RTV: raw constants remain useful.
    D3D11_VIEWPORT vps[]{vp,vp,{0,0,64,64,0,1},{0,0,256,144,.2f,.8f},vp};c->RSSetViewports(5,vps);
    camera.observe(c.Get(),1);c->RSSetViewports(0,nullptr);camera.observe(c.Get(),2);c->Flush();
    for(unsigned i=0;i<2000;++i){camera.poll();FC4CameraSample row{};if(!camera.read(0,row))return 6;
        if(row.state==FC4ConstantsReady){
            if(row.layoutKind!=1||row.usedMask!=4||row.viewportSelection!=1||row.viewportIndex!=3||std::memcmp(row.words,words+120,64))return 7;
            for(unsigned j=0;j<3;++j)if(std::memcmp(row.extraWords[j],words+layout.extraOffset[j]/4,64))return 8;
            if(!row.fullLayout||row.fullUsedMask!=(1u<<11)||row.fullPresentMask!=fullCameraMask)return 20;
            unsigned cursor=0;for(const auto& f:fullCameraFields){if(std::memcmp(row.fullWords+cursor,words+f.offset/4,f.words*4))return 21;cursor+=f.words;}
            break;
        }
        if(i==1999||row.state==FC4ConstantsFailed)return 9;Sleep(1);
    }
    const auto stats=camera.diagnosticStats();
    if(stats.find("\"position_dependencies\":[{\"sha256\":\""+std::string(digest.data())+
       "\",\"command_ordinal\":1,\"available\":true,\"cb0_rows\":[") == std::string::npos)return 26;
    FC4CameraSample absent{};if(!camera.read(1,absent)||absent.viewportSelection!=2||absent.viewportCount!=0)return 12;
    auto focusedStorage=std::make_unique<CameraCapture>();auto& focused=*focusedStorage;focused.registerShader(vs.Get(),layout,digest);
    if(FAILED(focused.arm(128,72)))return 13;
    D3D11_TEXTURE2D_DESC td{};td.Width=128;td.Height=72;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32G8X24_TYPELESS;td.BindFlags=D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depth,other,shadow;
    D3D11_DEPTH_STENCIL_VIEW_DESC vd{};vd.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;vd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11DepthStencilView> ds,shadowDsv;
    if(FAILED(d->CreateTexture2D(&td,nullptr,depth.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&td,nullptr,other.GetAddressOf()))||
       FAILED(d->CreateDepthStencilView(depth.Get(),&vd,ds.GetAddressOf())))return 14;
    td.Width=td.Height=64;
    if(FAILED(d->CreateTexture2D(&td,nullptr,shadow.GetAddressOf()))||
       FAILED(d->CreateDepthStencilView(shadow.Get(),&vd,shadowDsv.GetAddressOf())))return 15;
    c->RSSetViewports(5,vps);c->OMSetRenderTargets(0,nullptr,shadowDsv.Get());focused.observe(c.Get(),10);
    if(focused.count())return 16;
    c->OMSetRenderTargets(0,nullptr,ds.Get());focused.observe(c.Get(),11);
    FC4CameraSample candidate{};if(!focused.read(0,candidate)||candidate.depthWidth!=128||candidate.depthHeight!=72||candidate.depthFormat!=19)return 17;
    ComPtr<IUnknown> wrong,correct;other.As(&wrong);depth.As(&correct);
    focused.linkDepth(wrong.Get(),12);if(!focused.read(0,candidate)||candidate.depthConsumerOrdinal)return 18;
    focused.linkDepth(correct.Get(),13);if(!focused.read(0,candidate)||candidate.depthConsumerOrdinal!=13)return 19;
    // Native publication focus: reject shadow and mixed/off-size
    // viewports, admit identical geometry only as an ambiguous candidate.
    auto nativeStorage=std::make_unique<CameraCapture>();auto& native=*nativeStorage;native.registerShader(vs.Get(),layout,digest);
    if(SUCCEEDED(native.arm(0,0,true))||FAILED(native.arm(128,72,true)))return 27;
    c->RSSetViewports(1,&vp);c->OMSetRenderTargets(0,nullptr,shadowDsv.Get());
    native.observe(c.Get(),30);if(native.count())return 28;
    c->OMSetRenderTargets(0,nullptr,ds.Get());c->RSSetViewports(5,vps);
    native.observe(c.Get(),31);if(native.count())return 29;
    D3D11_VIEWPORT off{0,0,64,64,0,1};c->RSSetViewports(1,&off);
    native.observe(c.Get(),32);if(native.count())return 30;
    c->RSSetViewports(1,&vp);native.observe(c.Get(),33);
    if(!native.read(0,candidate)||candidate.depthSamples!=1||candidate.viewportSelection!=0)return 31;
    // Real CI283 post-FX layout: two identical viewports and empty slots.
    // The selected index is still ambiguous; no raster attestation follows.
    auto duplicateStorage=std::make_unique<CameraCapture>();auto& duplicate=*duplicateStorage;duplicate.registerShader(vs.Get(),layout,digest);
    if(FAILED(duplicate.arm(128,72,true)))return 37;
    D3D11_VIEWPORT sameVps[]{vp,vp,{},{},{}};
    c->RSSetViewports(5,sameVps);duplicate.observe(c.Get(),34);
    if(!duplicate.read(0,candidate)||candidate.viewportSelection!=1||
       candidate.viewportCount!=5||candidate.depthWidth!=128)return 38;
    if(duplicate.diagnosticStats().find("\"native_viewport_duplicate\":1")==std::string::npos||
       native.diagnosticStats().find("\"native_viewport_mixed\":1")==std::string::npos||
       native.diagnosticStats().find("\"native_viewport_no_match\":1")==std::string::npos)return 39;
    c->RSSetViewports(1,&vp);
    auto spaced=std::make_unique<CameraCapture>();spaced->registerShader(vs.Get(),layout,digest);
    if(FAILED(spaced->arm(128,72,true,15)))return 42;
    spaced->observe(c.Get(),100);spaced->observe(c.Get(),101);if(spaced->count()!=1)return 43;
    spaced->invalidateLinks();spaced->linkDepth(correct.Get(),102);
    if(!spaced->read(0,candidate)||candidate.depthConsumerOrdinal||candidate.interval!=1)return 46;
    for(unsigned i=0;i<14;++i){spaced->present();spaced->observe(c.Get(),102+i);}
    if(spaced->count()!=1)return 44;
    spaced->present();spaced->observe(c.Get(),120);
    if(spaced->count()!=2||!spaced->read(1,candidate)||candidate.interval!=16)return 45;
    // Compare a real dynamic upload against the existing asynchronous oracle.
    // The first draw registers the exact buffer; the later Map/Unmap pair
    // is forwarded exactly once and its data is not used to render.
    auto uploads=std::make_unique<CameraCapture>();uploads->registerShader(vs.Get(),layout,digest);
    if(FAILED(uploads->arm(128,72,true,1,true)))return 51;
    D3D11_BUFFER_DESC dynamic=bd;dynamic.Usage=D3D11_USAGE_DYNAMIC;dynamic.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> dynamicCb;
    if(FAILED(d->CreateBuffer(&dynamic,&init,dynamicCb.GetAddressOf())))return 52;
    auto* dynamicRaw=dynamicCb.Get();c->VSSetConstantBuffers(0,1,&dynamicRaw);
    uploads->observe(c.Get(),130);uploads->present();
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(c->Map(dynamicCb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped)))return 53;
    uploads->uploadMap(dynamicCb.Get(),0,D3D11_MAP_WRITE_DISCARD,&mapped,true);
    std::memcpy(mapped.pData,words,sizeof(words));
    uploads->uploadBeforeUnmap(dynamicCb.Get(),0,true);c->Unmap(dynamicCb.Get(),0);
    uploads->uploadAfterUnmap(dynamicCb.Get(),0,true);
    uploads->observe(c.Get(),131);c->Flush();
    for(unsigned i=0;i<2000;++i){uploads->poll();FC4CameraSample row{};if(!uploads->read(1,row))return 54;
        if(row.state==FC4ConstantsReady)break;
        if(i==1999||row.state==FC4ConstantsFailed)return 55;Sleep(1);
    }
    if(uploads->diagnosticStats().find("\"command_ordinal\":131,\"state\":2")==std::string::npos)return 56;
    uploads->pause();c->VSSetConstantBuffers(0,1,&b);
    // Use the actual WARP device to create a 2x depth view, not a mocked descriptor.
    td.Width=128;td.Height=72;td.SampleDesc.Count=2;td.SampleDesc.Quality=0;
    vd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DMS;
    ComPtr<ID3D11Texture2D> msDepth;ComPtr<ID3D11DepthStencilView> msDsv;
    if(FAILED(d->CreateTexture2D(&td,nullptr,msDepth.GetAddressOf()))||
       FAILED(d->CreateDepthStencilView(msDepth.Get(),&vd,msDsv.GetAddressOf())))return 32;
    auto msStorage=std::make_unique<CameraCapture>();auto& ms=*msStorage;ms.registerShader(vs.Get(),layout,digest);
    auto legacyStorage=std::make_unique<CameraCapture>();auto& legacy=*legacyStorage;legacy.registerShader(vs.Get(),layout,digest);
    if(FAILED(ms.arm(128,72,true))||FAILED(legacy.arm(128,72)))return 33;
    c->OMSetRenderTargets(0,nullptr,msDsv.Get());
    legacy.observe(c.Get(),34);ms.observe(c.Get(),34);
    if(legacy.count()||!ms.read(0,candidate)||candidate.depthSamples!=2||candidate.depthWidth!=128)return 34;
    ComPtr<IUnknown> msIdentity;msDepth.As(&msIdentity);
    ms.linkDepth(correct.Get(),35);if(!ms.read(0,candidate)||candidate.depthConsumerOrdinal)return 35;
    ms.linkDepth(msIdentity.Get(),36);if(!ms.read(0,candidate)||candidate.depthConsumerOrdinal!=36)return 36;
    c->OMSetRenderTargets(0,nullptr,nullptr);c->Flush();
    for(const auto& edit:{std::pair<const char*,const char*>{"register(b0)","register(b1)"},{"packoffset(c30)","packoffset(c31)"},{"column_major float4x4 _ProjectionMatrix","row_major float4x4 _ProjectionMatrix"}}){
        auto bad=source;bad.replace(bad.find(edit.first),std::strlen(edit.first),edit.second);
        if(FAILED(compile(bad,blob)))return 10;
        if(reflectCameraProjection(blob->GetBufferPointer(),blob->GetBufferSize(),layout))return 11;
    }
    auto missing=source;missing.replace(missing.find("_MotionVectorOffsets"),std::strlen("_MotionVectorOffsets"),"_UnknownOffsets");
    if(FAILED(compile(missing,blob))||!reflectCameraProjection(blob->GetBufferPointer(),blob->GetBufferSize(),layout)||!layout.fullLayout||layout.fullUsedMask!=(1u<<11)||layout.fullPresentMask!=(fullCameraMask&~(1u<<12)))return 22;
    return 0;
}

int main(){const int rc=runTest();if(rc)std::fprintf(stderr,"FC4 camera layout test failed at check %d\n",rc);return rc;}
