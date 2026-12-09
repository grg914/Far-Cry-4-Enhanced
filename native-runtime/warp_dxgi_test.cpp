#include "native_hooks.hpp"
#include "resolution.hpp"
#include "startup_identity.hpp"
#include "native_publication_gate.hpp"
#include <dxgi1_4.h>
#include <intrin.h>
#include <cstring>
#include <d3dcompiler.h>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
UINT observations=0;
void WINAPI discard(const FC4Observation*) noexcept {++observations;}
int run(ID3D11Device* dev,ID3D11DeviceContext* ctx,IDXGIFactory* factory,HWND window){
    FC4SwapInfo info{};
    if(FC4ReadSwapChain(&info)||!FC4WatchFactory(factory)||FC4WatchFactory(factory))return 2;
    DXGI_SWAP_CHAIN_DESC d{};
    d.BufferDesc.Width=128;d.BufferDesc.Height=72;d.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    d.SampleDesc.Count=1;d.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;d.BufferCount=1;
    d.OutputWindow=window;d.Windowed=TRUE;d.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    if(FAILED(factory->CreateSwapChain(dev,&d,chain.GetAddressOf()))||!chain)return 3;
    if(!FC4ReadSwapChain(&info)||info.width!=128||info.height!=72||info.samples!=1||info.format!=DXGI_FORMAT_R8G8B8A8_UNORM)return 4;
    using namespace fc4native;
    if(compare({64,36},{info.width,info.height})!=ResolutionEvidence::smallerSameAspect)return 5;
    // Exercise a real accepted temporal draw into the swapchain buffer,
    // then resize BEFORE Present or observer pause. No retained identity
    // may prevent DXGI from releasing the original buffer.
    {
        const char vertex[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(i==2?3:-1,i==1?-3:1,0,1);}";
        const char pixel[]="Texture2D<float2> MotionVectorsTexture:register(t0);Texture2D<float4> SceneColorTexture:register(t1);float4 main(float4 p:SV_Position):SV_Target{return SceneColorTexture.Load(int3(0,0,0))+float4(MotionVectorsTexture.Load(int3(0,0,0)),0,0);}";
        ComPtr<ID3DBlob> vb,pb;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
        if(FAILED(D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vb.GetAddressOf(),nullptr))||
           FAILED(dev->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||
           FAILED(D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,pb.GetAddressOf(),nullptr))||
           FAILED(dev->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return 13;
        ComPtr<ID3D11Texture2D> back;ComPtr<ID3D11RenderTargetView> rtv;
        if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||
           FAILED(dev->CreateRenderTargetView(back.Get(),nullptr,rtv.GetAddressOf())))return 14;
        ComPtr<IDXGIResource> dx;DXGI_USAGE usage=0;
        if(FAILED(back.As(&dx))||FAILED(dx->GetUsage(&usage))||!(usage&DXGI_USAGE_BACK_BUFFER))return 15;
        auto* target=rtv.Get();ctx->OMSetRenderTargets(1,&target,nullptr);
        D3D11_VIEWPORT vp{0,0,128,72,0,1};ctx->RSSetViewports(1,&vp);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);ctx->Draw(3,0);
        if(observations!=1)return 16;
        ctx->ClearState();
    }
    if(FAILED(chain->ResizeBuffers(1,192,108,DXGI_FORMAT_UNKNOWN,0)))return 6;
    if(!FC4ReadSwapChain(&info)||info.width!=192||info.height!=108)return 7;
    // Exercise canonical identity across the available DXGI interfaces;
    // this tests the guard policy, not a private SDK activation.
    NativePublicationResizeGuard guard;
    if(guard.arm(nullptr)||guard.suspend(chain.Get())||!guard.arm(chain.Get())||
       guard.arm(chain.Get())||guard.suspended())return 18;
    ComPtr<IDXGISwapChain3> chain3;
    const auto query=chain.As(&chain3);
    if(query==S_OK){
        if(!chain3||!guard.suspend(chain3.Get()))return 19;
    }else if(query!=E_NOINTERFACE||!guard.suspend(chain.Get()))return 20;
    if(!guard.suspended()||guard.suspend(chain.Get()))return 21;
    guard.reset();
    if(guard.suspended()||guard.suspend(chain.Get())||!guard.arm(chain.Get())||
       !guard.suspend(chain.Get()))return 22;
    guard.reset();
    // Optional HDR query can be unsupported on WARP/headless CI, never blocks descriptor retrieval.
    return 0;
}
__declspec(noinline) static fc4native::StartupCaller captureCaller(){
    return fc4native::startupCaller(_ReturnAddress());
}
int main(){
    const auto caller=captureCaller();
    if(std::strcmp(caller.module,"process_exe")!=0||!caller.rva||
       !caller.beginRva||caller.beginRva>=caller.rva||caller.rva>caller.endRva||
       fc4native::startupCaller(nullptr).rva)return 17;
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,dev.GetAddressOf(),nullptr,ctx.GetAddressOf())))return 1;
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(dev.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 8;
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 DXGI test",WS_OVERLAPPEDWINDOW,0,0,200,160,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 9;
    if(!FC4Start(dev.Get(),ctx.Get(),discard)){DestroyWindow(window);return 10;}
    const int result=run(dev.Get(),ctx.Get(),factory.Get(),window);
    ctx->ClearState();if(!FC4Stop())return 11;
    FC4SwapInfo info{};if(FC4ReadSwapChain(&info))return 12;
    DestroyWindow(window);return result;
}
