#define NOMINMAX
#include "hybrid_transport.hpp"
#include <cstdio>
#include <vector>
#include <cstring>
using Microsoft::WRL::ComPtr;
using namespace fc4direct;
namespace {
void physical(ID3D11Texture2D* t,D3D11_TEXTURE2D_DESC* d) noexcept {t->GetDesc(d);}
void barrier(ID3D12GraphicsCommandList* l,ID3D12Resource* t,D3D12_RESOURCE_STATES a,D3D12_RESOURCE_STATES b) noexcept {
    D3D12_RESOURCE_BARRIER x{};x.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    x.Transition.pResource=t;x.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    x.Transition.StateBefore=a;x.Transition.StateAfter=b;l->ResourceBarrier(1,&x);
}
HRESULT copy(void*,ID3D12GraphicsCommandList* l,const HybridTransport::Resources& r) noexcept {
    if(!r.color||!r.depth||!r.motion||!r.output||r.motion->GetDesc().Format!=DXGI_FORMAT_R16G16_FLOAT||
       r.depth->GetDesc().Format!=DXGI_FORMAT_R32_FLOAT)return E_FAIL;
    barrier(l,r.color,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COPY_SOURCE);
    barrier(l,r.output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_DEST);
    l->CopyResource(r.output,r.color);
    barrier(l,r.output,D3D12_RESOURCE_STATE_COPY_DEST,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    barrier(l,r.color,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    return S_OK;
}
// Simulate the actual intermediate dependency. Poisoning the shared
// output before pass two must not destroy the source of that pass.
struct Pair {
    ComPtr<ID3D12Resource> intermediate;
    ID3D12GraphicsCommandList* first{};
};
HRESULT produce(void* owner,ID3D12GraphicsCommandList* l,const HybridTransport::Resources& r) noexcept {
    auto& pair=*static_cast<Pair*>(owner);
    pair.first=l;
    auto* mid=pair.intermediate.Get();
    barrier(l,mid,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
    const auto hr=copy(nullptr,l,{r.color,r.depth,r.motion,mid});
    barrier(l,mid,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    return hr;
}
HRESULT consume(void* owner,ID3D12GraphicsCommandList* l,const HybridTransport::Resources& r) noexcept {
    auto& pair=*static_cast<Pair*>(owner);
    if(!pair.first||pair.first==l)return E_FAIL;
    pair.first=nullptr;
    return copy(nullptr,l,{pair.intermediate.Get(),r.depth,r.motion,r.output});
}
HRESULT warpCopy(void* owner,ID3D12GraphicsCommandList* l,const HybridTransport::WarpResources& r) noexcept {
    const auto format=owner?*static_cast<const DXGI_FORMAT*>(owner):DXGI_FORMAT_R8G8B8A8_UNORM;
    if(!r.scene||!r.ui||!r.depth||!r.motion||!r.output||
       r.scene->GetDesc().Format!=format||r.ui->GetDesc().Format!=format||
       r.depth->GetDesc().Format!=DXGI_FORMAT_R32_FLOAT||r.motion->GetDesc().Format!=DXGI_FORMAT_R16G16_FLOAT||
       r.output->GetDesc().Format!=format)return E_FAIL;
    return copy(nullptr,l,{r.scene,r.depth,r.motion,r.output});
}
HRESULT warpNoWrite(void*,ID3D12GraphicsCommandList*,const HybridTransport::WarpResources&) noexcept{return S_OK;}
HRESULT refused(void*,ID3D12GraphicsCommandList*,const HybridTransport::Resources&) noexcept{return E_FAIL;}
HRESULT noWrite(void*,ID3D12GraphicsCommandList*,const HybridTransport::Resources&) noexcept{return S_OK;}
HRESULT setup(void* owner,ID3D12GraphicsCommandList*,const HybridTransport::Resources& r) noexcept {
    if(!owner||!r.color||!r.depth||!r.motion||!r.output)return E_FAIL;
    ++*static_cast<unsigned*>(owner);return S_OK;
}
}
int main() {
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 77;
    auto* p=HybridTransport::create();if(!p)return 1;
    struct Owner{HybridTransport*& p;~Owner(){HybridTransport::destroy(p);}} guard{p};
    const auto hr=p->open(c.Get(),64,64,64,64);
    if(FAILED(hr)){std::printf("WARP transport preflight refused 0x%08lx\n",static_cast<unsigned long>(hr));return 77;}
    unsigned creates=0;
    if(FAILED(p->setup(setup,&creates))||FAILED(p->setup(setup,&creates))||creates!=2||!p->retired())return 1;
    constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
    std::array<ComPtr<ID3D11Texture2D>,4> t;
    D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=64;desc.MipLevels=desc.ArraySize=1;
    desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    for(unsigned i=0;i<4;++i){desc.Format=formats[i];if(FAILED(d->CreateTexture2D(&desc,nullptr,t[i].GetAddressOf())))return 1;}
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stage;if(FAILED(d->CreateTexture2D(&desc,nullptr,stage.GetAddressOf())))return 1;
    BackendInputs in{};in.color=t[0].Get();in.depth=t[1].Get();in.motion=t[2].Get();in.output=t[3].Get();
    in.width=in.height=64;in.mvScaleX=in.mvScaleY=64;in.frameTimeMs=16;in.physicalDesc=physical;
    auto bad=in;bad.output=bad.color;if(p->run(c.Get(),bad,copy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    bad=in;bad.width=63;if(p->run(c.Get(),bad,copy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    bad=in;bad.physicalDesc=nullptr;if(p->run(c.Get(),bad,copy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    std::vector<unsigned short> pixels(64*64*4),guide(64*64*2);
    Pair pair;
    D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC mid{};mid.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    mid.Width=mid.Height=64;mid.DepthOrArraySize=mid.MipLevels=mid.SampleDesc.Count=1;
    mid.Format=formats[0];mid.Flags=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    if(FAILED(p->device12()->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&mid,
        D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,nullptr,IID_PPV_ARGS(pair.intermediate.GetAddressOf()))))return 1;
    for(unsigned frame=0;frame<48;++frame){
        for(size_t i=0;i<pixels.size();++i)pixels[i]=static_cast<unsigned short>(0x3000+((i+frame*17)%1024));
        c->UpdateSubresource(in.color,0,nullptr,pixels.data(),64*8,0);
        c->UpdateSubresource(in.depth,0,nullptr,guide.data(),64*4,0);
        c->UpdateSubresource(in.motion,0,nullptr,guide.data(),64*4,0);
        const bool audit=frame%3==0;
        const bool split=frame%2==0;
        if(FAILED(p->run(c.Get(),in,split?produce:copy,&pair,split?consume:nullptr,audit)) ||
           !p->retired() || (audit && p->auditedPixels()!=64*64))return 1;
        c->CopyResource(stage.Get(),in.output);
        D3D11_MAPPED_SUBRESOURCE m{};if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool same=true;
        for(UINT y=0;y<64;++y)same&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,pixels.data()+y*64*4,64*8)==0;
        c->Unmap(stage.Get(),0);if(!same)return 1;
    }
    // Pass 281: deferred retirement. No CPU wait inside run(); the next run
    // (or retired()) settles the pending frame. GPU order keeps every output.
    p->setDeferredRetirement(true);
    for(unsigned frame=0;frame<24;++frame){
        for(size_t i=0;i<pixels.size();++i)pixels[i]=static_cast<unsigned short>(0x3400+((i+frame*29)%1024));
        c->UpdateSubresource(in.color,0,nullptr,pixels.data(),64*8,0);
        const bool split=frame%2==1;
        if(FAILED(p->run(c.Get(),in,split?produce:copy,&pair,split?consume:nullptr,false))||p->terminal())return 1;
        if(!p->deferredPending())return 1; // nothing waited on the CPU
        if(frame%4==3)continue; // two runs back to back: run settles the previous frame
        c->CopyResource(stage.Get(),in.output);
        D3D11_MAPPED_SUBRESOURCE m{};if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool same=true;
        for(UINT y=0;y<64;++y)same&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,pixels.data()+y*64*4,64*8)==0;
        c->Unmap(stage.Get(),0);if(!same)return 1;
    }
    if(!p->retired()||p->deferredPending())return 1;
    if(FAILED(p->run(c.Get(),in,copy,&pair,nullptr,true))||p->deferredPending()||p->auditedPixels()!=64*64)return 1; // audit stays synchronous
    p->setDeferredRetirement(false);
    std::puts("hybrid transport deferred retirement passed");
    if(FAILED(p->setup(setup,&creates))||creates!=3||!p->retired())return 1;
    // Display-format warp shares the SAME D3D12 device/queue/fences;
    // synthetic copy only, no SDK or latency claim.
    auto* originalDevice=p->device12();
    constexpr DXGI_FORMAT wf[]{DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_R8G8B8A8_UNORM,
        DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R8G8B8A8_UNORM};
    std::array<ComPtr<ID3D11Texture2D>,5> wt;
    D3D11_TEXTURE2D_DESC wd{};wd.Width=wd.Height=64;wd.MipLevels=wd.ArraySize=wd.SampleDesc.Count=1;
    wd.Usage=D3D11_USAGE_DEFAULT;wd.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    for(unsigned i=0;i<5;++i){wd.Format=wf[i];if(FAILED(d->CreateTexture2D(&wd,nullptr,wt[i].GetAddressOf())))return 1;}
    wd.Usage=D3D11_USAGE_STAGING;wd.BindFlags=0;wd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> warpRead;if(FAILED(d->CreateTexture2D(&wd,nullptr,warpRead.GetAddressOf())))return 1;
    fc4warp::Inputs<ID3D11Texture2D> wi{wt[0].Get(),wt[1].Get(),wt[2].Get(),wt[3].Get(),wt[4].Get(),
        nullptr,nullptr,nullptr,nullptr,64,64,1,fc4warp::DepthConvention::reverseZ};
    std::vector<unsigned> rgba(64*64);
    if(p->prepareWarp(c.Get(),63,64)!=E_INVALIDARG||FAILED(p->prepareWarp(c.Get(),64,64))||
       p->device12()!=originalDevice||p->resize(c.Get(),65,67,65,67)!=E_INVALIDARG)return 1;
    auto wrong=wi;wrong.output=wi.scene;
    if(p->runWarp(c.Get(),wrong,warpCopy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    for(unsigned frame=0;frame<2;++frame){
        for(size_t i=0;i<rgba.size();++i)rgba[i]=0xff000000u|unsigned((i*179+frame*313)&0xffffffu);
        c->UpdateSubresource(wi.scene,0,nullptr,rgba.data(),64*4,0);
        c->UpdateSubresource(wi.ui,0,nullptr,rgba.data(),64*4,0);
        c->UpdateSubresource(wi.depth,0,nullptr,guide.data(),64*4,0);
        c->UpdateSubresource(wi.motion,0,nullptr,guide.data(),64*4,0);
        wi.frame=frame+1;
        if(FAILED(p->runWarp(c.Get(),wi,warpCopy,nullptr))||!p->retired())return 1;
        c->CopyResource(warpRead.Get(),wi.output);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(warpRead.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool same=true;for(unsigned y=0;y<64;++y)same&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,rgba.data()+y*64,64*4)==0;
        c->Unmap(warpRead.Get(),0);if(!same)return 1;
        if(FAILED(p->run(c.Get(),in,copy,nullptr)))return 1; // SR path still works on same serials
    }
    // Real GPU queue dependencies, same private device. No CPU wait in
    // submitWarp. Only the fixture maps/reads to verify retired pixels.
    for(unsigned frame=0;frame<3;++frame){
        for(size_t i=0;i<rgba.size();++i)rgba[i]=0xff000000u|unsigned((i*197+frame*347)&0xffffffu);
        c->UpdateSubresource(wi.scene,0,nullptr,rgba.data(),64*4,0);
        wi.frame=frame+3;
        if(FAILED(p->submitWarp(c.Get(),wi,warpCopy,nullptr)))return 1;
        // Slot remains logically owned until poll, even if GPU completed.
        if(p->retired()||p->resize(c.Get(),65,67,65,67)!=E_INVALIDARG)return 1;
        if(FAILED(p->run(c.Get(),in,copy,nullptr)))return 1; // ordered SR can use its own storage
        if(p->pollWarp()!=S_OK||!p->retired())return 1;
        c->CopyResource(warpRead.Get(),wi.output);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(warpRead.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool same=true;for(unsigned y=0;y<64;++y)same&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,rgba.data()+y*64,64*4)==0;
        c->Unmap(warpRead.Get(),0);if(!same)return 1;
    }
    // A recorder claiming success without writing must return the NEW
    // seeded poison, not the previous frame's valid shared output.
    rgba.assign(64*64,0x13579bdfu);wi.frame=6;
    c->UpdateSubresource(wi.output,0,nullptr,rgba.data(),64*4,0);
    if(FAILED(p->submitWarp(c.Get(),wi,warpNoWrite,nullptr,true))||
       FAILED(p->run(c.Get(),in,copy,nullptr))||p->pollWarp()!=S_OK)return 1;
    c->CopyResource(warpRead.Get(),wi.output);D3D11_MAPPED_SUBRESOURCE seedMap{};
    if(FAILED(c->Map(warpRead.Get(),0,D3D11_MAP_READ,0,&seedMap)))return 1;
    bool seedMatch=true;for(unsigned y=0;y<64;++y)seedMatch&=std::memcmp(static_cast<unsigned char*>(seedMap.pData)+y*seedMap.RowPitch,rgba.data()+y*64,64*4)==0;
    c->Unmap(warpRead.Get(),0);if(!seedMatch)return 1;
    if(!p->releaseWarp()||!p->retired())return 1;
    // New isolated FP16 transport: preserve positive highlights above 1
    // and signed scRGB-like values bit-for-bit, not an NGX inference test.
    DXGI_FORMAT hdr=DXGI_FORMAT_R16G16B16A16_FLOAT;
    if(FAILED(p->prepareWarp(c.Get(),64,64,hdr))||p->warpColorFormat()!=hdr||
       p->prepareWarp(c.Get(),64,64)!=E_INVALIDARG||p->device12()!=originalDevice||
       p->runWarp(c.Get(),wi,warpCopy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    std::array<ComPtr<ID3D11Texture2D>,3> ht;
    wd.Usage=D3D11_USAGE_DEFAULT;wd.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;wd.CPUAccessFlags=0;wd.Format=hdr;
    for(auto& v:ht)if(FAILED(d->CreateTexture2D(&wd,nullptr,v.GetAddressOf())))return 1;
    auto hi=wi;hi.scene=ht[0].Get();hi.ui=ht[1].Get();hi.output=ht[2].Get();
    std::vector<unsigned short> hdrPixels(64*64*4),hdrZero(64*64*4,0),hdrPoison(64*64*4,0x7e00);
    for(size_t i=0;i<hdrPixels.size();i+=4){hdrPixels[i]=0x4000;hdrPixels[i+1]=0x4400;hdrPixels[i+2]=0xb800;hdrPixels[i+3]=0x3c00;}
    c->UpdateSubresource(hi.scene,0,nullptr,hdrPixels.data(),64*8,0);
    c->UpdateSubresource(hi.ui,0,nullptr,hdrZero.data(),64*8,0);
    for(unsigned mode=0;mode<2;++mode){
        c->UpdateSubresource(hi.output,0,nullptr,hdrPoison.data(),64*8,0);
        hi.frame=6+mode;
        const auto result=mode?p->submitWarp(c.Get(),hi,warpCopy,&hdr):p->runWarp(c.Get(),hi,warpCopy,&hdr);
        if(FAILED(result)||FAILED(p->run(c.Get(),in,copy,nullptr))||p->pollWarp()!=S_OK||!p->retired())return 1;
        c->CopyResource(stage.Get(),hi.output);D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(stage.Get(),0,D3D11_MAP_READ,0,&m)))return 1;
        bool same=true;for(UINT y=0;y<64;++y)same&=std::memcmp(static_cast<unsigned char*>(m.pData)+y*m.RowPitch,hdrPixels.data()+y*64*4,64*8)==0;
        c->Unmap(stage.Get(),0);if(!same)return 1;
    }
    if(!p->releaseWarp()||p->warpColorFormat()!=DXGI_FORMAT_UNKNOWN||!p->retired())return 1;
    if(p->resize(c.Get(),0,64,64,64)!=E_INVALIDARG||!p->retired())return 1;
    if(FAILED(p->resize(c.Get(),65,67,65,67))||p->device12()!=originalDevice||!p->retired())return 1;
    if(p->run(c.Get(),in,copy,nullptr)!=E_INVALIDARG||p->terminal())return 1;
    if(FAILED(p->resize(c.Get(),64,64,64,64))||p->device12()!=originalDevice||!p->retired())return 1;
    if(FAILED(p->setup(setup,&creates))||creates!=4||FAILED(p->run(c.Get(),in,copy,nullptr)))return 1;
    // A claimed successful second stage that leaves poison must never publish.
    if(SUCCEEDED(p->run(c.Get(),in,noWrite,nullptr,noWrite,true))||p->auditedPixels()!=0||!p->terminal()||
       SUCCEEDED(p->resize(c.Get(),65,67,65,67))||SUCCEEDED(p->run(c.Get(),in,copy,nullptr)))return 1;
    std::puts("Hybrid BackendInputs: 48 single/split pixel-exact roundtrips, resize/recreate, admission and terminal refusal passed; no NGX.");
    return 0;
}
