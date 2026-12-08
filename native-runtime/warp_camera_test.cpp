#include "native_hooks.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstring>
#include <initializer_list>
using Microsoft::WRL::ComPtr;
void WINAPI discard(const FC4Observation*) noexcept {}
int run(ID3D11Device* d,ID3D11DeviceContext* c){
    constexpr char source[]="cbuffer CViewportShaderParameterProvider:register(b3){float4 padding;row_major float4x4 ProjectionMatrix;column_major float4x4 InvProjectionMatrix;row_major float4x4 ViewRotProjectionMatrix;row_major float4x4 ViewRotProjectionMatrix_Previous;};float4 main(uint i:SV_VertexID):SV_Position{float4 v=float4(float(i),0,0,1);return mul(v,ProjectionMatrix)+mul(v,InvProjectionMatrix)+mul(v,ViewRotProjectionMatrix)+mul(v,ViewRotProjectionMatrix_Previous)+padding;}";
    ComPtr<ID3DBlob> blob;ComPtr<ID3D11VertexShader> vs;
    if(FAILED(D3DCompile(source,sizeof(source)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,blob.GetAddressOf(),nullptr))||
       FAILED(d->CreateVertexShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,vs.GetAddressOf())))return 3;
    float words[68]{};for(unsigned i=0;i<68;++i)words[i]=float(i)*.125f;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(words);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA init{words,0,0};ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&bd,&init,cb.GetAddressOf())))return 4;
    auto* b=cb.Get();c->VSSetConstantBuffers(3,1,&b);c->VSSetShader(vs.Get(),nullptr,0);
    D3D11_VIEWPORT vp{0,0,128,72,0,1};c->RSSetViewports(1,&vp);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->Draw(3,0);if(FC4CameraSampleCount()!=0)return 5;
    if(FAILED(FC4ArmCamera())||SUCCEEDED(FC4ArmCamera()))return 6;
    c->Draw(0,0);if(FC4CameraSampleCount()!=0)return 7;
    // Capture a draw with a real scene RTV, then a later temporal shader
    // consuming that exact texture. Same-sized unrelated resource is not a link.
    D3D11_TEXTURE2D_DESC td{};td.Width=128;td.Height=72;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> scene,other;
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11ShaderResourceView> srv,unrelated;
    if(FAILED(d->CreateTexture2D(&td,nullptr,scene.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&td,nullptr,other.GetAddressOf()))||
       FAILED(d->CreateRenderTargetView(scene.Get(),nullptr,rtv.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(scene.Get(),nullptr,srv.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(other.Get(),nullptr,unrelated.GetAddressOf())))return 15;
    auto* target=rtv.Get();c->OMSetRenderTargets(1,&target,nullptr);
    D3D11_QUERY_DESC pd{D3D11_QUERY_OCCLUSION_PREDICATE,0};
    ComPtr<ID3D11Predicate> predicate;
    if(FAILED(d->CreatePredicate(&pd,predicate.GetAddressOf())))return 21;
    c->Begin(predicate.Get());c->End(predicate.Get());
    for(BOOL value:{FALSE,TRUE}){
        c->SetPredication(predicate.Get(),value);
        c->Draw(3,0);
        if(FC4CameraSampleCount()!=0)return 22;
        ComPtr<ID3D11Predicate> retained;BOOL actual=FALSE;
        c->GetPredication(retained.GetAddressOf(),&actual);
        if(retained.Get()!=predicate.Get()||actual!=value)return 23;
    }
    c->SetPredication(nullptr,FALSE);
    c->Draw(3,0);c->Draw(3,0);
    if(FC4CameraSampleCount()!=1)return 8;
    c->OMSetRenderTargets(0,nullptr,nullptr);
    constexpr char pixel[]="Texture2D<float2> MotionVectorsTexture:register(t0);Texture2D<float4> SceneColorTexture:register(t1);float4 main(float4 p:SV_Position):SV_Target{return SceneColorTexture.Load(int3(0,0,0))+float4(MotionVectorsTexture.Load(int3(0,0,0)),0,0);}";
    ComPtr<ID3DBlob> pb;ComPtr<ID3D11PixelShader> ps;
    if(FAILED(D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,pb.GetAddressOf(),nullptr))||
       FAILED(d->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return 16;
    c->PSSetShader(ps.Get(),nullptr,0);
    auto* v=unrelated.Get();c->PSSetShaderResources(1,1,&v);c->Draw(3,0);
    FC4CameraSample lead{};if(!FC4ReadCameraSample(0,&lead)||lead.sceneConsumerOrdinal)return 17;
    // Rebind to create a fresh accepted temporal binding episode.
    c->PSSetShader(nullptr,nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    v=srv.Get();c->PSSetShaderResources(1,1,&v);c->Draw(3,0);
    if(!FC4ReadCameraSample(0,&lead)||lead.sceneConsumerOrdinal<=lead.commandOrdinal)return 18;
    // Same digest, different viewport: keep a separate camera observation.
    c->PSSetShader(nullptr,nullptr,0);vp.Width=96;c->RSSetViewports(1,&vp);c->Draw(3,0);
    if(FC4CameraSampleCount()!=2)return 19;
    // The two-sample interval limit remains enforced with multiple viewports.
    D3D11_VIEWPORT vps[]{vp,{0,0,128,72,0,1}};c->RSSetViewports(2,vps);c->Draw(3,0);
    if(FC4CameraSampleCount()!=2)return 20;
    c->Flush();FC4CameraSample sample{};
    const auto start=GetTickCount64();
    do{
        if(!FC4ReadCameraSample(0,&sample))return 9;
        if(sample.state!=FC4ConstantsPending)break;
        Sleep(1);
    }while(GetTickCount64()-start<5000);
    if(sample.state!=FC4ConstantsReady||sample.slot!=3||sample.offset!=16||sample.storage!=2||
       sample.interval!=1||sample.viewport[2]!=128||sample.viewport[3]!=72||
       std::memcmp(sample.words,words+4,64)!=0)return 10;
    for(unsigned j=0;j<3;++j)if(sample.extraOffset[j]!=80+64*j||sample.extraStorage[j]!=(j==0?3u:2u)||
        std::memcmp(sample.extraWords[j],words+20+16*j,64)!=0)return 14;
    if(!FC4SetObservationEnabled(FALSE))return 11;
    c->Draw(3,0);if(FC4CameraSampleCount()!=2)return 12;
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),discard))return 2;
    const int rc=run(d.Get(),c.Get());c->ClearState();return FC4Stop()?rc:13;
}
