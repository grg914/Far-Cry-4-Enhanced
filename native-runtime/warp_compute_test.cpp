#include "native_hooks.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <string_view>
using Microsoft::WRL::ComPtr;
FC4Observation last{};UINT observed{};
void WINAPI ignore(const FC4Observation* o) noexcept {last=*o;++observed;}
int run(ID3D11Device* d,ID3D11DeviceContext* c){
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
       !last.computeDepthIdentityMatch||std::string_view(last.computeProducerSha256)!=row.sha256)return 13;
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
    if(!last.pixelProducerOrdinal||last.pixelProducerOrdinal>=last.commandOrdinal||last.pixelProducerRole!=1)return 21;
    if(!FC4SetObservationEnabled(FALSE)||!FC4SetObservationEnabled(TRUE))return 22;
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(3,0);
    if(last.pixelProducerOrdinal||last.pixelProducerRole)return 23;
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),ignore))return 2;
    int rc=run(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 10;return rc;
}
