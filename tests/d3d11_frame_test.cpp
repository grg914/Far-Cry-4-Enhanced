#include "d3d11_frame.hpp"
#include "dunia_jitter_draw.hpp"
#include "../native-runtime/scoped_viewport_jitter.hpp"
#include "../native-runtime/geometry_stage_links.hpp"
#include <string>
#include "../native-runtime/native_upload_mirror.hpp"
#include "../native-runtime/native_geometry_frame.hpp"
#include "../native-runtime/pass_trace.hpp"
#include <d3dcompiler.h>
#include <cassert>
#include <cstring>
#include <cmath>
#include <utility>
using namespace fc4;
using R=sl::Result;
static ID3D11Texture2D* expected[4]{};
static unsigned evaluated{},tagged{};
static bool failEval{},expectReconstructedMotion{};
static ComPtr<ID3D11Texture2D> observedMotion;
struct Token:sl::FrameToken{uint32_t n{};operator uint32_t()const override{return n;}};
static Token tok;
static R init(const sl::Preferences&,uint64_t){return R::eOk;}
static R shutdown(){return R::eOk;}
static R device(void*){return R::eOk;}
static R supported(sl::Feature,const sl::AdapterInfo&){return R::eOk;}
static R upgrade(void**){return R::eOk;}
static R optimal(const sl::DLSSOptions& o,sl::DLSSOptimalSettings& s){s.optimalRenderWidth=o.mode==sl::DLSSMode::eDLAA?o.outputWidth:o.outputWidth*2/3;s.optimalRenderHeight=o.mode==sl::DLSSMode::eDLAA?o.outputHeight:o.outputHeight*2/3;return R::eOk;}
static R options(const sl::ViewportHandle&,const sl::DLSSOptions&){return R::eOk;}
static R feature(sl::Feature,const char* name,void*& f){
    if(!std::strcmp(name,"slDLSSGetOptimalSettings"))f=reinterpret_cast<void*>(optimal);
    else if(!std::strcmp(name,"slDLSSSetOptions"))f=reinterpret_cast<void*>(options);
    else return R::eErrorFeatureMissing;return R::eOk;
}
static R token(sl::FrameToken*& t,const uint32_t* i){tok.n=*i;t=&tok;return R::eOk;}
static R constants(const sl::Constants&,const sl::FrameToken&,const sl::ViewportHandle&){return R::eOk;}
static R tag(const sl::FrameToken&,const sl::ViewportHandle&,const sl::ResourceTag* tags,uint32_t n,sl::CommandBuffer* c){
    assert(c&&n==4);for(unsigned i=0;i<4;++i){
        if(i==3&&expectReconstructedMotion){
            auto* motion=static_cast<ID3D11Texture2D*>(tags[i].resource->native);assert(motion&&motion!=expected[i]);
            D3D11_TEXTURE2D_DESC desc{};motion->GetDesc(&desc);assert(desc.Format==DXGI_FORMAT_R16G16_FLOAT);
            if(observedMotion)assert(observedMotion.Get()==motion);else observedMotion=motion;
        }else assert(tags[i].resource->native==expected[i]);
    }
    ++tagged;return R::eOk;
}
static R evaluate(sl::Feature f,const sl::FrameToken&,const sl::BaseStructure**,uint32_t,sl::CommandBuffer* c){
    assert(f==sl::kFeatureDLSS);++evaluated;
    auto ctx=reinterpret_cast<ID3D11DeviceContext*>(c);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    ComPtr<ID3D11Device> d;ctx->GetDevice(d.GetAddressOf());
    ComPtr<ID3D11RenderTargetView> view;assert(SUCCEEDED(d->CreateRenderTargetView(expected[1],nullptr,view.GetAddressOf())));
    const float pixel[]{failEval?0.f:1.f,0.f,0.f,1.f};ctx->ClearRenderTargetView(view.Get(),pixel);
    return failEval?R::eErrorNGXFailed:R::eOk;
}
static R release(sl::Feature,const sl::ViewportHandle&){return R::eOk;}
// Backend contract fault injection: no real SDK calls or GPU evaluation.
struct BrokenFrameSession final : FrameSession {
    unsigned mode{};bool invalidated{},earlyPublishAccepted{};
    bool preparedSettings(sl::DLSSOptimalSettings&) const noexcept override{return false;}
    bool nativeResolutionMode() const noexcept override{return false;}
    bool historyResetRequired() const noexcept override{return invalidated;}
    void invalidateHistory() noexcept override{invalidated=true;}
    bool currentEvaluatedFrame(uint32_t) const noexcept override{return false;}
    Reply render(const Frame& frame,const FrameHooks& hooks) override {
        if(mode==0)return {Outcome::rendered}; // no callbacks
        if(mode==1){earlyPublishAccepted=hooks.publish(hooks.user);return {Outcome::rendered};}
        if(!hooks.save(hooks.user))return {Outcome::api_failure};
        static_cast<ID3D11DeviceContext*>(frame.context)->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        if(mode==2)return {Outcome::api_failure}; // forgotten restore
        if(mode==3){earlyPublishAccepted=hooks.publish(hooks.user);return {Outcome::rendered};}
        hooks.restore(hooks.user);
        if(mode==4)return {Outcome::rendered}; // forgotten publish
        hooks.restore(hooks.user); // duplicate restore poisons publication
        earlyPublishAccepted=hooks.publish(hooks.user);return {Outcome::rendered};
    }
};
static ComPtr<ID3D11Texture2D> texture(ID3D11Device* d,DXGI_FORMAT format,UINT w=64,UINT h=36){
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=1;desc.ArraySize=1;
    desc.Format=format;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> t;assert(SUCCEEDED(d->CreateTexture2D(&desc,nullptr,t.GetAddressOf())));return t;
}
static void checkPixel(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* texture,UINT16 red){
    D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> staging;assert(SUCCEEDED(d->CreateTexture2D(&desc,nullptr,staging.GetAddressOf())));
    c->CopyResource(staging.Get(),texture);
    D3D11_MAPPED_SUBRESOURCE mapped{};assert(SUCCEEDED(c->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
    UINT16 pixel[4]{};std::memcpy(pixel,mapped.pData,sizeof(pixel));c->Unmap(staging.Get(),0);
    assert(pixel[0]==red&&pixel[1]==0&&pixel[2]==0&&pixel[3]==0x3c00);
}
static void checkRasterJitter(ID3D11Device* d,ID3D11DeviceContext* c){
    // Synthetic geometry with exact audited matrix/offset storage. A true
    // raster edge starts at x=32.25 and shifts to x=32.625. Pixel x=32
    // is covered before and uncovered after the +.375 pixel shift.
    constexpr UINT w=64,h=36;
    sl::float4x4 id{},projection{},inverse{};
    id[0]={1,0,0,0};id[1]={0,1,0,0};id[2]={0,0,1,0};id[3]={0,0,0,1};
    projection[0]={1,0,0,0};projection[1]={float(w)/h,0,0,0};
    projection[1]={0,float(w)/h,0,0};
    projection[2]={0,0,.1f/7999.9f,-1};projection[3]={0,0,.1f*8000.f/7999.9f,0};
    assert(invertMatrix(projection,inverse));
    std::array<float,240> words{}; // full 960-byte allocation; retain tail
    auto put=[&](unsigned offset,const sl::float4x4& m){
        for(unsigned i=0;i<4;++i){const auto q=m[i];words[offset/4+i]=q.x;words[offset/4+4+i]=q.y;words[offset/4+8+i]=q.z;words[offset/4+12+i]=q.w;}
    };
    put(352,inverse);put(416,id);put(480,projection);put(560,id);put(704,projection);put(768,projection);
    words[208]=w;words[209]=h;words[210]=1.f/w;words[211]=1.f/h;words[239]=7.f;
    D3D11_BUFFER_DESC bd{};bd.ByteWidth=sizeof(words);bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    bd.Usage=D3D11_USAGE_DYNAMIC;bd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    D3D11_SUBRESOURCE_DATA init{words.data(),0,0};ComPtr<ID3D11Buffer> cb;
    assert(SUCCEEDED(d->CreateBuffer(&bd,&init,cb.GetAddressOf())));
    const char* shader=R"(
cbuffer Camera : register(b0) {
    column_major float4x4 ViewRotProjection:packoffset(c44);
    float2 Offset:packoffset(c53);
    float Tail:packoffset(c59.w);
};
float4 vs(uint i:SV_VertexID):SV_Position {
    float x=i==2?1.0:0.0078125;
    float y=i==0?-1.0:1.0;
    return mul(float4(x,y*(36.0/64.0),-1,1),ViewRotProjection);
}
float4 ps(float4 p:SV_Position):SV_Target {
    return float4(1.0,Offset.x, p.x-Offset.x,Tail);
}
)";
    ComPtr<ID3DBlob> vcode,pcode;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    assert(SUCCEEDED(D3DCompile(shader,std::strlen(shader),nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,vcode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(shader,std::strlen(shader),nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,pcode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateVertexShader(vcode->GetBufferPointer(),vcode->GetBufferSize(),nullptr,vs.GetAddressOf())));
    assert(SUCCEEDED(d->CreatePixelShader(pcode->GetBufferPointer(),pcode->GetBufferSize(),nullptr,ps.GetAddressOf())));
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;td.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> target,read,depth;ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11DepthStencilView> dsv;
    assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,target.GetAddressOf())));
    assert(SUCCEEDED(d->CreateRenderTargetView(target.Get(),nullptr,rtv.GetAddressOf())));
    td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;td.BindFlags=0;
    assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())));
    td.Usage=D3D11_USAGE_DEFAULT;td.CPUAccessFlags=0;td.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;td.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,depth.GetAddressOf())));
    assert(SUCCEEDED(d->CreateDepthStencilView(depth.Get(),nullptr,dsv.GetAddressOf())));
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> raster;assert(SUCCEEDED(d->CreateRasterizerState(&rd,raster.GetAddressOf())));
    D3D11_DEPTH_STENCIL_DESC dd{};dd.DepthEnable=FALSE;dd.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;dd.DepthFunc=D3D11_COMPARISON_ALWAYS;
    ComPtr<ID3D11DepthStencilState> depthState;assert(SUCCEEDED(d->CreateDepthStencilState(&dd,depthState.GetAddressOf())));
    c->ClearState();D3D11_VIEWPORT vp{0,0,float(w),float(h),0,1};
    c->RSSetViewports(1,&vp);c->RSSetState(raster.Get());c->OMSetDepthStencilState(depthState.Get(),0);
    auto* out=rtv.Get();c->OMSetRenderTargets(1,&out,dsv.Get());
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    auto* original=cb.Get();c->VSSetConstantBuffers(0,1,&original);c->PSSetConstantBuffers(0,1,&original);
    auto clear=[&](){const float zero[4]{};c->ClearRenderTargetView(rtv.Get(),zero);};
    auto pixels=[&](bool jittered,float tail=7.f){
        c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(m.pData)+4*m.RowPitch);
        assert(row[32*4]==(jittered?0.f:1.f));
        assert(row[33*4]==1.f&&row[33*4+1]==(jittered?.375f:0.f)&&row[33*4+3]==tail);
        assert(std::abs(row[33*4+2]-(33.5f-(jittered?.375f:0.f)))<.0001f);
        c->Unmap(read.Get(),0);
    };
    clear();c->Draw(3,0);pixels(false);
    // Actual 1x raster output: bit one and an entirely zero sample mask
    // cannot overwrite color. Bit zero enables the ordinary draw again.
    for(UINT mask:{0u,2u}){
        clear();c->OMSetBlendState(nullptr,nullptr,mask);c->Draw(3,0);
        c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(mapped.pData)+4*mapped.RowPitch);
        assert(row[33*4]==0.f&&row[33*4+1]==0.f&&row[33*4+2]==0.f&&row[33*4+3]==0.f);
        c->Unmap(read.Get(),0);
    }
    c->OMSetBlendState(nullptr,nullptr,1u);clear();c->Draw(3,0);pixels(false);
    c->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    // A native witness is not a jitter submission. The explicit zero
    // mode seals only the observed depth, never allows nonzero offsets.
    fc4native::NativeGeometryFrame nativeWitness;
    FC4NativeCombinedGeometry zero{};zero.unjitteredEvaluationOnly=TRUE;
    zero.begin=[](void*,UINT64,UINT,UINT,float* j) noexcept -> HRESULT {j[0]=j[1]=0;return S_OK;};
    zero.seal=[](void*,UINT64,ID3D11Resource*,UINT64 count,const float* j) noexcept -> HRESULT {return count==1&&j[0]==0&&j[1]==0?S_OK:S_FALSE;};
    assert(nativeWitness.begin(zero,1,w,h)&&nativeWitness.observeNative(dsv.Get()));
    assert(nativeWitness.seal(zero,1,depth.Get())&&nativeWitness.ready());
    nativeWitness.reset();assert(nativeWitness.begin(zero,2,w,h));
    nativeWitness.submitted(true,true);assert(nativeWitness.rejected());
    nativeWitness.reset();zero.begin=[](void*,UINT64,UINT,UINT,float* j) noexcept -> HRESULT {j[0]=.25f;j[1]=0;return S_OK;};
    assert(!nativeWitness.begin(zero,3,w,h)&&nativeWitness.rejected());
    DuniaJitterDraw jitter;assert(jitter.initialize(c,sizeof(words))==S_OK);
    assert(jitter.prepare(cb.Get(),words.data(),sizeof(words),vs.Get(),ps.Get(),dsv.Get(),w,h,1,{.375f,0},true)==S_OK);
    auto draw=[](void* p) noexcept {static_cast<ID3D11DeviceContext*>(p)->Draw(3,0);};
    // Alternative post-transform jitter: same raster edge without editing
    // any shader constants. Pixel coordinates are not compensated yet.
    auto viewportPixels=[&](){
        c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(m.pData)+4*m.RowPitch);
        assert(row[32*4]==0.f&&row[33*4]==1.f);
        assert(row[33*4+1]==0.f&&row[33*4+2]==33.5f&&row[33*4+3]==7.f);
        c->Unmap(read.Get(),0);
    };
    bool viewportSubmitted=false;
    auto markViewport=[](void* p) noexcept {*static_cast<bool*>(p)=true;};
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true)==S_OK&&!viewportSubmitted);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,false,markViewport,&viewportSubmitted)==E_INVALIDARG&&!viewportSubmitted);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.75f,0,true,markViewport,&viewportSubmitted)==E_INVALIDARG&&!viewportSubmitted);
    D3D11_VIEWPORT vpList[3]{vp,vp,{}};
    c->RSSetViewports(3,vpList);
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c)==S_OK);viewportPixels();
    D3D11_VIEWPORT restoredVp[3]{};UINT vpCount=3;c->RSGetViewports(&vpCount,restoredVp);
    assert(vpCount==3&&!std::memcmp(restoredVp,vpList,sizeof(vpList)));
    // Empty implicit scissors do not require a shader routing proof.
    // Preserve all native fields, including legal nondefault depth ranges.
    D3D11_VIEWPORT emptySlots[3]{vp,{3.25f,2.f,0.f,float(h),.125f,.75f},
        {1.f,4.5f,float(w),0.f,0.f,1.f}};
    assert(fc4native::emptyRasterViewport(emptySlots[1])&&fc4native::emptyRasterViewport(emptySlots[2]));
    auto invalidEmpty=emptySlots[1];invalidEmpty.MaxDepth=2.f;
    assert(!fc4native::emptyRasterViewport(invalidEmpty));
    auto activeSlot=emptySlots[1];activeSlot.Width=1.f;
    assert(!fc4native::emptyRasterViewport(activeSlot));
    c->RSSetViewports(3,emptySlots);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true)==S_OK&&!viewportSubmitted);
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c)==S_OK);viewportPixels();
    vpCount=3;c->RSGetViewports(&vpCount,restoredVp);
    assert(vpCount==3&&!std::memcmp(restoredVp,emptySlots,sizeof(emptySlots)));
    vpList[1].Width=float(w)/2;c->RSSetViewports(3,vpList);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted)==E_INVALIDARG&&!viewportSubmitted);
    assert(fc4native::reflectViewportIndexOutput(vcode->GetBufferPointer(),vcode->GetBufferSize())==fc4native::ViewportIndexOutput::absent);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,vs.Get())==S_OK&&!viewportSubmitted);
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c,false,vs.Get())==S_OK);viewportPixels();
    vpCount=3;c->RSGetViewports(&vpCount,restoredVp);
    assert(vpCount==3&&!std::memcmp(restoredVp,vpList,sizeof(vpList)));
    // A proof is specific to the currently bound VS, not the prior draw.
    c->VSSetShader(nullptr,nullptr,0);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,false,vs.Get())==E_INVALIDARG&&!viewportSubmitted);
    c->VSSetShader(vs.Get(),nullptr,0);
    std::swap(vpList[0],vpList[1]);c->RSSetViewports(3,vpList);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,false,vs.Get())==E_INVALIDARG&&!viewportSubmitted);
    c->RSSetViewports(1,&vp);
    clear();c->Draw(3,0);pixels(false);
    assert(jitter.draw(2,draw,c)==E_INVALIDARG);
    clear();assert(jitter.draw(1,draw,c)==S_OK);pixels(true);
    ComPtr<ID3D11Buffer> a,b;c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    // Deliberate reentrant adapter misuse during a synchronous draw:
    // nested operations must not clear or replace the outer saved binding.
    struct ReentrantProjection {
        DuniaJitterDraw* jitter;ID3D11DeviceContext* c;ID3D11Buffer* source;
        const float* words;UINT bytes;ID3D11VertexShader* vs;ID3D11PixelShader* ps;
        ID3D11DepthStencilView* depth;UINT w,h;unsigned calls{};
    } reentry{&jitter,c,cb.Get(),words.data(),sizeof(words),vs.Get(),ps.Get(),dsv.Get(),w,h};
    const auto reentrantDraw=[](void* p) noexcept {
        auto& r=*static_cast<ReentrantProjection*>(p);++r.calls;
        r.jitter->invalidate();
        const auto forbidden=[](void*) noexcept {assert(false);};
        assert(r.jitter->draw(1,forbidden,nullptr)==E_UNEXPECTED);
        assert(r.jitter->prepare(r.source,r.words,r.bytes,r.vs,r.ps,r.depth,r.w,r.h,2,{.25f,0},true)==E_UNEXPECTED);
        assert(r.jitter->drawFromUpload(r.c,nullptr,r.source,r.vs,r.ps,r.depth,r.w,r.h,{.25f,0},true,forbidden,nullptr)==E_UNEXPECTED);
        r.c->Draw(3,0);
    };
    clear();assert(jitter.draw(1,reentrantDraw,&reentry)==S_OK&&reentry.calls==1);pixels(true);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    clear();assert(jitter.draw(1,draw,c)==S_OK);pixels(true);
    // Zero-offset nested viewport submissions previously passed the layout
    // checks. The outer viewport and native draw must remain unchanged.
    struct ReentrantViewport {ID3D11DeviceContext* c;ID3D11DepthStencilView* depth;UINT w,h;unsigned calls{};} rv{c,dsv.Get(),w,h};
    const auto nestedViewport=[](void* p) noexcept {
        auto& r=*static_cast<ReentrantViewport*>(p);++r.calls;
        const auto forbidden=[](void*) noexcept {assert(false);};
        assert(fc4native::scopedViewportJitter(r.c,r.depth,r.w,r.h,0,0,true,forbidden,nullptr)==E_UNEXPECTED);
        r.c->Draw(3,0);
    };
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,0,0,true,nestedViewport,&rv)==S_OK&&rv.calls==1);pixels(false);
    vpCount=3;c->RSGetViewports(&vpCount,restoredVp);assert(vpCount==1&&!std::memcmp(restoredVp,&vp,sizeof(vp)));
    clear();c->Draw(3,0);pixels(false);
    jitter.invalidate();assert(jitter.draw(1,draw,c)==E_INVALIDARG);
    // Oversized geometry intersects all clip planes. Unlike shifting
    // the viewport, shifting its projection retains the integer scissor.
    {
        constexpr char edgeVS[]=R"(
cbuffer Camera : register(b0) { column_major float4x4 ViewRotProjection:packoffset(c44); };
float4 main(uint i:SV_VertexID):SV_Position {
    float x=i==2?8.0:-4.0;
    float y=i==1?8.0:-4.0;
    return mul(float4(x,y*(36.0/64.0),-1,1),ViewRotProjection);
})";
        ComPtr<ID3DBlob> edgeCode;ComPtr<ID3D11VertexShader> edgeVertex;
        assert(SUCCEEDED(D3DCompile(edgeVS,sizeof(edgeVS)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,edgeCode.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(d->CreateVertexShader(edgeCode->GetBufferPointer(),edgeCode->GetBufferSize(),nullptr,edgeVertex.GetAddressOf())));
        c->VSSetShader(edgeVertex.Get(),nullptr,0);
        auto fullPixels=[&](){
            c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
            assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
            for(UINT y=0;y<h;++y){
                const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch);
                for(UINT x=0;x<w;++x)assert(row[x*4]==1.f);
            }
            c->Unmap(read.Get(),0);
        };
        clear();c->Draw(3,0);fullPixels();
        DuniaJitterDraw edgeJitter;
        assert(edgeJitter.initialize(c,927)==E_INVALIDARG);
        assert(edgeJitter.initialize(c,sizeof(words))==S_OK);
        assert(edgeJitter.initialize(c,sizeof(words))==E_INVALIDARG);
        UINT64 edgeEpoch=0;
        for(float x:{-.375f,.375f})for(float y:{-.375f,.375f}){
            ++edgeEpoch;
            assert(edgeJitter.prepare(cb.Get(),words.data(),sizeof(words),edgeVertex.Get(),ps.Get(),dsv.Get(),w,h,edgeEpoch,{x,y},true)==S_OK);
            clear();assert(edgeJitter.draw(edgeEpoch,draw,c)==S_OK);fullPixels();
            UINT count=1;D3D11_VIEWPORT unchanged{};c->RSGetViewports(&count,&unchanged);
            assert(count==1&&!std::memcmp(&unchanged,&vp,sizeof(vp)));
        }
        c->VSSetShader(vs.Get(),nullptr,0);
    }
    // Real Map/Unmap upload -> exact mirror ABI -> scoped GPU jitter.
    fc4native::NativeUploadMirror mirror;assert(mirror.watch(cb.Get()));
    static fc4native::NativeUploadMirror* activeMirror=nullptr;activeMirror=&mirror;
    auto reader=[](ID3D11DeviceContext*,ID3D11Buffer* b,float* p,UINT n,UINT64* e) noexcept -> HRESULT {
        return activeMirror&&activeMirror->read(b,p,n,e)?S_OK:S_FALSE;
    };
    // x64 Windows has a single calling convention.
    DuniaJitterDraw linked;assert(linked.initialize(c,sizeof(words))==S_OK);
    auto apply=[&](sl::float2 offset,bool proof,bool viewportZero=false){return linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,offset,proof,draw,c,viewportZero);};
    assert(apply({.375f,0},true)==E_INVALIDARG);
    D3D11_MAPPED_SUBRESOURCE map{};
    assert(c->Map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)==S_OK);
    mirror.map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,&map,true);std::memcpy(map.pData,words.data(),sizeof(words));
    mirror.beforeUnmap(cb.Get(),0,true);c->Unmap(cb.Get(),0);mirror.afterUnmap(cb.Get(),0,true);
    assert(apply({.375f,0},false)==E_INVALIDARG);
    // Native preflight validates fresh bytes/raster without issuing the
    // supplied callback or changing bindings. Same generation must upload
    // real scratch constants on the following actual submission.
    bool submitted=false;
    auto forbidden=[](void* p) noexcept {*static_cast<bool*>(p)=true;};
    clear();assert(linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,forbidden,&submitted,false,false,true)==S_OK&&!submitted);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    c->Draw(3,0);pixels(false);
    const auto preflightAudit=linked.lastPatchAudit();
    assert(preflightAudit.allowed&&preflightAudit.epoch);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    const auto submittedAudit=linked.lastPatchAudit();
    assert(submittedAudit.allowed&&submittedAudit.epoch==preflightAudit.epoch&&submittedAudit.changed==preflightAudit.changed);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    assert(linked.lastPatchAudit().allowed&&linked.lastPatchAudit().changed==submittedAudit.changed);
    assert(apply({.25f,0},true)==E_INVALIDARG);
    assert(!linked.lastPatchAudit().epoch&&!linked.lastPatchAudit().allowed);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    assert(linked.lastPatchAudit().epoch==submittedAudit.epoch&&linked.lastPatchAudit().allowed);
    // A bound stream-output target blocks both preflight and submission
    // even on the VS route and with an already cached scratch generation.
    D3D11_BUFFER_DESC streamDesc{};streamDesc.ByteWidth=256;streamDesc.BindFlags=D3D11_BIND_STREAM_OUTPUT;
    ComPtr<ID3D11Buffer> jitterStream;
    assert(SUCCEEDED(d->CreateBuffer(&streamDesc,nullptr,jitterStream.GetAddressOf())));
    auto* streamRaw=jitterStream.Get();UINT streamOffset=0;
    c->SOSetTargets(1,&streamRaw,&streamOffset);
    assert(!fc4native::noRasterStreamOutput(c));
    submitted=false;
    assert(linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,forbidden,&submitted)==E_INVALIDARG&&!submitted);
    assert(linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,forbidden,&submitted,false,false,true)==E_INVALIDARG&&!submitted);
    ComPtr<ID3D11Buffer> observedStream;c->SOGetTargets(1,observedStream.GetAddressOf());
    assert(observedStream.Get()==streamRaw);
    c->SOSetTargets(0,nullptr,nullptr);
    assert(fc4native::noRasterStreamOutput(c));
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    // A second independently approved PS consumes the same patched bytes.
    // Reuse the upload generation without requiring an extra Map.
    ComPtr<ID3D11PixelShader> otherPs;
    assert(SUCCEEDED(d->CreatePixelShader(pcode->GetBufferPointer(),pcode->GetBufferSize(),nullptr,otherPs.GetAddressOf())));
    c->PSSetShader(otherPs.Get(),nullptr,0);
    clear();assert(linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),otherPs.Get(),dsv.Get(),w,h,{.375f,0},true,draw,c)==S_OK);pixels(true);
    c->PSSetShader(ps.Get(),nullptr,0);
    // Reuse the same zero-area secondary viewport contract as the
    // viewport translation route, including origin and depth interval.
    c->RSSetViewports(3,emptySlots);
    submitted=false;
    assert(linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,forbidden,&submitted,false,false,true)==S_OK&&!submitted);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    vpCount=3;c->RSGetViewports(&vpCount,restoredVp);
    assert(vpCount==3&&!std::memcmp(restoredVp,emptySlots,sizeof(emptySlots)));
    D3D11_VIEWPORT multiple[]{vp,vp,{},{},{}};
    c->RSSetViewports(5,multiple);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    multiple[1]={0,0,32,18,0,1};c->RSSetViewports(5,multiple);
    assert(apply({.375f,0},true)==E_INVALIDARG);
    // The synthetic VS declares only SV_Position; an absent viewport-index
    // proof allows slot zero without changing the bound viewport array.
    clear();assert(apply({.375f,0},true,true)==S_OK);pixels(true);
    D3D11_VIEWPORT actual[5]{};UINT actualCount=5;c->RSGetViewports(&actualCount,actual);
    assert(actualCount==5&&actual[0].Width==vp.Width&&actual[1].Width==32);
    // No proof leakage into another draw reusing the same CPU generation.
    assert(apply({.375f,0},true)==E_INVALIDARG);
    std::swap(multiple[0],multiple[1]);c->RSSetViewports(5,multiple);
    assert(apply({.375f,0},true,true)==E_INVALIDARG);
    c->RSSetViewports(1,&vp);
    // Null-PS depth-only route: reflect the actual synthetic VS signature,
    // keep the PS buffer untouched, and require actual enabled depth writes.
    bool positionOnly=false;
    assert(fc4native::reflectViewportIndexOutput(vcode->GetBufferPointer(),vcode->GetBufferSize(),&positionOnly)==fc4native::ViewportIndexOutput::absent&&positionOnly);
    c->PSSetShader(nullptr,nullptr,0);c->OMSetRenderTargets(0,nullptr,dsv.Get());
    auto depthApply=[&](bool proof){return linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),nullptr,dsv.Get(),w,h,{.375f,0},true,draw,c,true,proof);};
    assert(depthApply(false)==E_INVALIDARG);
    assert(depthApply(true)==E_INVALIDARG); // depth disabled
    c->OMSetDepthStencilState(nullptr,0);
    assert(fc4native::depthOnlyRasterState(c,dsv.Get()));
    // A null PS cannot write color, even with a bound writable RTV.
    c->OMSetRenderTargets(1,&out,dsv.Get());c->OMSetBlendState(nullptr,nullptr,0xffffffff);
    clear();c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(depthApply(true)==S_OK);
    c->CopyResource(read.Get(),target.Get());
    D3D11_MAPPED_SUBRESOURCE nullPixelColor{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&nullPixelColor)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(nullPixelColor.pData)+y*nullPixelColor.RowPitch);
        for(UINT x=0;x<w*4;++x)assert(row[x]==0.f);
    }
    c->Unmap(read.Get(),0);
    // A bound RTV with explicit zero write mask is not a color writer.
    // Keep the original attachment and native PS state unchanged.
    D3D11_BLEND_DESC noColor{};noColor.RenderTarget[0].SrcBlend=D3D11_BLEND_ONE;
    noColor.RenderTarget[0].DestBlend=D3D11_BLEND_ZERO;noColor.RenderTarget[0].BlendOp=D3D11_BLEND_OP_ADD;
    noColor.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_ONE;
    noColor.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_ZERO;noColor.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
    ComPtr<ID3D11BlendState> noColorState;
    assert(SUCCEEDED(d->CreateBlendState(&noColor,noColorState.GetAddressOf())));
    c->OMSetBlendState(noColorState.Get(),nullptr,0xffffffff);
    assert(fc4native::depthOnlyRasterState(c,dsv.Get()));
    clear();c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(depthApply(true)==S_OK);
    ComPtr<ID3D11RenderTargetView> retainedTarget;
    c->OMGetRenderTargets(1,retainedTarget.GetAddressOf(),nullptr);assert(retainedTarget.Get()==out);
    c->CopyResource(read.Get(),target.Get());
    D3D11_MAPPED_SUBRESOURCE untouchedColor{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&untouchedColor)));
    const auto* untouchedRow=reinterpret_cast<const float*>(static_cast<const unsigned char*>(untouchedColor.pData)+4*untouchedColor.RowPitch);
    for(unsigned i=0;i<w*4;++i)assert(untouchedRow[i]==0.f);
    c->Unmap(read.Get(),0);
    c->OMSetBlendState(noColorState.Get(),nullptr,2u);
    assert(depthApply(true)==E_INVALIDARG);
    c->OMSetBlendState(nullptr,nullptr,0xffffffff);
    // The same null PS remains a nonwriter after restoring normal masks.
    assert(depthApply(true)==S_OK);
    c->OMSetRenderTargets(0,nullptr,dsv.Get());
    c->OMSetBlendState(nullptr,nullptr,0u);
    assert(depthApply(true)==E_INVALIDARG);
    c->OMSetBlendState(nullptr,nullptr,0xffffffff);
    c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(depthApply(true)==S_OK);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    // A real coverage-only PS with clip() and user varying; no color/depth
    // export. Preserve its original b0 even when the VS scratch differs.
    const char* coverage=R"(
