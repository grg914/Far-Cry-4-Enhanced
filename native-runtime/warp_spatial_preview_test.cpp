#include "spatial_preview.hpp"
#include "pass_trace.hpp"
#include <cstring>
#include <vector>
#include <memory>
#include <algorithm>
#include <cmath>
using Microsoft::WRL::ComPtr;
int run(ID3D11Device* d,ID3D11DeviceContext* c,HWND window,fc4native::SpatialPreview& pass,bool foreign=false){
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> a;ComPtr<IDXGIFactory> f;
    if(FAILED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))||FAILED(dx->GetAdapter(a.GetAddressOf()))||FAILED(a->GetParent(IID_PPV_ARGS(f.GetAddressOf()))))return 2;
    DXGI_SWAP_CHAIN_DESC sd{};sd.BufferDesc.Width=192;sd.BufferDesc.Height=108;sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sd.SampleDesc.Count=1;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;sd.OutputWindow=window;sd.Windowed=TRUE;
    ComPtr<IDXGISwapChain> chain;if(FAILED(f->CreateSwapChain(d,&sd,chain.GetAddressOf())))return 3;
    ComPtr<ID3D11Texture2D> back,scene,other,read;ComPtr<ID3D11RenderTargetView> output,source;
    ComPtr<ID3D11ShaderResourceView> srv,wrong;
    D3D11_TEXTURE2D_DESC td{};td.Width=128;td.Height=72;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Format=DXGI_FORMAT_B8G8R8A8_TYPELESS;td.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    // Affine two-axis ramp: independent red X, green Y, blue X+Y.
    // Unlike a vertical color split, detects stretching at the bottom too.
    std::vector<UINT> pixels(128*72);
    for(UINT y=0;y<72;++y)for(UINT x=0;x<128;++x)
        pixels[y*128+x]=0xff000000u|(x<<16)|((3*y)<<8)|(16+x+y);
    D3D11_SUBRESOURCE_DATA data{pixels.data(),128*4,0};
    D3D11_RENDER_TARGET_VIEW_DESC rv{};rv.Format=sd.BufferDesc.Format;rv.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{};sv.Format=sd.BufferDesc.Format;sv.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sv.Texture2D.MipLevels=1;
    if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||FAILED(d->CreateRenderTargetView(back.Get(),nullptr,output.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&td,&data,scene.GetAddressOf()))||FAILED(d->CreateRenderTargetView(scene.Get(),&rv,source.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(scene.Get(),&sv,srv.GetAddressOf()))||FAILED(d->CreateTexture2D(&td,nullptr,other.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(other.Get(),&sv,wrong.GetAddressOf())))return 4;
    auto* rt=output.Get();c->OMSetRenderTargets(1,&rt,nullptr);
    auto* in=srv.Get();c->PSSetShaderResources(0,1,&in);
    if(foreign){
        pass.boundary();auto* producer=source.Get();c->PSSetShaderResources(0,0,nullptr);
        c->OMSetRenderTargets(1,&producer,nullptr);
        // Clear the real SRV slot before binding it as an output.
        ID3D11ShaderResourceView* none=nullptr;c->PSSetShaderResources(0,1,&none);
        if(!pass.observeProducer(c,chain.Get(),9000))return 102;
        c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
        c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
        const auto drawn=pass.drawnCount();
        if(pass.replace(d,c,chain.Get(),9001)!=E_INVALIDARG||pass.drawnCount()!=drawn)return 103;
        D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
        ComPtr<ID3D11RenderTargetView> bound;c->OMGetRenderTargets(1,bound.GetAddressOf(),nullptr);
        if(topology!=D3D11_PRIMITIVE_TOPOLOGY_LINELIST||bound.Get()!=rt)return 104;
        c->ClearState();return 0;
    }
    if(pass.replace(d,c,chain.Get(),11)!=S_FALSE)return 5;
    auto bindProducer=[&](UINT64 ordinal){auto* s=source.Get();c->PSSetShaderResources(0,0,nullptr);c->OMSetRenderTargets(1,&s,nullptr);return pass.observeProducer(c,chain.Get(),ordinal);};
    if(!bindProducer(10))return 6;c->OMSetRenderTargets(1,&rt,nullptr);auto* w=wrong.Get();c->PSSetShaderResources(0,1,&w);
    if(pass.replace(d,c,chain.Get(),11)!=S_FALSE)return 7;
    if(!bindProducer(20))return 8;c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
    if(pass.replace(d,c,chain.Get(),22)!=S_FALSE)return 9;
    if(pass.replace(d,c,chain.Get(),21)!=S_FALSE)return 33; // rejected evidence cannot be replayed
    // Even a pure sample PS can depend on output merger blending/masks.
    for(UINT mode=0;mode<3;++mode){
        if(!bindProducer(100+mode*2))return 34;
        c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
        D3D11_BLEND_DESC bd{};bd.RenderTarget[0].SrcBlend=D3D11_BLEND_ONE;
        bd.RenderTarget[0].DestBlend=D3D11_BLEND_ZERO;bd.RenderTarget[0].BlendOp=D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_ONE;bd.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_ZERO;
        bd.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
        bd.RenderTarget[0].RenderTargetWriteMask=mode==1?D3D11_COLOR_WRITE_ENABLE_RED:D3D11_COLOR_WRITE_ENABLE_ALL;
        bd.RenderTarget[0].BlendEnable=mode==0;
        ComPtr<ID3D11BlendState> blend;
        if(FAILED(d->CreateBlendState(&bd,blend.GetAddressOf())))return 35;
        c->OMSetBlendState(blend.Get(),nullptr,mode==2?0:0xffffffffu);
        if(pass.replace(d,c,chain.Get(),101+mode*2)!=S_FALSE)return 36;
        c->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    }
    if(!bindProducer(30))return 10;c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&in);
    D3D11_VIEWPORT vp{7,5,32,24,0,1};c->RSSetViewports(1,&vp);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    D3D11_TEXTURE2D_DESC dd=td;dd.Width=192;dd.Height=108;dd.Format=DXGI_FORMAT_D24_UNORM_S8_UINT;dd.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> ds;ComPtr<ID3D11DepthStencilView> dsv;ComPtr<ID3D11DepthStencilState> disabled;
    D3D11_DEPTH_STENCIL_DESC state{};state.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;state.DepthFunc=D3D11_COMPARISON_ALWAYS;
    if(FAILED(d->CreateTexture2D(&dd,nullptr,ds.GetAddressOf()))||FAILED(d->CreateDepthStencilView(ds.Get(),nullptr,dsv.GetAddressOf()))||FAILED(d->CreateDepthStencilState(&state,disabled.GetAddressOf())))return 18;
    c->OMSetRenderTargets(1,&rt,dsv.Get());c->OMSetDepthStencilState(disabled.Get(),0);
    // Inspect the real pipeline state with a synthetic exact identity, not
    // the game shader. No draw, no state mutation, no retained backbuffer.
    {
        auto leadTrace=std::make_unique<fc4native::PassTrace>();
        constexpr std::string_view lead="127568d4e06916810b5e9825433de072a5143abc34afad2282910948414889e7";
        std::array<char,65> leadDigest{};std::memcpy(leadDigest.data(),lead.data(),64);
        if(!leadTrace->preComposeLead(lead)||leadTrace->preComposeLead(fc4native::SpatialPreview::blit))return 90;
        leadTrace->capture(c,leadDigest,1,false,true);
        if(leadTrace->count()!=1||leadTrace->preComposeLead(lead))return 91;
        leadTrace->boundary();if(!leadTrace->preComposeLead(lead))return 92;
    }
    {
        auto trace=std::make_unique<fc4native::PassTrace>();
        std::array<char,65> digest{};std::memcpy(digest.data(),fc4native::SpatialPreview::blit.data(),64);
        D3D11_VIEWPORT vps[]{vp,{0,0,192,108,0,1}};c->RSSetViewports(2,vps);
        D3D11_RECT rect{1,2,190,106};c->RSSetScissorRects(1,&rect);
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.ScissorEnable=TRUE;rd.DepthClipEnable=TRUE;
        ComPtr<ID3D11RasterizerState> rs;if(FAILED(d->CreateRasterizerState(&rd,rs.GetAddressOf())))return 19;
        c->RSSetState(rs.Get());
        D3D11_SAMPLER_DESC ss{};ss.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;ss.AddressU=ss.AddressV=ss.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;ss.MaxAnisotropy=1;ss.ComparisonFunc=D3D11_COMPARISON_NEVER;ss.MaxLOD=D3D11_FLOAT32_MAX;
        ComPtr<ID3D11SamplerState> sampler;if(FAILED(d->CreateSamplerState(&ss,sampler.GetAddressOf())))return 20;
        auto* samplerPtr=sampler.Get();c->PSSetSamplers(0,1,&samplerPtr);
        // Exercise the exact trace (not just late discovery).
        if(!fc4native::PassTrace::selected(fc4native::SpatialPreview::producer,false)||
           !fc4native::PassTrace::selected(fc4native::SpatialPreview::blit,false))return 37;
        trace->capture(c,digest,31,false,false,chain.Get());
        if(trace->count()!=1)return 21;
        const auto& e=trace->event(0);const auto& r=e.raster;
        float width=0;std::memcpy(&width,&r.viewports[1][2],sizeof(width));
        if(e.backbufferMask!=1||!r.present||r.viewportCount!=2||width!=192||r.scissorCount!=1||r.scissors[0].right!=190||!r.scissorEnabled||
           !r.samplerBound||r.addressU!=D3D11_TEXTURE_ADDRESS_CLAMP||r.topology!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||r.geometryShaderBound)return 22;
        if(trace->json().find("\"final_blit_state\"")==std::string::npos)return 23;
        UINT n=0;c->RSGetViewports(&n,nullptr);if(n!=2)return 24;
        trace->capture(c,digest,32,false,true,nullptr);
        if(trace->count()!=2||trace->event(1).raster.present)return 25;
        c->RSSetViewports(1,&vp);c->RSSetState(nullptr);c->RSSetScissorRects(0,nullptr);
        ID3D11SamplerState* empty=nullptr;c->PSSetSamplers(0,1,&empty);
    }
    // Observe a synthetic MSAA resolve only when its source was registered
    // as the exact producer RT0 in this segment. No original game bytecode.
    {
        D3D11_TEXTURE2D_DESC ms{};back->GetDesc(&ms);
        ms.SampleDesc.Count=2;ms.SampleDesc.Quality=0;ms.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        ms.MiscFlags=0;ms.Usage=D3D11_USAGE_DEFAULT;ms.CPUAccessFlags=0;
        UINT quality=0;if(FAILED(d->CheckMultisampleQualityLevels(ms.Format,2,&quality))||!quality)return 38;
        ComPtr<ID3D11Texture2D> source;ComPtr<ID3D11RenderTargetView> view;
        if(FAILED(d->CreateTexture2D(&ms,nullptr,source.GetAddressOf()))||
           FAILED(d->CreateRenderTargetView(source.Get(),nullptr,view.GetAddressOf())))return 39;
        auto trace=std::make_unique<fc4native::PassTrace>();
        std::array<char,65> digest{};std::memcpy(digest.data(),fc4native::SpatialPreview::producer.data(),64);
        trace->resolve(back.Get(),0,source.Get(),0,ms.Format,1,chain.Get());
        if(trace->resolveCount())return 40;
        ComPtr<ID3D11Texture2D> secondSource;ComPtr<ID3D11RenderTargetView> secondView;
        if(FAILED(d->CreateTexture2D(&ms,nullptr,secondSource.GetAddressOf()))||
           FAILED(d->CreateRenderTargetView(secondSource.Get(),nullptr,secondView.GetAddressOf())))return 65;
        ID3D11RenderTargetView* pair[]{view.Get(),secondView.Get()};c->OMSetRenderTargets(2,pair,nullptr);
        D3D11_VIEWPORT producerVps[]{vp,{0,0,192,108,0,1}};
        c->RSSetViewports(2,producerVps);
        trace->capture(c,digest,2,false,false,chain.Get());
        const auto& producerRaster=trace->event(0).raster;
        if(!producerRaster.present||!producerRaster.producer||producerRaster.viewportCount!=2||
           producerRaster.depthBound||producerRaster.hullShaderBound||producerRaster.domainShaderBound||
           trace->json().find("\"producer_raster_state\"")==std::string::npos)return 62;
        UINT producerCount=0;c->RSGetViewports(&producerCount,nullptr);
        if(producerCount!=2)return 63;
        c->RSSetViewports(1,&vp);
        trace->resolve(back.Get(),0,source.Get(),0,ms.Format,3,chain.Get());
        if(trace->resolveCount()!=1||!trace->resolveLead(0).backbuffer||trace->resolveLead(0).producerOrdinal!=2||
           trace->resolveLead(0).source.samples!=2||trace->resolveLead(0).destination.samples!=1||
           trace->json().find("\"destination_backbuffer\":true")==std::string::npos)return 41;
        // No tail before producer / on duplicate ordinal. Match exact source
        // identity in another slot and direct backbuffer output.
        if(trace->publicationTail(c,chain.Get(),2))return 43;
        ComPtr<ID3D11ShaderResourceView> sourceSrv;
        if(FAILED(d->CreateShaderResourceView(source.Get(),nullptr,sourceSrv.GetAddressOf())))return 44;
        c->OMSetRenderTargets(1,&rt,dsv.Get());
        auto* sourcePtr=sourceSrv.Get();c->PSSetShaderResources(7,1,&sourcePtr);
        if(!trace->publicationTail(c,chain.Get(),4))return 45;
        ComPtr<ID3D11ShaderResourceView> secondSrv;
        if(FAILED(d->CreateShaderResourceView(secondSource.Get(),nullptr,secondSrv.GetAddressOf())))return 66;
        sourcePtr=secondSrv.Get();c->PSSetShaderResources(7,1,&sourcePtr);
        if(!trace->publicationTail(c,chain.Get(),4))return 67;
        sourcePtr=nullptr;c->PSSetShaderResources(7,1,&sourcePtr);
        if(!trace->publicationTail(c,chain.Get(),5))return 46;
        if(!fc4native::PassTrace::selected(fc4native::PassTrace::nativeMsaaBlit,false))return 48;
        std::array<char,65> nativeDigest{};
        std::memcpy(nativeDigest.data(),fc4native::PassTrace::nativeMsaaBlit.data(),64);
        sourcePtr=sourceSrv.Get();c->PSSetShaderResources(0,1,&sourcePtr);
        trace->capture(c,nativeDigest,5,false,false,chain.Get());
        if(trace->count()!=2||!trace->event(1).raster.present||trace->event(1).backbufferMask!=1||
           trace->event(1).inputs[0].id!=trace->event(0).outputs[0].id)return 49;
        if(trace->publicationPair())return 68; // non-adjacent ordinals, no draw metadata
        // Separate exact adjacent synthetic pair, matching the observed 4-vertex
        // native MSAA route. Never use a shader digest alone as evidence.
        trace->boundary();
        c->PSSetShaderResources(0,1,&in);
        c->OMSetRenderTargets(2,pair,nullptr);
        trace->capture(c,digest,10,false,false,chain.Get(),nullptr,{FC4DrawDirect,4,1,0,0,0});
        c->OMSetRenderTargets(1,&rt,nullptr);
        sourcePtr=sourceSrv.Get();c->PSSetShaderResources(0,1,&sourcePtr);
        trace->capture(c,nativeDigest,11,false,false,chain.Get(),nullptr,{FC4DrawDirect,4,1,0,0,0});
        auto* linked=trace->publicationPair();
        if(!linked||linked->ordinal!=11)return 69;
        linked->startupPresentSeq=38;
        if(trace->publicationPair()||trace->json().find("\"startup_present_seq\":38")==std::string::npos)return 70;
        // Same exact identity and draw requirements for the single-sample
        // publication shader; reject a shader/sample-count mismatch.
        D3D11_TEXTURE2D_DESC mono=ms;mono.SampleDesc.Count=1;
        ComPtr<ID3D11Texture2D> monoSource;
        ComPtr<ID3D11RenderTargetView> monoRtv;
        ComPtr<ID3D11ShaderResourceView> monoSrv;
        if(FAILED(d->CreateTexture2D(&mono,nullptr,monoSource.GetAddressOf()))||
           FAILED(d->CreateRenderTargetView(monoSource.Get(),nullptr,monoRtv.GetAddressOf()))||
           FAILED(d->CreateShaderResourceView(monoSource.Get(),nullptr,monoSrv.GetAddressOf())))return 71;
        std::array<char,65> singleDigest{};
        std::memcpy(singleDigest.data(),fc4native::PassTrace::singleSampleBlit.data(),64);
        auto previousTrace=std::move(trace);
        trace=std::make_unique<fc4native::PassTrace>();
        auto monoPair=[&](const std::array<char,65>& key,ID3D11ShaderResourceView* input){
            trace->reset();
            c->PSSetShaderResources(0,1,&in);
            auto* target=monoRtv.Get();c->OMSetRenderTargets(1,&target,nullptr);
            trace->capture(c,digest,20,false,false,chain.Get(),nullptr,{FC4DrawDirect,4,1,0,0,0});
            c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&input);
            trace->capture(c,key,21,false,false,chain.Get(),nullptr,{FC4DrawDirect,4,1,0,0,0});
            return trace->publicationPair();
        };
        if(monoPair(nativeDigest,monoSrv.Get())||monoPair(singleDigest,srv.Get()))return 72;
        auto* monoLinked=monoPair(singleDigest,monoSrv.Get());
        if(!monoLinked||monoLinked->ordinal!=21)return 73;
        monoLinked->startupPresentSeq=39;
        if(trace->publicationPair()||trace->json().find("\"startup_present_seq\":39")==std::string::npos)return 74;
        trace=std::move(previousTrace);
        // Restore the original single-sample input needed by the next spatial test.
        c->PSSetShaderResources(0,1,&in);
        trace->boundary();trace->resolve(back.Get(),0,source.Get(),0,ms.Format,12,chain.Get());
        if(trace->publicationTail(c,chain.Get(),13)||trace->publicationPair())return 47;
        if(trace->resolveCount()!=1)return 42;
        c->OMSetRenderTargets(1,&rt,dsv.Get());
    }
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
    // Compare every output pixel to an independent CPU bilinear reference.
    // The affine ramp makes bilinear filtering exactly affine inside the
    // clamped source bounds; tolerate two UNORM levels for GPU quantization.
    auto verify=[&](double uvScale,bool requireWrong)->bool{
        c->CopyResource(read.Get(),back.Get());D3D11_MAPPED_SUBRESOURCE m{};
        if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)))return false;
        bool ok=true;UINT differs=0;
        auto coord=[](UINT i,UINT dst,UINT src,double scale){
            return std::clamp((double(i)+.5)*double(src)/double(dst)*scale-.5,0.,double(src-1));
        };
        auto matches=[](const unsigned char* p,double x,double y){
            return std::fabs(double(p[0])-(16+x+y))<=2&&std::fabs(double(p[1])-3*y)<=2&&
                   std::fabs(double(p[2])-x)<=2&&p[3]==255;
        };
        for(UINT y=0;y<108;++y)for(UINT x=0;x<192;++x){
            const auto* p=static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4;
            ok=ok&&matches(p,coord(x,192,128,uvScale),coord(y,108,72,uvScale));
            if(!matches(p,coord(x,192,128,1),coord(y,108,72,1)))++differs;
            if(requireWrong){
                // UV > 1 at x>=128 or y>=72: constant edge channels,
                // not merely a missing draw or a black uncovered region.
                if(x>=128)ok=ok&&p[2]==127;
                if(y>=72)ok=ok&&p[1]==213;
            }
        }
        c->Unmap(read.Get(),0);
        return ok&&(requireWrong?differs>192*108/2:differs==0);
    };
    if(!verify(1.,false))return 16;
    // Independent synthetic fault: same fullscreen output and texture but
    // deliberately multiply UV by 3/2. This is NOT recovered FC4 bytecode
    // and does not establish that its real vertex path has this fault.
    constexpr char badVs[]=R"(
