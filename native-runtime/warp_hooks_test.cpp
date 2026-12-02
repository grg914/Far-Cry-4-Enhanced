#include "native_hooks.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static unsigned observations;
void WINAPI report(const FC4Observation*) noexcept {++observations;}
int main(){
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,ctx.GetAddressOf())))return 1;
    if(!FC4Start(device.Get(),ctx.Get(),report))return 2;
    ComPtr<ID3DBlob> code;ComPtr<ID3D11PixelShader> ps;
    constexpr char shader[]="float4 main():SV_Target{return float4(1,0,0,1);}";
    int result=0;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr)))result=3;
    else if(FAILED(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf())))result=4;
    else {ctx->PSSetShader(ps.Get(),nullptr,0);ctx->Draw(0,0);ctx->DrawIndexed(0,0,0);if(FC4CreatedShaders()!=1||observations!=0)result=5;}
    ctx->ClearState();if(!FC4Stop())return 6;return result;
}
