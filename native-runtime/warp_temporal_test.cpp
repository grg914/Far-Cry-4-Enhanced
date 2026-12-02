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
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),report))return 11;
    int result=run(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 12;return result;
}