cbuffer Camera:register(b0){column_major float4x4 M:packoffset(c44);float2 Offset:packoffset(c53);};
struct V{float4 p:SV_Position;float a:TEXCOORD0;};
V cv(uint i:SV_VertexID){V o;o.p=mul(float4(i==2?1.0:0.0078125,i==0?-.5625:.5625,-1,1),M);o.a=.25;return o;}
void cp(float a:TEXCOORD0){clip(a-Offset.x);}
void screen(float4 p:SV_Position){clip(p.x-Offset.x);}
void cp4(float4 p:SV_Position,float a:TEXCOORD0,bool facing:SV_IsFrontFace){clip(a-.125);}
void facing4(float4 p:SV_Position,float a:TEXCOORD0,bool facing:SV_IsFrontFace){clip(facing?a:-a);}
void screen4(float4 p:SV_Position,float a:TEXCOORD0,bool facing:SV_IsFrontFace){clip(p.x+a);}
struct C{float4 p:SV_Position;float dist:SV_ClipDistance0;};
C clipv(uint i:SV_VertexID){C o;o.p=mul(float4(float(i),0,-1,1),M);o.dist=Offset.x;return o;}
)";
    ComPtr<ID3DBlob> cvb,cpb,screenb;ComPtr<ID3D11VertexShader> cv;ComPtr<ID3D11PixelShader> cp;
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"cv","vs_5_0",0,0,cvb.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"cp","ps_5_0",0,0,cpb.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"screen","ps_5_0",0,0,screenb.GetAddressOf(),nullptr)));
    bool ordinaryVaryings=false,solePosition=true;
    assert(fc4native::reflectViewportIndexOutput(cvb->GetBufferPointer(),cvb->GetBufferSize(),&solePosition,&ordinaryVaryings)==fc4native::ViewportIndexOutput::absent&&!solePosition&&ordinaryVaryings);
    ComPtr<ID3DBlob> clipvb;
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"clipv","vs_5_0",0,0,clipvb.GetAddressOf(),nullptr)));
    assert(fc4native::reflectViewportIndexOutput(clipvb->GetBufferPointer(),clipvb->GetBufferSize(),&solePosition,&ordinaryVaryings)==fc4native::ViewportIndexOutput::absent&&!solePosition&&!ordinaryVaryings);
    assert(fc4native::reflectViewportIndexOutput(nullptr,0,&solePosition,&ordinaryVaryings)==fc4native::ViewportIndexOutput::unknown&&!solePosition&&!ordinaryVaryings);
    assert(fc4native::reflectCoverageOnlyPixel(cpb->GetBufferPointer(),cpb->GetBufferSize()));
    assert(!fc4native::reflectCoverageOnlyPixel(screenb->GetBufferPointer(),screenb->GetBufferSize()));
    assert(!fc4native::reflectCoverageOnlyPixel(pcode->GetBufferPointer(),pcode->GetBufferSize()));
    assert(SUCCEEDED(d->CreateVertexShader(cvb->GetBufferPointer(),cvb->GetBufferSize(),nullptr,cv.GetAddressOf())));
    assert(SUCCEEDED(d->CreatePixelShader(cpb->GetBufferPointer(),cpb->GetBufferSize(),nullptr,cp.GetAddressOf())));
    c->VSSetShader(cv.Get(),nullptr,0);c->PSSetShader(cp.Get(),nullptr,0);
    struct CoverageCheck{ID3D11DeviceContext* c;ID3D11Buffer* b;bool issued;};CoverageCheck check{c,cb.Get(),false};
    auto coverageDraw=[](void* p) noexcept {auto& q=*static_cast<CoverageCheck*>(p);ComPtr<ID3D11Buffer> v,b;q.c->VSGetConstantBuffers(0,1,v.GetAddressOf());q.c->PSGetConstantBuffers(0,1,b.GetAddressOf());assert(v&&v.Get()!=q.b&&b.Get()==q.b);q.c->Draw(3,0);q.issued=true;};
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true)==S_OK&&check.issued);
    c->OMSetRenderTargets(1,&out,dsv.Get());check.issued=false;
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true)==E_INVALIDARG&&!check.issued);
    c->OMSetBlendState(noColorState.Get(),nullptr,0xffffffff);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true)==S_OK&&check.issued);
    c->OMSetBlendState(nullptr,nullptr,0xffffffff);
    // Explicit private no-output proof admits the bound color attachment;
    // the generic caller above still fails without it. Verify actual color.
    check.issued=false;clear();c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true,true,true,nullptr,0,false,nullptr,true)==S_OK&&!check.issued);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true,false,false,nullptr,0,false,nullptr,true)==E_INVALIDARG&&!check.issued);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv.Get(),cp.Get(),dsv.Get(),w,h,{.375f,0},true,coverageDraw,&check,true,true,false,true,nullptr,0,false,nullptr,true)==S_OK&&check.issued);
    c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE coverageColor{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&coverageColor)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(coverageColor.pData)+y*coverageColor.RowPitch);
        for(UINT x=0;x<w*4;++x)assert(row[x]==0.f);
    }
    c->Unmap(read.Get(),0);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    // Real SM4 no-output coverage pair, matching the observed water PS
    // signature shape (unused position and face, consumed TEXCOORD0).
    // The fixture is original synthetic HLSL, not game bytecode.
    ComPtr<ID3DBlob> cv4b,cp4b,face4b,screen4b;
    ComPtr<ID3D11VertexShader> cv4;ComPtr<ID3D11PixelShader> cp4;
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"cv","vs_4_0",0,0,cv4b.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"cp4","ps_4_0",0,0,cp4b.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"facing4","ps_4_0",0,0,face4b.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(coverage,std::strlen(coverage),nullptr,nullptr,nullptr,"screen4","ps_4_0",0,0,screen4b.GetAddressOf(),nullptr)));
    ComPtr<ID3D11ShaderReflection> coverageReflection;
    assert(SUCCEEDED(D3DReflect(cp4b->GetBufferPointer(),cp4b->GetBufferSize(),IID_PPV_ARGS(coverageReflection.GetAddressOf()))));
    D3D11_SHADER_DESC coverageDesc{};
    assert(SUCCEEDED(coverageReflection->GetDesc(&coverageDesc))&&!coverageDesc.OutputParameters&&!coverageDesc.BoundResources);
    bool unusedPosition=false,unusedFace=false,usedVarying=false;
    for(UINT i=0;i<coverageDesc.InputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        assert(SUCCEEDED(coverageReflection->GetInputParameterDesc(i,&p)));
        if(p.SystemValueType==D3D_NAME_POSITION)unusedPosition=p.ReadWriteMask==0;
        if(p.SystemValueType==D3D_NAME_IS_FRONT_FACE)unusedFace=p.ReadWriteMask==0;
        if(p.SystemValueType==D3D_NAME_UNDEFINED)usedVarying=p.ReadWriteMask!=0;
    }
    assert(unusedPosition&&unusedFace&&usedVarying);
    assert(fc4native::reflectCoverageOnlyPixel(cp4b->GetBufferPointer(),cp4b->GetBufferSize()));
    assert(!fc4native::reflectCoverageOnlyPixel(face4b->GetBufferPointer(),face4b->GetBufferSize()));
    assert(!fc4native::reflectCoverageOnlyPixel(screen4b->GetBufferPointer(),screen4b->GetBufferSize()));
    assert(!fc4native::reflectProjectionMaterialPixel(cp4b->GetBufferPointer(),cp4b->GetBufferSize()));
    assert(SUCCEEDED(d->CreateVertexShader(cv4b->GetBufferPointer(),cv4b->GetBufferSize(),nullptr,cv4.GetAddressOf())));
    assert(SUCCEEDED(d->CreatePixelShader(cp4b->GetBufferPointer(),cp4b->GetBufferSize(),nullptr,cp4.GetAddressOf())));
    {
        fc4native::GeometryStageLinks coverageLinks;
        assert(coverageLinks.addProjectionVertex(cv4.Get(),cv4b->GetBufferPointer(),cv4b->GetBufferSize()));
        assert(coverageLinks.addPixel(cp4.Get(),cp4b->GetBufferPointer(),cp4b->GetBufferSize()));
        assert(coverageLinks.matchesProjectionMaterial(cv4.Get(),cp4.Get()));
    }
    c->VSSetShader(cv4.Get(),nullptr,0);c->PSSetShader(cp4.Get(),nullptr,0);
    ID3D11Buffer* absentCoverageB0=nullptr;c->PSSetConstantBuffers(0,1,&absentCoverageB0);
    assert(fc4native::depthOnlyShaderCandidate(true,false,true,true,true,true));
    assert(fc4native::depthOnlyRasterState(c,dsv.Get(),cp4.Get(),true));
    c->OMSetBlendState(nullptr,nullptr,0u);
    assert(!fc4native::depthOnlyRasterState(c,dsv.Get(),cp4.Get(),true));
    c->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    struct WaterCoverageCheck{ID3D11DeviceContext* context;ID3D11Buffer* original;bool issued;};
    WaterCoverageCheck waterCheck{c,cb.Get(),false};
    auto waterDraw=[](void* p) noexcept {
        auto& q=*static_cast<WaterCoverageCheck*>(p);ComPtr<ID3D11Buffer> v,b;
        q.context->VSGetConstantBuffers(0,1,v.GetAddressOf());q.context->PSGetConstantBuffers(0,1,b.GetAddressOf());
        assert(v&&v.Get()!=q.original&&!b);q.context->Draw(3,0);q.issued=true;
    };
    linked.invalidate();clear();c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv4.Get(),cp4.Get(),dsv.Get(),w,h,{.375f,0},true,waterDraw,&waterCheck,true,true,true,true,nullptr,0,false,nullptr,false,1)==E_INVALIDARG);
    assert(linked.lastRefusal()&&!std::strcmp(linked.lastRefusal(),"upload_material_slots")&&!waterCheck.issued);
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv4.Get(),cp4.Get(),dsv.Get(),w,h,{.375f,0},true,waterDraw,&waterCheck,true,true,true,true,nullptr,0,false,nullptr,true)==S_OK&&!waterCheck.issued);
    assert(!linked.lastRefusal());
    assert(linked.drawFromUpload(c,reader,cb.Get(),cv4.Get(),cp4.Get(),dsv.Get(),w,h,{.375f,0},true,waterDraw,&waterCheck,true,true,false,true,nullptr,0,false,nullptr,true)==S_OK&&waterCheck.issued);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&!b);
    c->CopyResource(read.Get(),target.Get());
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&coverageColor)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(coverageColor.pData)+y*coverageColor.RowPitch);
        for(UINT x=0;x<w*4;++x)assert(row[x]==0.f);
    }
    c->Unmap(read.Get(),0);
    c->PSSetConstantBuffers(0,1,&original);linked.invalidate();
    // Impostor signature shape: ordinary varying + invariant clip
    // distance. Also exercise the 32-character packed tree semantic,
    // preserving the exact name rather than truncating the final char.
    {
        constexpr char clipSource[]=R"(
struct V{float4 p:SV_Position;float a:_PackedSyntheticSemanticName0123Z;float clip:SV_ClipDistance0;};
V vs(uint i:SV_VertexID){V o;o.p=float4(i==2?1:0,i==0?-1:1,0,1);o.a=.25;o.clip=0;return o;}
float4 ps(float4 p:SV_Position,float a:_PackedSyntheticSemanticName0123Z):SV_Target{return float4(a,0,0,1);}
float4 bad(float4 p:SV_Position,float a:_PackedSyntheticSemanticName0123Y):SV_Target{return float4(a,0,0,1);}
)";
        ComPtr<ID3DBlob> vbClip,pbClip,pbBad;ComPtr<ID3D11VertexShader> clipVS;ComPtr<ID3D11PixelShader> clipPS,clipBad;
        assert(SUCCEEDED(D3DCompile(clipSource,sizeof(clipSource)-1,nullptr,nullptr,nullptr,"vs","vs_5_0",0,0,vbClip.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(D3DCompile(clipSource,sizeof(clipSource)-1,nullptr,nullptr,nullptr,"ps","ps_5_0",0,0,pbClip.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(D3DCompile(clipSource,sizeof(clipSource)-1,nullptr,nullptr,nullptr,"bad","ps_5_0",0,0,pbBad.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(d->CreateVertexShader(vbClip->GetBufferPointer(),vbClip->GetBufferSize(),nullptr,clipVS.GetAddressOf())));
        assert(SUCCEEDED(d->CreatePixelShader(pbClip->GetBufferPointer(),pbClip->GetBufferSize(),nullptr,clipPS.GetAddressOf())));
        assert(SUCCEEDED(d->CreatePixelShader(pbBad->GetBufferPointer(),pbBad->GetBufferSize(),nullptr,clipBad.GetAddressOf())));
        fc4native::GeometryStageLinks clipLinks;
        assert(!clipLinks.addProjectionVertex(clipVS.Get(),vbClip->GetBufferPointer(),vbClip->GetBufferSize()));
        assert(clipLinks.addProjectionVertex(clipVS.Get(),vbClip->GetBufferPointer(),vbClip->GetBufferSize(),true));
        assert(clipLinks.addPixel(clipPS.Get(),pbClip->GetBufferPointer(),pbClip->GetBufferSize()));
        assert(clipLinks.addPixel(clipBad.Get(),pbBad->GetBufferPointer(),pbBad->GetBufferSize()));
        assert(clipLinks.matchesProjectionMaterial(clipVS.Get(),clipPS.Get()));
        assert(!clipLinks.matchesProjectionMaterial(clipVS.Get(),clipBad.Get()));
    }
    // An ordinary material can keep an unrelated or absent PS b0.
    constexpr char materialSource[]="float4 main(float a:TEXCOORD0):SV_Target{return float4(a,0,0,1);}";
    ComPtr<ID3DBlob> materialCode;ComPtr<ID3D11PixelShader> materialPS;
    assert(SUCCEEDED(D3DCompile(materialSource,sizeof(materialSource)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,materialCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(materialCode->GetBufferPointer(),materialCode->GetBufferSize()));
    assert(!fc4native::reflectProjectionMaterialPixel(pcode->GetBufferPointer(),pcode->GetBufferSize()));
    assert(!fc4native::reflectProjectionMaterialPixel(cpb->GetBufferPointer(),cpb->GetBufferSize()));
    assert(SUCCEEDED(d->CreatePixelShader(materialCode->GetBufferPointer(),materialCode->GetBufferSize(),nullptr,materialPS.GetAddressOf())));
    // D3D11 stage linkage requires matching signature register and mask.
    // Place the user varying first in the material VS output, matching
    // the standalone PS input register. Keep the coverage fixture intact.
    constexpr char materialVsSource[]=R"(
cbuffer Camera:register(b0){column_major float4x4 M:packoffset(c44);};
struct V{float a:TEXCOORD0;float4 p:SV_Position;};
V main(uint i:SV_VertexID){V o;o.a=.25;o.p=mul(float4(i==2?1.0:0.0078125,i==0?-.5625:.5625,-1,1),M);return o;}
)";
    ComPtr<ID3DBlob> materialVsCode;ComPtr<ID3D11VertexShader> materialVS;
    assert(SUCCEEDED(D3DCompile(materialVsSource,sizeof(materialVsSource)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,materialVsCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateVertexShader(materialVsCode->GetBufferPointer(),materialVsCode->GetBufferSize(),nullptr,materialVS.GetAddressOf())));
    fc4native::GeometryStageLinks materialLinks;
    assert(materialLinks.addProjectionVertex(cv.Get(),cvb->GetBufferPointer(),cvb->GetBufferSize()));
    assert(materialLinks.addProjectionVertex(materialVS.Get(),materialVsCode->GetBufferPointer(),materialVsCode->GetBufferSize()));
    assert(materialLinks.addPixel(materialPS.Get(),materialCode->GetBufferPointer(),materialCode->GetBufferSize()));
    assert(!materialLinks.matchesProjectionMaterial(cv.Get(),materialPS.Get()));
    assert(materialLinks.matchesProjectionMaterial(materialVS.Get(),materialPS.Get()));
    c->VSSetShader(materialVS.Get(),nullptr,0);
    D3D11_DEPTH_STENCIL_DESC materialDepth{};materialDepth.DepthEnable=TRUE;
    // Reverse-Z fixture, matching the decoded camera projection.
    materialDepth.DepthFunc=D3D11_COMPARISON_GREATER_EQUAL;materialDepth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    ComPtr<ID3D11DepthStencilState> materialState;
    assert(SUCCEEDED(d->CreateDepthStencilState(&materialDepth,materialState.GetAddressOf())));
    c->OMSetDepthStencilState(materialState.Get(),0);c->PSSetShader(materialPS.Get(),nullptr,0);
    c->OMSetRenderTargets(1,&out,dsv.Get());c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,0.f,0);
    ID3D11Buffer* nullPixel=nullptr;c->PSSetConstantBuffers(0,1,&nullPixel);
    auto materialApply=[&](bool proof,bool preflight,UINT slots=1u){
        return linked.drawFromUpload(c,reader,cb.Get(),materialVS.Get(),materialPS.Get(),dsv.Get(),w,h,{.375f,0},true,
            preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),proof,false,preflight,true,nullptr,0,true,nullptr,false,slots);
    };
    submitted=false;assert(materialApply(false,true)==E_INVALIDARG&&!submitted);
    assert(materialApply(true,true,0)==E_INVALIDARG&&!submitted);
    assert(materialApply(true,true,0x10u)==E_INVALIDARG&&!submitted);
    assert(materialApply(true,true,0x101u)==E_INVALIDARG&&!submitted);
    assert(materialApply(true,true)==S_OK&&!submitted);
    // First establish a native baseline with the same material, depth
    // state and viewport. Coverage uses alpha (exact 0/1), while the
    // interpolated material value has a floating-point tolerance.
    auto materialPixels=[&](bool shifted){
        c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE materialMap{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&materialMap)));
        const auto* materialRow=reinterpret_cast<const float*>(static_cast<const unsigned char*>(materialMap.pData)+4*materialMap.RowPitch);
        const float edge=materialRow[32*4+3],inside=materialRow[33*4+3],value=materialRow[33*4];
        c->Unmap(read.Get(),0);
        assert(edge==(shifted?0.f:1.f)&&inside==1.f);
        assert(std::abs(value-.25f)<.0001f);
    };
    clear();c->Draw(3,0);materialPixels(false);
    clear();assert(materialApply(true,false)==S_OK);materialPixels(true);
    clear();c->Draw(3,0);materialPixels(false);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&!b);
    // Native G-buffer attachments can remain bound although this proven
    // material PS declares only SV_Target0. Verify actual motion storage
    // remains unchanged and that the ordinary color edge is jittered.
    D3D11_TEXTURE2D_DESC motionMaterialDesc{};
    motionMaterialDesc.Width=w;motionMaterialDesc.Height=h;
    motionMaterialDesc.MipLevels=motionMaterialDesc.ArraySize=motionMaterialDesc.SampleDesc.Count=1;
    motionMaterialDesc.Format=DXGI_FORMAT_R16G16_FLOAT;
    motionMaterialDesc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> materialMotion,materialMotionRead;
    ComPtr<ID3D11RenderTargetView> materialMotionRTV;
    assert(SUCCEEDED(d->CreateTexture2D(&motionMaterialDesc,nullptr,materialMotion.GetAddressOf())));
    assert(SUCCEEDED(d->CreateRenderTargetView(materialMotion.Get(),nullptr,materialMotionRTV.GetAddressOf())));
    motionMaterialDesc.BindFlags=0;motionMaterialDesc.Usage=D3D11_USAGE_STAGING;
    motionMaterialDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(d->CreateTexture2D(&motionMaterialDesc,nullptr,materialMotionRead.GetAddressOf())));
    const float sentinel[4]{.25f,-.5f,0.f,0.f};
    c->ClearRenderTargetView(materialMotionRTV.Get(),sentinel);
    ID3D11RenderTargetView* materialMrt[5]{out,nullptr,nullptr,nullptr,materialMotionRTV.Get()};
    c->OMSetRenderTargets(5,materialMrt,dsv.Get());
    submitted=false;assert(materialApply(true,true)==S_OK&&!submitted);
    clear();assert(materialApply(true,false)==S_OK);materialPixels(true);
    c->OMSetRenderTargets(1,&out,dsv.Get());
    c->CopyResource(materialMotionRead.Get(),materialMotion.Get());
    D3D11_MAPPED_SUBRESOURCE motionMaterialMap{};
    assert(SUCCEEDED(c->Map(materialMotionRead.Get(),0,D3D11_MAP_READ,0,&motionMaterialMap)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const unsigned short*>(static_cast<const unsigned char*>(motionMaterialMap.pData)+y*motionMaterialMap.RowPitch);
        for(UINT x=0;x<w;++x)assert(row[2*x]==0x3400u&&row[2*x+1]==0xb800u);
    }
    c->Unmap(materialMotionRead.Get(),0);
    // Real sparse MRT0/2 raster submission: identical color in both targets
    // must show the same shifted edge, without a write to bound motion RT4.
    constexpr char multiSource[]="struct O{float4 a:SV_Target0;float4 b:SV_Target2;};O main(float a:TEXCOORD0){O o;o.a=float4(a,0,0,1);o.b=o.a;return o;}";
    ComPtr<ID3DBlob> multiCode;ComPtr<ID3D11PixelShader> multiPS;
    assert(SUCCEEDED(D3DCompile(multiSource,sizeof(multiSource)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,multiCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(multiCode->GetBufferPointer(),multiCode->GetBufferSize()));
    assert(fc4native::reflectPixelColorSlots(multiCode->GetBufferPointer(),multiCode->GetBufferSize())==5u);
    assert(SUCCEEDED(d->CreatePixelShader(multiCode->GetBufferPointer(),multiCode->GetBufferSize(),nullptr,multiPS.GetAddressOf())));
    D3D11_TEXTURE2D_DESC multiDesc{};target->GetDesc(&multiDesc);
    ComPtr<ID3D11Texture2D> multiTarget;ComPtr<ID3D11RenderTargetView> multiView;
    assert(SUCCEEDED(d->CreateTexture2D(&multiDesc,nullptr,multiTarget.GetAddressOf())));
    assert(SUCCEEDED(d->CreateRenderTargetView(multiTarget.Get(),nullptr,multiView.GetAddressOf())));
    c->PSSetShader(multiPS.Get(),nullptr,0);materialMrt[2]=multiView.Get();c->OMSetRenderTargets(5,materialMrt,dsv.Get());
    auto multiApply=[&](bool preflight){return linked.drawFromUpload(c,reader,cb.Get(),materialVS.Get(),multiPS.Get(),dsv.Get(),w,h,{.375f,0},true,
        preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),true,false,preflight,true,nullptr,0,true,nullptr,false,5u);};
    submitted=false;assert(multiApply(true)==S_OK&&!submitted);
    const float multiZero[4]{};clear();c->ClearRenderTargetView(multiView.Get(),multiZero);
    assert(multiApply(false)==S_OK);
    c->OMSetRenderTargets(1,&out,dsv.Get());materialPixels(true);
    c->CopyResource(read.Get(),multiTarget.Get());D3D11_MAPPED_SUBRESOURCE multiMap{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&multiMap)));
    const auto* multiRow=reinterpret_cast<const float*>(static_cast<const unsigned char*>(multiMap.pData)+4*multiMap.RowPitch);
    assert(multiRow[32*4+3]==0.f&&multiRow[33*4+3]==1.f&&std::abs(multiRow[33*4]-.25f)<.0001f);
    c->Unmap(read.Get(),0);
    // A real shader writing ONLY RT2, with RT0 absent and a bound
    // but undeclared motion target. No RT0 requirement for color-only.
    constexpr char sparseSource[]="float4 main(float a:TEXCOORD0):SV_Target2{return float4(a,0,0,1);}";
    ComPtr<ID3DBlob> sparseCode;ComPtr<ID3D11PixelShader> sparsePS;
    assert(SUCCEEDED(D3DCompile(sparseSource,sizeof(sparseSource)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,sparseCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(sparseCode->GetBufferPointer(),sparseCode->GetBufferSize()));
    assert(fc4native::reflectPixelColorSlots(sparseCode->GetBufferPointer(),sparseCode->GetBufferSize())==4u);
    assert(SUCCEEDED(d->CreatePixelShader(sparseCode->GetBufferPointer(),sparseCode->GetBufferSize(),nullptr,sparsePS.GetAddressOf())));
    assert(materialLinks.addPixel(sparsePS.Get(),sparseCode->GetBufferPointer(),sparseCode->GetBufferSize()));
    assert(materialLinks.matchesProjectionMaterial(materialVS.Get(),sparsePS.Get()));
    materialMrt[0]=nullptr;c->OMSetRenderTargets(5,materialMrt,dsv.Get());c->PSSetShader(sparsePS.Get(),nullptr,0);
    auto sparseApply=[&](bool preflight){return linked.drawFromUpload(c,reader,cb.Get(),materialVS.Get(),sparsePS.Get(),dsv.Get(),w,h,{.375f,0},true,
        preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),true,false,preflight,true,nullptr,0,true,nullptr,false,4u);};
    submitted=false;assert(sparseApply(true)==S_OK&&!submitted);
    c->ClearRenderTargetView(multiView.Get(),multiZero);assert(sparseApply(false)==S_OK);
    c->OMSetRenderTargets(1,&out,dsv.Get());
    c->CopyResource(read.Get(),multiTarget.Get());
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&multiMap)));
    const auto* sparseRow=reinterpret_cast<const float*>(static_cast<const unsigned char*>(multiMap.pData)+4*multiMap.RowPitch);
    assert(sparseRow[32*4+3]==0.f&&sparseRow[33*4+3]==1.f&&std::abs(sparseRow[33*4]-.25f)<.0001f);
    c->Unmap(read.Get(),0);
    c->CopyResource(materialMotionRead.Get(),materialMotion.Get());
    assert(SUCCEEDED(c->Map(materialMotionRead.Get(),0,D3D11_MAP_READ,0,&motionMaterialMap)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const unsigned short*>(static_cast<const unsigned char*>(motionMaterialMap.pData)+y*motionMaterialMap.RowPitch);
        for(UINT x=0;x<w;++x)assert(row[2*x]==0x3400u&&row[2*x+1]==0xb800u);
    }
    c->Unmap(materialMotionRead.Get(),0);c->PSSetShader(materialPS.Get(),nullptr,0);
    // Z/W-only screen position is compatible with homogeneous XY shift.
    // The fixture has constant clip Z/W, so compare actual native and
    // shifted interior depth/reciprocal-W plus the changed edge coverage.
    constexpr char zwMaterial[]="float4 main(float a:TEXCOORD0,float4 p:SV_Position):SV_Target{return float4(a,p.z,p.w,1);}";
    ComPtr<ID3DBlob> zwCode;ComPtr<ID3D11PixelShader> zwPS;
    assert(SUCCEEDED(D3DCompile(zwMaterial,sizeof(zwMaterial)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,zwCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(zwCode->GetBufferPointer(),zwCode->GetBufferSize()));
    assert(SUCCEEDED(d->CreatePixelShader(zwCode->GetBufferPointer(),zwCode->GetBufferSize(),nullptr,zwPS.GetAddressOf())));
    assert(materialLinks.addPixel(zwPS.Get(),zwCode->GetBufferPointer(),zwCode->GetBufferSize()));
    assert(materialLinks.matchesProjectionMaterial(materialVS.Get(),zwPS.Get()));
    c->PSSetShader(zwPS.Get(),nullptr,0);
    auto zwPixels=[&](bool shifted){
        c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(m.pData)+4*m.RowPitch);
        assert(row[32*4+3]==(shifted?0.f:1.f)&&row[33*4+3]==1.f);
        const std::array<float,3> v{row[33*4],row[33*4+1],row[33*4+2]};c->Unmap(read.Get(),0);return v;
    };
    clear();c->Draw(3,0);const auto nativeZw=zwPixels(false);
    clear();assert(linked.drawFromUpload(c,reader,cb.Get(),materialVS.Get(),zwPS.Get(),dsv.Get(),w,h,{.375f,0},true,
        draw,c,true,false,false,true,nullptr,0,true,nullptr,false,1u)==S_OK);
    const auto shiftedZw=zwPixels(true);
    for(unsigned k=0;k<3;++k)assert(std::abs(nativeZw[k]-shiftedZw[k])<.0001f);
    c->PSSetShader(materialPS.Get(),nullptr,0);
    // Invariant camera b0: the PS retains its original allocation during
    // preflight and draw. Unbound or unwitnessed separate b0 is refused.
    constexpr char cameraMaterial[]="cbuffer CViewportShaderParameterProvider:register(b0){float4 _CameraPosition_DistanceScale:packoffset(c8);float4 tail:packoffset(c57);};float4 main():SV_Target{return _CameraPosition_DistanceScale;}";
    ComPtr<ID3DBlob> cameraMatCode;ComPtr<ID3D11PixelShader> cameraMatPS;bool cameraB0=false;
    assert(SUCCEEDED(D3DCompile(cameraMaterial,sizeof(cameraMaterial)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,cameraMatCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(cameraMatCode->GetBufferPointer(),cameraMatCode->GetBufferSize(),&cameraB0)&&cameraB0);
    assert(SUCCEEDED(d->CreatePixelShader(cameraMatCode->GetBufferPointer(),cameraMatCode->GetBufferSize(),nullptr,cameraMatPS.GetAddressOf())));
    c->PSSetShader(cameraMatPS.Get(),nullptr,0);
    auto cameraMatApply=[&](bool preflight){return linked.drawFromUpload(c,reader,cb.Get(),materialVS.Get(),cameraMatPS.Get(),dsv.Get(),w,h,{.375f,0},true,
        preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),true,false,preflight,true,nullptr,0,true,nullptr,false,1u,true);};
    submitted=false;assert(cameraMatApply(true)==E_INVALIDARG&&!submitted);
    c->PSSetConstantBuffers(0,1,&original);
    assert(cameraMatApply(true)==S_OK&&!submitted);
    // An unwitnessed allocation or a shifted subrange cannot inherit proof.
    ComPtr<ID3D11Buffer> unrelatedCamera;assert(SUCCEEDED(d->CreateBuffer(&bd,&init,unrelatedCamera.GetAddressOf())));
    auto* unrelatedRaw=unrelatedCamera.Get();c->PSSetConstantBuffers(0,1,&unrelatedRaw);
    assert(cameraMatApply(true)==E_INVALIDARG&&!submitted);
    ComPtr<ID3D11DeviceContext1> cameraContext;assert(SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(cameraContext.GetAddressOf()))));
    UINT cameraFirst=16,cameraCount=32;
    cameraContext->PSSetConstantBuffers1(0,1,&original,&cameraFirst,&cameraCount);
    // Context emulation may normalize unsupported range bindings. Check
    // the actual returned range, rather than assuming driver behavior.
    ComPtr<ID3D11Buffer> cameraBound;UINT materialFirst{},materialCount{};
    cameraContext->PSGetConstantBuffers1(0,1,cameraBound.GetAddressOf(),&materialFirst,&materialCount);
    if(cameraBound.Get()!=cb.Get()||materialFirst||materialCount<58)assert(cameraMatApply(true)==E_INVALIDARG&&!submitted);
    c->PSSetConstantBuffers(0,1,&original);
    assert(cameraMatApply(false)==S_OK);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    // Actual compensated screen coordinates, both signs and axes. The
    // exact same scratch supplies the final VS and PS; original bindings
    // and original offsets are preserved after the synchronous callback.
    constexpr char screenMaterial[]="cbuffer CViewportShaderParameterProvider:register(b0){float4 _CameraDirection_FOVDeg:packoffset(c3);float2 _MotionVectorOffsets:packoffset(c53);float4 tail:packoffset(c57);};float4 main(float4 p:SV_Position):SV_Target{return float4(p.xy-_MotionVectorOffsets,_CameraDirection_FOVDeg.x,1);}";
    ComPtr<ID3DBlob> screenMatCode;ComPtr<ID3D11PixelShader> screenMatPS;bool screenB0=false,screenXY=false;
    assert(SUCCEEDED(D3DCompile(screenMaterial,sizeof(screenMaterial)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,screenMatCode.GetAddressOf(),nullptr)));
    assert(fc4native::reflectProjectionMaterialPixel(screenMatCode->GetBufferPointer(),screenMatCode->GetBufferSize(),&screenB0,&screenXY)&&screenB0&&screenXY);
    assert(SUCCEEDED(d->CreatePixelShader(screenMatCode->GetBufferPointer(),screenMatCode->GetBufferSize(),nullptr,screenMatPS.GetAddressOf())));
    assert(materialLinks.addProjectionVertex(vs.Get(),vcode->GetBufferPointer(),vcode->GetBufferSize()));
    assert(materialLinks.addPixel(screenMatPS.Get(),screenMatCode->GetBufferPointer(),screenMatCode->GetBufferSize()));
    assert(materialLinks.matchesProjectionMaterial(vs.Get(),screenMatPS.Get()));
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(screenMatPS.Get(),nullptr,0);
    struct ScreenCheck{ID3D11DeviceContext* context;ID3D11Buffer* original;bool issued;bool split{};ID3D11Buffer* originalPixel{};};
    ScreenCheck screenCheck{c,cb.Get(),false};
    auto screenDraw=[](void* user) noexcept {auto& q=*static_cast<ScreenCheck*>(user);ComPtr<ID3D11Buffer> v,p;
        q.context->VSGetConstantBuffers(0,1,v.GetAddressOf());q.context->PSGetConstantBuffers(0,1,p.GetAddressOf());
        assert(v&&p&&v.Get()!=q.original&&p.Get()!=q.original&&p.Get()!=q.originalPixel&&
               (q.split?v.Get()!=p.Get():v.Get()==p.Get()));q.context->Draw(3,0);q.issued=true;};
    auto screenApply=[&](sl::float2 j,bool preflight,bool cameraProof=true){return linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),screenMatPS.Get(),dsv.Get(),w,h,j,true,
        screenDraw,&screenCheck,true,false,preflight,true,nullptr,0,true,nullptr,false,1u,cameraProof,true);};
    auto screenPixels=[&](sl::float2 j,float materialValue=0.f){c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE m{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(m.pData)+4*m.RowPitch);
        assert(row[33*4+3]==1.f&&std::abs(row[33*4]-(33.5f-j.x))<.0001f&&std::abs(row[33*4+1]-(4.5f-j.y))<.0001f&&row[33*4+2]==materialValue);
        c->Unmap(read.Get(),0);};
    clear();c->Draw(3,0);screenPixels({0,0});
    assert(screenApply({.375f,.25f},true,false)==E_INVALIDARG&&!screenCheck.issued);
    c->PSSetConstantBuffers(0,1,&unrelatedRaw);assert(screenApply({.375f,.25f},true)==E_INVALIDARG&&!screenCheck.issued);
    c->PSSetConstantBuffers(0,1,&original);
    for(const sl::float2 j:std::array<sl::float2,4>{{{.375f,.25f},{-.375f,.25f},{.375f,-.25f},{-.375f,-.25f}}}){
        screenCheck.issued=false;assert(screenApply(j,true)==S_OK&&!screenCheck.issued);
        clear();assert(screenApply(j,false)==S_OK&&screenCheck.issued);screenPixels(j);
        a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
        assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
        clear();c->Draw(3,0);screenPixels({0,0});
    }
    // A camera allocation may not be uploaded again between logical
    // frames. A new private interval can refresh its jitter payload without
    // inventing a new upload generation or changing the original binding.
    DuniaJitterDraw intervalJitter;assert(intervalJitter.initialize(c,sizeof(words))==S_OK);
    auto intervalApply=[&](UINT64 interval,sl::float2 j){
        return intervalJitter.drawFromUpload(c,reader,cb.Get(),vs.Get(),screenMatPS.Get(),dsv.Get(),w,h,j,true,
            screenDraw,&screenCheck,true,false,false,true,nullptr,interval,true,nullptr,false,1u,true,true);
    };
    screenCheck.issued=false;clear();assert(intervalApply(1,{.375f,.25f})==S_OK&&screenCheck.issued);screenPixels({.375f,.25f});
    const auto stableEpoch=intervalJitter.lastPatchAudit().epoch;assert(stableEpoch);
    screenCheck.issued=false;assert(intervalApply(1,{-.375f,.25f})==E_INVALIDARG&&!screenCheck.issued);
    clear();assert(intervalApply(2,{-.375f,.25f})==S_OK&&screenCheck.issued);screenPixels({-.375f,.25f});
    assert(intervalJitter.lastPatchAudit().allowed&&intervalJitter.lastPatchAudit().epoch==stableEpoch);
    screenCheck.issued=false;assert(intervalApply(1,{.375f,.25f})==E_INVALIDARG&&!screenCheck.issued);
    clear();assert(intervalApply(3,{-.375f,.25f})==S_OK&&screenCheck.issued);screenPixels({-.375f,.25f});
    screenCheck.issued=false;assert(intervalApply(3,{.375f,-.25f})==E_INVALIDARG&&!screenCheck.issued);
    clear();assert(intervalApply(4,{.375f,-.25f})==S_OK&&screenCheck.issued);screenPixels({.375f,-.25f});
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==cb.Get());
    clear();c->Draw(3,0);screenPixels({0,0});
    // A distinct PS allocation with fresh identical full bytes is valid.
    // Missing mirror evidence above was refused; now publish exact bytes.
    assert(mirror.watch(unrelatedCamera.Get()));
    auto uploadMaterialCamera=[&](const std::array<float,240>& data){D3D11_MAPPED_SUBRESOURCE m{};
        assert(c->Map(unrelatedCamera.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)==S_OK);
        mirror.map(unrelatedCamera.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);std::memcpy(m.pData,data.data(),sizeof(data));
        mirror.beforeUnmap(unrelatedCamera.Get(),0,true);c->Unmap(unrelatedCamera.Get(),0);mirror.afterUnmap(unrelatedCamera.Get(),0,true);};
    uploadMaterialCamera(words);c->PSSetConstantBuffers(0,1,&unrelatedRaw);
    screenCheck.issued=false;assert(screenApply({.375f,.25f},true)==S_OK&&!screenCheck.issued);
    clear();assert(screenApply({.375f,.25f},false)==S_OK&&screenCheck.issued);screenPixels({.375f,.25f});
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==unrelatedCamera.Get());
    // Divergent nondecoder fields and allocation tail: keep the PS's
    // native value and patch only its own camera words. Check actual pixels.
    auto differentMaterialCamera=words;differentMaterialCamera[12]=.75f;differentMaterialCamera[239]+=1.f;
    uploadMaterialCamera(differentMaterialCamera);screenCheck.split=true;screenCheck.originalPixel=unrelatedCamera.Get();
    screenCheck.issued=false;assert(screenApply({.375f,.25f},true)==S_OK&&!screenCheck.issued);
    clear();assert(screenApply({.375f,.25f},false)==S_OK&&screenCheck.issued);screenPixels({.375f,.25f},.75f);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==unrelatedCamera.Get());
    clear();c->Draw(3,0);screenPixels({0,0},.75f);
    // New PS generation, same VS generation and same jitter: refresh the
    // second scratch instead of reusing a stale material constant.
    differentMaterialCamera[12]=.5f;uploadMaterialCamera(differentMaterialCamera);screenCheck.issued=false;
    clear();assert(screenApply({.375f,.25f},false)==S_OK&&screenCheck.issued);screenPixels({.375f,.25f},.5f);
    // The reflected PS only subtracts native XY offsets, not projection
    // rows. Its independent camera bytes must stay native in its scratch.
    differentMaterialCamera[104]+=1.f;differentMaterialCamera[176]+=1.f;
    uploadMaterialCamera(differentMaterialCamera);screenCheck.issued=false;
    assert(screenApply({.375f,.25f},true)==S_OK&&!screenCheck.issued);
    clear();assert(screenApply({.375f,.25f},false)==S_OK&&screenCheck.issued);screenPixels({.375f,.25f},.5f);
    differentMaterialCamera[212]=.0005f;uploadMaterialCamera(differentMaterialCamera);
    screenCheck.issued=false;assert(screenApply({.375f,.25f},true)==E_INVALIDARG&&!screenCheck.issued);
    differentMaterialCamera[212]=words[212];
    differentMaterialCamera[208]+=1.f;uploadMaterialCamera(differentMaterialCamera);
    assert(screenApply({.375f,.25f},true)==E_INVALIDARG&&!screenCheck.issued);
    mirror.invalidate(unrelatedCamera.Get());assert(screenApply({.375f,.25f},true)==E_INVALIDARG&&!screenCheck.issued);
    // The invariant material reads only its native camera-position vector.
    // A fresh separate allocation can disagree in decoder fields because
    // it is neither the raster camera nor a substituted motion consumer.
    c->VSSetShader(materialVS.Get(),nullptr,0);c->PSSetShader(cameraMatPS.Get(),nullptr,0);
    assert(materialLinks.addPixel(cameraMatPS.Get(),cameraMatCode->GetBufferPointer(),cameraMatCode->GetBufferSize()));
    assert(materialLinks.matchesProjectionMaterial(materialVS.Get(),cameraMatPS.Get()));
    submitted=false;assert(cameraMatApply(true)==E_INVALIDARG&&!submitted);
    auto invariantWords=words;invariantWords[32]=.625f;invariantWords[208]+=1.f;
    uploadMaterialCamera(invariantWords);
    assert(cameraMatApply(true)==S_OK&&!submitted);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==unrelatedCamera.Get());
    clear();assert(cameraMatApply(false)==S_OK);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==unrelatedCamera.Get());
    c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE invariantRead{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&invariantRead)));
    const auto* invariantRow=reinterpret_cast<const float*>(static_cast<const unsigned char*>(invariantRead.pData)+4*invariantRead.RowPitch);
    assert(std::abs(invariantRow[33*4]-.625f)<.0001f);
    c->Unmap(read.Get(),0);
    mirror.invalidate(unrelatedCamera.Get());assert(cameraMatApply(true)==E_INVALIDARG&&!submitted);
    c->PSSetConstantBuffers(0,1,&original);
    // The next material fixture uses another jitter for the same upload;
    // reset the controlled draw cache without changing original bindings.
    linked.invalidate();
    c->VSSetShader(materialVS.Get(),nullptr,0);c->PSSetConstantBuffers(0,1,&nullPixel);c->PSSetShader(materialPS.Get(),nullptr,0);
    // A target-zero shader cannot certify a draw to an alternate slot.
    ID3D11RenderTargetView* wrongColorSlot[2]{nullptr,out};
    c->OMSetRenderTargets(2,wrongColorSlot,dsv.Get());
    submitted=false;assert(materialApply(true,true)==E_INVALIDARG&&!submitted);
    c->OMSetRenderTargets(1,&out,dsv.Get());
    c->OMSetDepthStencilState(nullptr,0);
    submitted=false;assert(materialApply(true,true)==E_INVALIDARG&&!submitted);
    c->PSSetConstantBuffers(0,1,&original);
    c->VSSetShader(vs.Get(),nullptr,0);
    c->OMSetDepthStencilState(depthState.Get(),0);c->OMSetRenderTargets(1,&out,dsv.Get());c->PSSetShader(ps.Get(),nullptr,0);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    // Two live buffer generations may be drawn in reverse upload order.
    ComPtr<ID3D11Buffer> second;
    assert(SUCCEEDED(d->CreateBuffer(&bd,&init,second.GetAddressOf())));
    assert(mirror.watch(second.Get()));
    assert(c->Map(second.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)==S_OK);
    mirror.map(second.Get(),0,D3D11_MAP_WRITE_DISCARD,&map,true);std::memcpy(map.pData,words.data(),sizeof(words));
    mirror.beforeUnmap(second.Get(),0,true);c->Unmap(second.Get(),0);mirror.afterUnmap(second.Get(),0,true);
    auto* secondRaw=second.Get();c->VSSetConstantBuffers(0,1,&secondRaw);c->PSSetConstantBuffers(0,1,&secondRaw);
    clear();assert(linked.drawFromUpload(c,reader,second.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,draw,c)==S_OK);pixels(true);
    c->VSSetConstantBuffers(0,1,&original);c->PSSetConstantBuffers(0,1,&secondRaw);
    auto equivalent=[&](bool enabled,bool preflight=false){
        return linked.drawFromUpload(c,reader,cb.Get(),vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,
            preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),false,false,preflight,enabled);
    };
    assert(equivalent(false)==E_INVALIDARG);
    submitted=false;assert(equivalent(true,true)==S_OK&&!submitted);
    clear();assert(equivalent(true)==S_OK);pixels(true);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==second.Get());
    // Distinct pixel material/tail bytes require independent scratch data.
    auto different=words;different.back()+=1.f;
    assert(c->Map(second.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)==S_OK);
    mirror.map(second.Get(),0,D3D11_MAP_WRITE_DISCARD,&map,true);std::memcpy(map.pData,different.data(),sizeof(different));
    mirror.beforeUnmap(second.Get(),0,true);c->Unmap(second.Get(),0);mirror.afterUnmap(second.Get(),0,true);
    submitted=false;assert(equivalent(true,true)==S_OK&&!submitted);
    clear();assert(equivalent(true)==S_OK);pixels(true,8.f);
    clear();assert(equivalent(true)==S_OK);pixels(true,8.f);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==second.Get());
    mirror.invalidate(second.Get());assert(equivalent(true)==E_INVALIDARG);
    // DEFAULT camera constants use the same full-upload contract. Separate
    // pixel material bytes are preserved; different camera fields are refused.
    auto defaultDesc=bd;defaultDesc.Usage=D3D11_USAGE_DEFAULT;defaultDesc.CPUAccessFlags=0;
    ComPtr<ID3D11Buffer> defaultCamera;
    assert(SUCCEEDED(d->CreateBuffer(&defaultDesc,nullptr,defaultCamera.GetAddressOf())));
    assert(mirror.watch(defaultCamera.Get()));
    auto* defaultRaw=defaultCamera.Get();c->PSSetConstantBuffers(0,1,&defaultRaw);
    assert(equivalent(true)==E_INVALIDARG);
    c->UpdateSubresource(defaultRaw,0,nullptr,words.data(),0,0);
    mirror.update(defaultRaw,0,nullptr,words.data(),true);
    submitted=false;assert(equivalent(true,true)==S_OK&&!submitted);
    clear();assert(equivalent(true)==S_OK);pixels(true);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==defaultRaw);
    c->VSSetConstantBuffers(0,1,&defaultRaw);c->PSSetConstantBuffers(0,1,&original);
    clear();assert(linked.drawFromUpload(c,reader,defaultRaw,vs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,draw,c,false,false,false,true)==S_OK);pixels(true);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==defaultRaw&&b.Get()==cb.Get());
    c->VSSetConstantBuffers(0,1,&original);c->PSSetConstantBuffers(0,1,&defaultRaw);
    c->UpdateSubresource(defaultRaw,0,nullptr,different.data(),0,0);
    mirror.update(defaultRaw,0,nullptr,different.data(),true);
    clear();assert(equivalent(true)==S_OK);pixels(true,8.f);
    auto conflict=different;conflict[32]+=1.f;
    c->UpdateSubresource(defaultRaw,0,nullptr,conflict.data(),0,0);
    mirror.update(defaultRaw,0,nullptr,conflict.data(),true);
    submitted=false;assert(equivalent(true,true)==E_INVALIDARG&&!submitted);
    assert(equivalent(true)==E_INVALIDARG);
    a.Reset();b.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
    assert(a.Get()==cb.Get()&&b.Get()==defaultRaw);
    mirror.invalidate(defaultRaw);assert(equivalent(true)==E_INVALIDARG);
    c->PSSetConstantBuffers(0,1,&original);
    clear();assert(apply({.375f,0},true)==S_OK);pixels(true);
    assert(apply({.25f,0},true)==E_INVALIDARG);
    // Explicit GS raster route: the VS emits unprojected world coordinates.
    // Exercise real pixels, independent VS b0, preflight, exact GS identity
    // and restoration, using the same original 960-byte camera allocation.
    const char* geometrySource=R"(
