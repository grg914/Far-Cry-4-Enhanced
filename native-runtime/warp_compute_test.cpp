#include "native_hooks.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
void WINAPI ignore(const FC4Observation*) noexcept {}
int run(ID3D11Device* d,ID3D11DeviceContext* c){
    const char code[]="Texture2D<float> DepthTexture:register(t3); RWTexture2D<float2> CandidateOutput:register(u1); [numthreads(1,1,1)] void main(uint3 p:SV_DispatchThreadID){CandidateOutput[p.xy]=DepthTexture.Load(int3(p.xy,0)).xx;}";
    ComPtr<ID3DBlob> blob;ComPtr<ID3D11ComputeShader> shader;
    if(FAILED(D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","cs_5_0",0,0,blob.GetAddressOf(),nullptr))||
       FAILED(d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf())))return 3;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=4;desc.Height=4;desc.ArraySize=1;desc.MipLevels=1;desc.SampleDesc.Count=1;desc.Format=DXGI_FORMAT_R32_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> depth,out;ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11UnorderedAccessView> uav;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,depth.GetAddressOf()))||FAILED(d->CreateShaderResourceView(depth.Get(),nullptr,srv.GetAddressOf())))return 4;
    desc.Format=DXGI_FORMAT_R32G32_FLOAT;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))||FAILED(d->CreateUnorderedAccessView(out.Get(),nullptr,uav.GetAddressOf())))return 5;
    auto* sr=srv.Get();auto* ua=uav.Get();
    c->CSSetShader(shader.Get(),nullptr,0);c->CSSetShaderResources(3,1,&sr);c->CSSetUnorderedAccessViews(1,1,&ua,nullptr);
    c->Dispatch(0,1,1);c->Dispatch(4,4,1);c->Dispatch(2,2,1);
    FC4ComputeStats stats{};FC4ComputeRow row{};
    if(!FC4ReadComputeStats(&stats)||stats.created!=1||stats.registryCount!=1||stats.dispatches!=2||stats.unknownDispatches)return 6;
    if(!FC4ReadComputeRow(0,&row)||row.dispatches!=2||row.depthSlot!=3||row.uavSlot!=1||row.depth.width!=4||
       row.depth.format!=DXGI_FORMAT_R32_FLOAT||row.output.format!=DXGI_FORMAT_R32G32_FLOAT||row.groups[0]!=4||row.groups[1]!=4)return 7;
    if(!FC4SetObservationEnabled(FALSE))return 8;
    c->Dispatch(1,1,1);
    if(!FC4ReadComputeStats(&stats)||stats.dispatches!=2)return 9;
    return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!FC4Start(d.Get(),c.Get(),ignore))return 2;
    int rc=run(d.Get(),c.Get());c->ClearState();if(!FC4Stop())return 10;return rc;
}
