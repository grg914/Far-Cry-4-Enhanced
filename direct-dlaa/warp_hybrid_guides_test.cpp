#define NOMINMAX
#include "hybrid_guide_policy.hpp"
#include "nr_hdr_guard_policy.hpp"
#include "nr_photometric_shader.hpp"
#include "nr_reduced_shader.hpp"
#include "latewarp_display_guides.hpp"
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <array>
#include <vector>
#include <cstring>
#include <cstdio>
using Microsoft::WRL::ComPtr;
using namespace fc4direct;
namespace {
bool run(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11ComputeShader* shader,UINT w,UINT h,UINT ow,UINT oh,float dx=0,float dy=0) {
    std::vector<float> depth(size_t(w)*h);
    std::vector<unsigned short> motion(size_t(w)*h*2);
    // Exactly representable values, nonuniform in both axes, signed motion.
    const float xValues[]{0.f,0.25f,-0.5f,1.f};
    const unsigned short xHalf[]{0,0x3400,0xb800,0x3c00};
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        const auto i=size_t(y)*w+x;
        depth[i]=float((x+3*y)%16)/16.f;
        motion[2*i]=xHalf[(x+y)%4];motion[2*i+1]=xHalf[(2*x+y+1)%4];
    }
    std::array<ComPtr<ID3D11Texture2D>,4> t;
    std::array<ComPtr<ID3D11ShaderResourceView>,2> srv;
    std::array<ComPtr<ID3D11UnorderedAccessView>,2> uav;
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R32G32_FLOAT};
    D3D11_TEXTURE2D_DESC desc{};desc.MipLevels=desc.ArraySize=1;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
    for(unsigned i=0;i<4;++i){
        desc.Width=i<2?w:ow;desc.Height=i<2?h:oh;desc.Format=formats[i];
        desc.BindFlags=i<2?D3D11_BIND_SHADER_RESOURCE:D3D11_BIND_UNORDERED_ACCESS;
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=i==0?static_cast<const void*>(depth.data()):static_cast<const void*>(motion.data());
        init.SysMemPitch=w*4;
        if(FAILED(d->CreateTexture2D(&desc,i<2?&init:nullptr,t[i].GetAddressOf())))return false;
        if(i<2){if(FAILED(d->CreateShaderResourceView(t[i].Get(),nullptr,srv[i].GetAddressOf())))return false;}
        else if(FAILED(d->CreateUnorderedAccessView(t[i].Get(),nullptr,uav[i-2].GetAddressOf())))return false;
    }
    const float poison[]{-65504,-65504,-65504,-65504};
    ID3D11ShaderResourceView* reads[]{srv[0].Get(),srv[1].Get()};
    ID3D11UnorderedAccessView* writes[]{uav[0].Get(),uav[1].Get()};
    for(auto& v:uav)c->ClearUnorderedAccessViewFloat(v.Get(),poison);
    const float offsets[]{dx,dy,0,0};
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(offsets);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    D3D11_SUBRESOURCE_DATA data{};data.pSysMem=offsets;
    ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&bd,&data,cb.GetAddressOf())))return false;
    c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
    c->CSSetShader(shader,nullptr,0);c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);
    c->Dispatch((ow+7)/8,(oh+7)/8,1);
    reads[0]=reads[1]=nullptr;writes[0]=writes[1]=nullptr;
    c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);c->CSSetShader(nullptr,nullptr,0);
    for(unsigned i=2;i<4;++i){
        desc.Format=formats[i];desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&desc,nullptr,stage.GetAddressOf())))return false;
        c->CopyResource(stage.Get(),t[i].Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=ow*(i==2?4u:8u);
        for(UINT y=0;good&&y<oh;++y)for(UINT x=0;x<ow;++x){
            const auto sx=rasterGuideSource(x,w,ow,dx),sy=rasterGuideSource(y,h,oh,dy);
            const auto* row=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch;
            float actual[2]{};std::memcpy(actual,row+size_t(x)*(i==2?4:8),i==2?4:8);
            if(i==2)good&=actual[0]==depth[size_t(sy)*w+sx];
            else good&=actual[0]==xValues[(sx+sy)%4]&&actual[1]==xValues[(2*sx+sy+1)%4];
        }
        c->Unmap(stage.Get(),0);if(!good)return false;
    }
    return true;
}
// Execute the same shader as the D3D12 guard. Use FP32 targets to
// isolate the filter from vendor inference and half-float rounding.
bool guardPixels(ID3D11Device* d,ID3D11DeviceContext* c,ID3DBlob* code) {
    using Pixel=std::array<float,4>;
    constexpr UINT w=19,h=13;
    std::array<Pixel,w*h> ref{},raw{};
    for(unsigned i=0;i<w*h;++i){
        ref[i]={.125f,-.25f,float(i%13)/16.f,.375f};
        raw[i]=i%3?Pixel{.20f,-.15f,.25f,0.f}:Pixel{9.f,3.f,-1.f,0.f};
        if(i%23==0)ref[i][0]=8.f;
        if(i%17==0)raw[i][2]=-65504.f;
        if(i%29==0)ref[i]={0.f,0.f,0.f,1.f};
    }
    ComPtr<ID3D11ComputeShader> shader;
    if(!code||FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf())))return false;
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;td.Usage=D3D11_USAGE_DEFAULT;
    ComPtr<ID3D11Texture2D> tex[4];ComPtr<ID3D11ShaderResourceView> srv[2];
    ComPtr<ID3D11UnorderedAccessView> uav;
    for(unsigned i=0;i<4;++i){
        td.BindFlags=i<2?D3D11_BIND_SHADER_RESOURCE:i==2?D3D11_BIND_UNORDERED_ACCESS:0;
        if(i==3){td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;}
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=i?raw.data():ref.data();init.SysMemPitch=w*sizeof(Pixel);
        if(FAILED(d->CreateTexture2D(&td,i<2?&init:nullptr,tex[i].GetAddressOf())))return false;
        if(i<2&&FAILED(d->CreateShaderResourceView(tex[i].Get(),nullptr,srv[i].GetAddressOf())))return false;
    }
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(NrGuardParameters);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;
    if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf()))||
       FAILED(d->CreateUnorderedAccessView(tex[2].Get(),nullptr,uav.GetAddressOf())))return false;
    ID3D11ShaderResourceView* in[]{srv[0].Get(),srv[1].Get()};
    for(int strength=0;strength<=4;++strength)for(int limit=0;limit<7;++limit)for(int lights=0;lights<3;++lights){
        const auto params=nrGuardParameters(nrGuardPack(strength,limit,lights));
        c->UpdateSubresource(cb.Get(),0,nullptr,&params,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());c->CSSetShader(shader.Get(),nullptr,0);
        c->CSSetShaderResources(0,2,in);c->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);
        c->Dispatch((w+7)/8,(h+7)/8,1);c->ClearState();
        c->CopyResource(tex[3].Get(),tex[2].Get());D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(c->Map(tex[3].Get(),0,D3D11_MAP_READ,0,&map)))return false;
        bool ok=map.pData&&map.RowPitch>=w*sizeof(Pixel);
        for(UINT y=0;ok&&y<h;++y)for(UINT x=0;x<w;++x){
            const auto i=y*w+x;
            float peak=0.f;
            auto include=[&](unsigned j){for(unsigned k=0;k<3;++k)peak=(std::max)(peak,std::abs(ref[j][k]));};
            if(x)include(i-1);
            if(x+1<w)include(i+1);
            if(y)include(i-w);
            if(y+1<h)include(i+w);
            if(y&&x)include(i-w-1);
            if(y&&x+1<w)include(i-w+1);
            if(y+1<h&&x)include(i+w-1);
            if(y+1<h&&x+1<w)include(i+w+1);
            const auto expected=guardedNrPixel(ref[i],raw[i],params,peak);
            Pixel actual{};
            std::memcpy(actual.data(),static_cast<const unsigned char*>(map.pData)+y*map.RowPitch+x*sizeof(Pixel),sizeof(Pixel));
            for(unsigned k=0;k<4;++k)ok&=std::abs(expected[k]-actual[k])<=2e-6f;
        }
        c->Unmap(tex[3].Get(),0);if(!ok)return false;
    }
    std::puts("NR guard: 105 settings x 247 pixels, bright edges, signed RGB, black, poison and alpha passed.");
    return true;
}
bool photometricPixels(ID3D11Device* d,ID3D11DeviceContext* c) {
    using P=std::array<float,4>;
    constexpr UINT w=4,h=1;
    const std::array<P,w> original{{{.20f,.10f,.05f,.25f},{4.f,2.f,1.f,.5f},{-.25f,.1f,.05f,.75f},{0.f,0.f,0.f,1.f}}};
    ComPtr<ID3D11ComputeShader> shaders[4];
    const char* entries[]{"encode","resolve","meter","clampPass"};
    for(unsigned i=0;i<4;++i){
        ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(nrPhotometricShader,sizeof(nrPhotometricShader)-1,nullptr,nullptr,nullptr,entries[i],"cs_5_0",
            D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||
            FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shaders[i].GetAddressOf())))return false;
    }
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
    ComPtr<ID3D11Texture2D> t[4];ComPtr<ID3D11ShaderResourceView> srv[2];ComPtr<ID3D11UnorderedAccessView> uav;
    for(unsigned i=0;i<4;++i){
        td.Usage=i==3?D3D11_USAGE_STAGING:D3D11_USAGE_DEFAULT;
        td.CPUAccessFlags=i==3?D3D11_CPU_ACCESS_READ:0;
        td.BindFlags=i<2?D3D11_BIND_SHADER_RESOURCE:i==2?D3D11_BIND_UNORDERED_ACCESS:0;
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=original.data();init.SysMemPitch=w*sizeof(P);
        if(FAILED(d->CreateTexture2D(&td,i==0?&init:nullptr,t[i].GetAddressOf())))return false;
        if(i<2&&FAILED(d->CreateShaderResourceView(t[i].Get(),nullptr,srv[i].GetAddressOf())))return false;
    }
    if(FAILED(d->CreateUnorderedAccessView(t[2].Get(),nullptr,uav.GetAddressOf())))return false;
    ComPtr<ID3D11Texture2D> white,whiteRead,priorWhite;
    ComPtr<ID3D11ShaderResourceView> priorWhiteSrv;
    ComPtr<ID3D11ShaderResourceView> whiteSrv;ComPtr<ID3D11UnorderedAccessView> whiteUav;
    td.Width=td.Height=1;td.Usage=D3D11_USAGE_DEFAULT;td.CPUAccessFlags=0;
    td.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    if(FAILED(d->CreateTexture2D(&td,nullptr,white.GetAddressOf()))||FAILED(d->CreateShaderResourceView(white.Get(),nullptr,whiteSrv.GetAddressOf()))||
       FAILED(d->CreateUnorderedAccessView(white.Get(),nullptr,whiteUav.GetAddressOf())))return false;
    const P priorInit{.25f,0,0,1};D3D11_SUBRESOURCE_DATA init{};init.pSysMem=priorInit.data();init.SysMemPitch=sizeof(P);
    if(FAILED(d->CreateTexture2D(&td,&init,priorWhite.GetAddressOf()))||FAILED(d->CreateShaderResourceView(priorWhite.Get(),nullptr,priorWhiteSrv.GetAddressOf())))return false;
    td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;td.BindFlags=0;
    if(FAILED(d->CreateTexture2D(&td,nullptr,whiteRead.GetAddressOf())))return false;
    struct Constants{NrGuardParameters p;float white,detail,color,pad;};
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(Constants);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf())))return false;
    auto meter=[&](float fixed,float& value,bool history=false){
        Constants p{nrGuardParameters(),fixed,1,1,history?1.f:0.f};c->UpdateSubresource(cb.Get(),0,nullptr,&p,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());c->CSSetShader(shaders[2].Get(),nullptr,0);
        c->CSSetShaderResources(0,1,srv[0].GetAddressOf());
        if(history)c->CSSetShaderResources(2,1,priorWhiteSrv.GetAddressOf());
        c->CSSetUnorderedAccessViews(0,1,whiteUav.GetAddressOf(),nullptr);
        c->Dispatch(1,1,1);c->ClearState();c->CopyResource(whiteRead.Get(),white.Get());
        D3D11_MAPPED_SUBRESOURCE map{};if(FAILED(c->Map(whiteRead.Get(),0,D3D11_MAP_READ,0,&map)))return false;
        std::memcpy(&value,map.pData,sizeof(value));c->Unmap(whiteRead.Get(),0);return std::isfinite(value);
    };
    float measured=0,unsmoothed=0;
    if(!meter(0.f,unsmoothed)||unsmoothed<=.25f||unsmoothed>8.f||!meter(0.f,measured,true)||
        measured<=.25f||measured>=unsmoothed||measured>.25f*std::exp2(.0801f))return false;
    if(!meter(2.f,measured,true)||measured!=2.f||!meter(1.f,measured)||measured!=1.f)return false;
    std::array<P,w> black{};c->UpdateSubresource(t[0].Get(),0,nullptr,black.data(),sizeof(black),0);
    if(!meter(0.f,measured,true)||measured!=.25f||!meter(0.f,measured)||measured!=1.f)return false;
    c->UpdateSubresource(t[0].Get(),0,nullptr,original.data(),sizeof(original),0);
    if(!meter(1.f,measured)||measured!=1.f)return false;
    auto run=[&](unsigned phase,NrGuardParameters p,std::array<P,w>& output,float detail=1.f,float color=1.f){
        Constants params{p,1.f,detail,color,0};c->UpdateSubresource(cb.Get(),0,nullptr,&params,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());c->CSSetShader(shaders[phase].Get(),nullptr,0);
        ID3D11ShaderResourceView* reads[]{srv[0].Get(),phase?srv[1].Get():nullptr,whiteSrv.Get()};
        c->CSSetShaderResources(0,3,reads);c->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);
        c->Dispatch(1,1,1);c->ClearState();c->CopyResource(t[3].Get(),t[2].Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(c->Map(t[3].Get(),0,D3D11_MAP_READ,0,&map)))return false;
        const bool valid=map.pData&&map.RowPitch>=sizeof(output);
        if(valid)std::memcpy(output.data(),map.pData,sizeof(output));
        c->Unmap(t[3].Get(),0);return valid;
    };
    const auto full=nrGuardParameters(nrGuardPack(4,6,1));
    std::array<P,w> encoded{},out{};
    if(!run(0,full,encoded))return false;
    for(auto& pixel:encoded){
        if(pixel[3]!=1.f)return false;
        for(unsigned k=0;k<3;++k)if(!std::isfinite(pixel[k])||pixel[k]<0||pixel[k]>1)return false;
    }
    if(!(encoded[1][0]>encoded[0][0]&&encoded[0][0]>encoded[0][1]))return false;
    c->UpdateSubresource(t[1].Get(),0,nullptr,encoded.data(),sizeof(encoded),0);
    if(!run(1,full,out)||out!=original)return false;
    encoded[0]={.8f,.4f,.2f,0.f};encoded[1]={-65504.f,0.f,0.f,0.f};encoded[2]={.9f,.8f,.6f,0.f};
    c->UpdateSubresource(t[1].Get(),0,nullptr,encoded.data(),sizeof(encoded),0);
    if(!run(1,nrGuardParameters(nrGuardPack(0,6,1)),out)||out!=original)return false;
    if(!run(1,full,out)||out[0][0]<=original[0][0]||out[0][3]!=original[0][3]||
       out[1]!=original[1]||out[2]!=original[2])return false;
    for(unsigned k=0;k<3;++k)if(std::abs(out[0][k]-original[0][k])>.20001f)return false;
    auto strong=out;
    if(!run(1,nrGuardParameters(nrGuardPack(4,1,1)),out)||!(out[0][0]<strong[0][0]))return false;
    if(!run(1,full,out,0.f,0.f)||out!=original)return false;
    if(!run(1,full,out,1.f,0.f)||std::abs(out[0][0]-2*out[0][1])>1e-6f||std::abs(out[0][1]-2*out[0][2])>1e-6f)return false;
    if(!meter(2.f,measured)||!run(0,full,encoded))return false;
    c->UpdateSubresource(t[1].Get(),0,nullptr,encoded.data(),sizeof(encoded),0);
    if(!run(1,full,out)||out!=original)return false;
    std::puts("NR photometric encode/resolve: bounded proxy, identity, zero mix, signed/poison refusal and stronger correction passed.");
    return true;
}
bool reducedPixels(ID3D11Device* d,ID3D11DeviceContext* c) {
    using P=std::array<float,4>;constexpr UINT w=6,h=6,sw=4,sh=4;
    std::array<P,w*h> original{},out{};
    std::array<P,sw*sh> reducedBase{},answer{};
    for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){const float v=.1f+.02f*((x+y)%2);original[y*w+x]={v,v*.5f,v*.25f,.25f};}
    original[0]={-.25f,.1f,.05f,.75f};
    ComPtr<ID3D11ComputeShader> shader[3];const char* entries[]{"downsample","residual","deferred"};
    for(unsigned i=0;i<3;++i){ComPtr<ID3DBlob> code;
        if(FAILED(D3DCompile(nrReducedShader,sizeof(nrReducedShader)-1,nullptr,nullptr,nullptr,entries[i],"cs_5_0",0,0,code.GetAddressOf(),nullptr))||
           FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader[i].GetAddressOf())))return false;
    }
    ComPtr<ID3D11Texture2D> t[6];ComPtr<ID3D11ShaderResourceView> sr[3];ComPtr<ID3D11UnorderedAccessView> ur[2];
    for(unsigned i=0;i<6;++i){
        D3D11_TEXTURE2D_DESC td{};td.Width=(i==1||i==2||i==4)?sw:w;td.Height=(i==1||i==2||i==4)?sh:h;
        td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
        td.Usage=i>=4?D3D11_USAGE_STAGING:D3D11_USAGE_DEFAULT;td.CPUAccessFlags=i>=4?D3D11_CPU_ACCESS_READ:0;
        td.BindFlags=i==0||i==2?D3D11_BIND_SHADER_RESOURCE:i==1?(D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS):i==3?D3D11_BIND_UNORDERED_ACCESS:0;
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=original.data();init.SysMemPitch=w*sizeof(P);
        if(FAILED(d->CreateTexture2D(&td,i==0?&init:nullptr,t[i].GetAddressOf())))return false;
        if(i<3&&FAILED(d->CreateShaderResourceView(t[i].Get(),nullptr,sr[i].GetAddressOf())))return false;
        if((i==1||i==3)&&FAILED(d->CreateUnorderedAccessView(t[i].Get(),nullptr,ur[i/2].GetAddressOf())))return false;
    }
    D3D11_BUFFER_DESC bd{};struct Params{NrGuardParameters p;float x,y,z,w;};bd.ByteWidth=sizeof(Params);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> cb;if(FAILED(d->CreateBuffer(&bd,nullptr,cb.GetAddressOf())))return false;
    const auto p=nrGuardParameters(nrGuardPack(4,6,1));
    auto run=[&](unsigned phase,P* dst,UINT dw,UINT dh,float x=0.f,float y=0.f){
        if(phase>=sizeof(shader)/sizeof(shader[0])||!dst||dw!=(phase?w:sw)||dh!=(phase?h:sh))return false;
        const Params constants{p,x,y,0,0};c->UpdateSubresource(cb.Get(),0,nullptr,&constants,0,0);c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
        ID3D11ShaderResourceView* reads[]{sr[0].Get(),phase?sr[1].Get():nullptr,phase?sr[2].Get():nullptr};
        c->CSSetShaderResources(0,3,reads);c->CSSetUnorderedAccessViews(0,1,ur[phase?1:0].GetAddressOf(),nullptr);
        // Residual (1) and deferred (2) both write the full-resolution target.
        // Use the same staging resource for CopyResource, Map and Unmap.
        auto* staging=t[phase?5:4].Get();
        c->CSSetShader(shader[phase].Get(),nullptr,0);c->Dispatch(1,1,1);c->ClearState();c->CopyResource(staging,t[phase?3:1].Get());
        D3D11_MAPPED_SUBRESOURCE map{};if(FAILED(c->Map(staging,0,D3D11_MAP_READ,0,&map)))return false;
        bool ok=map.pData&&map.RowPitch>=dw*sizeof(P);
        if(ok)for(UINT y=0;y<dh;++y)std::memcpy(dst+y*dw,static_cast<const unsigned char*>(map.pData)+y*map.RowPitch,dw*sizeof(P));
        c->Unmap(staging,0);return ok;
    };
    if(!run(0,reducedBase.data(),sw,sh))return false;
    // First area is [0,1.5]^2, exact weights 1,.5,.5,.25.
    if(std::abs(reducedBase[0][0]-(original[0][0]+.5f*original[1][0]+.5f*original[w][0]+.25f*original[w+1][0])/2.25f)>1e-6f)return false;
    c->UpdateSubresource(t[2].Get(),0,nullptr,reducedBase.data(),sw*sizeof(P),0);
    if(!run(1,out.data(),w,h)||out!=original||!run(2,out.data(),w,h,.25f,-.25f)||out!=original)return false;
    answer=reducedBase;for(auto& px:answer)if(px[0]>=0)px[0]+=.04f;
    c->UpdateSubresource(t[2].Get(),0,nullptr,answer.data(),sw*sizeof(P),0);
    if(!run(1,out.data(),w,h)||out[0]!=original[0]||out[w*h-1][0]<=original[w*h-1][0])return false;
    for(unsigned i=0;i<w*h;++i)if(out[i][3]!=original[i][3]||!std::isfinite(out[i][0])||
       std::abs(out[i][0]-original[i][0])>.04001f)return false;
    if(!run(2,out.data(),w,h,.25f,-.25f)||out[0]!=original[0]||out[w*h-1][0]<=original[w*h-1][0])return false;
    std::puts("NR reduced Post-SR: area base, identity residual, full-resolution detail and alpha passed.");
    return true;
}
bool displayRun(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11ComputeShader* savedShader,UINT w,UINT h,UINT ow,UINT oh) {
    c->ClearState();
    std::vector<float> depth(size_t(w)*h);
    std::vector<unsigned short> motion(size_t(w)*h*2);
    const unsigned short halves[]{0,0x3400,0xb800,0x3c00};
    for(UINT y=0;y<h;++y)for(UINT x=0;x<w;++x){
        auto i=size_t(y)*w+x;depth[i]=float((x+3*y)%17)/16.f;
        motion[2*i]=halves[(x+y)%4];motion[2*i+1]=halves[(2*x+y+1)%4];
    }
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> src[2],saved[2];
    ComPtr<ID3D11ShaderResourceView> sr[2];ComPtr<ID3D11UnorderedAccessView> ur[2];
    for(unsigned i=0;i<2;++i){
        td.Format=i?DXGI_FORMAT_R16G16_FLOAT:DXGI_FORMAT_R32_FLOAT;
        D3D11_SUBRESOURCE_DATA init{};init.pSysMem=i?static_cast<const void*>(motion.data()):static_cast<const void*>(depth.data());init.SysMemPitch=w*4;
        if(FAILED(d->CreateTexture2D(&td,&init,src[i].GetAddressOf()))||
           FAILED(d->CreateTexture2D(&td,&init,saved[i].GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(src[i].Get(),nullptr,sr[i].GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(saved[i].Get(),nullptr,ur[i].GetAddressOf())))return false;
    }
    ID3D11ShaderResourceView* reads[]{sr[0].Get(),sr[1].Get()};
    ID3D11UnorderedAccessView* writes[]{ur[0].Get(),ur[1].Get()};
    c->CSSetShader(savedShader,nullptr,0);c->CSSetShaderResources(0,2,reads);c->CSSetUnorderedAccessViews(0,2,writes,nullptr);
    LatewarpDisplayGuides pass;LatewarpDisplayGuidePair out;
    if(pass.submit(c,src[0].Get(),src[0].Get(),ow,oh,1,out)||out.frame||
       pass.submit(c,src[0].Get(),src[1].Get(),ow,oh,0,out)||out.frame||
       pass.submit(c,src[0].Get(),src[1].Get(),ow,oh*2,1,out)||out.frame)return false;
    if(!pass.submit(c,src[0].Get(),src[1].Get(),ow,oh,5,out)||out.frame!=5||!out.depth||!out.motion)return false;
    bool native=w==ow&&h==oh;
    if((out.depth.Get()==src[0].Get())!=native||(out.motion.Get()==src[1].Get())!=native)return false;
    ComPtr<ID3D11ComputeShader> actualShader;c->CSGetShader(actualShader.GetAddressOf(),nullptr,nullptr);
    if(actualShader.Get()!=savedShader)return false;
    for(unsigned i=0;i<2;++i){
        ComPtr<ID3D11ShaderResourceView> read;ComPtr<ID3D11UnorderedAccessView> write;
        c->CSGetShaderResources(i,1,read.GetAddressOf());c->CSGetUnorderedAccessViews(i,1,write.GetAddressOf());
        if(read.Get()!=reads[i]||write.Get()!=writes[i])return false;
    }
    c->ClearState();
    // Compare every output, both untouched input textures and both prior UAVs.
    for(unsigned role=0;role<3;++role)for(unsigned i=0;i<2;++i){
        auto* tex=role==0?(i?out.motion.Get():out.depth.Get()):role==1?src[i].Get():saved[i].Get();
        tex->GetDesc(&td);const UINT dw=role==0?ow:w,dh=role==0?oh:h;
        if(td.Width!=dw||td.Height!=dh||td.Format!=(i?DXGI_FORMAT_R16G16_FLOAT:DXGI_FORMAT_R32_FLOAT))return false;
        td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&td,nullptr,stage.GetAddressOf())))return false;
        c->CopyResource(stage.Get(),tex);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool good=m.pData&&m.RowPitch>=dw*4;
        for(UINT y=0;good&&y<dh;++y)for(UINT x=0;x<dw;++x){
            const auto j=size_t(guideSource(y,h,dh))*w+guideSource(x,w,dw);
            const auto* actual=static_cast<const unsigned char*>(m.pData)+size_t(y)*m.RowPitch+x*4;
            const void* expected=i?static_cast<const void*>(motion.data()+2*j):static_cast<const void*>(depth.data()+j);
            good&=std::memcmp(actual,expected,4)==0;
        }
        c->Unmap(stage.Get(),0);if(!good)return false;
    }
    return true;
}
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;ComPtr<ID3DBlob> code;ComPtr<ID3D11ComputeShader> shader;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    if(FAILED(D3DCompile(postGuideShader,sizeof(postGuideShader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,code.GetAddressOf(),nullptr))||!code||
       FAILED(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,shader.GetAddressOf())))return 1;
    const D3D_SHADER_MACRO defines[]={{"POST_RASTER","1"},{nullptr,nullptr}};
    ComPtr<ID3DBlob> rasterCode,guardCode;
    ComPtr<ID3D11ComputeShader> raster;
    if(FAILED(D3DCompile(guardedNrShader,sizeof(guardedNrShader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,guardCode.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(postGuideShader,sizeof(postGuideShader)-1,nullptr,defines,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,rasterCode.GetAddressOf(),nullptr))||
       FAILED(d->CreateComputeShader(rasterCode->GetBufferPointer(),rasterCode->GetBufferSize(),nullptr,raster.GetAddressOf())))return 3;
    if(!guardPixels(d.Get(),c.Get(),guardCode.Get()))return 5;
    if(!photometricPixels(d.Get(),c.Get()))return 6;
    if(!reducedPixels(d.Get(),c.Get()))return 7;
    for(float dx:{-.5f,-.25f,0.f,.25f,.5f})
        if(!run(d.Get(),c.Get(),raster.Get(),17,11,34,22,dx,-dx))return 4;
    // Keep the actual compiled shader explicit for every geometry case.
    constexpr UINT sizes[][4]={{17,11,29,19},{32,24,48,36},{1,1,9,7}};
    for(const auto& size:sizes)
        if(!run(d.Get(),c.Get(),shader.Get(),size[0],size[1],size[2],size[3]))return 1;
    // Exact same aspect; DLAA, Quality, Balanced, Performance, Ultra Performance.
    constexpr UINT displays[][4]={{64,36,64,36},{64,36,96,54},{58,29,100,50},{32,18,64,36},{32,18,96,54}};
    for(const auto& size:displays)
        if(!displayRun(d.Get(),c.Get(),shader.Get(),size[0],size[1],size[2],size[3]))return 2;
    std::puts("Post-SR guide HLSL: all depth and signed-motion pixels match CPU mapping (WARP D3D11).");return 0;
}
