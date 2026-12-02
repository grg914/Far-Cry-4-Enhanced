#include "bootstrap.hpp"
#include "temporal_geometry.hpp"
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
using Microsoft::WRL::ComPtr;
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

int run(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain){
    FC4SwapInfo info{};
    if(!FC4BridgeReadSwapChain(&info)||info.width!=192||info.height!=108)return 2;
    ComPtr<ID3DBlob> code;ComPtr<ID3D11PixelShader> ps;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr)))return 3;
    if(FAILED(d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf())))return 4;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=128;desc.Height=72;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::array<ComPtr<ID3D11Texture2D>,5> tex;std::array<ComPtr<ID3D11ShaderResourceView>,5> srv;ID3D11ShaderResourceView* raw[5]{};
    for(unsigned i=0;i<5;++i){if(FAILED(d->CreateTexture2D(&desc,nullptr,tex[i].GetAddressOf()))||FAILED(d->CreateShaderResourceView(tex[i].Get(),nullptr,srv[i].GetAddressOf())))return 5;raw[i]=srv[i].Get();}
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=112;bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf())))return 6;
    c->PSSetShaderResources(0,5,raw);auto b=cb.Get();c->PSSetConstantBuffers(0,1,&b);
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(0,0);
    FC4FrameEvidence e{};
    if(!FC4BridgeReadFrameEvidence(0,&e)||e.backBuffer.width!=192||e.backBuffer.height!=108)return 7;
    using namespace fc4native;
    auto image=[&](unsigned i){return Image{{e.temporal.width[i],e.temporal.height[i]},e.temporal.samples[i]};};
    if(temporalGeometry(image(0),image(1),image(2),image(3),{{e.backBuffer.width,e.backBuffer.height},e.backBuffer.samples})!=Geometry::smallerCandidate)return 8;
    if(FAILED(chain->ResizeBuffers(1,256,144,DXGI_FORMAT_UNKNOWN,0)))return 9;
    c->PSSetShader(ps.Get(),nullptr,0);c->Draw(0,0);
    if(!FC4BridgeReadFrameEvidence(1,&e)||e.backBuffer.width!=256||e.backBuffer.height!=144)return 10;
    if(!FC4BridgeReadFrameEvidence(0,&e)||e.backBuffer.width!=192)return 11;
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{};
    if(!GetTempPathW(MAX_PATH,folder)||!GetTempFileNameW(folder,L"fc4",0,path))return 17;
    DeleteFileW(path);
    if(FAILED(FC4BridgeWriteReport(path)))return 18;
    HANDLE report=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(report==INVALID_HANDLE_VALUE)return 19;
    LARGE_INTEGER size{};BOOL ok=GetFileSizeEx(report,&size);CloseHandle(report);DeleteFileW(path);
    if(!ok||size.QuadPart<=0)return 20;
    return 0;
}
int main(){
    if(!FC4BridgeArm())return 1;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(FC4BridgeCreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf()))||FC4BridgeStatus()!=FC4Attached||!FC4BridgeFactoryWatching()){FC4BridgeStop();return 12;}
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))){FC4BridgeStop();return 13;}
    HWND window=CreateWindowExW(0,L"STATIC",L"FC4 frame evidence",WS_OVERLAPPEDWINDOW,0,0,300,200,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window){FC4BridgeStop();return 14;}
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=192;desc.BufferDesc.Height=108;desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;
    int result=FAILED(factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf()))?15:run(d.Get(),c.Get(),chain.Get());
    c->ClearState();if(!FC4BridgeStop())return 16;chain.Reset();DestroyWindow(window);return result;
}
