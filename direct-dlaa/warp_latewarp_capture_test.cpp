#include "latewarp_capture.hpp"
#include "latewarp_hud_witness.hpp"
#include <array>
#include <cstdio>
#include <cstring>
using Microsoft::WRL::ComPtr;
using fc4direct::LatewarpCapture;
void desc(ID3D11Texture2D* t,D3D11_TEXTURE2D_DESC* d) noexcept {t->GetDesc(d);}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    D3D11_TEXTURE2D_DESC td{};td.Width=8;td.Height=8;td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
    td.Usage=D3D11_USAGE_DEFAULT;td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    std::array<ComPtr<ID3D11Texture2D>,4> t;
    const DXGI_FORMAT formats[]{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT};
    for(unsigned i=0;i<4;++i){td.Format=formats[i];td.BindFlags=D3D11_BIND_SHADER_RESOURCE|(i==0?D3D11_BIND_RENDER_TARGET:0);if(i==2)td.Width=td.Height=4;
        if(FAILED(d->CreateTexture2D(&td,nullptr,t[i].GetAddressOf())))return 1;}
    LatewarpCapture cap;using Seam=LatewarpCapture::Seam;
    auto capture=[&](unsigned frame){return cap.capture(c.Get(),t[0].Get(),t[0].Get(),t[2].Get(),t[3].Get(),frame,Seam::engineEnlarge,desc);};
    if(cap.capture(c.Get(),t[0].Get(),t[1].Get(),t[2].Get(),t[3].Get(),1,Seam::compose,desc))return 1;
    if(!capture(1)||cap.before()||cap.finish(c.Get(),t[0].Get(),2,desc))return 1;
    if(!capture(2)||capture(2)||cap.finish(c.Get(),t[0].Get(),2,desc))return 1;
    if(!capture(3)||cap.finish(c.Get(),t[1].Get(),3,desc))return 1;
    std::array<unsigned,64> before{},after{};before.fill(0xff221144);after.fill(0xff775533);
    c->UpdateSubresource(t[0].Get(),0,nullptr,before.data(),32,0);
    if(!capture(4))return 1;
    c->UpdateSubresource(t[0].Get(),0,nullptr,after.data(),32,0);
    if(!cap.finish(c.Get(),t[0].Get(),4,desc)||!cap.before()||!cap.after()||!cap.depth()||!cap.motion())return 1;
    td.Width=td.Height=8;td.Format=formats[0];td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&td,nullptr,stage.GetAddressOf())))return 1;
    for(unsigned i=0;i<2;++i){c->CopyResource(stage.Get(),i?cap.after():cap.before());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool equal=true;for(unsigned y=0;y<8;++y)equal&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,(i?after:before).data()+y*8,32)==0;
        c->Unmap(stage.Get(),0);if(!equal)return 1;}
    // Real WARP bindings and source snapshot; no claim of shader semantics.
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11ShaderResourceView> srv;ComPtr<ID3D11BlendState> blend;
    D3D11_BLEND_DESC bd{};auto& b=bd.RenderTarget[0];b.BlendEnable=TRUE;b.SrcBlend=D3D11_BLEND_ONE;
    b.DestBlend=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOp=D3D11_BLEND_OP_ADD;
    b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_INV_SRC_ALPHA;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;b.RenderTargetWriteMask=15;
    if(FAILED(d->CreateRenderTargetView(t[0].Get(),nullptr,rtv.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(t[1].Get(),nullptr,srv.GetAddressOf()))||
       FAILED(d->CreateBlendState(&bd,blend.GetAddressOf())))return 2;
    c->UpdateSubresource(t[1].Get(),0,nullptr,before.data(),32,0);
    cap.invalidate();if(!capture(5))return 3;
    c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    D3D11_VIEWPORT vp{0,0,8,8,0,1};c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
    cap.noteDraw(c.Get(),true,desc);
    if(!cap.finish(c.Get(),t[0].Get(),5,desc)||cap.tailDraws()!=1||!cap.hudSourceCandidate())return 4;
    c->CopyResource(stage.Get(),cap.hudSourceCandidate());D3D11_MAPPED_SUBRESOURCE hm{};
    if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&hm)))return 5;
    bool equal=true;for(unsigned y=0;y<8;++y)equal&=std::memcmp(static_cast<unsigned char*>(hm.pData)+y*hm.RowPitch,before.data()+y*8,32)==0;
    c->Unmap(stage.Get(),0);if(!equal)return 6;
    cap.invalidate();if(!capture(6))return 7;cap.noteDraw(c.Get(),true,desc);cap.noteDraw(c.Get(),true,desc);
    if(!cap.finish(c.Get(),t[0].Get(),6,desc)||cap.hudSourceCandidate()||cap.tailDraws()!=2)return 8;
    cap.invalidate();if(!capture(7))return 9;cap.noteDraw(c.Get(),true,desc);cap.noteOpaque();
    if(!cap.finish(c.Get(),t[0].Get(),7,desc)||cap.hudSourceCandidate()||!cap.tailOpaque())return 10;
    // Exercise real staging/readback and exact RGB algebra for both modes.
    // These CPU-authored expected bytes are not a Dunia shader qualification.
    fc4direct::LatewarpHudWitness witness;
    using Status=fc4direct::LatewarpHudWitness::Status;
    for(unsigned mode=0;mode<3;++mode){
        c->ClearState();cap.invalidate();
        std::array<unsigned,64> base{},ui{},final{};
        base.fill(0xff646464);ui.fill(mode==0?0x80323232:0x80646464);
        final.fill(0xff646464); // 50 + round(100*127/255) = 100; replace base for visible witness.
        base.fill(0xff141414);final.fill(0xff3c3c3c); // 50 + 10 = 60
        if(mode==2)final[17]=0xff000000;
        c->UpdateSubresource(t[0].Get(),0,nullptr,base.data(),32,0);
        c->UpdateSubresource(t[1].Get(),0,nullptr,ui.data(),32,0);
        if(!capture(10+mode))return 11;
        ComPtr<ID3D11BlendState> blendMode;b.SrcBlend=mode==0?D3D11_BLEND_ONE:D3D11_BLEND_SRC_ALPHA;
        if(FAILED(d->CreateBlendState(&bd,blendMode.GetAddressOf())))return 12;
        c->OMSetRenderTargets(1,rtv.GetAddressOf(),nullptr);c->OMSetBlendState(blendMode.Get(),nullptr,0xffffffffu);
        c->RSSetViewports(1,&vp);c->PSSetShaderResources(0,1,srv.GetAddressOf());
        cap.noteDraw(c.Get(),true,desc);
        c->ClearState();c->UpdateSubresource(t[0].Get(),0,nullptr,final.data(),32,0);
        if(!cap.finish(c.Get(),t[0].Get(),10+mode,desc)||!witness.begin(c.Get(),cap,10+mode))return 13;
        cap.invalidate();c->Flush();fc4direct::LatewarpHudWitness::Report report{};
        auto result=Status::pending;const auto start=GetTickCount64();
        while(result==Status::pending&&GetTickCount64()-start<2000){result=witness.poll(c.Get(),report);if(result==Status::pending)Sleep(1);}
        if(result!=(mode==2?Status::mismatch:Status::agrees)||report.pixels!=64||report.partialAlpha!=64||
           report.visibleChange!=64||report.mismatches!=(mode==2?1u:0u)||report.frame!=10+mode)return 14;
    }
    c->ClearState();cap.release();if(cap.before()||cap.after()||cap.depth()||cap.motion())return 1;
    std::puts("Latewarp same-frame private capture: identity, stale, ambiguous and pixel checks passed.");return 0;
}
