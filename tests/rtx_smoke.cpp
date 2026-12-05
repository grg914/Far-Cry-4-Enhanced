// Explicit hardware-only test. No game files, injection or embedded app ID.
#include "streamline_runtime_api.hpp"
#include "temporal.hpp"
#include <wrl/client.h>
#include <d3dcompiler.h>
#include <cstdio>
#include <cwchar>
#include <cmath>
#include <cstdint>
#include <vector>
#include <cstring>
#include <string>
#include <algorithm>
using Microsoft::WRL::ComPtr;
namespace {
constexpr UINT width=1920,height=1080;
constexpr UINT16 sentinel=0x7e00;
bool parse(const wchar_t* text,UINT& value) noexcept {
    if(!text||!*text)return false;
    uint64_t v=0;
    for(auto p=text;*p;++p){if(*p<L'0'||*p>L'9')return false;
        v=v*10+(*p-L'0');if(v>0xffffffffull)return false;}
    value=static_cast<UINT>(v);return true;
}
void usage(){
    std::puts("fc4_rtx_smoke.exe <absolute trusted runtime folder> <project | authorized NVIDIA app ID> <mode 0/1/2/3>");
    std::puts("Standalone Windows D3D11 hardware test; requires RTX driver and the four pinned NVIDIA DLLs.");
    std::puts("Mode 0 Quality K, 1 Balanced K, 2 Performance M, 3 DLAA K. No game installation.");
    std::puts("project selects the standalone test's own GUID and custom engine version.");
}
bool step(const char* name,HRESULT hr,FC4SlHandle* h=nullptr){
    int32_t slResult=0;if(h)FC4SlLastResult(h,&slResult);
    std::printf("%s: HRESULT=0x%08lx sl.Result=%d\n",name,static_cast<unsigned long>(hr),slResult);
    std::fflush(stdout);return hr==S_OK;
}
bool waitGpu(ID3D11Device* d,ID3D11DeviceContext* c){
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> q;
    if(FAILED(d->CreateQuery(&qd,q.GetAddressOf())))return false;
    c->End(q.Get());c->Flush();
    const auto start=GetTickCount64();
    for(;;){auto hr=c->GetData(q.Get(),nullptr,0,D3D11_ASYNC_GETDATA_DONOTFLUSH);
        if(hr==S_OK)return true;
        if(hr!=S_FALSE||GetTickCount64()-start>=15000)return false;
        Sleep(1);}
}
struct Targets {
    FC4SlRenderTargets t{};
    ~Targets(){
        IUnknown* refs[]{t.colorRtv,t.motionRtv,t.depthDsv,t.colorSrv,t.depthSrv,t.motionSrv,t.outputSrv,t.color,t.depth,t.motion,t.output};
        for(auto* p:refs)if(p)p->Release();
    }
};
float half(UINT16 h) noexcept {
    const unsigned exponent=(h>>10)&31,mantissa=h&1023;
    if(exponent==31)return NAN;
    const float v=exponent?std::ldexp(1.f+float(mantissa)/1024.f,int(exponent)-15):std::ldexp(float(mantissa),-24);
    return h&0x8000?-v:v;
}
bool inspect(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* src,ID3D11Texture2D* staging,UINT index,UINT w,UINT h,float expectedEdge){
    c->CopyResource(staging,src);
    if(!waitGpu(d,c))return false;
    // Allocate before mapping, so allocation failure cannot leave a mapped resource.
    std::vector<double> profile(w,0.);
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(staging,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return false;
    bool finite=true;double left=0,right=0;UINT nl=0,nr=0;
    for(UINT y=0;y<h;++y){
        auto* row=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
        for(UINT x=0;x<w;++x){
            UINT16 px[4];std::memcpy(px,row+x*8,8);
            for(unsigned k=0;k<3;++k)finite=finite&&std::isfinite(half(px[k]));
            if(y>=h/4&&y<3*h/4){
                const auto red=half(px[0]);profile[x]+=red;
                if(x>=w/8&&x<w/4){left+=red;++nl;}
                if(x>=3*w/4&&x<7*w/8){right+=red;++nr;}
            }
        }
    }
    c->Unmap(staging,0);
    left/=nl;right/=nr;
    if(!finite||!std::isfinite(left)||!std::isfinite(right)||right-left<=0.05)return false;
    const double mid=(left+right)*.5;
    const UINT rows=3*h/4-h/4;
    // Locate the moving edge by the first midpoint crossing in the central
    // half of the output, not a claimed pixel-perfect quality comparison.
    UINT crossing=w;
    for(UINT x=w/4;x<3*w/4;++x)if(profile[x]/rows>=mid){crossing=x;break;}
    const double measured=double(crossing)/w;
    std::printf("frame=%u output=%ux%u finite_rgb=yes left_R=%.6f right_R=%.6f edge=%.5f expected=%.5f\n",index,w,h,left,right,measured,expectedEdge);
    return crossing!=w&&std::abs(measured-expectedEdge)<=0.08;
}
bool untouched(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* src,ID3D11Texture2D* staging,UINT w,UINT h){
    c->CopyResource(staging,src);if(!waitGpu(d,c))return false;
    D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(staging,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m)))return false;
    bool same=true;
    for(UINT y=0;y<h&&same;++y){
        auto* row=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
        for(UINT x=0;x<w*4;++x){UINT16 v;std::memcpy(&v,row+2*x,2);if(v!=sentinel){same=false;break;}}
    }
    c->Unmap(staging,0);return same;
}
// Native stand-in: an actual full-screen copy/point-upscale draw. It is NOT
// Dunia's TAA and does not claim to reproduce its history or sharpening.
struct NativeRoute {
    ComPtr<ID3D11Texture2D> native;
    ComPtr<ID3D11RenderTargetView> nativeRtv,finalRtv;
    ComPtr<ID3D11ShaderResourceView> nativeSrv;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11RasterizerState> raster;
    bool initialize(ID3D11Device* d,ID3D11Texture2D* destination,UINT rw,UINT rh){
        D3D11_TEXTURE2D_DESC desc{};desc.Width=rw;desc.Height=rh;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        if(FAILED(d->CreateTexture2D(&desc,nullptr,native.GetAddressOf()))||
           FAILED(d->CreateRenderTargetView(native.Get(),nullptr,nativeRtv.GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(native.Get(),nullptr,nativeSrv.GetAddressOf()))||
           FAILED(d->CreateRenderTargetView(destination,nullptr,finalRtv.GetAddressOf())))return false;
        constexpr char vertex[]="struct V{float4 p:SV_Position;float2 uv:TEXCOORD0;}; V main(uint i:SV_VertexID){V o;o.uv=float2((i<<1)&2,i&2);o.p=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;}";
        constexpr char pixel[]="Texture2D<float4> Input:register(t3);SamplerState Point:register(s0);float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target{return Input.SampleLevel(Point,uv,0);}";
        ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,code.GetAddressOf(),nullptr))||
           FAILED(d->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,vs.GetAddressOf())))return false;
        code.Reset();
        if(FAILED(D3DCompile(pixel,sizeof(pixel)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr))||
           FAILED(d->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf())))return false;
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sd.MaxAnisotropy=1;sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxLOD=D3D11_FLOAT32_MAX;
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
        return SUCCEEDED(d->CreateSamplerState(&sd,sampler.GetAddressOf()))&&SUCCEEDED(d->CreateRasterizerState(&rd,raster.GetAddressOf()));
    }
    void bind(ID3D11DeviceContext* c,ID3D11ShaderResourceView* input,ID3D11RenderTargetView* target,UINT w,UINT h){
        c->ClearState();c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
        auto* s=sampler.Get();c->PSSetSamplers(0,1,&s);c->PSSetShaderResources(3,1,&input);
        c->OMSetRenderTargets(1,&target,nullptr);c->RSSetState(raster.Get());
        D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};c->RSSetViewports(1,&vp);
    }
};
bool constants(sl::Constants& k,UINT w,UINT h,bool reversed){
    const float aspect=float(w)/h,nearPlane=.1f,farPlane=100.f,fov=1.f;
    const float ys=1.f/std::tan(fov/2),xs=ys/aspect,z=farPlane/(farPlane-nearPlane);
    fc4::CameraTransforms camera{};
    camera.viewToClip[0]={xs,0,0,0};camera.viewToClip[1]={0,ys,0,0};
    camera.viewToClip[2]={0,0,reversed?-nearPlane/(farPlane-nearPlane):z,1};
    camera.viewToClip[3]={0,0,reversed?nearPlane*z:-nearPlane*z,0};
    for(unsigned i=0;i<4;++i)camera.worldToView[i]={float(i==0),float(i==1),float(i==2),float(i==3)};
    camera.previousViewToClip=camera.viewToClip;camera.previousWorldToView=camera.worldToView;
    if(!fc4::cameraMatrices(camera,k))return false;
    k.cameraPos={0,0,0};k.cameraUp={0,1,0};k.cameraRight={1,0,0};k.cameraFwd={0,0,1};
    k.cameraNear=nearPlane;k.cameraFar=farPlane;k.cameraFOV=fov;k.cameraAspectRatio=aspect;
    // Camera is static. Motion belongs to a translating planar surface.
    // No projection jitter is applied.
    k.jitterOffset={0,0};k.mvecScale={1,1};k.cameraPinholeOffset={0,0};
    k.depthInverted=reversed?sl::Boolean::eTrue:sl::Boolean::eFalse;k.cameraMotionIncluded=sl::Boolean::eTrue;
    k.motionVectors3D=k.motionVectorsDilated=k.motionVectorsJittered=k.orthographicProjection=sl::Boolean::eFalse;
    return true;
}
int sequence(FC4SlHandle* h,ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,
             const FC4SlRenderSize& size,UINT w,UINT heightOut,UINT first,bool moving){
    const UINT oh=heightOut;
    std::printf("render=%ux%u output=%ux%u moving=%s\n",size.optimalWidth,size.optimalHeight,w,oh,moving?"yes":"no");
    Targets targets;auto& t=targets.t;
    if(!step("allocate",FC4SlCreateRenderTargets(h,&t),h))return 8;
    ComPtr<ID3D11Texture2D> destination,staging;
    if(!step("destination",FC4SlCreateOutput(h,destination.GetAddressOf()),h))return 9;
    D3D11_TEXTURE2D_DESC desc{};destination->GetDesc(&desc);
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(!step("readback allocation",d->CreateTexture2D(&desc,nullptr,staging.GetAddressOf())))return 9;
    const UINT rw=size.optimalWidth,rh=size.optimalHeight;
    // Deliberately encode the known synthetic displacement in UNORM8.
    // Integer pixel offsets fit in signed 8-bit range at this smoke extent.
    ComPtr<ID3D11Texture2D> encoded,normalized,velocityReadback;
    ComPtr<ID3D11Texture2D> linearDepth,projectedDepth,depthReadback;
    ComPtr<ID3D11ShaderResourceView> linearDepthSrv;
    ComPtr<ID3D11RenderTargetView> linearDepthRtv;
    ComPtr<ID3D11ShaderResourceView> encodedSrv;
    ComPtr<ID3D11RenderTargetView> encodedRtv;
    if(moving){
        D3D11_TEXTURE2D_DESC md{};md.Width=rw;md.Height=rh;md.MipLevels=md.ArraySize=md.SampleDesc.Count=1;
        md.Format=DXGI_FORMAT_R8G8_UNORM;md.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        if(!step("encoded motion",d->CreateTexture2D(&md,nullptr,encoded.GetAddressOf()))||
           !step("encoded motion SRV",d->CreateShaderResourceView(encoded.Get(),nullptr,encodedSrv.GetAddressOf()))||
           !step("encoded motion RTV",d->CreateRenderTargetView(encoded.Get(),nullptr,encodedRtv.GetAddressOf()))||
           !step("normalized motion",FC4SlCreateNormalizedMotion(h,normalized.GetAddressOf()),h))return 29;
        normalized->GetDesc(&md);md.Usage=D3D11_USAGE_STAGING;md.BindFlags=0;md.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!step("motion readback allocation",d->CreateTexture2D(&md,nullptr,velocityReadback.GetAddressOf())))return 29;
        md.Format=DXGI_FORMAT_R32_FLOAT;md.Usage=D3D11_USAGE_DEFAULT;md.CPUAccessFlags=0;
        md.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        if(!step("linear depth",d->CreateTexture2D(&md,nullptr,linearDepth.GetAddressOf()))||
           !step("linear depth SRV",d->CreateShaderResourceView(linearDepth.Get(),nullptr,linearDepthSrv.GetAddressOf()))||
           !step("linear depth RTV",d->CreateRenderTargetView(linearDepth.Get(),nullptr,linearDepthRtv.GetAddressOf()))||
           !step("projective depth",FC4SlCreateProjectiveDepth(h,projectedDepth.GetAddressOf()),h))return 32;
        projectedDepth->GetDesc(&md);md.Usage=D3D11_USAGE_STAGING;md.BindFlags=0;md.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(!step("depth readback allocation",d->CreateTexture2D(&md,nullptr,depthReadback.GetAddressOf())))return 32;
    }
    NativeRoute native;
    if(moving&&!native.initialize(d,destination.Get(),rw,rh)){std::puts("FAIL: native stand-in creation");return 22;}
    FC4SlHandoffRoute route{native.native.Get(),destination.Get(),native.ps.Get(),3,TRUE,TRUE};
    std::vector<UINT16> pattern(size_t(rw)*rh*4),poison(size_t(w)*oh*4,sentinel);
    sl::Constants k{};if(!constants(k,w,oh,moving))return 10;
    FC4SlFrameInput f{};f.color=t.color;f.output=t.output;f.depth=t.depth;f.motion=t.motion;
    f.constants=&k;f.semanticsVerified=f.resolutionSeparated=f.hudSeparate=f.safeBoundary=f.hdr=f.autoExposure=TRUE;
    f.preExposure=1.f;
    const float z=100.f/(100.f-.1f)*(1.f-.1f/2.f);
    UINT previousEdge=0;
    for(UINT i=0;i<8;++i){
        // Shift a planar texture to the right by an integer number of render
        // pixels. Current-to-previous normalized motion is negative.
        const UINT edge=moving?(rw*3/8+i*(std::max)(1u,rw/32)):rw/2;
        const bool reset=i==0||i==4||(moving&&i==7);
        const int displacement=reset?0:int(previousEdge)-int(edge);
        const float velocity[4]{float(displacement)/float(rw),0,0,0};
        previousEdge=edge;
        for(UINT y=0;y<rh;++y)for(UINT x=0;x<rw;++x){
            auto j=(size_t(y)*rw+x)*4;
            pattern[j]=x<edge?0x3400:0x3c00;
            pattern[j+1]=0x3800;pattern[j+2]=0x3400;pattern[j+3]=0x3c00;
        }
        MSG msg{};while(PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        c->ClearState();
        c->UpdateSubresource(t.color,0,nullptr,pattern.data(),rw*8,0);
        if(!moving)c->ClearRenderTargetView(t.motionRtv,velocity);
        else{
            if(displacement<-128||displacement>127)return 29;
            const float packed[]{float(128+displacement)/255.f,128.f/255.f,0,0};
            c->ClearRenderTargetView(encodedRtv.Get(),packed);
            FC4SlMotionDecode decode{255.f/rw,255.f/rh,-128.f/rw,-128.f/rh,first+i,first+i,TRUE,TRUE,TRUE,TRUE};
            if(!step("normalize encoded motion",FC4SlNormalizeMotion(h,c,encodedSrv.Get(),normalized.Get(),&decode),h))return 30;
            c->CopyResource(velocityReadback.Get(),normalized.Get());
            if(!waitGpu(d,c))return 16;
            D3D11_MAPPED_SUBRESOURCE mv{};
            if(FAILED(c->Map(velocityReadback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&mv)))return 31;
            bool valid=true;
            for(UINT y=0;y<rh&&valid;++y)for(UINT x=0;x<rw;++x){
                float xy[2];std::memcpy(xy,static_cast<const unsigned char*>(mv.pData)+size_t(y)*mv.RowPitch+x*8,8);
                if(!std::isfinite(xy[0])||!std::isfinite(xy[1])||std::abs(xy[0]-velocity[0])>1e-5f||std::abs(xy[1])>1e-5f){valid=false;break;}
            }
            c->Unmap(velocityReadback.Get(),0);
            if(!valid){std::puts("FAIL: normalized motion readback");return 31;}
            std::printf("motion_decode_frame=%u verified_synthetic_readback=yes\n",first+i);
            f.motion=normalized.Get();
        }
        if(!moving)c->ClearDepthStencilView(t.depthDsv,D3D11_CLEAR_DEPTH,z,0);
        else{
            // Same planar synthetic surface, now supplied as linear view Z.
            // The second sequence has an independently constructed reversed-Z
            // projection and resets temporal history after resize.
            const float linear[4]{2.f,0,0,0};
            c->ClearRenderTargetView(linearDepthRtv.Get(),linear);
            FC4SlDepthDecode decode{1.f,0.f,k.cameraNear,k.cameraFar,&k.cameraViewToClip,
                first+i,first+i,TRUE,TRUE,TRUE,TRUE,TRUE,TRUE};
            if(!step("project linear depth",FC4SlProjectDepth(h,c,linearDepthSrv.Get(),projectedDepth.Get(),&decode),h))return 33;
            c->CopyResource(depthReadback.Get(),projectedDepth.Get());
            if(!waitGpu(d,c))return 16;
            D3D11_MAPPED_SUBRESOURCE dm{};
            if(FAILED(c->Map(depthReadback.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&dm)))return 34;
            const double expected=double(k.cameraNear)/(k.cameraFar-k.cameraNear)*(double(k.cameraFar)/2.-1.);
            bool valid=true;
            for(UINT y=0;y<rh&&valid;++y)for(UINT x=0;x<rw;++x){
                float v;std::memcpy(&v,static_cast<const unsigned char*>(dm.pData)+size_t(y)*dm.RowPitch+x*4,4);
                if(!std::isfinite(v)||std::abs(v-expected)>1e-5){valid=false;break;}
            }
            c->Unmap(depthReadback.Get(),0);
            if(!valid){std::puts("FAIL: projective depth readback");return 34;}
            std::printf("depth_decode_frame=%u reversed_z=yes verified_synthetic_readback=yes\n",first+i);
            f.depth=projectedDepth.Get();
        }
        c->UpdateSubresource(t.output,0,nullptr,poison.data(),w*8,0);
        c->UpdateSubresource(destination.Get(),0,nullptr,poison.data(),w*8,0);
        f.index=first+i;k.reset=reset?sl::Boolean::eTrue:sl::Boolean::eFalse;
        if(!step("selected presentation",FC4SlCheckPresentation(h,chain,FALSE),h))return 36;
        if(!moving){
            if(!step("evaluate/publish",FC4SlEvaluateTo(h,c,&f,destination.Get()),h))return 11;
        }else{
            if(!step("stage deferred",FC4SlStageHandoff(h,c,&f,&route),h))return 23;
            // Staging cannot change the native destination.
            if(!untouched(d,c,destination.Get(),staging.Get(),w,oh))return 24;
            native.bind(c,t.colorSrv,native.nativeRtv.Get(),rw,rh);c->Draw(3,0);
            native.bind(c,native.nativeSrv.Get(),native.finalRtv.Get(),w,oh);
            if(i==3||i==6){
                // Deliberately withhold pre-HUD evidence or cancel. In both
                // cases the actual native consumer must remain usable.
                if(i==3){
                    const auto hr=FC4SlPublishHandoff(h,c,f.index,TRUE,FALSE);
                    std::printf("intentional boundary rejection: 0x%08lx\n",static_cast<unsigned long>(hr));
                    if(SUCCEEDED(hr))return 25;
                }else if(!step("cancel skipped consumer at frame end",FC4SlCheckPresentation(h,chain,TRUE),h))return 25;
                c->ClearState();
                if(!untouched(d,c,destination.Get(),staging.Get(),w,oh))return 26;
                native.bind(c,native.nativeSrv.Get(),native.finalRtv.Get(),w,oh);c->Draw(3,0);
            }else{
                if(!step("publish deferred",FC4SlPublishHandoff(h,c,f.index,TRUE,TRUE),h))return 27;
                // The same staged frame must not be publishable twice.
                if(SUCCEEDED(FC4SlPublishHandoff(h,c,f.index,TRUE,TRUE)))return 28;
            }
            c->ClearState();
        }
        if(!inspect(d,c,destination.Get(),staging.Get(),f.index,w,oh,float(edge)/rw)){std::puts("FAIL: image/readback check");return 12;}
        ComPtr<ID3D11Texture2D> back;
        if(!step("backbuffer",chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()))))return 13;
        D3D11_TEXTURE2D_DESC b{};back->GetDesc(&b);
        if(b.Width!=w||b.Height!=oh||b.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||b.SampleDesc.Count!=1)return 13;
        c->ClearState();c->CopyResource(back.Get(),destination.Get());back.Reset();
        if(!step("selected presentation end",FC4SlCheckPresentation(h,chain,TRUE),h))return 36;
        if(!step("present",chain->Present(0,0),h))return 14;
    }
    // Retire all work before the local resource bundle is destroyed.
    c->ClearState();if(!waitGpu(d,c))return 16;
    return 0;
}
int run(FC4SlHandle* h,ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT mode){
    FC4SlRenderSize size{};
    if(!step("prepare",FC4SlPrepare(h,TRUE,TRUE,1,&size),h))return 7;
    if(mode==3&&(size.optimalWidth!=width||size.optimalHeight!=height))return 38;
    auto rc=sequence(h,d,c,chain,size,width,height,0,false);if(rc)return rc;
    c->ClearState();if(!waitGpu(d,c))return 16;
    if(!step("begin resize",FC4SlBeginResize(h,TRUE),h))return 19;
    constexpr UINT newWidth=1280,newHeight=720;
    if(!step("resize buffers",chain->ResizeBuffers(0,newWidth,newHeight,DXGI_FORMAT_UNKNOWN,0),h))return 20;
    if(!step("finish resize",FC4SlFinishResizeMode(h,chain,mode,TRUE,TRUE,1,&size),h))return 21;
    // Frame token indices remain globally monotonic across resize.
    if(mode==3&&(size.optimalWidth!=newWidth||size.optimalHeight!=newHeight))return 38;
    rc=sequence(h,d,c,chain,size,newWidth,newHeight,8,true);if(rc)return rc;
    // Simulate explicit retirement of the selected primary chain, after GPU
    // quiescence. The original native chain is still valid and host-owned.
    if(SUCCEEDED(FC4SlCheckPresentation(h,nullptr,FALSE))||
       SUCCEEDED(FC4SlCheckPresentation(h,chain,FALSE))||
       SUCCEEDED(FC4SlBeginResize(h,TRUE)))return 37;
    std::puts("selected_chain_retirement=verified");
    return 0;
}
}
int wmain(int argc,wchar_t** argv){
    // Link and exercise the new exports without opening the SDK, loading
    // proprietary plugins or requiring an NVIDIA device in CI.
    if(argc==2&&std::wcscmp(argv[1],L"--check-postfx-api")==0){
        if(FC4SlStageDuniaPostFx(nullptr,nullptr,nullptr,nullptr,nullptr,nullptr,FALSE)!=E_INVALIDARG||
           FC4SlPublishPostFx(nullptr,nullptr,0,nullptr,FALSE,FALSE)!=E_INVALIDARG||
           FC4SlCheckPresentation(nullptr,nullptr,FALSE)!=E_INVALIDARG||
           FC4SlNativeDlaaCapture(nullptr,nullptr,1,nullptr,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaCompose(nullptr,nullptr,1,nullptr,nullptr,nullptr)!=E_INVALIDARG)return 35;
        FC4SlNativeDlaaBinding empty{};
        if(FC4SlNativeDlaaCapture(&empty,nullptr,1,nullptr,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaCompose(&empty,nullptr,1,nullptr,nullptr,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaMatrix(nullptr,1,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaMatrix(&empty,1,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaCamera(nullptr,1,nullptr)!=E_INVALIDARG||
           FC4SlNativeDlaaCamera(&empty,1,nullptr)!=E_INVALIDARG||
           FC4SlAttachNativeDlaa(nullptr,nullptr,nullptr,nullptr,nullptr,FALSE,0)!=E_INVALIDARG||
           FC4SlDetachNativeDlaa(nullptr,TRUE)!=E_INVALIDARG)return 35;
        FC4SlNativeDlaaCancel(nullptr);FC4SlNativeDlaaCancel(&empty);
        std::puts("PASS: deferred post-FX ABI exports and null-handle rejection");
        return 0;
    }
    if(argc==2&&std::wcscmp(argv[1],L"--help")==0){usage();return 0;}
    UINT app=0,mode=0;
    const bool projectMode=argc==4&&std::wcscmp(argv[2],L"project")==0;
    if(argc!=4||(!projectMode&&(!parse(argv[2],app)||!app))||!parse(argv[3],mode)||mode>3){usage();return 2;}
    FC4SlHandle* h=nullptr;
    if(!step("open pinned runtime",FC4SlOpen(argv[1],&h)))return 3;
    ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> adapter;
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<IDXGISwapChain> chain;
    HWND window=nullptr;
    int rc=4;
    try{
        rc=[&](){
            // Unique GUID generated specifically for this standalone test project.
            const auto started=projectMode?FC4SlStartProject(h,width,height,mode,FALSE,
                "e86ff07d-5c71-4016-9195-54c21d097336","FC4Enhanced-Smoke/1.0",TRUE):
                FC4SlStartMode(h,width,height,mode,FALSE,app,nullptr,TRUE);
            if(!step("start",started,h))return 4;
            if(!step("factory",CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return 5;
            for(UINT i=0;;++i){
                ComPtr<IDXGIAdapter1> candidate;auto hr=factory->EnumAdapters1(i,candidate.GetAddressOf());
                if(hr==DXGI_ERROR_NOT_FOUND)break;if(FAILED(hr))return 5;
                DXGI_ADAPTER_DESC1 a{};if(FAILED(candidate->GetDesc1(&a)))continue;
                if(a.VendorId==0x10de&&!(a.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)){
                    adapter=candidate;std::printf("NVIDIA adapter: vendor=0x%04x device=0x%04x\n",a.VendorId,a.DeviceId);break;}
            }
            if(!adapter){std::puts("No NVIDIA hardware adapter found; no WARP fallback.");return 5;}
            D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
            if(!step("D3D11 hardware",D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,&level,1,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 5;
            if(!step("bind device / DLSS support",FC4SlBindDevice(h,d.Get()),h))return 5;
            window=CreateWindowExW(0,L"STATIC",L"FC4 RTX smoke - synthetic image",WS_OVERLAPPEDWINDOW|WS_VISIBLE,
                CW_USEDEFAULT,CW_USEDEFAULT,960,540,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(!window)return 6;
            DXGI_SWAP_CHAIN_DESC desc{};desc.BufferDesc.Width=width;desc.BufferDesc.Height=height;
            desc.BufferDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;desc.SampleDesc.Count=1;desc.BufferCount=2;
            desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;desc.OutputWindow=window;desc.Windowed=TRUE;desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
            if(!step("swapchain",factory->CreateSwapChain(d.Get(),&desc,chain.GetAddressOf())))return 6;
            auto* owned=chain.Detach();auto hr=FC4SlBindPresentation(h,&owned,TRUE);chain.Attach(owned);
            if(!step("upgrade swapchain",hr,h))return 6;
            return run(h,d.Get(),c.Get(),chain.Get(),mode);
        }();
    }catch(...){std::puts("FAIL: host exception");rc=15;}
    if(c){c->ClearState();if(!waitGpu(d.Get(),c.Get())){
        std::puts("FAIL: GPU did not quiesce; leaving SDK loaded until process termination.");
        std::fflush(stdout);ExitProcess(16);
    }}
    if(!step("shutdown",FC4SlShutdown(h),h)){
        std::puts("FAIL: SDK shutdown; leaving SDK loaded until process termination.");
        std::fflush(stdout);ExitProcess(17);
    }
    chain.Reset();c.Reset();d.Reset();adapter.Reset();factory.Reset();
    if(window)DestroyWindow(window);
    if(!step("close",FC4SlClose(h))){std::fflush(stdout);ExitProcess(18);}
    std::puts(rc?"FAIL: hardware smoke did not complete":"PASS: sixteen runtime evaluations, resize, motion and depth decode, deferred publication, native fallback/readback and shutdown");
    return rc;
}