struct O{float4 p:SV_Position;float2 uv:TEXCOORD0;};
O main(uint i:SV_VertexID){O o;float2 uv=float2((i<<1)&2,i&2);
o.p=float4(uv*float2(2,-2)+float2(-1,1),0,1);o.uv=uv*1.5;return o;}
)";
    constexpr char samplePs[]=R"(
Texture2D<float4> Scene:register(t0);SamplerState S:register(s0);
float4 main(float4 p:SV_Position,float2 uv:TEXCOORD0):SV_Target{return Scene.SampleLevel(S,uv,0);}
)";
    ComPtr<ID3DBlob> vb,pb;ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    if(FAILED(D3DCompile(badVs,sizeof(badVs)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vb.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(samplePs,sizeof(samplePs)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,pb.GetAddressOf(),nullptr))||
       FAILED(d->CreateVertexShader(vb->GetBufferPointer(),vb->GetBufferSize(),nullptr,vs.GetAddressOf()))||
       FAILED(d->CreatePixelShader(pb->GetBufferPointer(),pb->GetBufferSize(),nullptr,ps.GetAddressOf())))return 26;
    D3D11_SAMPLER_DESC ss{};ss.Filter=D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    ss.AddressU=ss.AddressV=ss.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;ss.MaxAnisotropy=1;ss.ComparisonFunc=D3D11_COMPARISON_NEVER;ss.MaxLOD=D3D11_FLOAT32_MAX;
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.DepthClipEnable=TRUE;
    ComPtr<ID3D11SamplerState> sm;ComPtr<ID3D11RasterizerState> rs;
    if(FAILED(d->CreateSamplerState(&ss,sm.GetAddressOf()))||FAILED(d->CreateRasterizerState(&rd,rs.GetAddressOf())))return 27;
    D3D11_VIEWPORT full{0,0,192,108,0,1};c->RSSetViewports(1,&full);c->RSSetState(rs.Get());
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
    auto* smp=sm.Get();c->PSSetSamplers(0,1,&smp);c->PSSetShaderResources(0,1,&in);
    c->OMSetRenderTargets(1,&rt,nullptr);c->ClearRenderTargetView(rt,black);
    // Exercise identity lookup for an actual bound synthetic VS, using an
    // injected test digest. Production registers SHA256 at CreateVertexShader.
    {
        auto vertices=std::make_unique<fc4native::VertexIdentityRegistry>();
        auto trace=std::make_unique<fc4native::PassTrace>();
        std::array<char,65> pixel{},vertex{};
        std::memcpy(pixel.data(),fc4native::SpatialPreview::blit.data(),64);
        std::memset(vertex.data(),'a',64);
        trace->capture(c,pixel,40,false,true,chain.Get(),vertices.get());
        if(trace->count()!=1||!trace->event(0).raster.present||trace->event(0).raster.vertexSha[0])return 29;
        vertices->add(vs.Get(),vertex,vb->GetBufferPointer(),vb->GetBufferSize());
        trace->capture(c,pixel,41,false,true,chain.Get(),vertices.get(),{FC4DrawDirect,3,1,0,0,0});
        if(trace->count()!=2||trace->event(1).raster.vertexSha!=vertex||
           trace->event(1).raster.vertexViewportIndex!=fc4native::ViewportIndexOutput::absent||
           trace->event(1).draw.kind!=FC4DrawDirect||trace->event(1).draw.elements!=3||
           trace->json().find("\"vertex_viewport_index_output\":false")==std::string::npos||
           trace->json().find("\"draw\":[1,3,1,0,0,0]")==std::string::npos)return 30;
        if(trace->json().find("\"vertex_sha256\":\""+std::string(vertex.data())+"\"")==std::string::npos)return 31;
        vertices->reset();
        trace->capture(c,pixel,42,false,true,chain.Get(),vertices.get());
        if(trace->count()!=3||trace->event(2).raster.vertexSha[0]||
           trace->event(2).raster.vertexViewportIndex!=fc4native::ViewportIndexOutput::unknown)return 32;
        // Positive output-signature test on a legal GS; no capability-specific
        // VS creation needed. Never bind this shader or alter the tested draw.
        constexpr char indexedGs[]=R"(
struct V{float4 p:SV_Position;};
struct O{float4 p:SV_Position;uint vp:SV_ViewportArrayIndex;};
[maxvertexcount(3)] void main(triangle V v[3],inout TriangleStream<O> stream){
    O o;o.vp=1;[unroll]for(uint i=0;i<3;++i){o.p=v[i].p;stream.Append(o);}
}
)";
        ComPtr<ID3DBlob> gsBytes;
        if(FAILED(D3DCompile(indexedGs,sizeof(indexedGs)-1,nullptr,nullptr,nullptr,"main","gs_5_0",0,0,gsBytes.GetAddressOf(),nullptr))||
           fc4native::reflectViewportIndexOutput(gsBytes->GetBufferPointer(),gsBytes->GetBufferSize())!=fc4native::ViewportIndexOutput::present||
           fc4native::reflectViewportIndexOutput(nullptr,0)!=fc4native::ViewportIndexOutput::unknown)return 64;
    }
    c->Draw(3,0);c->ClearState();
    if(!verify(1.5,true))return 28;
    // A display-sized private composition is distinct from the native
    // low-resolution source. Publication still joins the exact native t0
    // and adjacent ordinal, then samples the private image at 1:1.
    D3D11_TEXTURE2D_DESC pd{};pd.Width=192;pd.Height=108;
    pd.MipLevels=pd.ArraySize=pd.SampleDesc.Count=1;pd.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    pd.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    std::vector<UINT> privatePixels(192*108);
    for(UINT y=0;y<108;++y)for(UINT x=0;x<192;++x)
        privatePixels[y*192+x]=0xff000000u|(x<<16)|(y<<8)|((x+y)&255u);
    D3D11_SUBRESOURCE_DATA init{privatePixels.data(),192*4,0};
    ComPtr<ID3D11Texture2D> privateTex;ComPtr<ID3D11ShaderResourceView> privateSrv;
    if(FAILED(d->CreateTexture2D(&pd,&init,privateTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(privateTex.Get(),nullptr,privateSrv.GetAddressOf())))return 93;
    pass.boundary();
    auto privateProducer=[&](UINT64 ordinal,ID3D11ShaderResourceView* p,bool proof){
        c->ClearState();auto* src=source.Get();c->OMSetRenderTargets(1,&src,nullptr);
        return pass.observePrivateProducer(c,chain.Get(),ordinal,p,proof);
    };
    auto privateConsumer=[&](UINT64 ordinal,ID3D11ShaderResourceView* native){
        c->OMSetRenderTargets(1,&rt,nullptr);c->PSSetShaderResources(0,1,&native);
        c->RSSetViewports(1,&vp);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
        return pass.replace(d,c,chain.Get(),ordinal);
    };
    if(privateProducer(1000,privateSrv.Get(),false)||privateConsumer(1001,in)!=S_FALSE||
       privateProducer(1010,srv.Get(),true)||privateConsumer(1011,in)!=S_FALSE)return 94;
    if(!privateProducer(1020,privateSrv.Get(),true)||privateConsumer(1021,wrong.Get())!=S_FALSE||
       privateConsumer(1021,in)!=S_FALSE)return 95;
    if(!privateProducer(1030,privateSrv.Get(),true))return 96;
    pass.boundary();if(privateConsumer(1031,in)!=S_FALSE)return 97;
    if(!privateProducer(1040,privateSrv.Get(),true)||privateConsumer(1041,in)!=S_OK)return 98;
    restoredSrv.Reset();c->PSGetShaderResources(0,1,restoredSrv.GetAddressOf());
    restored.Reset();c->OMGetRenderTargets(1,restored.GetAddressOf(),nullptr);
    count=1;c->RSGetViewports(&count,&actual);c->IAGetPrimitiveTopology(&top);
    if(restoredSrv.Get()!=in||restored.Get()!=rt||count!=1||actual.TopLeftX!=7||
       top!=D3D11_PRIMITIVE_TOPOLOGY_POINTLIST||privateConsumer(1042,in)!=S_FALSE)return 99;
    c->ClearState();c->CopyResource(read.Get(),back.Get());D3D11_MAPPED_SUBRESOURCE m{};
    if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)))return 100;
    bool all=true;
    for(UINT y=0;y<108;++y)for(UINT x=0;x<192;++x){
        UINT value{};std::memcpy(&value,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4,4);
        all=all&&value==privatePixels[y*192+x];
    }
    c->Unmap(read.Get(),0);return all?0:101;
}

 // Independent synthetic publication test: different values at sample 0/1,
 // same-size mono-sample source, full and clipped raster coverage.
 // This is not the original Dunia shader and is never installed into the game.
