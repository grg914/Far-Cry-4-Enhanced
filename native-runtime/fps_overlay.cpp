#include "fps_overlay.hpp"
#include <d3dcompiler.h>
#include <cstdio>
#include <algorithm>
#include <cstring>
using Microsoft::WRL::ComPtr;
namespace fc4native {
namespace {
constexpr UINT W=128,H=11;
constexpr char vertex[]=R"(
struct O {float4 p:SV_Position;float2 uv:TEXCOORD0;};
O main(uint i:SV_VertexID){O o;o.uv=float2((i<<1)&2,i&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}
)";
constexpr char pixel[]=R"(
Texture2D<float> Mask:register(t0);
float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target{
    float a=Mask.Load(int3(clamp(int2(uv*float2(128,11)),int2(0,0),int2(127,10)),0));
    return float4(lerp(float3(.035,.045,.055),float3(.95,.95,.95),a),1);
}
)";
const unsigned char* glyph(char c) noexcept {
    static constexpr unsigned char rows[][7]={
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
        {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
        {14,17,17,15,1,1,14},{31,16,16,30,16,16,16},{30,17,17,30,16,16,16},
        {15,16,16,14,1,1,30},{17,27,21,21,17,17,17},{0,0,0,0,0,12,12},
        {0,0,0,31,0,0,0},{0,0,0,0,0,0,0},{16,16,16,16,16,16,31},{17,17,10,4,10,17,17}};
    if(c>='0'&&c<='9')return rows[c-'0'];
    switch(c){case 'F':return rows[10];case 'P':return rows[11];case 'S':return rows[12];
        case 'M':return rows[13];case '.':return rows[14];case '-':return rows[15];case 'L':return rows[17];case 'X':return rows[18];default:return rows[16];}
}
struct Restore {
    ID3D11DeviceContext1* ctx;ComPtr<ID3DDeviceContextState> old;
    Restore(ID3D11DeviceContext1* c,ID3DDeviceContextState* s):ctx(c){ctx->SwapDeviceContextState(s,old.GetAddressOf());}
    ~Restore(){ctx->ClearState();ctx->SwapDeviceContextState(old.Get(),nullptr);}
};
}
void FpsOverlay::presented() noexcept {
    // QPC frequency is fixed for the system boot. Only the measured value
    // changing can make the overlay label dirty (including timer reset).
    static const LONGLONG frequency=[]() noexcept {LARGE_INTEGER f{};return QueryPerformanceFrequency(&f)?f.QuadPart:0ll;}();
    LARGE_INTEGER t{};
    if(frequency>0&&QueryPerformanceCounter(&t)){
        const auto previous=meter_.fps();
        meter_.tick(t.QuadPart,frequency);
        if(meter_.fps()!=previous)labelDirty_=true;
    }else resetTiming(); // no stale measurement after a failed clock query
}
HRESULT FpsOverlay::initialize(ID3D11Device* d) noexcept {
    if(device_&&device_.Get()!=d)return E_INVALIDARG;
    if(attempted_)return failed_?E_FAIL:S_OK;
    attempted_=failed_=true;
    ComPtr<ID3D11Device1> d1;if(FAILED(d->QueryInterface(IID_PPV_ARGS(d1.GetAddressOf()))))return E_NOINTERFACE;
    auto level=d->GetFeatureLevel();if(level<D3D_FEATURE_LEVEL_11_0)return E_NOTIMPL;
    auto hr=d1->CreateDeviceContextState(0,&level,1,D3D11_SDK_VERSION,__uuidof(ID3D11Device),nullptr,scratch_.GetAddressOf());
    if(FAILED(hr))return hr;
    ComPtr<ID3DBlob> v,p;
    if(FAILED(hr=D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,v.GetAddressOf(),nullptr))||
       FAILED(hr=D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,p.GetAddressOf(),nullptr))||
       FAILED(hr=d->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs_.GetAddressOf()))||
       FAILED(hr=d->CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,ps_.GetAddressOf())))return hr;
    D3D11_TEXTURE2D_DESC td{};td.Width=W;td.Height=H;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R8_UNORM;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    if(FAILED(hr=d->CreateTexture2D(&td,nullptr,mask_.GetAddressOf()))||
       FAILED(hr=d->CreateShaderResourceView(mask_.Get(),nullptr,srv_.GetAddressOf())))return hr;
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;rd.ScissorEnable=TRUE;
    if(FAILED(hr=d->CreateRasterizerState(&rd,raster_.GetAddressOf())))return hr;
    device_=d;failed_=false;return S_OK;
}
HRESULT FpsOverlay::draw(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain) noexcept {
    if(!d||!c||!chain||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    if(device_&&device_.Get()!=d)return E_INVALIDARG;
    if(failed_)return S_FALSE;
    ComPtr<ID3D11DeviceContext1> ctx;if(FAILED(c->QueryInterface(IID_PPV_ARGS(ctx.GetAddressOf()))))return E_NOINTERFACE;
    ComPtr<ID3D11Device> owner;c->GetDevice(owner.GetAddressOf());if(owner.Get()!=d)return E_INVALIDARG;
    ComPtr<ID3D11Texture2D> back;if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()))))return S_FALSE;
    back->GetDevice(owner.ReleaseAndGetAddressOf());if(owner.Get()!=d)return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC td{};back->GetDesc(&td);
    if(td.ArraySize!=1||td.MipLevels!=1||td.SampleDesc.Count!=1||td.SampleDesc.Quality||
       (td.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&td.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&
        td.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB&&td.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB&&
        td.Format!=DXGI_FORMAT_R10G10B10A2_UNORM))return S_FALSE; // Pass 282: any 8/10-bit display format
    const UINT scale=td.Height>=1440?3:td.Height>=720?2:1;
    const UINT w=W*scale,h=H*scale,margin=8*scale;
    if(td.Width<w+2*margin||td.Height<h+2*margin)return S_FALSE;
    auto hr=initialize(d);if(FAILED(hr))return hr;
    ComPtr<ID3D11RenderTargetView> target;
    if(FAILED(hr=d->CreateRenderTargetView(back.Get(),nullptr,target.GetAddressOf())))return hr;
    Restore restore(ctx.Get(),scratch_.Get());ctx->ClearState();
    if(labelDirty_){
        char label[32]{};
        // Pass 297: with frame generation, shown images (real x ratio), then X<n>.
        const double ratio=shownTenths_/10.,fps=meter_.fps()*ratio,ms=meter_.ms()/ratio;
        char gen[8]{};if(shownTenths_>10)std::snprintf(gen,sizeof(gen)," X%d",(shownTenths_+5)/10);
        if(latencyOnly_){
            if(latencyTenths_>0)std::snprintf(label,sizeof(label),"L%4.1f MS",(std::min)(latencyTenths_/10.,99.9));
            else std::snprintf(label,sizeof(label),"L---- MS");
        }else if(!frameTime_){
            if(meter_.fps()>0)std::snprintf(label,sizeof(label),"%4.0f FPS%s",(std::min)(fps,9999.),gen);
            else std::snprintf(label,sizeof(label),"---- FPS");
        }else if(meter_.fps()>0&&latencyTenths_>0)std::snprintf(label,sizeof(label),"%4.0f FPS%s L%4.1f MS",
            (std::min)(fps,9999.),gen,(std::min)(latencyTenths_/10.,99.9));
        else if(meter_.fps()>0)std::snprintf(label,sizeof(label),"%4.0f FPS%s %5.1f MS",
            (std::min)(fps,9999.),gen,(std::min)(ms,999.9));
        else std::snprintf(label,sizeof(label),"---- FPS  ---- MS");
        if(tag_>=0&&tag_<=9){const size_t n=std::strlen(label);if(n+2<sizeof(label)){label[n]=' ';label[n+1]=char('0'+tag_);label[n+2]=0;}}
        // The device-owned mask does not depend on the swapchain extent.
        // Update it only when the rounded visible text actually changes.
        if(std::strcmp(label,uploadedLabel_)!=0){
            unsigned char bitmap[W*H]{};
            for(unsigned i=0;i<20&&label[i];++i){
                const auto* g=glyph(label[i]);
                for(unsigned y=0;y<7;++y)for(unsigned x=0;x<5;++x)
                    if(g[y]&(1u<<(4-x)))bitmap[(y+2)*W+4+i*6+x]=255;
            }
            ctx->UpdateSubresource(mask_.Get(),0,nullptr,bitmap,W,0);
            std::memcpy(uploadedLabel_,label,sizeof(label));++maskUploads_;
        }
        labelDirty_=false;
    }
    D3D11_VIEWPORT vp{float(margin),float(margin),float(w),float(h),0,1};
    // The dark box ends 4 texels after the label's last glyph (shorter labels:
    // "FPS" or latency only), instead of always spanning the mask's 128 texels.
    const UINT chars=UINT(std::strlen(uploadedLabel_)),texels=(std::min)(W,chars?6*chars+7:W);
    const D3D11_RECT box{LONG(margin),LONG(margin),LONG(margin+texels*scale),LONG(margin+h)};
    ctx->RSSetViewports(1,&vp);ctx->RSSetScissorRects(1,&box);ctx->RSSetState(raster_.Get());
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ctx->VSSetShader(vs_.Get(),nullptr,0);ctx->PSSetShader(ps_.Get(),nullptr,0);
    auto* source=srv_.Get();ctx->PSSetShaderResources(0,1,&source);
    auto* dest=target.Get();ctx->OMSetRenderTargets(1,&dest,nullptr);
    ctx->Draw(3,0);return d->GetDeviceRemovedReason();
}
}
