#include "fps_overlay.hpp"
#include <cstring>
using Microsoft::WRL::ComPtr;
int run(ID3D11Device* d,ID3D11DeviceContext* c,HWND window){
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> a;ComPtr<IDXGIFactory> factory;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||FAILED(dx->GetAdapter(a.GetAddressOf()))||
       FAILED(a->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))))return 2;
    DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=320;desc.BufferDesc.Height=180;desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count=1;desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.BufferCount=1;desc.OutputWindow=window;desc.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;if(FAILED(factory->CreateSwapChain(d,&desc,chain.GetAddressOf())))return 3;
    fc4native::FpsOverlay overlay;
    {
        ComPtr<ID3D11Texture2D> back,read;ComPtr<ID3D11RenderTargetView> target;
        if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||
           FAILED(d->CreateRenderTargetView(back.Get(),nullptr,target.GetAddressOf())))return 4;
        const float red[]{1,0,0,1};c->ClearRenderTargetView(target.Get(),red);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
        auto* rt=target.Get();c->OMSetRenderTargets(1,&rt,nullptr);
        if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=1)return 5;
        if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=1)return 13;
        overlay.resetTiming(); // same displayed text, no redundant upload
        if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=1)return 14;
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        ComPtr<ID3D11RenderTargetView> restored;c->OMGetRenderTargets(1,restored.GetAddressOf(),nullptr);
        if(topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||restored.Get()!=target.Get())return 6;
        c->ClearState();D3D11_TEXTURE2D_DESC td{};back->GetDesc(&td);td.BindFlags=0;td.MiscFlags=0;
        td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())))return 7;
        c->CopyResource(read.Get(),back.Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)))return 8;
        auto* bytes=static_cast<unsigned char*>(m.pData);
        bool intact=true,white=false,dark=false;
        for(UINT y=0;y<180;++y)for(UINT x=0;x<320;++x){
            auto* pixel=bytes+y*m.RowPitch+x*4;
            if(x<8||x>=136||y<8||y>=19){
                intact=intact&&pixel[0]==255&&pixel[1]==0&&pixel[2]==0;
                continue;
            }
            white=white||(pixel[0]>220&&pixel[1]>220&&pixel[2]>220);
            dark=dark||(pixel[0]<32&&pixel[1]<32&&pixel[2]<32);
        }
        c->Unmap(read.Get(),0);if(!intact||!white||!dark)return 9;
    }
    if(FAILED(chain->ResizeBuffers(1,640,360,DXGI_FORMAT_UNKNOWN,0)))return 10;
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=1)return 11;
    overlay.showFrameTime(false);
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=2)return 15;
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=2)return 16;
    overlay.showFrameTime(true);
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=3)return 17;
    // Pass 297: frame generation (shown images per real frame) changes the
    // label once; the same tenths upload nothing; back to 1 restores it.
    for(int i=0;i<40;++i){overlay.presented();Sleep(20);}
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=4)return 24;
    overlay.setShownPerReal(2.0);
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=5)return 25;
    overlay.setShownPerReal(2.01);
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=5)return 26;
    overlay.setShownPerReal(1.0);
    if(overlay.draw(d,c,chain.Get())!=S_OK||overlay.maskUploads()!=6)return 27;
    c->ClearState();
    // A new device can have a valid chain and context, but must never reuse
    // the first device's scratch state or cached shader/mask resources.
    ComPtr<ID3D11Device> second;ComPtr<ID3D11DeviceContext> secondContext;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        second.GetAddressOf(),nullptr,secondContext.GetAddressOf())))return 18;
    ComPtr<IDXGIDevice> secondDx;ComPtr<IDXGIAdapter> secondAdapter;ComPtr<IDXGIFactory> secondFactory;
    if(FAILED(second.As(&secondDx))||FAILED(secondDx->GetAdapter(secondAdapter.GetAddressOf()))||
       FAILED(secondAdapter->GetParent(IID_PPV_ARGS(secondFactory.GetAddressOf()))))return 19;
    chain.Reset();
    ComPtr<IDXGISwapChain> secondChain;
    if(FAILED(secondFactory->CreateSwapChain(second.Get(),&desc,secondChain.GetAddressOf())))return 20;
    secondContext->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    if(overlay.draw(second.Get(),secondContext.Get(),secondChain.Get())!=E_INVALIDARG||overlay.maskUploads()!=6)return 21;
    D3D11_PRIMITIVE_TOPOLOGY after{};secondContext->IAGetPrimitiveTopology(&after);
    if(after!=D3D11_PRIMITIVE_TOPOLOGY_LINELIST)return 22;
    secondContext->ClearState();
    fc4native::FpsOverlay fresh;
    return fresh.draw(second.Get(),secondContext.Get(),secondChain.Get())==S_OK?0:23;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    HWND window=CreateWindowExW(0,L"STATIC",L"FPS overlay test",WS_OVERLAPPEDWINDOW,0,0,640,360,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!window)return 12;
    int rc=run(d.Get(),c.Get(),window);DestroyWindow(window);return rc;
}