int publicationResolveTest(ID3D11Device* d,ID3D11DeviceContext* c){
    constexpr UINT n=16;
    constexpr char vertex[]=R"(
float4 main(uint i:SV_VertexID):SV_Position{
    float2 uv=float2((i<<1)&2,i&2);
    return float4(uv*float2(2,-2)+float2(-1,1),0,1);
}
)";
    constexpr char fill[]=R"(
float4 main(float4 p:SV_Position,uint sampleIndex:SV_SampleIndex):SV_Target{
    return float4(float((uint)p.x*8),float((uint)p.y*8),sampleIndex==0?32.0:96.0,255.0)/255.0;
}
)";
    constexpr char resolve[]=R"(
Texture2DMS<float4,2> Color:register(t0);
float4 main(float4 p:SV_Position):SV_Target{
    int2 xy=int2(p.xy);
    return (Color.Load(xy,0)+Color.Load(xy,1))*0.5;
}
)";
    constexpr char mono[]=R"(
Texture2D<float4> Color:register(t0);
float4 main(float4 p:SV_Position):SV_Target{
    return Color.Load(int3(int2(p.xy),0));
}
)";
    c->ClearState();
    ComPtr<ID3DBlob> v;
    ComPtr<ID3D11VertexShader> vs;
    if(FAILED(D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,v.GetAddressOf(),nullptr))||
       FAILED(d->CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,vs.GetAddressOf())))return 50;
    auto compile=[&](const char* code,size_t len,ComPtr<ID3D11PixelShader>& out){
        ComPtr<ID3DBlob> b;
        return SUCCEEDED(D3DCompile(code,len,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,b.GetAddressOf(),nullptr))&&
            SUCCEEDED(d->CreatePixelShader(b->GetBufferPointer(),b->GetBufferSize(),nullptr,out.GetAddressOf()));
    };
    ComPtr<ID3D11PixelShader> fillPs,resolvePs,monoPs;
    if(!compile(fill,sizeof(fill)-1,fillPs)||!compile(resolve,sizeof(resolve)-1,resolvePs)||
       !compile(mono,sizeof(mono)-1,monoPs))return 51;
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=desc.Height=n;desc.MipLevels=desc.ArraySize=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;desc.SampleDesc.Count=2;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> ms,single,out,read;
    ComPtr<ID3D11RenderTargetView> msRt,outRt;
    ComPtr<ID3D11ShaderResourceView> msSrv,singleSrv;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,ms.GetAddressOf()))||
       FAILED(d->CreateRenderTargetView(ms.Get(),nullptr,msRt.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(ms.Get(),nullptr,msSrv.GetAddressOf())))return 52;
    desc.SampleDesc.Count=1;
    // Independent CPU reference with exactly representable 8-bit average.
    std::array<UINT,n*n> pixels{};
    for(UINT y=0;y<n;++y)for(UINT x=0;x<n;++x)pixels[y*n+x]=0xff000040u|(x*8<<16)|(y*8<<8);
    D3D11_SUBRESOURCE_DATA init{pixels.data(),n*4,0};
    if(FAILED(d->CreateTexture2D(&desc,&init,single.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(single.Get(),nullptr,singleSrv.GetAddressOf()))||
       FAILED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))||
       FAILED(d->CreateRenderTargetView(out.Get(),nullptr,outRt.GetAddressOf())))return 53;
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,read.GetAddressOf())))return 54;
    D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;
    rd.DepthClipEnable=TRUE;rd.MultisampleEnable=TRUE;
    ComPtr<ID3D11RasterizerState> fullRs,clipRs;
    if(FAILED(d->CreateRasterizerState(&rd,fullRs.GetAddressOf())))return 55;
    rd.MultisampleEnable=FALSE;rd.ScissorEnable=TRUE;
    if(FAILED(d->CreateRasterizerState(&rd,clipRs.GetAddressOf())))return 56;
    const D3D11_VIEWPORT full{0,0,float(n),float(n),0,1},offset{3,2,10,8,0,1};
    const D3D11_RECT rect{5,3,11,9};
    c->RSSetViewports(1,&full);c->RSSetState(fullRs.Get());
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(fillPs.Get(),nullptr,0);
    auto* rt=msRt.Get();c->OMSetRenderTargets(1,&rt,nullptr);c->Draw(3,0);
    c->OMSetRenderTargets(0,nullptr,nullptr);
    // Compare both shader paths against the CPU reference, including pixels
    // outside the clipped draw, which must retain the sentinel color.
    const FLOAT sentinel[]{1,0,1,1};
    for(unsigned clipped=0;clipped<2;++clipped){
        c->RSSetViewports(1,clipped?&offset:&full);
        c->RSSetState(clipped?clipRs.Get():fullRs.Get());
        c->RSSetScissorRects(1,&rect);
        for(unsigned path=0;path<2;++path){
            rt=outRt.Get();c->OMSetRenderTargets(1,&rt,nullptr);
            c->ClearRenderTargetView(rt,sentinel);
            auto* srv=path?singleSrv.Get():msSrv.Get();c->PSSetShaderResources(0,1,&srv);
            c->PSSetShader(path?monoPs.Get():resolvePs.Get(),nullptr,0);c->Draw(3,0);
            srv=nullptr;c->PSSetShaderResources(0,1,&srv);
            c->OMSetRenderTargets(0,nullptr,nullptr);
            c->CopyResource(read.Get(),out.Get());D3D11_MAPPED_SUBRESOURCE mapped{};
            if(FAILED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&mapped)))return 57;
            bool ok=true;
            for(UINT y=0;y<n;++y)for(UINT x=0;x<n;++x){
                const bool covered=!clipped||(x>=5&&x<11&&y>=3&&y<9);
                const UINT expected=covered?pixels[y*n+x]:0xffff00ffu;
                UINT actual=0;
                std::memcpy(&actual,static_cast<const unsigned char*>(mapped.pData)+y*mapped.RowPitch+x*4,4);
                ok=ok&&actual==expected;
            }
            c->Unmap(read.Get(),0);
            if(!ok)return 58+int(clipped*2+path);
        }
    }
    c->ClearState();return 0;
}

int main(){
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())))return 1;
    HWND w=CreateWindowExW(0,L"STATIC",L"Spatial preview",WS_OVERLAPPEDWINDOW,0,0,320,180,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!w)return 17;
    fc4native::SpatialPreview pass;
    int rc=run(d.Get(),c.Get(),w,pass);
    if(!rc){
        ComPtr<ID3D11Device> second;ComPtr<ID3D11DeviceContext> secondContext;
        if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,
            second.GetAddressOf(),nullptr,secondContext.GetAddressOf())))rc=105;
        else rc=run(second.Get(),secondContext.Get(),w,pass,true);
    }
    DestroyWindow(w);return rc?rc:publicationResolveTest(d.Get(),c.Get());
}
