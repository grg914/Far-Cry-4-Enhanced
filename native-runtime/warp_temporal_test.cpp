#include "native_hooks.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <cstring>
using Microsoft::WRL::ComPtr;
static FC4Observation last{};static UINT observed{};
void WINAPI report(const FC4Observation* sample) noexcept {if(sample){last=*sample;++observed;}}
static constexpr char shader[]=R"(
Texture2D<float4> MotionVectorsTexture_TextureObject : register(t0);
Texture2D<float4> MotionVectorsHistoryTexture : register(t1);
Texture2D<float4> SceneColorTexture : register(t2);
Texture2D<float4> SceneColorPreviousFrameTexture : register(t3);
Texture2D<float4> SceneColorAccumulationTexture : register(t4);
cbuffer CTemporalEffectsProvider : register(b0) {
 float4x4 CurrentToPrev;float4 Jitter;float4 SceneSize;float4 Temporal;
};
float4 main(float4 pos:SV_Position):SV_Target {
 int3 p=int3(pos.xy,0);
 return MotionVectorsTexture_TextureObject.Load(p)+MotionVectorsHistoryTexture.Load(p)
 +SceneColorTexture.Load(p)+SceneColorPreviousFrameTexture.Load(p)+SceneColorAccumulationTexture.Load(p)
 +mul(pos,CurrentToPrev)+Jitter+SceneSize+Temporal;
}
)";
int run(ID3D11Device* d,ID3D11DeviceContext* c){
    ComPtr<ID3DBlob> code;ComPtr<ID3D11PixelShader> ps;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr)))return 2;
    if(FAILED(d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf())))return 3;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=64;desc.Height=32;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::array<ComPtr<ID3D11Texture2D>,5> tex;std::array<ComPtr<ID3D11ShaderResourceView>,5> srv;
    ID3D11ShaderResourceView* raw[5]{};
    for(unsigned i=0;i<5;++i){
        if(FAILED(d->CreateTexture2D(&desc,nullptr,tex[i].GetAddressOf()))||FAILED(d->CreateShaderResourceView(tex[i].Get(),nullptr,srv[i].GetAddressOf())))return 4;
        raw[i]=srv[i].Get();
    }
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=112;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf())))return 5;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;ComPtr<ID3D11Texture2D> color;ComPtr<ID3D11RenderTargetView> rtv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,color.GetAddressOf()))||FAILED(d->CreateRenderTargetView(color.Get(),nullptr,rtv.GetAddressOf())))return 6;
    desc.Format=DXGI_FORMAT_D32_FLOAT;desc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11DepthStencilView> dsv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,depth.GetAddressOf()))||FAILED(d->CreateDepthStencilView(depth.Get(),nullptr,dsv.GetAddressOf())))return 7;
    c->PSSetShaderResources(0,5,raw);auto b=cb.Get();c->PSSetConstantBuffers(0,1,&b);
    auto rt=rtv.Get();c->OMSetRenderTargets(1,&rt,dsv.Get());
    for(unsigned i=0;i<40;++i){c->PSSetShader(ps.Get(),nullptr,0);c->Draw(0,0);}
    if(observed!=32||last.matchKind!=FC4MatchReflection||std::strlen(last.shaderSha256)!=64||last.constantBytes!=112)return 8;
    for(unsigned i=0;i<5;++i)if(last.width[i]!=64||last.height[i]!=32||last.samples[i]!=1||last.format[i]!=DXGI_FORMAT_R16G16B16A16_FLOAT)return 9;
    if(last.output.width!=64||last.output.height!=32||last.output.format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       last.depth.width!=64||last.depth.height!=32||last.depth.format!=DXGI_FORMAT_D32_FLOAT)return 10;
    FC4ShaderStats stats{};
    if(!FC4ReadShaderStats(&stats)||stats.reflectionCreated!=1||stats.hashed!=1||
       stats.inventoryCount!=1||stats.bindsSelected!=40||stats.drawsSelected!=40||
       stats.drawsCandidate!=32||stats.observations!=32)return 13;
    return 0;
}
static constexpr char partialShader[]=R"(
Texture2D<float4> MotionVectorTexture : register(t3);
Texture2D<float4> OriginalSceneTexture : register(t7);
Texture2D<float> LinearDepthTexture : register(t8);
float4 main(float4 pos:SV_Position):SV_Target {
 return MotionVectorTexture.Load(int3(pos.xy,0))+OriginalSceneTexture.Load(int3(pos.xy,0))+LinearDepthTexture.Load(int3(pos.xy,0));
}
)";
static constexpr char ambiguousShader[]=R"(
Texture2D<float4> MotionVectorTexture : register(t3);
Texture2D<float4> MotionVectorsTexture : register(t4);
Texture2D<float4> OriginalSceneTexture : register(t7);
float4 main(float4 pos:SV_Position):SV_Target {
 return MotionVectorTexture.Load(int3(pos.xy,0))+MotionVectorsTexture.Load(int3(pos.xy,0))+OriginalSceneTexture.Load(int3(pos.xy,0));
}
)";
int runPartial(ID3D11Device* d,ID3D11DeviceContext* c){
    auto make=[&](const char* text,SIZE_T n,ComPtr<ID3D11PixelShader>& ps){
        ComPtr<ID3DBlob> code;
        return SUCCEEDED(D3DCompile(text,n,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr))&&
            SUCCEEDED(d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf()));
    };
    ComPtr<ID3D11PixelShader> partial,ambiguous;
    if(!make(partialShader,sizeof(partialShader)-1,partial)||!make(ambiguousShader,sizeof(ambiguousShader)-1,ambiguous))return 20;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=64;desc.Height=32;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> motion,scene;ComPtr<ID3D11ShaderResourceView> mv,sv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,motion.GetAddressOf()))||FAILED(d->CreateShaderResourceView(motion.Get(),nullptr,mv.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&desc,nullptr,scene.GetAddressOf()))||FAILED(d->CreateShaderResourceView(scene.Get(),nullptr,sv.GetAddressOf())))return 21;
    desc.Format=DXGI_FORMAT_R32_FLOAT;
    ComPtr<ID3D11Texture2D> depth;ComPtr<ID3D11ShaderResourceView> dv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,depth.GetAddressOf()))||FAILED(d->CreateShaderResourceView(depth.Get(),nullptr,dv.GetAddressOf())))return 28;
    auto m=mv.Get(),s=sv.Get(),z=dv.Get();c->PSSetShaderResources(3,1,&m);c->PSSetShaderResources(7,1,&s);c->PSSetShaderResources(8,1,&z);
    D3D11_VIEWPORT vp{2,3,60,28,0,1};c->RSSetViewports(1,&vp);
    c->PSSetShader(ambiguous.Get(),nullptr,0);c->Draw(0,0);if(observed)return 22;
    c->PSSetShader(partial.Get(),nullptr,0);c->Draw(0,0);
    if(observed!=1||last.matchKind!=FC4MatchReflection||last.constantBytes!=0||
       last.width[0]!=64||last.width[2]!=64||last.width[1]||last.width[3]||last.width[4])return 23;
    if(!last.passGeometryKnown||!last.viewportValid||last.viewportCount!=1||last.viewport[0]!=2||last.viewport[2]!=60||
       last.sampledDepthSlot!=8||last.sampledDepth.width!=64||last.sampledDepth.format!=DXGI_FORMAT_R32_FLOAT||
       last.depth.width||last.renderTargetCount)return 29;
    FC4ShaderStats stats{};if(!FC4ReadShaderStats(&stats)||stats.reflectionCreated!=1||stats.signatureCreated||stats.observations!=1)return 24;
    if(last.drawKind!=FC4DrawDirect||last.elementCount!=0||last.instanceCount!=1||last.drawOrdinal!=2||!last.constantCaptureTracked||last.constantCaptureSubmitted)return 30;
    c->PSSetShader(partial.Get(),nullptr,0);c->DrawInstanced(0,2,0,0);
    if(observed!=2||last.drawKind!=FC4DrawInstanced||last.elementCount!=0||last.instanceCount!=2)return 31;
    c->PSSetShader(partial.Get(),nullptr,0);c->DrawIndexedInstanced(0,3,0,0,0);
    if(observed!=3||last.drawKind!=FC4DrawIndexedInstanced||last.instanceCount!=3||last.drawOrdinal!=4)return 32;
    if(!FC4ReadShaderStats(&stats)||stats.drawInstancedSelected!=1||stats.drawIndexedInstancedSelected!=1||stats.drawsSelected!=4)return 33;
    FC4ConstantSample sample{};if(FC4ReadConstants(&sample))return 25;
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),report))return 11;
    int result=run(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 12;if(result)return result;
    observed=0;last={};if(!FC4Start(d.Get(),c.Get(),report))return 26;
    result=runPartial(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 27;return result;
}