cbuffer Camera:register(b0){column_major float4x4 M:packoffset(c44);};
struct V{float4 p:POSITION;};
struct G{float4 p:SV_Position;};
V world(uint i:SV_VertexID){V o;o.p=float4(i==2?1.0:0.0078125,i==0?-.5625:.5625,-1,1);return o;}
[maxvertexcount(3)]
void project(triangle V v[3],inout TriangleStream<G> stream){
    G o;
    o.p=mul(v[0].p,M);stream.Append(o);
    o.p=mul(v[1].p,M);stream.Append(o);
    o.p=mul(v[2].p,M);stream.Append(o);
}
)";
    ComPtr<ID3DBlob> worldCode,geometryCode;
    ComPtr<ID3D11VertexShader> worldVs;
    ComPtr<ID3D11GeometryShader> projectGs;
    assert(SUCCEEDED(D3DCompile(geometrySource,std::strlen(geometrySource),nullptr,nullptr,nullptr,"world","vs_5_0",0,0,worldCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(geometrySource,std::strlen(geometrySource),nullptr,nullptr,nullptr,"project","gs_5_0",0,0,geometryCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateVertexShader(worldCode->GetBufferPointer(),worldCode->GetBufferSize(),nullptr,worldVs.GetAddressOf())));
    assert(SUCCEEDED(d->CreateGeometryShader(geometryCode->GetBufferPointer(),geometryCode->GetBufferSize(),nullptr,projectGs.GetAddressOf())));
    c->VSSetShader(worldVs.Get(),nullptr,0);c->GSSetShader(projectGs.Get(),nullptr,0);
    c->VSSetConstantBuffers(0,1,&secondRaw);c->GSSetConstantBuffers(0,1,&original);
    DuniaJitterDraw gsJitter;assert(gsJitter.initialize(c,sizeof(words))==S_OK);
    auto gsApply=[&](ID3D11GeometryShader* proof,bool preflight=false,bool viewportProof=true){
        return gsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,
            preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),
            viewportProof,false,preflight,false,proof);
    };
    clear();c->Draw(3,0);pixels(false);
    assert(gsApply(nullptr)==E_INVALIDARG);
    assert(gsApply(projectGs.Get(),false,false)==E_INVALIDARG);
    submitted=false;assert(gsApply(projectGs.Get(),true)==S_OK&&!submitted);
    ComPtr<ID3D11Buffer> g;
    auto restored=[&](){
        a.Reset();b.Reset();g.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());
        c->GSGetConstantBuffers(0,1,g.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
        assert(a.Get()==second.Get()&&g.Get()==cb.Get()&&b.Get()==cb.Get());
    };
    restored();clear();assert(gsApply(projectGs.Get())==S_OK);pixels(true);restored();
    // GS color-only route: stable user varying, unrelated VS b0 and
    // absent PS b0. The native viewport and other stages stay untouched.
    {
        constexpr char gsMaterialSource[]=R"(
cbuffer Camera:register(b0){column_major float4x4 M:packoffset(c44);};
struct V{float4 p:POSITION;};struct G{float a:TEXCOORD0;float4 p:SV_Position;};
[maxvertexcount(3)] void main(triangle V v[3],inout TriangleStream<G> s){
    G o;o.a=.25;o.p=mul(v[0].p,M);s.Append(o);
    o.a=.25;o.p=mul(v[1].p,M);s.Append(o);
    o.a=.25;o.p=mul(v[2].p,M);s.Append(o);
})";
        ComPtr<ID3DBlob> materialGsCode;ComPtr<ID3D11GeometryShader> materialGs;
        assert(SUCCEEDED(D3DCompile(gsMaterialSource,sizeof(gsMaterialSource)-1,nullptr,nullptr,nullptr,"main","gs_5_0",0,0,materialGsCode.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(d->CreateGeometryShader(materialGsCode->GetBufferPointer(),materialGsCode->GetBufferSize(),nullptr,materialGs.GetAddressOf())));
        assert(materialLinks.addVertex(worldVs.Get(),worldCode->GetBufferPointer(),worldCode->GetBufferSize()));
        assert(materialLinks.addGeometry(materialGs.Get(),materialGsCode->GetBufferPointer(),materialGsCode->GetBufferSize()));
        c->GSSetShader(materialGs.Get(),nullptr,0);c->PSSetShader(materialPS.Get(),nullptr,0);
        c->PSSetConstantBuffers(0,1,&nullPixel);c->OMSetDepthStencilState(materialState.Get(),0);
        c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,0.f,0);
        assert(materialLinks.matches(c));
        auto submitMaterial=[&](ID3D11GeometryShader* proof,bool preflight){
            return gsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),materialPS.Get(),dsv.Get(),w,h,{.375f,0},true,
                preflight?+forbidden:+draw,preflight?static_cast<void*>(&submitted):static_cast<void*>(c),
                true,false,preflight,true,proof,0,true,nullptr,false,1u);
        };
        submitted=false;assert(submitMaterial(projectGs.Get(),true)==E_INVALIDARG&&!submitted);
        assert(submitMaterial(materialGs.Get(),true)==S_OK&&!submitted);
        clear();c->Draw(3,0);materialPixels(false);
        clear();assert(submitMaterial(materialGs.Get(),false)==S_OK);materialPixels(true);
        a.Reset();b.Reset();g.Reset();c->VSGetConstantBuffers(0,1,a.GetAddressOf());
        c->GSGetConstantBuffers(0,1,g.GetAddressOf());c->PSGetConstantBuffers(0,1,b.GetAddressOf());
        assert(a.Get()==second.Get()&&g.Get()==cb.Get()&&!b);
        c->GSSetShader(projectGs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
        c->PSSetConstantBuffers(0,1,&original);c->OMSetDepthStencilState(depthState.Get(),0);
    }
    clear();c->Draw(3,0);pixels(false);
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c)==S_OK);viewportPixels();restored();
    D3D11_VIEWPORT gsMixed[]{vp,{0,0,float(w)/2,float(h),0,1}};
    c->RSSetViewports(2,gsMixed);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,false,worldVs.Get())==E_INVALIDARG&&!viewportSubmitted);
    assert(fc4native::reflectViewportIndexOutput(geometryCode->GetBufferPointer(),geometryCode->GetBufferSize())==fc4native::ViewportIndexOutput::absent);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,nullptr,true,projectGs.Get())==S_OK&&!viewportSubmitted);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,worldVs.Get(),true,projectGs.Get())==E_INVALIDARG&&!viewportSubmitted);
    clear();assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c,false,nullptr,true,projectGs.Get())==S_OK);viewportPixels();restored();
    UINT gsCount=2;D3D11_VIEWPORT gsAfter[2]{};c->RSGetViewports(&gsCount,gsAfter);
    assert(gsCount==2&&std::memcmp(gsAfter,gsMixed,sizeof(gsMixed))==0);
    // An independently verified final GS can consume tessellated triangles.
    // Actual HS/DS objects exercise the paired-stage rule; do not certify
    // the upstream camera layout from this routing proof.
    const char* tessSource=R"(
