#include "hdr_api.hpp"
#include "hdr.hpp"
#include "native_hooks.hpp"
#include <dxgi1_2.h>
#include <wrl/client.h>
#include <thread>
#include <DirectXPackedVector.h>
#include <cmath>
using Microsoft::WRL::ComPtr;
using DirectX::PackedVector::XMConvertHalfToFloat;
void WINAPI sink(const FC4Observation*) noexcept {}
int run(ID3D11Device* d,ID3D11DeviceContext* c,FC4HdrHandle* pass){
    auto render=[&](ID3D11ShaderResourceView* a,ID3D11ShaderResourceView* b,ID3D11RenderTargetView* out,fc4::hdr::Settings s){
        return FC4HdrRenderGuarded(pass,a,b,out,s.peak,s.paperWhite,s.uiWhite,s.exposureEv,s.blackClipNits);
    };
    HRESULT wrong=S_OK;
    std::thread t([&]{wrong=FC4HdrDestroy(pass);});t.join();
    if(SUCCEEDED(wrong)||SUCCEEDED(FC4HdrConfigureOutput(pass,nullptr)))return 2;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=2;desc.Height=1;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    float scene[]{1,1,1,1,8,4,2,1},ui[]{0,0,0,0,1,1,1,0.5f};
    D3D11_SUBRESOURCE_DATA sa{scene,32,0},sb{ui,32,0};
    ComPtr<ID3D11Texture2D> a,b,out,read;
    ComPtr<ID3D11ShaderResourceView> av,bv;
    if(FAILED(d->CreateTexture2D(&desc,&sa,a.GetAddressOf()))||FAILED(d->CreateTexture2D(&desc,&sb,b.GetAddressOf())))return 3;
    if(FAILED(d->CreateShaderResourceView(a.Get(),nullptr,av.GetAddressOf()))||FAILED(d->CreateShaderResourceView(b.Get(),nullptr,bv.GetAddressOf())))return 4;
    desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11ShaderResourceView> outSrv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))||FAILED(d->CreateRenderTargetView(out.Get(),nullptr,rtv.GetAddressOf()))||FAILED(d->CreateShaderResourceView(out.Get(),nullptr,outSrv.GetAddressOf())))return 5;
    if(SUCCEEDED(render(outSrv.Get(),bv.Get(),rtv.Get(),{})))return 6;
    if(SUCCEEDED(render(av.Get(),bv.Get(),rtv.Get(),{0,203,180})))return 7;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    ID3D11ShaderResourceView* before=av.Get();c->PSSetShaderResources(7,1,&before);
    if(FAILED(render(av.Get(),bv.Get(),rtv.Get(),{})))return 8;
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    ComPtr<ID3D11ShaderResourceView> after;c->PSGetShaderResources(7,1,after.GetAddressOf());
    if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||after.Get()!=before)return 9;
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,read.GetAddressOf())))return 10;
    c->CopyResource(read.Get(),out.Get());
    D3D11_MAPPED_SUBRESOURCE map{};if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 11;
    const auto* p=static_cast<const unsigned short*>(map.pData);
    float values[8]{};for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    const auto first=fc4::hdr::sceneToScRgb({1,1,1},{});
    const auto second=fc4::hdr::compositeUi(fc4::hdr::sceneToScRgb({8,4,2},{}),{1,1,1},0.5f,{});
    const float expected[]{first.r,first.g,first.b,1,second.r,second.g,second.b,1};
    for(unsigned i=0;i<8;++i)if(!std::isfinite(values[i])||std::fabs(values[i]-expected[i])>0.012f)return 12;
    if(values[0]<=1||values[4]<=values[5])return 13;
    // Repeat to exercise reusable shaders, state and constants.
    if(FAILED(render(av.Get(),bv.Get(),rtv.Get(),{800,160,120})))return 14;
    // Calibrated scene exposure + near-black cutoff, then verify all pixels.
    // The fully opaque UI must be independent of scene exposure/black cutoff.
    const float newScene[]{0.001f,0.001f,0.001f,1,8,4,2,1};
    const float newUi[]{0,0,0,0,1,1,1,1};
    c->PSSetShaderResources(7,1,&before);
    c->UpdateSubresource(a.Get(),0,nullptr,newScene,32,0);
    c->UpdateSubresource(b.Get(),0,nullptr,newUi,32,0);
    const fc4::hdr::Settings calibrated{1000,200,160,1.f,0.5f};
    if(FAILED(FC4HdrRenderGuarded(pass,av.Get(),bv.Get(),rtv.Get(),calibrated.peak,calibrated.paperWhite,calibrated.uiWhite,calibrated.exposureEv,calibrated.blackClipNits)))return 21;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 22;
    p=static_cast<const unsigned short*>(map.pData);
    for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    for(unsigned i=0;i<8;++i){
        const float want=i<3?0.f:(i==3||i==7?1.f:2.f);
        if(!std::isfinite(values[i])||std::fabs(values[i]-want)>0.012f)return 23;
    }
    // Changing exposure affects bright scene data, not the opaque HUD.
    const float visibleScene[]{0.25f,0.125f,0.0625f,1,8,4,2,1};
    c->UpdateSubresource(a.Get(),0,nullptr,visibleScene,32,0);
    if(FAILED(FC4HdrRenderCalibrated(pass,av.Get(),bv.Get(),rtv.Get(),calibrated.peak,calibrated.paperWhite,calibrated.uiWhite,calibrated.exposureEv,calibrated.blackClipNits)))return 24;
    c->CopyResource(read.Get(),out.Get());
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&map)))return 25;
    p=static_cast<const unsigned short*>(map.pData);
    for(unsigned i=0;i<8;++i)values[i]=XMConvertHalfToFloat(p[i]);
    c->Unmap(read.Get(),0);
    const auto calibratedScene=fc4::hdr::sceneToScRgb({0.25f,0.125f,0.0625f},calibrated);
    const float expectedCalibrated[]{calibratedScene.r,calibratedScene.g,calibratedScene.b,1,2,2,2,1};
    for(unsigned i=0;i<8;++i)if(!std::isfinite(values[i])||std::fabs(values[i]-expectedCalibrated[i])>0.012f)return 26;
    if(SUCCEEDED(FC4HdrRenderGuarded(pass,av.Get(),bv.Get(),rtv.Get(),1000,200,160,5,0)))return 27;
    // A real active occlusion query blocks the private HDR draw; a completed
    // pair returns to a clear state and permits the next guarded pass.
    D3D11_QUERY_DESC queryDesc{D3D11_QUERY_OCCLUSION,0};
    ComPtr<ID3D11Query> activeQuery;
    if(FAILED(d->CreateQuery(&queryDesc,activeQuery.GetAddressOf())))return 28;
    c->Begin(activeQuery.Get());
    if(FC4HdrRenderGuarded(pass,av.Get(),bv.Get(),rtv.Get(),1000,200,160,0,0)!=DXGI_ERROR_INVALID_CALL)return 29;
    c->End(activeQuery.Get());
    if(FAILED(render(av.Get(),bv.Get(),rtv.Get(),{})))return 30;
    // Deferred playback has opaque query contents. The observer loses trust
    // before ExecuteCommandList and stays fail-closed until hook teardown.
    ComPtr<ID3D11DeviceContext> deferred;
    ComPtr<ID3D11CommandList> commands;
    if(FAILED(d->CreateDeferredContext(0,deferred.GetAddressOf())))return 31;
    deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if(FAILED(deferred->FinishCommandList(FALSE,commands.GetAddressOf())))return 32;
    c->ExecuteCommandList(commands.Get(),FALSE);
    if(render(av.Get(),bv.Get(),rtv.Get(),{})!=DXGI_ERROR_INVALID_CALL)return 33;
    c->ClearState();return 0;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_HDR_QUERY_GUARD",L"1"))return 21;
    if(!FC4Start(d.Get(),c.Get(),sink))return 22;
    FC4HdrHandle* pass=nullptr;
    if(FAILED(FC4HdrCreate(c.Get(),&pass))||!pass){FC4Stop();return 15;}
    int result=run(d.Get(),c.Get(),pass);
    if(!result){
        ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory2> factory;
        if(FAILED(d.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf()))||FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))result=16;
        else {
            HWND window=CreateWindowExW(0,L"STATIC",L"FC4 HDR output test",WS_OVERLAPPEDWINDOW,0,0,128,128,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!window)result=17;
            else {
                DXGI_SWAP_CHAIN_DESC1 desc{};desc.Width=128;desc.Height=72;desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
                desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=2;
                desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;desc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
                ComPtr<IDXGISwapChain1> chain;
                if(FAILED(factory->CreateSwapChainForHwnd(d.Get(),window,&desc,nullptr,nullptr,chain.GetAddressOf())))result=18;
                else if(FC4HdrConfigureOutput(pass,chain.Get())!=DXGI_ERROR_UNSUPPORTED)result=19;
                chain.Reset();DestroyWindow(window);
            }
        }
    }
    c->ClearState();
    if(FAILED(FC4HdrDestroy(pass)))return 20;
    if(!FC4Stop())return 23;
    SetEnvironmentVariableW(L"FC4_ENHANCED_HDR_QUERY_GUARD",nullptr);
    return result;
}
