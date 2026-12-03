#include "spatial_preview.hpp"
#include <vector>
using Microsoft::WRL::ComPtr;
int run(ID3D11Device* d,ID3D11DeviceContext* c,HWND window){
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> a;ComPtr<IDXGIFactory> f;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||FAILED(dx->GetAdapter(a.GetAddressOf()))||FAILED(a->GetParent(IID_PPV_ARGS(f.GetAddressOf()))))return 2;
    DXGI_SWAP_CHAIN_DESC sd{};sd.BufferDesc.Width=192;sd.BufferDesc.Height=108;sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sd.SampleDesc.Count=1;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;sd.OutputWindow=window;sd.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;if(FAILED(f->CreateSwapChain(d,&sd,chain.GetAddressOf())))return 3;
    ComPtr<ID3D11Texture2D> back,scene,other,read;ComPtr<ID3D11RenderTargetView> output,source;
    ComPtr<ID3D11ShaderResourceView> srv,wrong;
    D3D11_TEXTURE2D_DESC td{};td.Width=128;td.Height=72;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Format=DXGI_FORMAT_B8G8R8A8_TYPELESS;td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    std::vector<UINT> pixels(128*72);for(UINT y=0;y<72;++y)for(UINT x=0;x<128;++x)pixels[y*128+x]=x<64?0xffff0000u:0xff00ff00u;
    D3D11_SUBRESOURCE_DATA data{pixels.data(),128*4,0};
    D3D11_RENDER_TARGET_VIEW_DESC rv{};rv.Format=sd.BufferDesc.Format;rv.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=sd.BufferDesc.Format;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sv.Texture2D.MipLevels=1;
    if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||FAILED(d->CreateRenderTargetView(back.Get(),nullptr,output.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&td,&data,scene.GetAddressOf()))||FAILED(d->CreateRenderTargetView(scene.Get(),&rv,source.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(scene.Get(),&sv,srv.GetAddressOf()))||FAILED(d->CreateTexture2D(&td,nullptr,other.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(other.Get(),&sv,wrong.GetAddressOf())))return 4;
    fc4native::SpatialPreview pass;auto* rt=output.Get();c->OMSetRenderTargets(1,&rt,nullptr);
    auto* in=srv.Get();c->PSSetShaderResources(0,1,&in);
    if(pass.replace(d,c,chain.Get(),11)!=S_FALSE)return 5;
    auto bindProducer=[&](UINT64 ordinal){auto* s=source.Get();c->PSSetShaderResources(0,0,nullptr);c->OMSetRenderTargets(1,&s,nullptr);return pass.observeProducer(c,chain.Get(),ordinal);};
    if(!bindProducer(10))return 6;c->OMSetRenderTargets(1,&rt,nullptr);auto* w=wrong.Get();c->PSSetShaderResources(0,1,&w);
    if(pass.replace(d,c,chain.Get(),11)!=S_FALSE)return 7;
    if(!bindProducer(20))return 8;c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
    if(pass.replace(d,c,chain.Get(),22)!=S_FALSE)return 9;
    if(!bindProducer(30))return 10;c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
    D3D11_VIEWPORT vp{7,5,32,24,0,1};c->RSSetViewports(1,&vp);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    D3D11_TEXTURE2D_DESC dd=td;dd.Width=192;dd.Height=108;dd.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;dd.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> ds;ComPtr<ID3D11DepthStencilView> dsv;ComPtr<ID3D11DepthStencilState> disabled;
    D3D11_DEPTH_STENCIL_DESC state{};state.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;state.DepthFunc=D3D11_COMPARISON_ALWAYS;
    if(FAILED(d->CreateTexture2D(&dd,nullptr,ds.GetAddressOf()))||FAILED(d->CreateDepthStencilView(ds.Get(),nullptr,dsv.GetAddressOf()))||FAILED(d->CreateDepthStencilState(&state,disabled.GetAddressOf())))return 18;
    c->OMSetRenderTargets(1,&rt,dsv.Get());c->OMSetDepthStencilState(disabled.Get(),0);
    const float black[]{0,0,0,1};c->ClearRenderTargetView(output.Get(),black);
    if(pass.replace(d,c,chain.Get(),31)!=S_OK)return 11;
    D3D11_PRIMITIVE_TOPOLOGY top{};c->IAGetPrimitiveTopology(&top);
    D3D11_VIEWPORT actual{};UINT count=1;c->RSGetViewports(&count,&actual);
    ComPtr<ID3D11RenderTargetView> restored;c->OMGetRenderTargets(1,restored.GetAddressOf(),nullptr);
    ComPtr<ID3D11ShaderResourceView> restoredSrv;c->PSGetShaderResources(0,1,restoredSrv.GetAddressOf());
    if(top!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||count!=1||actual.TopLeftX!=7||restored.Get()!=rt||restoredSrv.Get()!=in)return 12;
    if(pass.replace(d,c,chain.Get(),32)!=S_FALSE)return 13;
    c->ClearState();back->GetDesc(&td);td.BindFlags=td.MiscFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())))return 14;
    c->CopyResource(read.Get(),back.Get());D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)))return 15;
    bool ok=true;
    for(UINT y=0;y<108;++y)for(UINT x=0;x<192;++x){
        const auto* p=static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4;
        if(x<90)ok=ok&&p[0]==0&&p[1]==0&&p[2]==255;
        if(x>102)ok=ok&&p[0]==0&&p[1]==255&&p[2]==0;
    }
    c->Unmap(read.Get(),0);return ok?0:16;
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    HWND w=CreateWindowExW(0,L"STATIC",L"Spatial preview",WS_OVERLAPPEDWINDOW,0,0,320,180,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w)return 17;int rc=run(d.Get(),c.Get(),w);DestroyWindow(w);return rc;
}
