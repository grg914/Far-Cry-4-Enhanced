#include "bootstrap.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static void WINAPI discard(const FC4Observation*) noexcept {}
static HRESULT create(ComPtr<ID3D11Device>& d,ComPtr<ID3D11DeviceContext>& c){
    return FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        d.ReleaseAndGetAddressOf(),nullptr,c.ReleaseAndGetAddressOf());
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(create(d,c))||!d||!c||FC4BridgeStatus()!=FC4Idle)return 1;
    c.Reset();d.Reset();
    if(!FC4BridgeArm()||FC4BridgeArm()||FC4BridgeStatus()!=FC4Armed)return 2;
    const auto invalid=FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,nullptr,nullptr,nullptr);
    if(SUCCEEDED(invalid)||FC4BridgeStatus()!=FC4Armed)return 3;
    if(FAILED(create(d,c))||!d||!c||FC4BridgeStatus()!=FC4Attached){FC4BridgeStop();return 4;}
    ComPtr<ID3DBlob> bytecode;ComPtr<ID3D11PixelShader> ps;
    constexpr char src[]="float4 main():SV_Target{return float4(0,1,0,1);}";
    int result=0;
    if(FAILED(D3DCompile(src,sizeof(src)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,bytecode.GetAddressOf(),nullptr)))result=5;
    else if(FAILED(d->CreatePixelShader(bytecode->GetBufferPointer(),bytecode->GetBufferSize(),nullptr,ps.GetAddressOf())))result=6;
    else {
        c->PSSetShader(ps.Get(),nullptr,0);
        c->Draw(0,0);
        FC4Observation sample{};
        if(FC4CreatedShaders()!=1||FC4BridgeObservationCount()!=0||FC4BridgeReadObservation(0,&sample))result=7;
    }
    c->ClearState();if(!FC4BridgeStop()||!FC4BridgeStop()||FC4BridgeStatus()!=FC4Idle)return 8;
    if(result)return result;
    c.Reset();d.Reset();ps.Reset();
    if(!FC4BridgeArm()||!FC4BridgeStop())return 9;
    // A rejected bridge start must not stop a pre-existing native session.
    if(FAILED(create(d,c))||!d||!c)return 15;
    BOOL retained=TRUE;
    if(FC4StartTracked(nullptr,c.Get(),discard,&retained)||retained)return 16;
    if(!FC4StartTracked(d.Get(),c.Get(),discard,&retained)||!retained)return 17;
    retained=TRUE;
    if(FC4StartTracked(d.Get(),c.Get(),discard,&retained)||retained)return 18;
    ComPtr<ID3D11Device> other;ComPtr<ID3D11DeviceContext> otherContext;
    if(!FC4BridgeArm()||FAILED(create(other,otherContext))||FC4BridgeStatus()!=FC4AttachFailed)return 19;
    if(!FC4BridgeStop()||FC4BridgeStatus()!=FC4Idle)return 20;
    // Verify the first owner still has working shader hooks, not just a flag.
    if(FAILED(d->CreatePixelShader(bytecode->GetBufferPointer(),bytecode->GetBufferSize(),nullptr,ps.GetAddressOf()))||FC4CreatedShaders()!=1)return 21;
    if(!FC4Stop())return 22;
    ps.Reset();otherContext.Reset();other.Reset();c.Reset();d.Reset();
    // Exercise the second forwarding entry with a real windowed WARP swap chain.
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 WARP",WS_OVERLAPPEDWINDOW,
        0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 10;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=64;desc.BufferDesc.Height=64;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;
    desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    if(!FC4BridgeArm())result=11;
    else {
        const auto hr=FC4BridgeCreateDeviceAndSwapChain(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&desc,chain.GetAddressOf(),d.GetAddressOf(),nullptr,c.GetAddressOf());
        if(FAILED(hr)||!chain||!d||!c||FC4BridgeStatus()!=FC4Attached)result=12;
        FC4SwapInfo info{};if(!FC4BridgeReadSwapChain(&info)||info.width!=64||info.height!=64)result=14;
        if(!FC4BridgeStop())result=13;
    }
    chain.Reset();c.Reset();d.Reset();DestroyWindow(window);return result;
}