struct V { float4 p:POSITION; };
struct Factors { float edge[3]:SV_TessFactor; float inside:SV_InsideTessFactor; };
Factors factors(InputPatch<V,3> patch) {
    Factors f; f.edge[0]=1; f.edge[1]=1; f.edge[2]=1; f.inside=1; return f;
}
[domain("tri")][partitioning("integer")][outputtopology("triangle_cw")]
[outputcontrolpoints(3)][patchconstantfunc("factors")]
V hull(InputPatch<V,3> patch,uint i:SV_OutputControlPointID) { return patch[i]; }
[domain("tri")]
V domainMain(Factors f,float3 b:SV_DomainLocation,const OutputPatch<V,3> patch) {
    V v; v.p=patch[0].p*b.x+patch[1].p*b.y+patch[2].p*b.z; return v;
}
)";
    ComPtr<ID3DBlob> hullCode,domainCode;
    ComPtr<ID3D11HullShader> hull;
    ComPtr<ID3D11DomainShader> domain;
    assert(SUCCEEDED(D3DCompile(tessSource,std::strlen(tessSource),nullptr,nullptr,nullptr,"hull","hs_5_0",0,0,hullCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(tessSource,std::strlen(tessSource),nullptr,nullptr,nullptr,"domainMain","ds_5_0",0,0,domainCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateHullShader(hullCode->GetBufferPointer(),hullCode->GetBufferSize(),nullptr,hull.GetAddressOf())));
    assert(SUCCEEDED(d->CreateDomainShader(domainCode->GetBufferPointer(),domainCode->GetBufferSize(),nullptr,domain.GetAddressOf())));
    auto tessPreflight=[&](){
        return fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,nullptr,true,projectGs.Get());
    };
    c->HSSetShader(hull.Get(),nullptr,0);
    assert(tessPreflight()==S_FALSE&&!viewportSubmitted);
    c->DSSetShader(domain.Get(),nullptr,0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    assert(tessPreflight()==S_OK&&!viewportSubmitted);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,worldVs.Get(),true)==S_FALSE&&!viewportSubmitted);
    clear();
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c,false,nullptr,true,projectGs.Get())==S_OK);
    restored();
    gsCount=2;c->RSGetViewports(&gsCount,gsAfter);
    assert(gsCount==2&&std::memcmp(gsAfter,gsMixed,sizeof(gsMixed))==0);
    // Controlled final GS projection after tessellation: only GS b0
    // changes. Actual HS/DS bindings and IA topology must match the proof.
    {
        c->HSSetConstantBuffers(0,1,&secondRaw);c->DSSetConstantBuffers(0,1,&secondRaw);
        c->PSSetShader(nullptr,nullptr,0);c->OMSetRenderTargets(0,nullptr,dsv.Get());
        c->OMSetDepthStencilState(nullptr,0);
        DuniaJitterDraw::DomainProof tessProof{hull.Get(),domain.Get(),D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST,false,true};
        struct TessCheck {ID3D11DeviceContext* context;ID3D11Buffer* original;ID3D11Buffer* upstream;bool issued{};};
        TessCheck tessCheck{c,cb.Get(),second.Get()};
        auto submitTess=[](void* u) noexcept {
            auto& q=*static_cast<TessCheck*>(u);ComPtr<ID3D11Buffer> v,h,d,g,p;
            q.context->VSGetConstantBuffers(0,1,v.GetAddressOf());q.context->HSGetConstantBuffers(0,1,h.GetAddressOf());
            q.context->DSGetConstantBuffers(0,1,d.GetAddressOf());q.context->GSGetConstantBuffers(0,1,g.GetAddressOf());
            q.context->PSGetConstantBuffers(0,1,p.GetAddressOf());
            assert(v.Get()==q.upstream&&h.Get()==q.upstream&&d.Get()==q.upstream&&g&&g.Get()!=q.original&&p.Get()==q.original);
            q.context->Draw(3,0);q.issued=true;
        };
        auto tessApply=[&](const DuniaJitterDraw::DomainProof* proof,bool preflight){
            return gsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),nullptr,dsv.Get(),w,h,{.375f,0},true,
                submitTess,&tessCheck,true,true,preflight,true,projectGs.Get(),0,false,proof);
        };
        assert(tessApply(nullptr,true)==E_INVALIDARG&&!tessCheck.issued);
        auto wrongProof=tessProof;wrongProof.topology=D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST;
        assert(tessApply(&wrongProof,true)==E_INVALIDARG&&!tessCheck.issued);
        wrongProof=tessProof;wrongProof.finalGeometry=false;
        assert(tessApply(&wrongProof,true)==E_INVALIDARG&&!tessCheck.issued);
        assert(tessApply(&tessProof,true)==S_OK&&!tessCheck.issued);
        c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
        assert(tessApply(&tessProof,false)==S_OK&&tessCheck.issued);
        restored();
        ComPtr<ID3D11Buffer> restoredHs,restoredDs;
        c->HSGetConstantBuffers(0,1,restoredHs.GetAddressOf());c->DSGetConstantBuffers(0,1,restoredDs.GetAddressOf());
        assert(restoredHs.Get()==second.Get()&&restoredDs.Get()==second.Get());
        // Real color-only tessellated draw. A constant material PS does not
        // consume SV_Position or b0 and needs no PS camera substitution.
        constexpr char flatMaterial[]="float4 main():SV_Target{return float4(.25,0,0,1);}";
        ComPtr<ID3DBlob> flatCode;ComPtr<ID3D11PixelShader> flatPS;
        assert(SUCCEEDED(D3DCompile(flatMaterial,sizeof(flatMaterial)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,flatCode.GetAddressOf(),nullptr)));
        assert(SUCCEEDED(d->CreatePixelShader(flatCode->GetBufferPointer(),flatCode->GetBufferSize(),nullptr,flatPS.GetAddressOf())));
        assert(fc4native::reflectProjectionMaterialPixel(flatCode->GetBufferPointer(),flatCode->GetBufferSize()));
        c->PSSetShader(flatPS.Get(),nullptr,0);c->OMSetRenderTargets(1,&out,dsv.Get());
        c->OMSetDepthStencilState(materialState.Get(),0);c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,0.f,0);
        auto colorApply=[&](const DuniaJitterDraw::DomainProof* proof,bool preflight){
            return gsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),flatPS.Get(),dsv.Get(),w,h,{.375f,0},true,
                submitTess,&tessCheck,true,false,preflight,true,projectGs.Get(),0,true,proof,false,1u);
        };
        tessCheck.issued=false;assert(colorApply(nullptr,true)==E_INVALIDARG&&!tessCheck.issued);
        auto stale=tessProof;stale.domain=nullptr;
        assert(colorApply(&stale,true)==E_INVALIDARG&&!tessCheck.issued);
        assert(colorApply(&tessProof,true)==S_OK&&!tessCheck.issued);
        clear();c->Draw(3,0);materialPixels(false);
        clear();assert(colorApply(&tessProof,false)==S_OK&&tessCheck.issued);materialPixels(true);
        restored();restoredHs.Reset();restoredDs.Reset();
        c->HSGetConstantBuffers(0,1,restoredHs.GetAddressOf());c->DSGetConstantBuffers(0,1,restoredDs.GetAddressOf());
        assert(restoredHs.Get()==second.Get()&&restoredDs.Get()==second.Get());
        c->PSSetShader(ps.Get(),nullptr,0);c->OMSetRenderTargets(1,&out,dsv.Get());
        c->OMSetDepthStencilState(depthState.Get(),0);
        // Controlled GS/PS transport with exact pair and motion proof.
        // The synthetic PS exercises bindings, not the real game's MRT4.
        tessProof.motion=true;tessCheck.issued=false;
        auto submitMotion=[](void* u) noexcept {
            auto& q=*static_cast<TessCheck*>(u);ComPtr<ID3D11Buffer> v,h,d,g,p;
            q.context->VSGetConstantBuffers(0,1,v.GetAddressOf());q.context->HSGetConstantBuffers(0,1,h.GetAddressOf());
            q.context->DSGetConstantBuffers(0,1,d.GetAddressOf());q.context->GSGetConstantBuffers(0,1,g.GetAddressOf());
            q.context->PSGetConstantBuffers(0,1,p.GetAddressOf());
            assert(v.Get()==q.upstream&&h.Get()==q.upstream&&d.Get()==q.upstream&&g&&g.Get()!=q.original&&p.Get()==g.Get());
            q.context->Draw(3,0);q.issued=true;
        };
        auto motionApply=[&](bool preflight,bool equivalent){
            return gsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),ps.Get(),dsv.Get(),w,h,{.375f,0},true,
                submitMotion,&tessCheck,true,false,preflight,equivalent,projectGs.Get(),0,false,&tessProof);
        };
        assert(motionApply(true,false)==E_INVALIDARG&&!tessCheck.issued);
        assert(motionApply(true,true)==S_OK&&!tessCheck.issued);
        clear();assert(motionApply(false,true)==S_OK&&tessCheck.issued);
        restored();restoredHs.Reset();restoredDs.Reset();
        c->HSGetConstantBuffers(0,1,restoredHs.GetAddressOf());c->DSGetConstantBuffers(0,1,restoredDs.GetAddressOf());
        assert(restoredHs.Get()==second.Get()&&restoredDs.Get()==second.Get());
    }
    // A separate final DS emits SV_Position instead of world POSITION.
    // The intermediate DS above must not be accepted as a raster proof.
    std::string finalSource=tessSource;
    const auto sig=finalSource.find("V domainMain(");
    const auto body=finalSource.find("V v; v.p=patch[0]");
    assert(sig!=std::string::npos&&body!=std::string::npos);
    finalSource.replace(body,2,"R ");
    finalSource.replace(sig,2,"R ");
    finalSource.insert(0,"struct R { float4 p:SV_Position; };\n");
    ComPtr<ID3DBlob> finalCode;
    ComPtr<ID3D11DomainShader> finalDomain;
    assert(SUCCEEDED(D3DCompile(finalSource.data(),finalSource.size(),nullptr,nullptr,nullptr,"domainMain","ds_5_0",0,0,finalCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateDomainShader(finalCode->GetBufferPointer(),finalCode->GetBufferSize(),nullptr,finalDomain.GetAddressOf())));
    fc4native::GeometryStageLinks routing;
    assert(!routing.addViewportDomain(domain.Get(),domainCode->GetBufferPointer(),domainCode->GetBufferSize()));
    assert(!routing.viewportZeroDomain(finalDomain.Get()));
    assert(routing.addViewportDomain(finalDomain.Get(),finalCode->GetBufferPointer(),finalCode->GetBufferSize()));
    assert(routing.viewportZeroDomain(finalDomain.Get()));
    c->GSSetShader(nullptr,nullptr,0);
    c->DSSetShader(finalDomain.Get(),nullptr,0);
    auto dsPreflight=[&](ID3D11DomainShader* proof){
        return fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,nullptr,true,nullptr,proof);
    };
    assert(dsPreflight(domain.Get())==E_INVALIDARG&&!viewportSubmitted);
    assert(dsPreflight(nullptr)==S_FALSE&&!viewportSubmitted);
    assert(dsPreflight(finalDomain.Get())==S_OK&&!viewportSubmitted);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,worldVs.Get(),true,nullptr,finalDomain.Get())==E_INVALIDARG&&!viewportSubmitted);
    clear();
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,draw,c,false,nullptr,true,nullptr,finalDomain.Get())==S_OK);
    gsCount=2;c->RSGetViewports(&gsCount,gsAfter);
    assert(gsCount==2&&std::memcmp(gsAfter,gsMixed,sizeof(gsMixed))==0);
    // Controlled DS projection transport. Reuse the existing world VS
    // and HS, but project only in the final DS. No production hook uses it.
    auto projectedSource=finalSource;
    const auto ret=projectedSource.find("return v;");
    assert(ret!=std::string::npos);
    projectedSource.insert(ret,"v.p=mul(v.p,M); ");
    projectedSource.insert(0,"cbuffer Camera:register(b0){column_major float4x4 M:packoffset(c44);};\n");
    ComPtr<ID3DBlob> projectedCode;ComPtr<ID3D11DomainShader> projectedDs;
    assert(SUCCEEDED(D3DCompile(projectedSource.data(),projectedSource.size(),nullptr,nullptr,nullptr,"domainMain","ds_5_0",0,0,projectedCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateDomainShader(projectedCode->GetBufferPointer(),projectedCode->GetBufferSize(),nullptr,projectedDs.GetAddressOf())));
    c->DSSetShader(projectedDs.Get(),nullptr,0);c->DSSetConstantBuffers(0,1,&original);
    c->HSSetConstantBuffers(0,1,&secondRaw);
    c->PSSetShader(nullptr,nullptr,0);c->OMSetRenderTargets(0,nullptr,dsv.Get());
    c->OMSetDepthStencilState(nullptr,0);
    DuniaJitterDraw dsJitter;assert(dsJitter.initialize(c,sizeof(words))==S_OK);
    DuniaJitterDraw::DomainProof domainProof{hull.Get(),projectedDs.Get(),D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST};
    struct DomainCheck{ID3D11DeviceContext* c;ID3D11Buffer* original;ID3D11Buffer* upstream;bool issued;};
    DomainCheck domainCheck{c,cb.Get(),second.Get(),false};
    auto domainDraw=[](void* u) noexcept {
        auto& q=*static_cast<DomainCheck*>(u);ComPtr<ID3D11Buffer> v,h,d,p;
        q.c->VSGetConstantBuffers(0,1,v.GetAddressOf());q.c->HSGetConstantBuffers(0,1,h.GetAddressOf());
        q.c->DSGetConstantBuffers(0,1,d.GetAddressOf());q.c->PSGetConstantBuffers(0,1,p.GetAddressOf());
        assert(v.Get()==q.upstream&&h.Get()==q.upstream&&d&&d.Get()!=q.original&&p.Get()==q.original);
        q.c->Draw(3,0);q.issued=true;
    };
    auto dsApply=[&](const DuniaJitterDraw::DomainProof* proof,bool preflight=false){
        return dsJitter.drawFromUpload(c,reader,cb.Get(),worldVs.Get(),nullptr,dsv.Get(),w,h,{.375f,0},true,
            domainDraw,&domainCheck,true,true,preflight,false,nullptr,0,false,proof);
    };
    assert(dsApply(nullptr)==E_INVALIDARG&&!domainCheck.issued);
    assert(dsApply(&domainProof,true)==S_OK&&!domainCheck.issued);
    auto dsRestored=[&](){
        ComPtr<ID3D11Buffer> v,h,d,p;UINT first=999,count=0;
        c->VSGetConstantBuffers(0,1,v.GetAddressOf());c->HSGetConstantBuffers(0,1,h.GetAddressOf());
        ComPtr<ID3D11DeviceContext1> rangeContext;assert(SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(rangeContext.GetAddressOf()))));
        rangeContext->DSGetConstantBuffers1(0,1,d.GetAddressOf(),&first,&count);
        c->PSGetConstantBuffers(0,1,p.GetAddressOf());
        assert(v.Get()==second.Get()&&h.Get()==second.Get()&&d.Get()==cb.Get()&&p.Get()==cb.Get()&&first==0&&count>=sizeof(words)/16);
    };
    dsRestored();
    c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(dsApply(&domainProof)==S_OK&&domainCheck.issued);dsRestored();
    domainCheck.issued=false;c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST);
    assert(dsApply(&domainProof)==E_INVALIDARG&&!domainCheck.issued);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST);
    c->DSSetConstantBuffers(0,1,&secondRaw);assert(dsApply(&domainProof)==E_INVALIDARG&&!domainCheck.issued);
    c->DSSetConstantBuffers(0,1,&original);c->DSSetShader(finalDomain.Get(),nullptr,0);
    assert(dsApply(&domainProof)==E_INVALIDARG&&!domainCheck.issued);dsRestored();
    // Exercise the real callback ABI as well as direct DS transport.
    c->DSSetShader(projectedDs.Get(),nullptr,0);
    DuniaNativeJitterBinding domainBinding{};
    domainBinding.draw=&dsJitter;domainBinding.read=reader;domainBinding.allowEquivalentPixelSource=true;
    domainBinding.policy=[](void*,const FC4NativeGeometryDraw*,sl::float2* j) noexcept -> HRESULT {
        *j={.375f,0};return S_OK;
    };
    FC4NativeGeometryDraw domainInfo{};
    domainInfo.context=c;domainInfo.source=cb.Get();domainInfo.vertex=worldVs.Get();domainInfo.depth=dsv.Get();
    domainInfo.width=w;domainInfo.height=h;domainInfo.interval=1;domainInfo.ordinal=1;
    domainInfo.elements=3;domainInfo.instances=1;domainInfo.fixedJitter=TRUE;domainInfo.jitter[0]=.375f;
    domainInfo.vertexClass=8;domainInfo.viewportZeroVerified=TRUE;domainInfo.depthOnlyVerified=TRUE;
    domainInfo.projectionHull=hull.Get();domainInfo.projectionDomain=projectedDs.Get();
    domainInfo.projectionTopology=D3D11_PRIMITIVE_TOPOLOGY_3_CONTROL_POINT_PATCHLIST;domainInfo.preflightOnly=TRUE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&!domainCheck.issued);
    domainInfo.projectionHull=nullptr;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionHull=hull.Get();domainBinding.allowEquivalentPixelSource=false;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainBinding.allowEquivalentPixelSource=true;domainInfo.pixel=ps.Get();
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.pixel=nullptr;domainInfo.preflightOnly=FALSE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&domainCheck.issued);dsRestored();
    // Controlled DS material: interpolate an unmodified user varying,
    // patch only DS position and keep VS/HS/PS constants unchanged.
    auto dsMaterialSource=projectedSource;
    const auto structPos=dsMaterialSource.find("struct R { float4 p:SV_Position; };");
    assert(structPos!=std::string::npos);
    dsMaterialSource.replace(structPos,std::strlen("struct R { float4 p:SV_Position; };"),
        "struct R { float a:TEXCOORD0; float4 p:SV_Position; };");
    const auto assignPos=dsMaterialSource.find("v.p=mul(v.p,M);");
    assert(assignPos!=std::string::npos);
    dsMaterialSource.insert(assignPos,"v.a=b.x; ");
    ComPtr<ID3DBlob> dsMaterialCode;ComPtr<ID3D11DomainShader> dsMaterial;
    assert(SUCCEEDED(D3DCompile(dsMaterialSource.data(),dsMaterialSource.size(),nullptr,nullptr,nullptr,"domainMain","ds_5_0",0,0,dsMaterialCode.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateDomainShader(dsMaterialCode->GetBufferPointer(),dsMaterialCode->GetBufferSize(),nullptr,dsMaterial.GetAddressOf())));
    assert(routing.addDomain(dsMaterial.Get(),dsMaterialCode->GetBufferPointer(),dsMaterialCode->GetBufferSize()));
    assert(routing.addPixel(materialPS.Get(),materialCode->GetBufferPointer(),materialCode->GetBufferSize()));
    assert(routing.matchesDomainMaterial(dsMaterial.Get(),materialPS.Get()));
    assert(!routing.matchesDomainMaterial(projectedDs.Get(),materialPS.Get()));
    // A coverage-only PS is not a material/motion producer. Its linked
    // ordinary varying remains unmodified by DS projection substitution.
    assert(routing.addPixel(cp.Get(),cpb->GetBufferPointer(),cpb->GetBufferSize()));
    assert(routing.matchesDomainMaterial(dsMaterial.Get(),cp.Get()));
    assert(!routing.matchesDomainMaterial(projectedDs.Get(),cp.Get()));
    c->DSSetShader(dsMaterial.Get(),nullptr,0);c->PSSetShader(cp.Get(),nullptr,0);
    c->OMSetRenderTargets(0,nullptr,dsv.Get());c->OMSetDepthStencilState(nullptr,0);
    domainInfo.vertexClass=8;domainInfo.pixel=cp.Get();domainInfo.projectionDomain=dsMaterial.Get();
    domainInfo.depthOnlyVerified=TRUE;domainInfo.preflightOnly=TRUE;
    domainInfo.pixelSha256[0]='b';domainCheck.issued=false;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionCoveragePixel=TRUE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&!domainCheck.issued);dsRestored();
    domainInfo.pixelSha256[0]=0;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.pixelSha256[0]='b';
    c->OMSetRenderTargets(1,&out,dsv.Get());
    domainInfo.projectionCoveragePixel=FALSE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionCoveragePixel=TRUE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&!domainCheck.issued);
    domainInfo.preflightOnly=FALSE;clear();c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&domainCheck.issued);dsRestored();
    c->CopyResource(read.Get(),target.Get());D3D11_MAPPED_SUBRESOURCE dsCoverageColor{};
    assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&dsCoverageColor)));
    for(UINT y=0;y<h;++y){
        const auto* row=reinterpret_cast<const float*>(static_cast<const unsigned char*>(dsCoverageColor.pData)+y*dsCoverageColor.RowPitch);
        for(UINT x=0;x<w*4;++x)assert(row[x]==0.f);
    }
    c->Unmap(read.Get(),0);
    domainInfo.projectionCoveragePixel=FALSE;
    c->DSSetShader(dsMaterial.Get(),nullptr,0);c->PSSetShader(materialPS.Get(),nullptr,0);
    c->OMSetRenderTargets(1,&out,dsv.Get());c->OMSetDepthStencilState(materialState.Get(),0);
    domainInfo.vertexClass=9;domainInfo.pixel=materialPS.Get();domainInfo.depthOnlyVerified=FALSE;
    domainInfo.projectionDomain=dsMaterial.Get();domainInfo.vertexSha256[0]='a';domainInfo.pixelSha256[0]='b';
    domainInfo.preflightOnly=TRUE;domainCheck.issued=false;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionMaterialSlots=1u;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&!domainCheck.issued);
    domainInfo.projectionDomain=projectedDs.Get();
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionDomain=dsMaterial.Get();domainInfo.depthOnlyVerified=TRUE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.depthOnlyVerified=FALSE;domainInfo.preflightOnly=FALSE;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&domainCheck.issued);dsRestored();
    // Synthetic motion policy tests transport only. The real hook separately
    // verifies previous clip, exact archived PS and actual MRT4 resource.
    c->DSSetShader(projectedDs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    c->OMSetDepthStencilState(depthState.Get(),0);
    domainInfo.vertexClass=10;domainInfo.pixel=ps.Get();domainInfo.projectionDomain=projectedDs.Get();domainInfo.projectionMaterialSlots=0;
    assert(!fc4native::archivedMotionPair(domainInfo));
    std::memcpy(domainInfo.pixelSha256,fc4native::objectShaders[0].data(),64);
    assert(fc4native::archivedMotionPair(domainInfo));
    assert(!fc4native::projectionLateColorCandidate(domainInfo));
    assert(!fc4native::archivedMotionTarget(domainInfo)); // no MRT4
    // Pre-seal color-only use of the same admitted motion class must not
    // reserve a motion target. Require exact live tessellation identities
    // and independently read-only temporal output state.
    assert(!fc4native::projectionMotionAdmission(domainInfo,true).readOnlyColor);
    c->OMSetDepthStencilState(materialState.Get(),0);
    const auto domainColorAdmission=fc4native::projectionMotionAdmission(domainInfo,true);
    assert(!domainColorAdmission.target&&domainColorAdmission.readOnlyColor);
    assert(!fc4native::projectionMotionAdmission(domainInfo,false).readOnlyColor);
    // The late path must independently establish exactly the same
    // temporal read-only state; it cannot reserve or replace MRT4.
    assert(fc4native::projectionLateColorCandidate(domainInfo));
    auto wrongDomainColor=domainInfo;wrongDomainColor.projectionDomain=dsMaterial.Get();
    assert(!fc4native::projectionMotionAdmission(wrongDomainColor,true).readOnlyColor);
    assert(!fc4native::projectionLateColorCandidate(wrongDomainColor));
    wrongDomainColor=domainInfo;wrongDomainColor.projectionTopology=D3D11_PRIMITIVE_TOPOLOGY_4_CONTROL_POINT_PATCHLIST;
    assert(!fc4native::projectionMotionAdmission(wrongDomainColor,true).readOnlyColor);
    assert(!fc4native::projectionLateColorCandidate(wrongDomainColor));
    // The host's color-only admission is not a motion-camera witness.
    // Use the actual callback and reject a forged read-only role when
    // depth writes are restored. The flag must be consumed per call.
    const auto ordinaryDomainPolicy=domainBinding.policy;
    domainBinding.user=&domainBinding;
    domainBinding.policy=[](void* u,const FC4NativeGeometryDraw*,sl::float2* j) noexcept -> HRESULT {
        static_cast<DuniaNativeJitterBinding*>(u)->readOnlyMotionColor=true;
        *j={.375f,0};return S_OK;
    };
    domainInfo.preflightOnly=TRUE;domainCheck.issued=false;
    std::array<float,232> colorCamera{};
    std::memcpy(colorCamera.data(),words.data(),sizeof(colorCamera));
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==S_OK&&!domainCheck.issued);
    assert(!domainBinding.readOnlyMotionColor);
    assert(!dsJitter.witness().matchesPublicationCamera(domainInfo.interval,colorCamera,w,h));
    c->OMSetDepthStencilState(depthState.Get(),0);
    assert(!fc4native::projectionLateColorCandidate(domainInfo));
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    assert(!domainBinding.readOnlyMotionColor);
    domainBinding.policy=ordinaryDomainPolicy;domainBinding.user=nullptr;
    auto domainMotionDraw=[](void* u) noexcept {
        auto& q=*static_cast<DomainCheck*>(u);ComPtr<ID3D11Buffer> v,h,d,p;
        q.c->VSGetConstantBuffers(0,1,v.GetAddressOf());q.c->HSGetConstantBuffers(0,1,h.GetAddressOf());
        q.c->DSGetConstantBuffers(0,1,d.GetAddressOf());q.c->PSGetConstantBuffers(0,1,p.GetAddressOf());
        assert(v.Get()==q.upstream&&h.Get()==q.upstream&&d&&d.Get()!=q.original&&p.Get()==d.Get());
        q.c->Draw(3,0);q.issued=true;
    };
    domainInfo.preflightOnly=TRUE;domainCheck.issued=false;
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainMotionDraw,&domainCheck)==S_OK&&!domainCheck.issued);dsRestored();
    assert(dsJitter.witness().matchesPublicationCamera(domainInfo.interval,colorCamera,w,h));
    domainInfo.projectionHull=nullptr;
    assert(!fc4native::archivedMotionPair(domainInfo));
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainMotionDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.projectionHull=hull.Get();domainInfo.depthOnlyVerified=TRUE;
    assert(!fc4native::archivedMotionPair(domainInfo));
    assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainMotionDraw,&domainCheck)==E_INVALIDARG&&!domainCheck.issued);
    domainInfo.depthOnlyVerified=FALSE;domainInfo.preflightOnly=FALSE;
    clear();assert(DuniaNativeJitterBinding::apply(&domainBinding,&domainInfo,domainMotionDraw,&domainCheck)==S_OK&&domainCheck.issued);dsRestored();
    c->DSSetConstantBuffers(0,1,&secondRaw);c->HSSetConstantBuffers(0,1,&secondRaw);
    c->PSSetShader(ps.Get(),nullptr,0);c->OMSetRenderTargets(1,&out,dsv.Get());
    c->OMSetDepthStencilState(depthState.Get(),0);
    // The DS callback fixture left projectedDs bound. Restore the
    // expected finalDomain before testing the independent missing-HS gate.
    c->DSSetShader(finalDomain.Get(),nullptr,0);
    c->HSSetShader(nullptr,nullptr,0);
    assert(dsPreflight(finalDomain.Get())==S_FALSE&&!viewportSubmitted);
    routing.reset();assert(!routing.viewportZeroDomain(finalDomain.Get()));
    c->DSSetShader(domain.Get(),nullptr,0);c->GSSetShader(projectGs.Get(),nullptr,0);
    c->HSSetShader(nullptr,nullptr,0);
    assert(tessPreflight()==S_FALSE&&!viewportSubmitted);
    c->DSSetShader(nullptr,nullptr,0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->GSSetShader(nullptr,nullptr,0);
    assert(fc4native::scopedViewportJitter(c,dsv.Get(),w,h,.375f,0,true,markViewport,&viewportSubmitted,true,nullptr,true,projectGs.Get())==E_INVALIDARG&&!viewportSubmitted);
    c->GSSetShader(projectGs.Get(),nullptr,0);
    c->RSSetViewports(1,&vp);
    clear();c->Draw(3,0);pixels(false);
    c->GSSetConstantBuffers(0,1,&secondRaw);assert(gsApply(projectGs.Get())==E_INVALIDARG);
    c->GSSetConstantBuffers(0,1,&original);c->GSSetShader(nullptr,nullptr,0);
    assert(gsApply(projectGs.Get())==E_INVALIDARG);
    // Exercise the actual native callback bridge, not only the direct
    // adapter. Private class 4 must remain depth-only, preserve VS and PS
    // bindings, validate without submitting, and refuse missing GS proof.
    c->GSSetShader(projectGs.Get(),nullptr,0);
    c->PSSetShader(nullptr,nullptr,0);c->OMSetRenderTargets(0,nullptr,dsv.Get());
    c->OMSetDepthStencilState(nullptr,0);
    DuniaNativeJitterBinding nativeBinding{};
    nativeBinding.draw=&gsJitter;nativeBinding.read=reader;
    nativeBinding.allowEquivalentPixelSource=true;
    nativeBinding.policy=[](void*,const FC4NativeGeometryDraw*,sl::float2* j) noexcept -> HRESULT {
        *j={.375f,0};return S_OK;
    };
    FC4NativeGeometryDraw nativeInfo{};
    nativeInfo.context=c;nativeInfo.source=cb.Get();nativeInfo.vertex=worldVs.Get();nativeInfo.depth=dsv.Get();
    nativeInfo.width=w;nativeInfo.height=h;nativeInfo.interval=1;nativeInfo.ordinal=1;
    nativeInfo.elements=3;nativeInfo.instances=1;nativeInfo.fixedJitter=TRUE;nativeInfo.jitter[0]=.375f;
    nativeInfo.vertexClass=4;nativeInfo.viewportZeroVerified=TRUE;nativeInfo.depthOnlyVerified=TRUE;
    nativeInfo.geometry=projectGs.Get();nativeInfo.preflightOnly=TRUE;
    submitted=false;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==S_OK&&!submitted);
    nativeInfo.geometry=nullptr;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==E_INVALIDARG&&!submitted);
    nativeInfo.geometry=projectGs.Get();nativeInfo.depthOnlyVerified=FALSE;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==E_INVALIDARG&&!submitted);
    nativeInfo.depthOnlyVerified=TRUE;nativeBinding.allowEquivalentPixelSource=false;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==E_INVALIDARG&&!submitted);
    nativeBinding.allowEquivalentPixelSource=true;nativeInfo.preflightOnly=FALSE;
    c->ClearDepthStencilView(dsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,draw,c)==S_OK);
    restored();
    c->PSSetShader(ps.Get(),nullptr,0);
    auto* originalRt=rtv.Get();c->OMSetRenderTargets(1,&originalRt,dsv.Get());
    c->OMSetDepthStencilState(depthState.Get(),0); // restore preceding color-test state
    // Class 5 is explicitly motion-producing; synthetic policy verifies
    // transport and compensation only, not the archived game PS identity.
    nativeInfo.vertexClass=5;nativeInfo.pixel=ps.Get();nativeInfo.depthOnlyVerified=FALSE;
    nativeInfo.preflightOnly=TRUE;submitted=false;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==S_OK&&!submitted);
    nativeInfo.preflightOnly=FALSE;clear();
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,draw,c)==S_OK);pixels(true);restored();
    nativeInfo.depthOnlyVerified=TRUE;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,draw,c)==E_INVALIDARG);
    // A valid upload generation cannot change the previous camera within
    // the same render interval, even when shader bindings still agree.
    std::array<float,232> originalCamera{};
    std::memcpy(originalCamera.data(),words.data(),sizeof(originalCamera));
    assert(gsJitter.witness().matches(1,originalCamera));
    auto movedCamera=words;movedCamera[36]+=1.f;
    assert(c->Map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map)==S_OK);
    mirror.map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,&map,true);std::memcpy(map.pData,movedCamera.data(),sizeof(movedCamera));
    mirror.beforeUnmap(cb.Get(),0,true);c->Unmap(cb.Get(),0);mirror.afterUnmap(cb.Get(),0,true);
    nativeInfo.depthOnlyVerified=FALSE;nativeInfo.preflightOnly=TRUE;submitted=false;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==E_INVALIDARG&&!submitted);
    assert(gsJitter.witness().matches(1,originalCamera));
    nativeInfo.interval=2;
    assert(DuniaNativeJitterBinding::apply(&nativeBinding,&nativeInfo,forbidden,&submitted)==S_OK&&!submitted);
    std::array<float,232> movedPrefix{};
    std::memcpy(movedPrefix.data(),movedCamera.data(),sizeof(movedPrefix));
    assert(gsJitter.witness().matches(2,movedPrefix)&&!gsJitter.witness().matches(2,originalCamera));
    c->GSSetShader(nullptr,nullptr,0);
    c->VSSetShader(vs.Get(),nullptr,0);c->VSSetConstantBuffers(0,1,&original);
    ID3D11Buffer* noGeometryBuffer=nullptr;c->GSSetConstantBuffers(0,1,&noGeometryBuffer);
    mirror.invalidate(cb.Get());assert(apply({.375f,0},true)==E_INVALIDARG);
    clear();c->Draw(3,0);pixels(false);activeMirror=nullptr;
    c->ClearState();
}
int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())));
    checkRasterJitter(d.Get(),c.Get());
    const auto nativePlan=nativeTexturePlan(3840,2160,3840,2160,true,false);
    assert(nativePlan.inputs==165888000ull&&nativePlan.output==66355200ull&&!nativePlan.postFx);
    const auto srPlan=nativeTexturePlan(2560,1440,3840,2160,true,true);
    assert(srPlan.inputs==73728000ull&&srPlan.output==66355200ull&&srPlan.postFx==41472000ull);
    assert(nativeTexturePlan(64,36,64,36,false,false).total()==UINT64(64)*36*24);
    assert(!nativeTexturePlan(0,36,64,36,true,true).total());
    assert(!nativeTexturePlan(64,36,UINT(-1),36,true,true).total());
    assert(localMemoryHeadroom({100,40,0,0})==60&&localMemoryHeadroom({100,120,0,0})==0);
    LocalMemoryBudget budget{1,2,3,4};
    assert(queryLocalMemoryBudget(nullptr,budget)==E_INVALIDARG&&!budget.budget&&!budget.usage&&!budget.reservation&&!budget.availableForReservation);
    const auto budgetResult=queryLocalMemoryBudget(d.Get(),budget);
    // WARP may not expose a meaningful local video memory budget.
    if(budgetResult==S_OK)assert(budget.budget>0);
    else assert(!budget.budget&&!budget.usage&&!budget.reservation&&!budget.availableForReservation);
    SessionApi api{};api.core.init=init;api.core.shutdown=shutdown;api.core.device=device;api.core.supported=supported;api.core.upgrade=upgrade;api.feature=feature;
    api.core.token=token;api.core.constants=constants;api.core.tag=tag;api.core.evaluate=evaluate;api.core.freeResources=release;
    Session session(api,{96,54,false,true});const wchar_t* path[]={L"mock"};
    assert(session.start(path,1,1,nullptr,true).outcome==Outcome::ready);
    uint8_t luid[8]{};sl::AdapterInfo info{};info.deviceLUID=luid;info.deviceLUIDSizeInBytes=8;
    assert(session.bindDevice(d.Get(),info).outcome==Outcome::ready);
    Presentation p{d.Get()};assert(session.bindPresentation(p,true).outcome==Outcome::ready);
    assert(session.prepare(true,true,1).outcome==Outcome::ready);
    // Controlled material sampler: actual WARP state creation, not a game binding.
    {
        D3D11_TEXTURE2D_DESC desc{};desc.Width=desc.Height=32;desc.ArraySize=1;desc.MipLevels=6;
        desc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;desc.SampleDesc.Count=1;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> material;ComPtr<ID3D11ShaderResourceView> srv,single;
        assert(SUCCEEDED(d->CreateTexture2D(&desc,nullptr,material.GetAddressOf())));
        assert(SUCCEEDED(d->CreateShaderResourceView(material.Get(),nullptr,srv.GetAddressOf())));
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};vd.Format=desc.Format;vd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;vd.Texture2D.MipLevels=1;
        assert(SUCCEEDED(d->CreateShaderResourceView(material.Get(),&vd,single.GetAddressOf())));
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=D3D11_TEXTURE_ADDRESS_WRAP;sd.AddressV=D3D11_TEXTURE_ADDRESS_CLAMP;sd.AddressW=D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;sd.MaxAnisotropy=1;sd.MaxLOD=D3D11_FLOAT32_MAX;sd.MipLODBias=.25f;
        ComPtr<ID3D11SamplerState> native,variant,comparison;
        assert(SUCCEEDED(d->CreateSamplerState(&sd,native.GetAddressOf())));
        auto* bound=native.Get();c->PSSetSamplers(3,1,&bound);
        SceneSamplerEvidence proof{true,true,true};
        auto make=[&](ID3D11SamplerState* s,ID3D11ShaderResourceView* v,SceneSamplerEvidence ev,UINT af){
            return createSceneSamplerVariant(d.Get(),session,s,v,ev,af,variant.GetAddressOf());};
        assert(FAILED(make(native.Get(),srv.Get(),{},16))&&!variant);
        assert(FAILED(make(native.Get(),single.Get(),proof,16))&&!variant);
        assert(FAILED(make(native.Get(),srv.Get(),proof,3))&&!variant);
        auto cmp=sd;cmp.Filter=D3D11_FILTER_COMPARISON_MIN_MAG_MIP_LINEAR;cmp.ComparisonFunc=D3D11_COMPARISON_LESS;
        assert(SUCCEEDED(d->CreateSamplerState(&cmp,comparison.GetAddressOf())));
        assert(FAILED(make(comparison.Get(),srv.Get(),proof,16))&&!variant);
        assert(SUCCEEDED(make(native.Get(),srv.Get(),proof,16))&&variant);
        D3D11_SAMPLER_DESC actual{};variant->GetDesc(&actual);
        assert(actual.Filter==D3D11_FILTER_ANISOTROPIC&&actual.MaxAnisotropy==16&&std::abs(actual.MipLODBias+1.3349625f)<.0001f);
        assert(actual.AddressU==sd.AddressU&&actual.AddressV==sd.AddressV&&actual.AddressW==sd.AddressW&&actual.MinLOD==sd.MinLOD&&actual.MaxLOD==sd.MaxLOD);
        ComPtr<ID3D11SamplerState> current;c->PSGetSamplers(3,1,current.GetAddressOf());assert(current.Get()==native.Get());
        assert(FAILED(make(native.Get(),srv.Get(),proof,16)));
        variant.Reset();assert(SUCCEEDED(make(native.Get(),srv.Get(),proof,0)));
        variant->GetDesc(&actual);// MaxAnisotropy is unused in trilinear filtering; the driver may canonicalize it.
        assert(actual.Filter==sd.Filter&&std::abs(actual.MipLODBias+1.3349625f)<.0001f);
        native->GetDesc(&actual);assert(actual.MipLODBias==sd.MipLODBias&&actual.Filter==sd.Filter);
        bound=nullptr;c->PSSetSamplers(3,1,&bound);
    }
    D3DFrameExecutor exec;assert(SUCCEEDED(exec.initialize(c.Get(),d.Get()))&&exec.matches(c.Get()));
    D3DRenderTargets targets;
    assert(FAILED(createRenderTargets(d.Get(),64,40,96,54,targets))&&targets.empty());
    assert(FAILED(createRenderTargets(d.Get(),96,54,96,54,targets))&&targets.empty());
    assert(SUCCEEDED(createRenderTargets(d.Get(),64,36,96,54,targets)));
    assert(FAILED(createRenderTargets(d.Get(),64,36,96,54,targets)));
    // Controlled output-resolution pair: native post-FX color and luminance
    // must be allocated together, never as mixed-sample attachments.
    {
        D3DPostFxTargets post;
        assert(FAILED(createSingleSamplePostFxTargets(d.Get(),0,54,post))&&post.empty());
        assert(FAILED(createSingleSamplePostFxTargets(d.Get(),16385,54,post))&&post.empty());
        assert(SUCCEEDED(createSingleSamplePostFxTargets(d.Get(),96,54,post)));
        auto* original=post.color.Get();
        assert(FAILED(createSingleSamplePostFxTargets(d.Get(),192,108,post))&&post.color.Get()==original);
        assert(post.color.Get()!=post.luminance.Get());
        auto check=[&](ID3D11Texture2D* texture,ID3D11RenderTargetView* rtv,ID3D11ShaderResourceView* srv,DXGI_FORMAT format){
            D3D11_TEXTURE2D_DESC td{};texture->GetDesc(&td);
            assert(td.Width==96&&td.Height==54&&td.MipLevels==1&&td.ArraySize==1&&td.SampleDesc.Count==1&&td.SampleDesc.Quality==0&&td.Format==format);
            D3D11_RENDER_TARGET_VIEW_DESC rd{};rtv->GetDesc(&rd);
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};srv->GetDesc(&sd);
            assert(rd.Format==format&&rd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&rd.Texture2D.MipSlice==0);
            assert(sd.Format==format&&sd.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&sd.Texture2D.MostDetailedMip==0&&sd.Texture2D.MipLevels==1);
        };
        check(post.color.Get(),post.colorRtv.Get(),post.colorSrv.Get(),DXGI_FORMAT_B8G8R8A8_UNORM);
        check(post.luminance.Get(),post.luminanceRtv.Get(),post.luminanceSrv.Get(),DXGI_FORMAT_R8_UNORM);
        ID3D11RenderTargetView* mrt[]{post.colorRtv.Get(),post.luminanceRtv.Get()};
        c->OMSetRenderTargets(2,mrt,nullptr);
        ComPtr<ID3D11RenderTargetView> first,second;
        ID3D11RenderTargetView* bound[2]{};c->OMGetRenderTargets(2,bound,nullptr);
        first.Attach(bound[0]);second.Attach(bound[1]);
        assert(first.Get()==mrt[0]&&second.Get()==mrt[1]);
        c->OMSetRenderTargets(0,nullptr,nullptr);
    }
    auto& color=targets.color;auto& depth=targets.depth;auto& motion=targets.motion;auto& out=targets.output;
    D3D11_TEXTURE2D_DESC td{};depth->GetDesc(&td);
    assert(td.Width==64&&td.Height==36&&td.Format==DXGI_FORMAT_R32_TYPELESS&&td.SampleDesc.Count==1);
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{};targets.depthDsv->GetDesc(&dd);assert(dd.Format==DXGI_FORMAT_D32_FLOAT);
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};targets.depthSrv->GetDesc(&sd);assert(sd.Format==DXGI_FORMAT_R32_FLOAT);
    // Bind actual internal render targets, clear and unbind before evaluation.
    ID3D11RenderTargetView* views[]{targets.colorRtv.Get(),targets.motionRtv.Get()};
    c->OMSetRenderTargets(2,views,targets.depthDsv.Get());
    const float zero[4]{};c->ClearRenderTargetView(views[0],zero);c->ClearRenderTargetView(views[1],zero);
    c->ClearDepthStencilView(targets.depthDsv.Get(),D3D11_CLEAR_DEPTH,1.f,0);
    c->OMSetRenderTargets(0,nullptr,nullptr);
    D3DFrame f{};f.color=expected[0]=color.Get();f.output=expected[1]=out.Get();f.depth=expected[2]=depth.Get();f.motion=expected[3]=motion.Get();
    f.semanticsVerified=f.resolutionSeparated=f.hudSeparate=f.safeBoundary=f.hdr=f.autoExposure=true;
    auto& k=f.constants;for(auto m:{&k.cameraViewToClip,&k.clipToCameraView,&k.clipToPrevClip,&k.prevClipToClip})for(unsigned i=0;i<4;++i)(*m)[i]={float(i==0),float(i==1),float(i==2),float(i==3)};
    k.jitterOffset={0.25f,-0.25f};k.mvecScale={1,1};k.cameraPos={0,0,0};k.cameraUp={0,1,0};k.cameraRight={1,0,0};k.cameraFwd={0,0,1};k.cameraNear=.1f;k.cameraFar=1000;k.cameraFOV=1;k.cameraAspectRatio=16.f/9;
    k.depthInverted=sl::Boolean::eFalse;k.cameraMotionIncluded=sl::Boolean::eTrue;k.motionVectors3D=sl::Boolean::eFalse;k.reset=sl::Boolean::eTrue;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    auto checkState=[&](){D3D11_PRIMITIVE_TOPOLOGY t{};c->IAGetPrimitiveTopology(&t);assert(t==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);};
    for(unsigned mode=0;mode<6;++mode){
        BrokenFrameSession broken;broken.mode=mode;
        const auto refused=exec.render(broken,f);
        assert(refused.outcome==Outcome::api_failure&&broken.invalidated&&!broken.earlyPublishAccepted);
        assert(!std::strcmp(refused.stage,"evaluation callback sequence"));checkState();
    }
    auto invalid=f;invalid.safeBoundary=false;assert(exec.render(session,invalid).outcome==Outcome::missing_evidence);
    invalid=f;invalid.motion=color.Get();assert(exec.render(session,invalid).outcome==Outcome::invalid_resources);
    // Both color and output roles accept the output's FP16 descriptor,
    // so this must fail the canonical identity set, not format validation.
    invalid=f;invalid.color=f.output;
    const auto duplicateColor=exec.render(session,invalid);
    assert(duplicateColor.outcome==Outcome::invalid_resources&&
        std::strcmp(duplicateColor.stage,"resource alias")==0);
    assert(evaluated==0&&tagged==0);checkState();
    auto destination=texture(d.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,96,54);
    auto wrongFormat=texture(d.Get(),DXGI_FORMAT_R8G8B8A8_UNORM,96,54);
    assert(exec.renderTo(session,f,wrongFormat.Get()).outcome==Outcome::invalid_resources);
    assert(exec.renderTo(session,f,out.Get()).outcome==Outcome::invalid_resources);
    assert(exec.renderTo(session,f,color.Get()).outcome==Outcome::invalid_resources);
    assert(evaluated==0&&tagged==0);checkState();
    // Exercise the connected Dunia assembly -> SDK -> publication path.
    DuniaTemporalRaw raw{};for(unsigned i=0;i<4;++i)raw.currentToPrev[i*5]=1;
    raw.jitter[0]=.25f;raw.jitter[1]=-.25f;raw.sceneSize[0]=64;raw.sceneSize[1]=36;
    DuniaConvention convention{};convention.storage=MatrixStorage::rowMajor;convention.jitterUnits=JitterUnits::pixels;
    convention.verified=convention.unjitteredMatrix=convention.jitterYDown=convention.jitterSignMatches=true;
    sl::float4x4 identity{};for(unsigned i=0;i<4;++i)identity[i]={float(i==0),float(i==1),float(i==2),float(i==3)};
    CameraTransforms camera{identity,identity,identity,identity};
    DuniaFrameEvidence e{};e.renderWidth=64;e.renderHeight=36;e.outputWidth=96;e.outputHeight=54;
    e.sceneUnits=SceneSizeUnits::pixels;e.motionUnits=MotionUnits::normalized;
    e.sceneVerified=e.cameraVerified=e.depthVerified=e.motionVerified=e.sameFrameVerified=true;
    e.previousMinusCurrent=e.motionYDown=true;e.position=k.cameraPos;e.up=k.cameraUp;e.right=k.cameraRight;e.forward=k.cameraFwd;
    e.nearPlane=k.cameraNear;e.farPlane=k.cameraFar;e.verticalFov=k.cameraFOV;e.aspect=k.cameraAspectRatio;
    e.depthInverted=e.motionDilated=e.motionJittered=sl::Boolean::eFalse;e.cameraMotionIncluded=e.reset=sl::Boolean::eTrue;
    const float sy=1.f/std::tan(e.verticalFov/2),sx=sy/e.aspect,az=e.farPlane/(e.farPlane-e.nearPlane);
    camera.viewToClip[0]={sx,0,0,0};camera.viewToClip[1]={0,sy,0,0};
    camera.viewToClip[2]={0,0,az,1};camera.viewToClip[3]={0,0,-e.nearPlane*az,0};camera.previousViewToClip=camera.viewToClip;
    e.rasterProjectionVerified=true;e.rasterProjection=camera.viewToClip;
    e.rasterProjection[2].x=2*raw.jitter[0]/e.renderWidth;e.rasterProjection[2].y=-2*raw.jitter[1]/e.renderHeight;
    auto stale=e;stale.depthFrame=1;
    assert(exec.renderDuniaTo(session,f,raw,convention,camera,stale,destination.Get()).outcome==Outcome::missing_evidence);
    stale=e;stale.renderWidth=63;
    assert(exec.renderDuniaTo(session,f,raw,convention,camera,stale,destination.Get()).outcome==Outcome::invalid_resources);
    assert(evaluated==0&&tagged==0);checkState();
    assert(exec.renderDuniaTo(session,f,raw,convention,camera,e,destination.Get()).outcome==Outcome::rendered&&evaluated==1&&tagged==1);checkState();
    checkPixel(d.Get(),c.Get(),destination.Get(),0x3c00);
    // Controlled host: retire GPU work before releasing viewport resources.
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};
    ComPtr<ID3D11Query> q;assert(SUCCEEDED(d->CreateQuery(&qd,q.GetAddressOf())));
    c->End(q.Get());c->Flush();
    HRESULT wait=S_FALSE;
    const ULONGLONG start=GetTickCount64();
    while(wait==S_FALSE&&GetTickCount64()-start<5000){wait=c->GetData(q.Get(),nullptr,0,0);if(wait==S_FALSE)Sleep(1);}
    assert(wait==S_OK);
    assert(session.beginResize(true).outcome==Outcome::ready);
    assert(exec.render(session,f).outcome==Outcome::disabled&&evaluated==1);checkState();
    assert(session.finishResize(192,108,true,true,1).outcome==Outcome::ready);
    sl::DLSSOptimalSettings size{};assert(session.preparedSettings(size)&&size.optimalRenderWidth==128&&size.optimalRenderHeight==72);
    assert(exec.render(session,f).outcome==Outcome::invalid_resources&&evaluated==1);checkState();
    targets={};
    assert(SUCCEEDED(createRenderTargets(d.Get(),size.optimalRenderWidth,size.optimalRenderHeight,192,108,targets)));
    depth->GetDesc(&td);assert(td.Width==128&&td.Height==72);
    out->GetDesc(&td);assert(td.Width==192&&td.Height==108);
    f.color=expected[0]=color.Get();f.output=expected[1]=out.Get();f.depth=expected[2]=depth.Get();f.motion=expected[3]=motion.Get();
    // New textures alone are insufficient: frame token and history must be valid.
    assert(exec.render(session,f).outcome==Outcome::api_failure&&evaluated==1);checkState();
    f.index=1;f.constants.reset=sl::Boolean::eFalse;
    assert(exec.render(session,f).outcome==Outcome::api_failure&&evaluated==1);checkState();
    f.constants.reset=sl::Boolean::eTrue;
    assert(exec.renderTo(session,f,destination.Get()).outcome==Outcome::invalid_resources&&evaluated==1);checkState();
    destination=texture(d.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,192,108);
    D3DFrameExecutor::Timing timing{};assert(exec.readTiming(timing)&&timing.cpuSamples==0);
    assert(exec.setTimingEnabled(true));
    assert(exec.renderTo(session,f,destination.Get()).outcome==Outcome::rendered&&evaluated==2&&tagged==2);checkState();
    assert(exec.readTiming(timing)&&timing.cpuSamples==1&&timing.cpuTotalMs>=0&&timing.cpuPeakMs>=0);
    assert(exec.setTimingEnabled(false));
    checkPixel(d.Get(),c.Get(),destination.Get(),0x3c00);
    // Deferred route: native temporal target and destination are distinct.
    auto makeTarget=[&](UINT w,UINT h,ComPtr<ID3D11Texture2D>& tex,ComPtr<ID3D11RenderTargetView>& rtv){
        D3D11_TEXTURE2D_DESC x{};x.Width=w;x.Height=h;x.MipLevels=x.ArraySize=x.SampleDesc.Count=1;
        x.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;x.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        assert(SUCCEEDED(d->CreateTexture2D(&x,nullptr,tex.GetAddressOf())));
        assert(SUCCEEDED(d->CreateRenderTargetView(tex.Get(),nullptr,rtv.GetAddressOf())));
    };
    ComPtr<ID3D11Texture2D> native,final;ComPtr<ID3D11RenderTargetView> nativeRtv,finalRtv;
    makeTarget(128,72,native,nativeRtv);makeTarget(192,108,final,finalRtv);
    ComPtr<ID3D11ShaderResourceView> nativeSrv;assert(SUCCEEDED(d->CreateShaderResourceView(native.Get(),nullptr,nativeSrv.GetAddressOf())));
    const char code[]="Texture2D<float4> Input:register(t3); float4 main(float4 p:SV_Position):SV_Target{return Input.Load(int3(p.xy,0));}";
    ComPtr<ID3DBlob> blob;ComPtr<ID3D11PixelShader> consumer;
    assert(SUCCEEDED(D3DCompile(code,sizeof(code)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,blob.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreatePixelShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,consumer.GetAddressOf())));
    D3DHandoffRoute route{native.Get(),final.Get(),consumer.Get(),3,true,true};
    const float black[]{0,0,0,1};c->ClearRenderTargetView(finalRtv.Get(),black);
    f.index=2;f.constants.reset=sl::Boolean::eFalse;
    assert(exec.stageHandoff(session,f,route).outcome==Outcome::ready&&exec.handoffPending()&&evaluated==3);
    checkPixel(d.Get(),c.Get(),final.Get(),0);checkState();
    // Wrong consumer (null shader) must not publish; result consumed and history reset.
    assert(exec.publishHandoff(session,2,true,true).outcome==Outcome::missing_evidence&&!exec.handoffPending());
    checkPixel(d.Get(),c.Get(),final.Get(),0);
    f.index=3;f.constants.reset=sl::Boolean::eTrue;
    raw.sceneSize[0]=128;raw.sceneSize[1]=72;
    e.renderWidth=128;e.renderHeight=72;e.outputWidth=192;e.outputHeight=108;
    e.frame=e.cameraFrame=e.colorFrame=e.depthFrame=e.motionFrame=e.temporalFrame=e.rasterProjectionFrame=3;
    e.rasterProjection[2].x=2*raw.jitter[0]/e.renderWidth;e.rasterProjection[2].y=-2*raw.jitter[1]/e.renderHeight;
    auto wrongFrame=e;wrongFrame.motionFrame=2;
    assert(exec.stageDuniaHandoff(session,f,raw,convention,camera,wrongFrame,route).outcome==Outcome::missing_evidence&&evaluated==3);
    assert(exec.stageDuniaHandoff(session,f,raw,convention,camera,e,route).outcome==Outcome::ready&&evaluated==4);
    auto* targetView=finalRtv.Get();c->OMSetRenderTargets(1,&targetView,nullptr);
    auto* input=nativeSrv.Get();c->PSSetShaderResources(3,1,&input);c->PSSetShader(consumer.Get(),nullptr,0);
    D3D11_VIEWPORT vp{0,0,192,108,0,1};c->RSSetViewports(1,&vp);
    assert(exec.publishHandoff(session,3,true,true).outcome==Outcome::rendered&&!exec.handoffPending());
    checkState();
    ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(3,1,restored.GetAddressOf());assert(restored.Get()==nativeSrv.Get());
    c->OMSetRenderTargets(0,nullptr,nullptr);
    checkPixel(d.Get(),c.Get(),final.Get(),0x3c00);
    assert(exec.publishHandoff(session,3,true,true).outcome==Outcome::api_failure);
    f.index=4;f.constants.reset=sl::Boolean::eFalse;
    assert(exec.stageHandoff(session,f,route).outcome==Outcome::ready&&evaluated==5);
    assert(exec.cancelHandoff(session)&&!exec.handoffPending());
    assert(exec.publishHandoff(session,4,true,true).outcome==Outcome::api_failure);
    f.index=5;f.constants.reset=sl::Boolean::eFalse;
    invalid=f;invalid.semanticsVerified=false;assert(exec.render(session,invalid).outcome==Outcome::missing_evidence);
    assert(exec.render(session,f).outcome==Outcome::api_failure&&evaluated==5);checkState();
    // A full overwrite cannot substitute a consumer with observable side
    // effects or partial/conditional writes. Each rejected route is consumed
    // and leaves the black native target intact.
    failEval=false;
    ComPtr<ID3D11Predicate> predicate;D3D11_QUERY_DESC pd{D3D11_QUERY_OCCLUSION_PREDICATE,0};
    assert(SUCCEEDED(d->CreatePredicate(&pd,predicate.GetAddressOf())));
    D3D11_BUFFER_DESC sb{};sb.ByteWidth=256;sb.BindFlags=D3D11_BIND_STREAM_OUTPUT;
    ComPtr<ID3D11Buffer> stream;assert(SUCCEEDED(d->CreateBuffer(&sb,nullptr,stream.GetAddressOf())));
    D3D11_TEXTURE2D_DESC ud{};ud.Width=192;ud.Height=108;ud.MipLevels=ud.ArraySize=ud.SampleDesc.Count=1;
    ud.Format=DXGI_FORMAT_R32_UINT;ud.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> aux;ComPtr<ID3D11UnorderedAccessView> uav;
    assert(SUCCEEDED(d->CreateTexture2D(&ud,nullptr,aux.GetAddressOf())));
    assert(SUCCEEDED(d->CreateUnorderedAccessView(aux.Get(),nullptr,uav.GetAddressOf())));
    D3D11_BLEND_DESC bd{};auto& b0=bd.RenderTarget[0];
    b0.BlendEnable=TRUE;b0.SrcBlend=D3D11_BLEND_ONE;b0.DestBlend=D3D11_BLEND_ONE;b0.BlendOp=D3D11_BLEND_OP_ADD;
    b0.SrcBlendAlpha=D3D11_BLEND_ONE;b0.DestBlendAlpha=D3D11_BLEND_ONE;b0.BlendOpAlpha=D3D11_BLEND_OP_ADD;
    b0.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    ComPtr<ID3D11BlendState> blend;assert(SUCCEEDED(d->CreateBlendState(&bd,blend.GetAddressOf())));
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;rd.ScissorEnable=TRUE;
    ComPtr<ID3D11RasterizerState> raster;assert(SUCCEEDED(d->CreateRasterizerState(&rd,raster.GetAddressOf())));
    for(UINT i=0;i<6;++i){
        c->ClearState();c->ClearRenderTargetView(finalRtv.Get(),black);
        f.index=5+i;f.constants.reset=sl::Boolean::eTrue;
        assert(exec.stageHandoff(session,f,route).outcome==Outcome::ready&&evaluated==6+i);
        c->OMSetRenderTargets(1,&targetView,nullptr);
        c->PSSetShaderResources(3,1,&input);c->PSSetShader(consumer.Get(),nullptr,0);c->RSSetViewports(1,&vp);
        if(i==0)c->SetPredication(predicate.Get(),TRUE);
        if(i==1){auto* b=stream.Get();UINT offset=0;c->SOSetTargets(1,&b,&offset);}
        if(i==2){auto* u=uav.Get();c->OMSetRenderTargetsAndUnorderedAccessViews(1,&targetView,nullptr,1,1,&u,nullptr);}
        if(i==3)c->OMSetBlendState(blend.Get(),nullptr,~0u);
        if(i==4)c->RSSetState(raster.Get());
        if(i==5)c->OMSetBlendState(nullptr,nullptr,0);
        assert(exec.publishHandoff(session,f.index,true,true).outcome==Outcome::missing_evidence&&!exec.handoffPending());
        c->ClearState();checkPixel(d.Get(),c.Get(),final.Get(),0);
    }
    // An SDK error is terminal for this session. Run it LAST, not before
    // the recoverable route-rejection cases above.
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    f.index=11;f.constants.reset=sl::Boolean::eTrue;failEval=true;
    assert(exec.renderTo(session,f,destination.Get()).result==R::eErrorNGXFailed&&evaluated==12);checkState();
    assert(session.phase()==Phase::failed);
    // Mock wrote black to isolated output; destination still red.
    checkPixel(d.Get(),c.Get(),out.Get(),0);
    checkPixel(d.Get(),c.Get(),destination.Get(),0x3c00);
    f.index=12;failEval=false;
    assert(exec.stageHandoff(session,f,route).outcome==Outcome::disabled&&evaluated==12&&!exec.handoffPending());
    assert(session.shutdown().outcome==Outcome::ready);
    // Real WARP publication at equal extents with a mocked Streamline API.
    // The destination stays untouched until the independently verified consumer.
    Session dlaa(api,{96,54,false,true,QualityMode::dlaa});
    assert(dlaa.start(path,1,1,nullptr,true).outcome==Outcome::ready);
    assert(dlaa.bindDevice(d.Get(),info).outcome==Outcome::ready);
    Presentation p2{d.Get()};assert(dlaa.bindPresentation(p2,true).outcome==Outcome::ready);
    assert(dlaa.prepare(true,true,1).outcome==Outcome::ready);
    D3DRenderTargets nt;assert(SUCCEEDED(createRenderTargets(d.Get(),96,54,96,54,nt,true)));
    f.color=expected[0]=nt.color.Get();f.output=expected[1]=nt.output.Get();f.depth=expected[2]=nt.depth.Get();f.motion=expected[3]=nt.motion.Get();
    f.index=0;f.constants.reset=sl::Boolean::eTrue;
    ComPtr<ID3D11Texture2D> n2,final2;ComPtr<ID3D11RenderTargetView> nr2,fr2;
    makeTarget(96,54,n2,nr2);makeTarget(96,54,final2,fr2);
    ComPtr<ID3D11ShaderResourceView> ns2;assert(SUCCEEDED(d->CreateShaderResourceView(n2.Get(),nullptr,ns2.GetAddressOf())));
    D3DHandoffRoute r2{n2.Get(),final2.Get(),consumer.Get(),3,true,true};
    c->ClearState();c->ClearRenderTargetView(fr2.Get(),black);
    auto alias=r2;alias.nativeTemporalOutput=nt.color.Get();
    assert(exec.stageHandoff(dlaa,f,alias).outcome==Outcome::invalid_resources&&evaluated==12);
    alias=r2;alias.destination=alias.nativeTemporalOutput;
    const auto duplicateHandoff=exec.stageHandoff(dlaa,f,alias);
    assert(duplicateHandoff.outcome==Outcome::invalid_resources&&
        std::strcmp(duplicateHandoff.stage,"handoff resource alias")==0&&evaluated==12&&!exec.handoffPending());
    assert(exec.stageHandoff(dlaa,f,r2).outcome==Outcome::ready&&evaluated==13);
    checkPixel(d.Get(),c.Get(),final2.Get(),0);
    auto* tr2=fr2.Get();auto* sr2=ns2.Get();c->OMSetRenderTargets(1,&tr2,nullptr);
    c->PSSetShaderResources(3,1,&sr2);c->PSSetShader(consumer.Get(),nullptr,0);
    D3D11_VIEWPORT vp2{0,0,96,54,0,1};c->RSSetViewports(1,&vp2);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    assert(exec.publishHandoff(dlaa,0,true,true).outcome==Outcome::rendered);checkState();
    c->ClearState();checkPixel(d.Get(),c.Get(),final2.Get(),0x3c00);
    assert(dlaa.shutdown().outcome==Outcome::ready);
    // Complete verified-view snapshot -> Dunia assembly -> mocked SDK call.
    // No scene destination is passed or written, even when evaluation succeeds.
    Session isolated(api,{96,54,false,true});
    assert(isolated.start(path,1,1,nullptr,true).outcome==Outcome::ready);
    assert(isolated.bindDevice(d.Get(),info).outcome==Outcome::ready);
    Presentation p3{d.Get()};assert(isolated.bindPresentation(p3,true).outcome==Outcome::ready);
    assert(isolated.prepare(true,true,1).outcome==Outcome::ready);
    D3DRenderTargets inputTargets;assert(SUCCEEDED(createRenderTargets(d.Get(),64,36,96,54,inputTargets)));
    D3D11_TEXTURE2D_DESC depthDesc{};depthDesc.Width=64;depthDesc.Height=36;depthDesc.MipLevels=depthDesc.ArraySize=depthDesc.SampleDesc.Count=1;
    depthDesc.Format=DXGI_FORMAT_R32_TYPELESS;depthDesc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> rawDepth;assert(SUCCEEDED(d->CreateTexture2D(&depthDesc,nullptr,rawDepth.GetAddressOf())));
    D3D11_UNORDERED_ACCESS_VIEW_DESC depthViewDesc{};depthViewDesc.Format=DXGI_FORMAT_R32_FLOAT;depthViewDesc.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11UnorderedAccessView> rawDepthView;assert(SUCCEEDED(d->CreateUnorderedAccessView(rawDepth.Get(),&depthViewDesc,rawDepthView.GetAddressOf())));
    const float depthValue[]{.125f,0,0,0};c->ClearUnorderedAccessViewFloat(rawDepthView.Get(),depthValue);
    c->ClearRenderTargetView(inputTargets.colorRtv.Get(),black);
    const float motionValue[]{-.125f,.25f,0,0};c->ClearRenderTargetView(inputTargets.motionRtv.Get(),motionValue);
    D3DFrameViews actualViews{inputTargets.colorSrv.Get(),rawDepthView.Get(),inputTargets.motionSrv.Get()};
    D3DInputSnapshot cached;assert(SUCCEEDED(exec.snapshotInputs(actualViews,64,36,cached)));
    expected[0]=cached.color.Get();expected[1]=inputTargets.output.Get();expected[2]=cached.depth.Get();expected[3]=cached.motion.Get();
    D3DFrame isolatedFrame{};isolatedFrame.output=expected[1];isolatedFrame.index=0;
    isolatedFrame.semanticsVerified=isolatedFrame.resolutionSeparated=isolatedFrame.safeBoundary=isolatedFrame.hudSeparate=isolatedFrame.hdr=isolatedFrame.autoExposure=true;
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    // Restore a self-contained fixture after the previous resize scenario.
    auto isolatedEvidence=e;auto isolatedRaw=raw;
    isolatedEvidence.frame=isolatedEvidence.cameraFrame=isolatedEvidence.colorFrame=isolatedEvidence.depthFrame=
        isolatedEvidence.motionFrame=isolatedEvidence.temporalFrame=isolatedEvidence.rasterProjectionFrame=0;
    isolatedEvidence.renderWidth=64;isolatedEvidence.renderHeight=36;
    isolatedEvidence.outputWidth=96;isolatedEvidence.outputHeight=54;
    isolatedRaw.sceneSize[0]=64;isolatedRaw.sceneSize[1]=36;
    isolatedEvidence.rasterProjection=camera.viewToClip;
    assert(applyProjectionJitter(camera.viewToClip,64,36,{isolatedRaw.jitter[0],isolatedRaw.jitter[1]},isolatedEvidence.rasterProjection));
    auto staleEvidence=isolatedEvidence;staleEvidence.depthFrame=1;
    assert(exec.renderDuniaSnapshot(isolated,isolatedFrame,actualViews,isolatedRaw,convention,camera,staleEvidence).outcome==Outcome::missing_evidence&&evaluated==13);
    auto aliased=isolatedFrame;aliased.color=inputTargets.color.Get();
    assert(exec.renderDuniaSnapshot(isolated,aliased,actualViews,isolatedRaw,convention,camera,isolatedEvidence).outcome==Outcome::invalid_resources&&evaluated==13);
    auto noDepth=actualViews;noDepth.depth=nullptr;
    assert(exec.renderDuniaSnapshot(isolated,isolatedFrame,noDepth,isolatedRaw,convention,camera,isolatedEvidence).outcome==Outcome::invalid_resources&&evaluated==13);
    assert(exec.renderDuniaSnapshot(isolated,isolatedFrame,actualViews,isolatedRaw,convention,camera,isolatedEvidence).outcome==Outcome::rendered&&evaluated==14&&tagged==14);
    checkState();checkPixel(d.Get(),c.Get(),inputTargets.output.Get(),0x3c00);
    checkPixel(d.Get(),c.Get(),inputTargets.color.Get(),0);checkPixel(d.Get(),c.Get(),final2.Get(),0x3c00);
    // Real WARP producer draw consumes the exact mocked DLSS output directly.
    // This synthetic producer has two different output values and does not
    // stand in for the actual Dunia shader or its five-viewports configuration.
    D3DPostFxTargets post;assert(SUCCEEDED(createSingleSamplePostFxTargets(d.Get(),96,54,post)));
    constexpr char postVsCode[]=R"(
