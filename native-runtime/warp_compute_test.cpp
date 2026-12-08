#include "native_hooks.hpp"
#include "sampled_view.hpp"
#include "pass_trace.hpp"
#include <cstring>
#include <memory>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string_view>
using Microsoft::WRL::ComPtr;
FC4Observation last{};UINT observed{};
void WINAPI ignore(const FC4Observation* o) noexcept {last=*o;++observed;}
int run(ID3D11Device* d,ID3D11DeviceContext* c){
    // Actual WARP views: report MSAA as multisampled, not missing. The
    // descriptor reader accepts neither array views nor non-base mips.
    D3D11_TEXTURE2D_DESC ms{};ms.Width=16;ms.Height=8;ms.MipLevels=ms.ArraySize=1;
    ms.Format=DXGI_FORMAT_R8G8B8A8_UNORM;ms.SampleDesc.Count=4;
    ms.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
    UINT levels=0;
    if(FAILED(d->CheckMultisampleQualityLevels(ms.Format,4,&levels))||!levels)return 30;
    ComPtr<ID3D11Texture2D> msTex;ComPtr<ID3D11ShaderResourceView> msView;
    if(FAILED(d->CreateTexture2D(&ms,nullptr,msTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(msTex.Get(),nullptr,msView.GetAddressOf())))return 31;
    const auto m=fc4native::describeSampledView(msView.Get());
    if(m.width!=16||m.height!=8||m.samples!=4||m.format!=ms.Format)return 32;
    if(fc4native::describeSampledView(nullptr).samples)return 33;
    ms.SampleDesc.Count=1;ms.MipLevels=2;msTex.Reset();msView.Reset();
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{};vd.Format=ms.Format;vd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;
    vd.Texture2D.MostDetailedMip=1;vd.Texture2D.MipLevels=1;
    if(FAILED(d->CreateTexture2D(&ms,nullptr,msTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(msTex.Get(),&vd,msView.GetAddressOf())))return 34;
    if(fc4native::describeSampledView(msView.Get()).samples)return 35;
    const char code[]="Texture2D<float> DepthTexture:register(t3); RWTexture2D<float2> CandidateOutput:register(u1); [numthreads(1,1,1)] void main(uint3 p:SV_DispatchThreadID){CandidateOutput[p.xy]=DepthTexture.Load(int3(p.xy,0)).xx;}";
    ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;
    if(FAILED(D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr))||
       FAILED(d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf())))return 3;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=4;desc.Height=4;desc.ArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depth,out;ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11UnorderedAccessView> uav;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,depth.GetAddressOf()))||FAILED(d->CreateShaderResourceView(depth.Get(),nullptr,srv.GetAddressOf())))return 4;
    desc.Format=DXGI_FORMAT_R32G32_FLOAT;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS|D3D11_BIND_SHADER_RESOURCE;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))||FAILED(d->CreateUnorderedAccessView(out.Get(),nullptr,uav.GetAddressOf())))return 5;
    auto* sr=srv.Get();auto* ua=uav.Get();
    c->CSSetShader(shader.Get(),nullptr,0);c->CSSetShaderResources(3,1,&sr);c->CSSetUnorderedAccessViews(1,1,&ua,nullptr);
    c->Dispatch(0,1,1);c->Dispatch(4,4,1);c->Dispatch(2,2,1);
    FC4ComputeStats stats{};FC4ComputeRow row{};
    if(!FC4ReadComputeStats(&stats)||stats.created!=1||stats.registryCount!=1||stats.dispatches!=2||stats.unknownDispatches)return 6;
    if(!FC4ReadComputeRow(0,&row)||row.dispatches!=2||row.depthSlot!=3||row.uavSlot!=1||row.depth.width!=4||
       row.depth.format!=DXGI_FORMAT_R32_FLOAT||row.output.format!=DXGI_FORMAT_R32G32_FLOAT||row.groups[0]!=4||row.groups[1]!=4)return 7;
    if(row.threads[0]!=1||row.threads[1]!=1||row.threads[2]!=1||row.boundSrvs[3].format!=DXGI_FORMAT_R32_FLOAT||
       row.boundUavs[1].format!=DXGI_FORMAT_R32G32_FLOAT||row.boundSrvs[0].width||row.boundUavs[0].width)return 36;
    ID3D11UnorderedAccessView* nullUav=nullptr;c->CSSetUnorderedAccessViews(1,1,&nullUav,nullptr);
    ComPtr<ID3D11ShaderResourceView> mv;
    if(FAILED(d->CreateShaderResourceView(out.Get(),nullptr,mv.GetAddressOf())))return 11;
    const char pixel[]="Texture2D<float2> MotionVectorsTexture:register(t0); Texture2D<float> SceneColorTexture:register(t1); Texture2D<float> DepthTexture:register(t2); float4 main(float4 p:SV_Position):SV_Target{return float4(MotionVectorsTexture.Load(int3(p.xy,0)),SceneColorTexture.Load(int3(p.xy,0)),DepthTexture.Load(int3(p.xy,0)));}";
    ComPtr<ID3DBlob> pb;ComPtr<ID3D11PixelShader> ps;
    if(FAILED(D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,pb.GetAddressOf(),nullptr))||
       FAILED(d->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return 12;
    ID3D11ShaderResourceView* inputs[]{mv.Get(),srv.Get(),srv.Get()};
    c->PSSetShaderResources(0,3,inputs);c->PSSetShader(ps.Get(),nullptr,0);c->Draw(0,0);
    if(observed!=1||!last.computeProducerOrdinal||last.computeProducerOrdinal>=last.commandOrdinal||
       !last.computeDepthIdentityMatch||std::string_view(last.computeProducerSha256)!=row.sha256||
       last.computeProducerDepth.format!=DXGI_FORMAT_R32_FLOAT||last.computeProducerOutput.format!=DXGI_FORMAT_R32G32_FLOAT||
       last.computeProducerDepth.width!=4||last.computeProducerOutput.width!=4)return 13;
    if(!FC4SetObservationEnabled(FALSE))return 8;
    c->Dispatch(1,1,1);
    if(!FC4ReadComputeStats(&stats)||stats.dispatches!=2)return 9;
    if(!FC4SetObservationEnabled(TRUE))return 14;
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(0,0);
    if(observed!=2||last.computeProducerOrdinal||last.computeDepthIdentityMatch)return 15;
    // Real texture bindings for the later consumer; original graphics calls are
    // forwarded. No GPU output validation is claimed by this diagnostic.
    const char vertex[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(i==2?3:-1,i==1?-3:1,0,1);}";
    const char consumer[]="Texture2D<float4> InputTexture:register(t5);float4 main(float4 p:SV_Position):SV_Target{return InputTexture.Load(int3(int2(p.xy)/2,0));}";
    ComPtr<ID3DBlob> vb,cb;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> cp;
    if(FAILED(D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vb.GetAddressOf(),nullptr))||
       FAILED(d->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||
       FAILED(D3DCompile(consumer,sizeof(consumer)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,cb.GetAddressOf(),nullptr))||
       FAILED(d->CreatePixelShader(cb->GetBufferPointer(),cb->GetBufferSize(),nullptr,cp.GetAddressOf())))return 16;
    // Exact retained VS identity is immutable and absent after reset.
    {
        fc4native::VertexIdentityRegistry ids;
        std::array<char,65> sha{},other{};sha.fill('a');sha[64]=0;other=sha;other[0]='b';
        if(ids.lookup(vs.Get()).sha[0]||ids.lookup(nullptr).sha[0])return 62;
        ids.add(vs.Get(),sha,vb->GetBufferPointer(),vb->GetBufferSize());
        auto first=ids.lookup(vs.Get());
        if(first.sha!=sha||first.viewportIndex!=fc4native::ViewportIndexOutput::absent||!first.positionOnly)return 63;
        ids.add(vs.Get(),other);
        if(ids.lookup(vs.Get()).sha!=sha)return 64;
        ids.reset();
        auto missing=ids.lookup(vs.Get());
        if(missing.sha[0]||missing.viewportIndex!=fc4native::ViewportIndexOutput::unknown||missing.positionOnly)return 65;
        ids.add(vs.Get(),other,vb->GetBufferPointer(),vb->GetBufferSize());
        if(ids.lookup(vs.Get()).sha!=other)return 66;
        ids.reset();
    }
    desc.Width=4;desc.Height=4;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> temp,final;ComPtr<ID3D11RenderTargetView> tr,fr;ComPtr<ID3D11ShaderResourceView> ts;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,temp.GetAddressOf()))||FAILED(d->CreateRenderTargetView(temp.Get(),nullptr,tr.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(temp.Get(),nullptr,ts.GetAddressOf())))return 17;
    desc.Width=8;desc.Height=8;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,final.GetAddressOf()))||FAILED(d->CreateRenderTargetView(final.Get(),nullptr,fr.GetAddressOf())))return 18;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);c->VSSetShader(vs.Get(),nullptr,0);
    auto* rt=tr.Get();c->OMSetRenderTargets(1,&rt,nullptr);D3D11_VIEWPORT vp{0,0,4,4,0,1};c->RSSetViewports(1,&vp);
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(3,0);const auto producer=last.commandOrdinal;
    rt=fr.Get();c->OMSetRenderTargets(1,&rt,nullptr);vp.Width=vp.Height=8;c->RSSetViewports(1,&vp);
    auto* input=ts.Get();c->PSSetShaderResources(5,1,&input);c->PSSetShader(cp.Get(),nullptr,0);c->Draw(3,0);
    FC4ConsumerLinks links{};
    if(!FC4ReadConsumerLinks(&links)||links.count!=1||links.rows[0].producerOrdinal!=producer||
       links.rows[0].inputSlot!=5||links.rows[0].source.width!=4||links.rows[0].target.width!=8)return 19;
    // Depth/motion-only pixel pass is separate from temporal observations.
    const char pre[]="Texture2D<float> DepthTexture:register(t0); Texture2D<float2> MotionVectorsTexture:register(t1); cbuffer CTemporalEffectsProvider:register(b0){float4 v;} float4 main(float4 p:SV_Position):SV_Target{return float4(MotionVectorsTexture.Load(int3(p.xy,0)),DepthTexture.Load(int3(p.xy,0)),v.x);}";
    ComPtr<ID3DBlob> preBlob;ComPtr<ID3D11PixelShader> preShader;
    if(FAILED(D3DCompile(pre,sizeof(pre)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,preBlob.GetAddressOf(),nullptr))||
       FAILED(d->CreatePixelShader(preBlob->GetBufferPointer(),preBlob->GetBufferSize(),nullptr,preShader.GetAddressOf())))return 20;
    c->ClearState();c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);c->VSSetShader(vs.Get(),nullptr,0);
    ID3D11ShaderResourceView* preInputs[]{srv.Get(),mv.Get()};c->PSSetShaderResources(0,2,preInputs);
    rt=tr.Get();c->OMSetRenderTargets(1,&rt,nullptr);vp.Width=vp.Height=4;c->RSSetViewports(1,&vp);
    c->PSSetShader(preShader.Get(),nullptr,0);c->Draw(3,0);
    rt=fr.Get();c->OMSetRenderTargets(1,&rt,nullptr);vp.Width=vp.Height=8;c->RSSetViewports(1,&vp);
    ID3D11ShaderResourceView* nextInputs[]{ts.Get(),srv.Get(),srv.Get()};
    c->PSSetShaderResources(0,3,nextInputs);c->PSSetShader(ps.Get(),nullptr,0);c->Draw(3,0);
    if(!last.pixelProducerOrdinal||last.pixelProducerOrdinal>=last.commandOrdinal||last.pixelProducerRole!=1||
       last.pixelProducerDepth.format!=DXGI_FORMAT_R32_FLOAT||last.pixelProducerMotion.format!=DXGI_FORMAT_R32G32_FLOAT||
       last.pixelProducerOutput.format!=DXGI_FORMAT_R16G16B16A16_FLOAT||last.pixelProducerDepth.width!=4)return 21;
    if(!FC4SetObservationEnabled(FALSE)||!FC4SetObservationEnabled(TRUE))return 22;
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(3,0);
    if(last.pixelProducerOrdinal||last.pixelProducerRole)return 23;
    // Ambiguous multiple UAVs: old single-output gate remains unchanged,
    // while first-use inventory records actual independent bindings.
    c->ClearState();
    const char multi[]="Texture2D<float> Input:register(t7); RWTexture2D<float2> A:register(u0); RWTexture2D<float2> B:register(u2); [numthreads(2,2,1)] void main(uint3 p:SV_DispatchThreadID){A[p.xy]=Input.Load(int3(p.xy,0)).xx;B[p.xy]=float2(1,2);}";
    ComPtr<ID3DBlob> mb;ComPtr<ID3D11ComputeShader> mc;
    if(FAILED(D3DCompile(multi,sizeof(multi)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,mb.GetAddressOf(),nullptr))||FAILED(d->CreateComputeShader(mb->GetBufferPointer(),mb->GetBufferSize(),nullptr,mc.GetAddressOf())))return 37;
    D3D11_TEXTURE2D_DESC od{};out->GetDesc(&od);ComPtr<ID3D11Texture2D> out2;ComPtr<ID3D11UnorderedAccessView> uav2;
    if(FAILED(d->CreateTexture2D(&od,nullptr,out2.GetAddressOf()))||FAILED(d->CreateUnorderedAccessView(out2.Get(),nullptr,uav2.GetAddressOf())))return 38;
    auto* ub=uav2.Get();c->CSSetShader(mc.Get(),nullptr,0);c->CSSetShaderResources(7,1,&sr);c->CSSetUnorderedAccessViews(0,1,&ua,nullptr);c->CSSetUnorderedAccessViews(2,1,&ub,nullptr);c->Dispatch(2,2,1);
    FC4ComputeRow multiRow{};if(!FC4ReadComputeRow(1,&multiRow)||multiRow.uavSlot!=-2||multiRow.depthSlot!=-1||multiRow.output.width||
       multiRow.threads[0]!=2||multiRow.threads[1]!=2||multiRow.threads[2]!=1||multiRow.boundSrvs[7].width!=4||multiRow.boundUavs[0].width!=4||multiRow.boundUavs[2].width!=4)return 39;
    // Keep dense public row ordering when switching shaders and when the
    // driver deduplicates an identical creation (or returns a new object).
    ComPtr<ID3D11ComputeShader> again;
    if(FAILED(d->CreateComputeShader(mb->GetBufferPointer(),mb->GetBufferSize(),nullptr,again.GetAddressOf())))return 58;
    const bool same=again.Get()==mc.Get();
    c->CSSetShader(nullptr,nullptr,0);c->Dispatch(1,1,1);
    c->CSSetShader(again.Get(),nullptr,0);c->Dispatch(1,1,1);
    if(!FC4ReadComputeStats(&stats)||stats.registryCount!=(same?2u:3u)||stats.unknownDispatches!=1)return 59;
    if(!FC4ReadComputeRow(same?1:2,&multiRow)||multiRow.dispatches!=(same?2u:1u))return 60;
    if(!FC4ReadComputeRow(0,&row)||row.dispatches!=2)return 61;
    // Actual WARP bound resources: the two UAVs have distinct identities;
    // same resource as PS input links across view types, but not boundaries.
    // PassTrace contains bounded but large event/layout arrays. Keep test
    // recorders off the default Windows thread stack.
    auto graphStorage=std::make_unique<fc4native::PassTrace>();auto& graph=*graphStorage;
    std::array<char,65> csHash{},psHash{};
    std::memcpy(csHash.data(),"10811a0e64f9fa3334933c9ccd7adc9ec58cfc2052b95da201863071a3c704e1",65);
    std::memcpy(psHash.data(),"390f2145462da63d9db415f56f6be30171b833e38ef18cd048d6474f945891c5",65);
    graph.reflect(mb->GetBufferPointer(),mb->GetBufferSize(),csHash,true);
    if(graph.layoutCount()!=1||!graph.layout(0).available||graph.layout(0).count!=3)return 44;
    bool inputDeclared=false;for(unsigned i=0;i<graph.layout(0).count;++i){const auto& b=graph.layout(0).bindings[i];if(std::string_view(b.name.data())=="Input"&&b.slot==7)inputDeclared=true;}
    if(!inputDeclared)return 45;
    graph.capture(c,csHash,10,true);
    if(graph.count()!=1||!graph.event(0).outputs[0].id||!graph.event(0).outputs[2].id||
       graph.event(0).outputs[0].id==graph.event(0).outputs[2].id)return 40;
    const auto id=graph.event(0).outputs[0].id;
    c->ClearState();auto* sv=mv.Get();c->PSSetShaderResources(5,1,&sv);
    graph.capture(c,psHash,11,false);
    if(graph.count()!=2||graph.event(1).inputs[5].id!=id||graph.event(1).segment!=1)return 41;
    graph.boundary();graph.capture(c,psHash,12,false);
    if(graph.event(2).segment!=2)return 42;
    graph.boundary();graph.capture(c,psHash,13,false);graph.boundary();graph.capture(c,psHash,14,false);
    if(graph.count()!=4||graph.enabled())return 43;
    // Independent bounded discovery accepts a new full digest without
    // changing the targeted trace gate or assigning it a semantic role.
    auto discoveryStorage=std::make_unique<fc4native::PassTrace>();auto& discovery=*discoveryStorage;
    std::array<char,65> novel{};novel.fill('a');novel[64]=0;
    discovery.capture(c,novel,20,false);if(discovery.count())return 46;
    for(unsigned i=0;i<40;++i)discovery.capture(c,novel,21+i,false,true);
    if(discovery.count()!=32||discovery.discoveryEnabled())return 47;
    discovery.boundary();discovery.capture(c,novel,100,false,true);
    if(discovery.count()!=33||discovery.event(32).segment!=2)return 48;
    if(discovery.event(32).backbufferMask)return 49; // no selected chain supplied
    // Additional exact FP16 writer candidate consumes at most one existing
    // pre-compose discovery event per segment; no semantic inference.
    auto sceneLeadStorage=std::make_unique<fc4native::PassTrace>();auto& sceneLead=*sceneLeadStorage;
    std::array<char,65> writer{};
    std::memcpy(writer.data(),"d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c",65);
    if(!sceneLead.preComposeLead(writer.data()))return 50;
    sceneLead.capture(c,writer,200,false,true);
    if(sceneLead.count()!=1||sceneLead.preComposeLead(writer.data()))return 51;
    sceneLead.boundary();
    if(!sceneLead.preComposeLead(writer.data()))return 52;
    if(sceneLead.preComposeLead(novel.data()))return 53;
    // Read actual OM state on the exact compose metadata route, no shader
    // execution or assertion that the fixture is a real Dunia draw.
    c->ClearState();
    D3D11_TEXTURE2D_DESC targetDesc{};targetDesc.Width=targetDesc.Height=4;
    targetDesc.MipLevels=targetDesc.ArraySize=targetDesc.SampleDesc.Count=1;
    targetDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;targetDesc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target;ComPtr<ID3D11RenderTargetView> targetView;
    if(FAILED(d->CreateTexture2D(&targetDesc,nullptr,target.GetAddressOf()))||
       FAILED(d->CreateRenderTargetView(target.Get(),nullptr,targetView.GetAddressOf())))return 54;
    auto* targetRaw=targetView.Get();c->OMSetRenderTargets(1,&targetRaw,nullptr);
    std::array<char,65> compose{};
    std::memcpy(compose.data(),"130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5",65);
    sceneLead.capture(c,compose,201,false,true);
    const std::array<UINT,9> expectedDefault{0xffffffffu,0,0,0,0,15,15,3,0};
    if(sceneLead.count()!=2||!sceneLead.event(1).raster.present||
       sceneLead.event(1).raster.outputPolicy!=expectedDefault)return 55;
    D3D11_BLEND_DESC blendDesc{};blendDesc.IndependentBlendEnable=TRUE;
    for(auto& rt:blendDesc.RenderTarget){
        rt.SrcBlend=rt.SrcBlendAlpha=D3D11_BLEND_ONE;
        rt.DestBlend=rt.DestBlendAlpha=D3D11_BLEND_ZERO;
        rt.BlendOp=rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;rt.RenderTargetWriteMask=15;
    }
    blendDesc.RenderTarget[0].BlendEnable=TRUE;blendDesc.RenderTarget[1].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> blendState;
    if(FAILED(d->CreateBlendState(&blendDesc,blendState.GetAddressOf())))return 56;
    c->OMSetBlendState(blendState.Get(),nullptr,1);
    sceneLead.capture(c,compose,202,false,true);
    const std::array<UINT,9> expectedPartial{1,0,1,1,0,15,0,3,0};
    if(sceneLead.count()!=3||sceneLead.event(2).raster.outputPolicy!=expectedPartial)return 57;
    c->ClearState();
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),ignore))return 2;
    int rc=run(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 10;return rc;
}