float4 main(uint i:SV_VertexID):SV_Position{
    float2 uv=float2((i<<1)&2,i&2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
)";
    constexpr char postPsCode[]=R"(
Texture2D<float4> Scene:register(t0);
struct O{float4 color:SV_Target0;float luminance:SV_Target1;};
O main(float4 p:SV_Position){
    O o;float4 scene=Scene.Load(int3(int2(p.xy),0));
    o.color=float4(scene.r*0.5,0,0,1);o.luminance=scene.r*0.25;return o;
}
)";
    ComPtr<ID3DBlob> postVb,postPb;ComPtr<ID3D11VertexShader> postVs;ComPtr<ID3D11PixelShader> postPs;
    assert(SUCCEEDED(D3DCompile(postVsCode,sizeof(postVsCode)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,postVb.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(D3DCompile(postPsCode,sizeof(postPsCode)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,postPb.GetAddressOf(),nullptr)));
    assert(SUCCEEDED(d->CreateVertexShader(postVb->GetBufferPointer(),postVb->GetBufferSize(),nullptr,postVs.GetAddressOf())));
    assert(SUCCEEDED(d->CreatePixelShader(postPb->GetBufferPointer(),postPb->GetBufferSize(),nullptr,postPs.GetAddressOf())));
    D3D11_RASTERIZER_DESC postRd{};postRd.FillMode=D3D11_FILL_SOLID;postRd.CullMode=D3D11_CULL_NONE;postRd.DepthClipEnable=TRUE;
    ComPtr<ID3D11RasterizerState> postRaster;assert(SUCCEEDED(d->CreateRasterizerState(&postRd,postRaster.GetAddressOf())));
    auto setupPost=[&](){
        c->ClearState();
        ID3D11RenderTargetView* mrt[]{post.colorRtv.Get(),post.luminanceRtv.Get()};
        c->OMSetRenderTargets(2,mrt,nullptr);
        c->ClearRenderTargetView(mrt[0],black);c->ClearRenderTargetView(mrt[1],black);
        auto* src=inputTargets.colorSrv.Get();c->PSSetShaderResources(0,1,&src);
        c->VSSetShader(postVs.Get(),nullptr,0);c->PSSetShader(postPs.Get(),nullptr,0);
        c->RSSetState(postRaster.Get());c->RSSetViewports(1,&vp2);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    };
    auto checkPost=[&](unsigned colorValue,unsigned luminanceValue){
        c->OMSetRenderTargets(0,nullptr,nullptr);
        for(unsigned i=0;i<2;++i){
            auto* tex=i?post.luminance.Get():post.color.Get();
            D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);
            ComPtr<ID3D11Texture2D> resolved;
            if(td.SampleDesc.Count>1){
                UINT support=0;assert(SUCCEEDED(d->CheckFormatSupport(td.Format,&support)));
                assert(support&D3D11_FORMAT_SUPPORT_MULTISAMPLE_RESOLVE);
                td.SampleDesc.Count=1;td.SampleDesc.Quality=0;td.BindFlags=0;
                assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,resolved.GetAddressOf())));
                c->ResolveSubresource(resolved.Get(),0,tex,0,td.Format);
                tex=resolved.Get();
            }
            td.Usage=D3D11_USAGE_STAGING;td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> staging;assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,staging.GetAddressOf())));
            c->CopyResource(staging.Get(),tex);D3D11_MAPPED_SUBRESOURCE mapped{};
            assert(SUCCEEDED(c->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped)));
            for(UINT y=0;y<td.Height;++y)for(UINT x=0;x<td.Width;++x){
                const auto* pixel=static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch+x*(i?1:4);
                if(i)assert(std::abs(int(pixel[0])-int(luminanceValue))<=1);
                else assert(pixel[0]==0&&pixel[1]==0&&std::abs(int(pixel[2])-int(colorValue))<=1&&pixel[3]==255);
            }
            c->Unmap(staging.Get(),0);
        }
    };
    D3DFrame postFrame=f;postFrame.color=expected[0]=inputTargets.color.Get();
    postFrame.output=expected[1]=inputTargets.output.Get();postFrame.depth=expected[2]=inputTargets.depth.Get();
    postFrame.motion=expected[3]=inputTargets.motion.Get();postFrame.index=1;postFrame.constants.reset=sl::Boolean::eTrue;
    D3DPostFxRoute postRoute{postPs.Get(),inputTargets.outputSrv.Get(),&post,3,0,true,true,true,true};
    setupPost();
    auto invalidPost=postRoute;invalidPost.auxiliaryInputsVerified=false;
    assert(exec.renderPostFx(isolated,postFrame,invalidPost).outcome==Outcome::missing_evidence&&evaluated==14);
    invalidPost=postRoute;invalidPost.reconstructed=inputTargets.colorSrv.Get();
    assert(exec.renderPostFx(isolated,postFrame,invalidPost).outcome==Outcome::invalid_resources&&evaluated==14);
    // Native-size AA-off publication is 1x, but must still fully overwrite
    // both MRTs. Reject before SDK evaluation, preserve the native targets.
    auto partial=bd;partial.IndependentBlendEnable=TRUE;
    partial.RenderTarget[0].BlendEnable=FALSE;
    partial.RenderTarget[1]=partial.RenderTarget[0];
    partial.RenderTarget[1].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> partialPost;
    assert(SUCCEEDED(d->CreateBlendState(&partial,partialPost.GetAddressOf())));
    for(unsigned i=0;i<3;++i){
        setupPost();
        c->OMSetBlendState(i==0?blend.Get():i==1?partialPost.Get():nullptr,nullptr,i==2?0u:~0u);
        const auto rejected=exec.renderPostFx(isolated,postFrame,postRoute);
        assert(rejected.outcome==Outcome::missing_evidence&&evaluated==14);
        ComPtr<ID3D11ShaderResourceView> retained;
        c->PSGetShaderResources(0,1,retained.GetAddressOf());
        assert(retained.Get()==inputTargets.colorSrv.Get());
        checkPost(0,0);
    }
    // A single viewport does not excuse a missing or stale explicit
    // producer attestation. Refuse before evaluation and retain native t0/MRTs.
    setupPost();
    auto exactPost=postRoute;exactPost.viewport0OnlyVerified=true;
    assert(exec.renderPostFx(isolated,postFrame,exactPost).outcome==Outcome::missing_evidence&&evaluated==14);
    exactPost.viewport0Vertex=postVs.Get();exactPost.viewport0OnlyVerified=false;
    assert(exec.renderPostFx(isolated,postFrame,exactPost).outcome==Outcome::missing_evidence&&evaluated==14);
    exactPost.viewport0OnlyVerified=true;
    c->VSSetShader(nullptr,nullptr,0);
    assert(exec.renderPostFx(isolated,postFrame,exactPost).outcome==Outcome::missing_evidence&&evaluated==14);
    ComPtr<ID3D11ShaderResourceView> retainedExactPost;
    c->PSGetShaderResources(0,1,retainedExactPost.GetAddressOf());
    assert(retainedExactPost.Get()==inputTargets.colorSrv.Get());
    checkPost(0,0);
    setupPost();
    assert(exec.renderPostFx(isolated,postFrame,exactPost).outcome==Outcome::rendered&&evaluated==15);
    ComPtr<ID3D11ShaderResourceView> restoredPost;c->PSGetShaderResources(0,1,restoredPost.GetAddressOf());
    assert(restoredPost.Get()==inputTargets.colorSrv.Get());
    checkPost(128,64);checkPixel(d.Get(),c.Get(),inputTargets.color.Get(),0);
    // Five synthetic viewports: only the first one is used by this known VS
    // (no viewport index output). The others intentionally have smaller sizes.
    // This does not identify Dunia's actual five viewport roles.
    setupPost();postFrame.index=2;
    D3D11_VIEWPORT five[]{vp2,{0,0,64,36,0,1},{0,0,48,27,0,1},{0,0,32,18,0,1},{4,3,16,9,0,1}};
    c->RSSetViewports(5,five);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==15);
    postRoute.viewport0OnlyVerified=true;postRoute.viewport0Vertex=postVs.Get();
    c->VSSetShader(nullptr,nullptr,0);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==15);
    c->VSSetShader(postVs.Get(),nullptr,0);
    std::swap(five[0],five[1]);c->RSSetViewports(5,five);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==15);
    std::swap(five[0],five[1]);c->RSSetViewports(5,five);
    auto clipped=postRd;clipped.ScissorEnable=TRUE;
    ComPtr<ID3D11RasterizerState> postClip;assert(SUCCEEDED(d->CreateRasterizerState(&clipped,postClip.GetAddressOf())));
    c->RSSetState(postClip.Get());
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==15);
    D3D11_RECT clipRect{0,0,95,54};c->RSSetScissorRects(1,&clipRect);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==15);
    clipRect.right=96;c->RSSetScissorRects(1,&clipRect);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::rendered&&evaluated==16);
    // The exact full rectangle did not require a native raster-state change.
    ComPtr<ID3D11RasterizerState> retainedRaster;c->RSGetState(retainedRaster.GetAddressOf());
    assert(retainedRaster.Get()==postClip.Get());
    UINT rectCount=1;D3D11_RECT retainedRect{};c->RSGetScissorRects(&rectCount,&retainedRect);
    assert(rectCount==1&&retainedRect.left==0&&retainedRect.top==0&&retainedRect.right==96&&retainedRect.bottom==54);
    c->RSSetState(postRaster.Get());
    D3D11_VIEWPORT after[5]{};UINT viewportCount=5;c->RSGetViewports(&viewportCount,after);
    assert(viewportCount==5);
    for(UINT i=0;i<5;++i)assert(after[i].TopLeftX==five[i].TopLeftX&&after[i].TopLeftY==five[i].TopLeftY&&
        after[i].Width==five[i].Width&&after[i].Height==five[i].Height&&after[i].MinDepth==five[i].MinDepth&&after[i].MaxDepth==five[i].MaxDepth);
    checkPost(128,64);
    // Preserve the downstream 2x resolve on a controlled host. These are
    // synthetic native-style attachments, not the original game resources.
    D3DPostFxTargets single=std::move(post);
    auto makeMs=[&](DXGI_FORMAT format,auto& tex,auto& rtv,auto& srv){
        UINT quality=0;assert(SUCCEEDED(d->CheckMultisampleQualityLevels(format,2,&quality))&&quality);
        D3D11_TEXTURE2D_DESC td{};td.Width=96;td.Height=54;td.MipLevels=td.ArraySize=1;
        td.SampleDesc.Count=2;td.Format=format;
        td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,tex.GetAddressOf())));
        assert(SUCCEEDED(d->CreateRenderTargetView(tex.Get(),nullptr,rtv.GetAddressOf())));
        assert(SUCCEEDED(d->CreateShaderResourceView(tex.Get(),nullptr,srv.GetAddressOf())));
    };
    makeMs(DXGI_FORMAT_B8G8R8A8_UNORM,post.color,post.colorRtv,post.colorSrv);
    makeMs(DXGI_FORMAT_R8_UNORM,post.luminance,post.luminanceRtv,post.luminanceSrv);
    setupPost();postFrame.index=3;
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::invalid_resources&&evaluated==16);
    postRoute.preserveNativeMsaaVerified=true;
    c->OMSetBlendState(nullptr,nullptr,1);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::missing_evidence&&evaluated==16);
    c->OMSetBlendState(nullptr,nullptr,~0u);
    assert(exec.renderPostFx(isolated,postFrame,postRoute).outcome==Outcome::rendered&&evaluated==17);
    checkPost(128,64);
    // Split the temporal boundary from the native-style post-FX producer.
    // Reuse existing actual-view snapshot and its independent temporal proof.
    // These are synthetic frames, not engine evidence.
    auto stage=[&](UINT index){
        c->ClearState();
        isolatedFrame.index=index;
        isolatedEvidence.frame=isolatedEvidence.cameraFrame=isolatedEvidence.colorFrame=isolatedEvidence.depthFrame=
            isolatedEvidence.motionFrame=isolatedEvidence.temporalFrame=isolatedEvidence.rasterProjectionFrame=index;
        expected[0]=cached.color.Get();expected[1]=inputTargets.output.Get();expected[2]=cached.depth.Get();expected[3]=cached.motion.Get();
        return exec.stageDuniaPostFx(isolated,isolatedFrame,actualViews,isolatedRaw,convention,camera,isolatedEvidence,postPs.Get(),true);
    };
    assert(stage(4).outcome==Outcome::ready&&evaluated==18&&exec.handoffPending());
    // Wrong API may not consume a pending post-FX route.
    assert(exec.publishHandoff(isolated,4,true,true).outcome==Outcome::api_failure&&exec.handoffPending());
    setupPost();
    assert(exec.publishPostFx(isolated,5,postRoute,true,true).outcome==Outcome::missing_evidence&&!exec.handoffPending());
    checkPost(0,0);
    assert(stage(5).outcome==Outcome::ready&&evaluated==19);
    setupPost();
    // An intervening native scene write is not authorized by matching ID.
    assert(exec.publishPostFx(isolated,5,postRoute,false,true).outcome==Outcome::missing_evidence&&!exec.handoffPending());
    checkPost(0,0);
    assert(stage(6).outcome==Outcome::ready&&evaluated==20);
    setupPost();
    assert(exec.cancelHandoff(isolated)&&!exec.handoffPending());
    assert(exec.publishPostFx(isolated,6,postRoute,true,true).outcome==Outcome::api_failure);
    checkPost(0,0);
    // Fresh split storage defers color allocation until the composition
    // boundary, even when the capture is canceled before use.
    {
        D3DFrameExecutor split;assert(split.initialize(c.Get(),d.Get())==S_OK);
        setupPost();
        auto* boundMotion=inputTargets.motionSrv.Get();
        c->PSSetShaderResources(1,1,&boundMotion);
        assert(split.captureDuniaDepthMotion(isolated,6,rawDepthView.Get(),boundMotion,true,true,true,true)==S_OK);
        assert(split.inputStorageBytes()==UINT64(64)*36*8);
        ComPtr<ID3D11PixelShader> retainedPS;
        c->PSGetShader(retainedPS.GetAddressOf(),nullptr,nullptr);
        assert(retainedPS.Get()==postPs.Get());
        ComPtr<ID3D11ShaderResourceView> retainedMotion;
        c->PSGetShaderResources(1,1,retainedMotion.GetAddressOf());
        assert(retainedMotion.Get()==boundMotion);
        ComPtr<ID3D11RenderTargetView> retainedRT;
        c->OMGetRenderTargets(1,retainedRT.GetAddressOf(),nullptr);
        assert(retainedRT.Get()==post.colorRtv.Get());
        UINT count=1;D3D11_VIEWPORT retainedViewport{};
        c->RSGetViewports(&count,&retainedViewport);
        assert(count==1&&retainedViewport.Width==vp2.Width&&retainedViewport.Height==vp2.Height&&
            retainedViewport.TopLeftX==vp2.TopLeftX&&retainedViewport.TopLeftY==vp2.TopLeftY);
        assert(split.cancelHandoff(isolated));
    }
    // Native attachment preallocates the private color/depth/motion and
    // reconstructed motion before a capture or any geometry submission.
    {
        D3DFrameExecutor prepared;
        assert(prepared.prepareNativeInputStorage(64,36,true)==E_UNEXPECTED);
        assert(prepared.initialize(c.Get(),d.Get())==S_OK);
        setupPost();
        assert(prepared.prepareNativeInputStorage(63,36,true)==E_INVALIDARG);
        assert(prepared.prepareNativeInputStorage(64,36,true)==S_OK);
        assert(prepared.inputStorageBytes()==UINT64(64)*36*20&&!prepared.handoffPending());
        assert(prepared.prepareNativeInputStorage(64,36,true)==S_OK);
        assert(prepared.prepareNativeInputStorage(96,54,true)==E_INVALIDARG);
        ComPtr<ID3D11PixelShader> retained;
        c->PSGetShader(retained.GetAddressOf(),nullptr,nullptr);assert(retained.Get()==postPs.Get());
        auto* boundMotion=inputTargets.motionSrv.Get();
        c->PSSetShaderResources(1,1,&boundMotion);
        assert(prepared.captureDuniaDepthMotion(isolated,6,rawDepthView.Get(),boundMotion,true,true,true,true)==S_OK);
        assert(prepared.inputStorageBytes()==UINT64(64)*36*20);
        // Late-depth refresh may consume only the same pending input
        // frame, not the earlier native conversion or a second refresh.
        ComPtr<ID3D11Texture2D> lateDepth;ComPtr<ID3D11UnorderedAccessView> lateDepthView;
        assert(createProjectiveDepth(d.Get(),64,36,lateDepth.GetAddressOf())==S_OK);
        assert(SUCCEEDED(d->CreateUnorderedAccessView(lateDepth.Get(),nullptr,lateDepthView.GetAddressOf())));
        const float lateValue[]{.75f,0,0,0};c->ClearUnorderedAccessViewFloat(lateDepthView.Get(),lateValue);
        assert(prepared.refreshDuniaSplitDepth(isolated,5,lateDepthView.Get())==E_INVALIDARG);
        assert(prepared.refreshDuniaSplitDepth(isolated,6,rawDepthView.Get())==E_INVALIDARG);
        assert(prepared.refreshDuniaSplitDepth(isolated,6,lateDepthView.Get())==S_OK&&prepared.splitInputsPending());
        assert(prepared.refreshDuniaSplitDepth(isolated,6,lateDepthView.Get())==E_INVALIDARG);
        assert(prepared.prepareNativeInputStorage(64,36,true)==E_UNEXPECTED);
        assert(prepared.cancelHandoff(isolated));
        assert(prepared.releaseInputStorage(true)==S_OK&&prepared.inputStorageBytes()==0);
    }
    // Depth/motion arrive earlier than the color. A stale frame consumes
    // the early snapshot without evaluation; cancel also invalidates it.
    c->ClearState();
    assert(SUCCEEDED(exec.captureDuniaDepthMotion(isolated,6,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true)));
    assert(exec.splitInputsPending()&&exec.handoffPending()&&!exec.postFxPending());
    assert(exec.publishHandoff(isolated,6,true,true).outcome==Outcome::api_failure&&exec.splitInputsPending());
    assert(exec.cancelHandoff(isolated)&&!exec.handoffPending());
    assert(SUCCEEDED(exec.captureDuniaDepthMotion(isolated,6,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true)));
    isolatedFrame.index=7;
    assert(exec.stageDuniaSplitPostFx(isolated,isolatedFrame,inputTargets.colorSrv.Get(),isolatedRaw,convention,camera,isolatedEvidence,postPs.Get(),true).outcome==Outcome::missing_evidence);
    assert(!exec.handoffPending()&&evaluated==20);
    isolatedEvidence.frame=isolatedEvidence.cameraFrame=isolatedEvidence.colorFrame=isolatedEvidence.depthFrame=
        isolatedEvidence.motionFrame=isolatedEvidence.temporalFrame=isolatedEvidence.rasterProjectionFrame=7;
    expected[0]=cached.color.Get();expected[1]=inputTargets.output.Get();expected[2]=cached.depth.Get();expected[3]=cached.motion.Get();
    assert(SUCCEEDED(exec.captureDuniaDepthMotion(isolated,7,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true)));
    assert(FAILED(exec.captureDuniaDepthMotion(isolated,7,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true)));
    setupPost();
    c->OMSetBlendState(nullptr,nullptr,0);
    assert(exec.preflightSplitPostFx(isolated,7,inputTargets.colorSrv.Get(),inputTargets.output.Get(),postRoute).outcome==Outcome::missing_evidence);
    assert(exec.splitInputsPending()&&evaluated==20);
    c->OMSetBlendState(nullptr,nullptr,~0u);
    assert(exec.preflightSplitPostFx(isolated,8,inputTargets.colorSrv.Get(),inputTargets.output.Get(),postRoute).outcome==Outcome::api_failure);
    // Actual wrong-sized scene SRV, still on the same device and with
    // the correct output-resolution native MRT pair. No SDK evaluation.
    D3DRenderTargets wrongExtent;
    assert(SUCCEEDED(createRenderTargets(d.Get(),80,45,96,54,wrongExtent)));
    auto* wrongExtentSrv=wrongExtent.colorSrv.Get();c->PSSetShaderResources(0,1,&wrongExtentSrv);
    const auto wrongPreflight=exec.preflightSplitPostFx(isolated,7,wrongExtentSrv,inputTargets.output.Get(),postRoute);
    assert(wrongPreflight.outcome==Outcome::invalid_resources&&
        std::strcmp(wrongPreflight.stage,"split scene/temporal extent")==0);
    assert(exec.splitInputsPending()&&evaluated==20);
    auto* correctExtentSrv=inputTargets.colorSrv.Get();c->PSSetShaderResources(0,1,&correctExtentSrv);
    assert(exec.preflightSplitPostFx(isolated,7,inputTargets.colorSrv.Get(),inputTargets.output.Get(),postRoute).outcome==Outcome::ready);
    assert(exec.splitInputsPending()&&evaluated==20);
    assert(exec.stageDuniaSplitPostFx(isolated,isolatedFrame,inputTargets.colorSrv.Get(),isolatedRaw,convention,camera,isolatedEvidence,postPs.Get(),true).outcome==Outcome::ready&&evaluated==21);
    assert(!exec.splitInputsPending()&&exec.postFxPending());
    setupPost();
    assert(exec.publishPostFx(isolated,7,postRoute,true,true).outcome==Outcome::rendered&&!exec.handoffPending()&&evaluated==21);
    assert(exec.publishPostFx(isolated,7,postRoute,true,true).outcome==Outcome::api_failure&&evaluated==21);
    restoredPost.Reset();c->PSGetShaderResources(0,1,restoredPost.GetAddressOf());
    assert(restoredPost.Get()==inputTargets.colorSrv.Get());
    checkPost(128,64);
    c->ClearState();
    // Incoming snapshot mode: never tag the raw object branch directly.
    auto incomingConvention=convention;incomingConvention.storage=MatrixStorage::columnMajor;
    incomingConvention.jitterUnits=JitterUnits::verifiedRaster;
    isolatedEvidence.jitterAppliedVerified=true;
    DuniaIncomingMotionEvidence incomingProof{true,true};
    auto advance=[&](UINT index){
        isolatedFrame.index=index;
        isolatedEvidence.frame=isolatedEvidence.cameraFrame=isolatedEvidence.colorFrame=isolatedEvidence.depthFrame=
            isolatedEvidence.motionFrame=isolatedEvidence.temporalFrame=isolatedEvidence.rasterProjectionFrame=index;
    };
    advance(9);
    assert(exec.captureDuniaDepthMotion(isolated,9,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true,true)==S_OK);
    assert(exec.stageDuniaSplitPostFx(isolated,isolatedFrame,inputTargets.colorSrv.Get(),isolatedRaw,incomingConvention,camera,isolatedEvidence,postPs.Get(),true).outcome==Outcome::missing_evidence);
    assert(!exec.handoffPending()&&evaluated==21);
    expected[0]=cached.color.Get();expected[1]=inputTargets.output.Get();expected[2]=cached.depth.Get();expected[3]=cached.motion.Get();
    expectReconstructedMotion=true;
    D3DFrameExecutor referenceMotion;
    assert(referenceMotion.initialize(c.Get(),d.Get())==S_OK);
    ComPtr<ID3D11ShaderResourceView> referenceDepth,referenceIncoming;
    assert(SUCCEEDED(d->CreateShaderResourceView(cached.depth.Get(),nullptr,referenceDepth.GetAddressOf())));
    assert(SUCCEEDED(d->CreateShaderResourceView(cached.motion.Get(),nullptr,referenceIncoming.GetAddressOf())));
    for(UINT index=10;index<=11;++index){
        advance(index);c->ClearState();
        c->ClearRenderTargetView(inputTargets.motionRtv.Get(),motionValue);
        // Include a native zero sentinel, exercising the camera fallback
        // rather than only the object-vector preservation branch.
        const D3D11_BOX zeroBox{63,35,0,64,36,1};const UINT zero=0;
        c->UpdateSubresource(inputTargets.motion.Get(),0,&zeroBox,&zero,4,0);
        assert(exec.captureDuniaDepthMotion(isolated,index,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true,true,true)==S_OK);
        // Engine overwrite occurs after private incoming capture.
        c->ClearRenderTargetView(inputTargets.motionRtv.Get(),black);
        const bool direct=index==11;
        setupPost();
        if(direct)expected[0]=inputTargets.color.Get();
        assert(exec.stageDuniaSplitPostFx(isolated,isolatedFrame,inputTargets.colorSrv.Get(),isolatedRaw,incomingConvention,camera,isolatedEvidence,postPs.Get(),true,&incomingProof,direct).outcome==Outcome::ready);
        restoredPost.Reset();c->PSGetShaderResources(0,1,restoredPost.GetAddressOf());assert(restoredPost.Get()==inputTargets.colorSrv.Get());
        ComPtr<ID3D11PixelShader> restoredProducer;c->PSGetShader(restoredProducer.GetAddressOf(),nullptr,nullptr);
        assert(restoredProducer.Get()==postPs.Get());
        ID3D11RenderTargetView* restoredTargets[2]{};
        c->OMGetRenderTargets(2,restoredTargets,nullptr);
        ComPtr<ID3D11RenderTargetView> restoredColor,restoredLuma;
        restoredColor.Attach(restoredTargets[0]);restoredLuma.Attach(restoredTargets[1]);
        assert(restoredColor.Get()==post.colorRtv.Get()&&restoredLuma.Get()==post.luminanceRtv.Get());
        assert(exec.inputStorageBytes()==UINT64(64)*36*20&&observedMotion);
        D3D11_TEXTURE2D_DESC md{};observedMotion->GetDesc(&md);
        ComPtr<ID3D11Texture2D> referenceOutput;
        assert(SUCCEEDED(d->CreateTexture2D(&md,nullptr,referenceOutput.GetAddressOf())));
        sl::Constants referenceConstants{};
        assert(assembleDuniaFrameConstants(isolatedRaw,incomingConvention,camera,isolatedEvidence,referenceConstants)==TemporalAssembly::ready);
        DuniaCameraMotion referenceProof{};
        referenceProof.camera=camera;referenceProof.nativeMatrixColumnMajor=isolatedRaw.currentToPrev;
        referenceProof.rasterJitter=referenceConstants.jitterOffset;
        referenceProof.frame=referenceProof.depthFrame=referenceProof.motionFrame=index;
        referenceProof.routeVerified=referenceProof.rasterVerified=referenceProof.objectMotionVerified=
            referenceProof.depthVerified=referenceProof.denseValid=referenceProof.safeBoundary=true;
        referenceProof.objectConvention=incomingProof.objectConvention;referenceProof.zeroSentinelPreserved=incomingProof.zeroSentinelPreserved;
        // Public entry independently recomputes cameraMatrices. Require
        // exact full-surface FP16 agreement with the same-frame reuse path.
        assert(referenceMotion.reconstructDuniaCameraMotion(referenceDepth.Get(),referenceIncoming.Get(),referenceOutput.Get(),referenceProof)==S_OK);
        md.Usage=D3D11_USAGE_STAGING;md.BindFlags=0;md.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> read,referenceRead;
        assert(SUCCEEDED(d->CreateTexture2D(&md,nullptr,read.GetAddressOf())));
        assert(SUCCEEDED(d->CreateTexture2D(&md,nullptr,referenceRead.GetAddressOf())));
        c->CopyResource(read.Get(),observedMotion.Get());c->CopyResource(referenceRead.Get(),referenceOutput.Get());
        D3D11_MAPPED_SUBRESOURCE mapped{},referenceMapped{};
        assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
        assert(SUCCEEDED(c->Map(referenceRead.Get(),0,D3D11_MAP_READ,0,&referenceMapped)));
        for(UINT y=0;y<md.Height;++y)
            assert(!std::memcmp(static_cast<const unsigned char*>(mapped.pData)+size_t(y)*mapped.RowPitch,
                static_cast<const unsigned char*>(referenceMapped.pData)+size_t(y)*referenceMapped.RowPitch,size_t(md.Width)*4));
        UINT16 pair[2]{};std::memcpy(pair,mapped.pData,sizeof(pair));
        c->Unmap(referenceRead.Get(),0);c->Unmap(read.Get(),0);
        assert(pair[0]==0xb000&&pair[1]==0x3400); // -.125 and +.25, exact native FP16
        assert(exec.cancelHandoff(isolated));
    }
    assert(evaluated==23);expectReconstructedMotion=false;observedMotion.Reset();
    // A real typed FP16 SRV of typeless storage is eligible for the
    // private COPY fallback even when the direct scene path was requested.
    // Also bind the exact typed UNORM views of native-style typeless MRTs.
    {
        D3DPostFxTargets savedMs=std::move(post);
        auto makeTypedTarget=[&](DXGI_FORMAT storage,DXGI_FORMAT view,auto& tex,auto& rtv,auto& srv){
            D3D11_TEXTURE2D_DESC td{};td.Width=96;td.Height=54;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
            td.Format=storage;td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
            assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,tex.GetAddressOf())));
            D3D11_RENDER_TARGET_VIEW_DESC rd{};rd.Format=view;rd.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
            assert(SUCCEEDED(d->CreateRenderTargetView(tex.Get(),&rd,rtv.GetAddressOf())));
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=view;sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sd.Texture2D.MipLevels=1;
            assert(SUCCEEDED(d->CreateShaderResourceView(tex.Get(),&sd,srv.GetAddressOf())));
        };
        makeTypedTarget(DXGI_FORMAT_B8G8R8A8_TYPELESS,DXGI_FORMAT_B8G8R8A8_UNORM,post.color,post.colorRtv,post.colorSrv);
        makeTypedTarget(DXGI_FORMAT_R8_TYPELESS,DXGI_FORMAT_R8_UNORM,post.luminance,post.luminanceRtv,post.luminanceSrv);
        D3D11_TEXTURE2D_DESC td{};inputTargets.color->GetDesc(&td);td.Format=DXGI_FORMAT_R16G16B16A16_TYPELESS;
        ComPtr<ID3D11Texture2D> scene;assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,scene.GetAddressOf())));
        c->CopyResource(scene.Get(),inputTargets.color.Get());
        D3D11_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sd.Texture2D.MipLevels=1;
        ComPtr<ID3D11ShaderResourceView> sceneSrv;assert(SUCCEEDED(d->CreateShaderResourceView(scene.Get(),&sd,sceneSrv.GetAddressOf())));
        sd.Format=DXGI_FORMAT_R16G16B16A16_UINT;
        ComPtr<ID3D11ShaderResourceView> wrongSrv;assert(SUCCEEDED(d->CreateShaderResourceView(scene.Get(),&sd,wrongSrv.GetAddressOf())));
        auto typedRoute=postRoute;typedRoute.preserveNativeMsaaVerified=false;
        advance(12);c->ClearState();
        assert(exec.captureDuniaDepthMotion(isolated,12,rawDepthView.Get(),inputTargets.motionSrv.Get(),true,true,false,true)==S_OK);
        setupPost();auto* bound=wrongSrv.Get();c->PSSetShaderResources(0,1,&bound);
        assert(exec.preflightSplitPostFx(isolated,12,wrongSrv.Get(),inputTargets.output.Get(),typedRoute).outcome==Outcome::invalid_resources);
        bound=sceneSrv.Get();c->PSSetShaderResources(0,1,&bound);
        assert(exec.preflightSplitPostFx(isolated,12,sceneSrv.Get(),inputTargets.output.Get(),typedRoute).outcome==Outcome::ready);
        expected[0]=cached.color.Get();expected[1]=inputTargets.output.Get();expected[2]=cached.depth.Get();expected[3]=cached.motion.Get();
        assert(exec.stageDuniaSplitPostFx(isolated,isolatedFrame,sceneSrv.Get(),isolatedRaw,convention,camera,isolatedEvidence,postPs.Get(),true,nullptr,true).outcome==Outcome::ready&&evaluated==24);
        // No typeless source reaches the SDK; the existing mock verifies
        // the private typed texture identity. Publication substitutes t0 only.
        assert(exec.publishPostFx(isolated,12,typedRoute,true,true).outcome==Outcome::rendered&&evaluated==24);
        ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(0,1,restored.GetAddressOf());
        assert(restored.Get()==sceneSrv.Get());
        c->OMSetRenderTargets(0,nullptr,nullptr);
        // Read through typed staging allocations, not typeless descriptors.
        for(UINT i=0;i<2;++i){
            auto* tex=i?post.luminance.Get():post.color.Get();
            D3D11_TEXTURE2D_DESC rd{};tex->GetDesc(&rd);rd.Format=i?DXGI_FORMAT_R8_UNORM:DXGI_FORMAT_B8G8R8A8_UNORM;
            rd.Usage=D3D11_USAGE_STAGING;rd.BindFlags=0;rd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> read;assert(SUCCEEDED(d->CreateTexture2D(&rd,nullptr,read.GetAddressOf())));
            c->CopyResource(read.Get(),tex);D3D11_MAPPED_SUBRESOURCE mapped{};
            assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)));
            const auto* pixel=static_cast<const unsigned char*>(mapped.pData);
            if(i)assert(std::abs(int(pixel[0])-64)<=1);
            else assert(pixel[0]==0&&pixel[1]==0&&std::abs(int(pixel[2])-128)<=1&&pixel[3]==255);
            c->Unmap(read.Get(),0);
        }
        c->ClearState();post=std::move(savedMs);
    }
    auto previousPost=std::move(post);
    post=std::move(single);
    // v0.55 shape: native compose targets remain render-sized. Preserve
    // them, render the same producer into a private display-sized pair,
    // and restore native OM, all viewports and t0 for original compose.
    D3DPostFxTargets nativeSmall;
    assert(SUCCEEDED(createSingleSamplePostFxTargets(d.Get(),64,36,nativeSmall)));
    auto displayPost=std::move(post);post=std::move(nativeSmall);
    setupPost();
    D3D11_VIEWPORT smallVps[]{{0,0,64,36,0,1},{0,0,32,18,0,1}};
    c->RSSetViewports(2,smallVps);
    c->ClearRenderTargetView(displayPost.colorRtv.Get(),black);
    c->ClearRenderTargetView(displayPost.luminanceRtv.Get(),black);
    D3DPostFxRoute redirected{postPs.Get(),inputTargets.outputSrv.Get(),&post,3,0,true,true,true,true,postVs.Get(),true,false};
    redirected.privateOutput=&displayPost;
    postFrame.index=13;postFrame.constants.reset=sl::Boolean::eTrue;
    expected[0]=postFrame.color;expected[1]=postFrame.output;expected[2]=postFrame.depth;expected[3]=postFrame.motion;
    assert(exec.renderPostFx(isolated,postFrame,redirected).outcome==Outcome::missing_evidence&&evaluated==24);
    redirected.privateOutputVerified=true;
    auto* privateInput=displayPost.colorSrv.Get();c->VSSetShaderResources(7,1,&privateInput);
    assert(exec.renderPostFx(isolated,postFrame,redirected).outcome==Outcome::invalid_resources&&evaluated==24);
    ID3D11ShaderResourceView* nullInput=nullptr;c->VSSetShaderResources(7,1,&nullInput);
    assert(exec.renderPostFx(isolated,postFrame,redirected).outcome==Outcome::rendered&&evaluated==25);
    ID3D11RenderTargetView* nativeBound[2]{};c->OMGetRenderTargets(2,nativeBound,nullptr);
    assert(nativeBound[0]==post.colorRtv.Get()&&nativeBound[1]==post.luminanceRtv.Get());
    nativeBound[0]->Release();nativeBound[1]->Release();
    UINT vpCount=2;D3D11_VIEWPORT restoredVps[2]{};c->RSGetViewports(&vpCount,restoredVps);
    assert(vpCount==2&&std::memcmp(restoredVps,smallVps,sizeof(smallVps))==0);
    ComPtr<ID3D11ShaderResourceView> nativeScene;c->PSGetShaderResources(0,1,nativeScene.GetAddressOf());
    assert(nativeScene.Get()==inputTargets.colorSrv.Get());
    checkPost(0,0);
    std::swap(post,displayPost);checkPost(128,64);
    c->ClearState();
    // SDK failure is terminal for this controlled Session. Keep the
    // existing failure regression last, after the successful SR redirect.
    post=std::move(previousPost);
    setupPost();postFrame.index=14;failEval=true;
    expected[0]=postFrame.color;expected[1]=postFrame.output;expected[2]=postFrame.depth;expected[3]=postFrame.motion;
    assert(exec.renderPostFx(isolated,postFrame,postRoute).result==R::eErrorNGXFailed&&evaluated==26);
    checkPost(0,0);failEval=false;c->ClearState();
    assert(isolated.shutdown().outcome==Outcome::ready);
}
