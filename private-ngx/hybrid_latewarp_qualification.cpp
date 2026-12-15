// Private synthetic RTX qualification of the actual HybridPreBackend.
// Separate process for each mode; no game, no hooks, no borrowed app ID.
// Reuses original T51/T52 RH rotation reference (not external GPL code).
#include "../direct-dlaa/hybrid_backend_factory.hpp"
#include "latewarp_parameter_contract.hpp"
#include "nr_temporal_trace.hpp"
#include "../direct-dlaa/latewarp_fixed_layers.hpp"
#include "../direct-dlaa/latewarp_hdr_range.hpp"
#include "../direct-dlaa/nr_hdr_guard_policy.hpp"
#include "../direct-dlaa/nr_temporal_metrics.hpp"
#include <DirectXMath.h>
#include <wrl/client.h>
#include <dxgi.h>
#include <array>
#include <vector>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <cwchar>
using Microsoft::WRL::ComPtr;
using namespace fc4direct;
namespace {
constexpr UINT rw=1280,rh=720,ow=1920,oh=1080;
using Texture=ID3D11Texture2D;
[[noreturn]] void fail(const char* why) {
    std::fprintf(stderr,"hybrid_latewarp_qualification_refused_or_partial %s\n",why);
    std::fflush(nullptr);std::_Exit(13); // uncertain vendor resources stay process-lifetime
}
void physical(Texture* t,D3D11_TEXTURE2D_DESC* d)noexcept {t->GetDesc(d);}
bool texture(ID3D11Device* d,UINT w,UINT h,DXGI_FORMAT f,ComPtr<Texture>& out) {
    D3D11_TEXTURE2D_DESC desc{};desc.Width=w;desc.Height=h;desc.MipLevels=desc.ArraySize=desc.SampleDesc.Count=1;
    desc.Format=f;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    return SUCCEEDED(d->CreateTexture2D(&desc,nullptr,out.GetAddressOf()))&&out;
}
bool bytes(ID3D11Device* d,ID3D11DeviceContext* c,Texture* t,UINT bpp,std::vector<unsigned char>& out) {
    D3D11_TEXTURE2D_DESC desc{};t->GetDesc(&desc);
    desc.Usage=D3D11_USAGE_STAGING;desc.BindFlags=desc.MiscFlags=0;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<Texture> stage;
    if(FAILED(d->CreateTexture2D(&desc,nullptr,stage.GetAddressOf())))return false;
    c->CopyResource(stage.Get(),t);
    // Bounded polling in the qualification process only. No game waits.
    c->Flush();D3D11_MAPPED_SUBRESOURCE map{};const auto start=GetTickCount64();
    HRESULT hr;
    do {hr=c->Map(stage.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING)Sleep(1);
    }while(hr==DXGI_ERROR_WAS_STILL_DRAWING&&GetTickCount64()-start<3000);
    if(hr!=S_OK)return false;
    if(!map.pData||map.RowPitch<desc.Width*bpp){c->Unmap(stage.Get(),0);return false;}
    out.resize(size_t(desc.Width)*desc.Height*bpp);
    for(UINT y=0;y<desc.Height;++y)
        std::memcpy(out.data()+size_t(y)*desc.Width*bpp,static_cast<unsigned char*>(map.pData)+size_t(y)*map.RowPitch,desc.Width*bpp);
    c->Unmap(stage.Get(),0);return d->GetDeviceRemovedReason()==S_OK;
}
// Independent D3D11 consumer-side audit: the private D3D12 intermediate
// audit alone cannot prove the texture actually returned to D3D11.
bool auditSrReturn(ID3D11Device* d,ID3D11DeviceContext* c,Texture* output,
                   const std::array<ComPtr<Texture>,4>& inputs,
                   const std::vector<uint16_t>& color,const std::vector<float>& depth,
                   const std::vector<uint32_t>& motion,const char* phase,
                   std::vector<uint16_t>* prior=nullptr,unsigned frame=0) {
    std::vector<unsigned char> raw;
    const size_t count=size_t(ow)*oh;
    if(!bytes(d,c,output,8,raw)||raw.size()!=count*8)return false;
    size_t invalid=0,nonzero=0,varied=0;
    uint16_t first[3]{};
    std::memcpy(first,raw.data(),sizeof(first));
    for(size_t i=0;i<count;++i){
        uint16_t rgb[3]{};
        std::memcpy(rgb,raw.data()+i*8,sizeof(rgb));
        bool finite=true,lit=false;
        for(auto v:rgb){finite=finite&&((v&0x7c00u)!=0x7c00u);lit=lit||((v&0x7fffu)!=0);}
        if(!finite)++invalid;
        if(lit&&finite)++nonzero;
        if(std::memcmp(rgb,first,sizeof(rgb)))++varied;
    }
    if(prior){
        std::vector<uint16_t> pixels(count*4);
        std::memcpy(pixels.data(),raw.data(),raw.size());
        fc4direct::NrMetrics m{};
        if(invalid||frame>=12||!fc4direct::nrMetrics(pixels,*prior,ow,oh,frame>=10?15u:0u,frame%3!=0,false,m))return false;
        if(!writeNrTemporalTrace("hybrid_nr_output frame=%u eligible=%zu bright=%zu changed=%zu mean_micro=%llu max_micro=%llu rgb=%016llx\n",
                    frame,m.eligible,m.bright,m.changed,m.meanMicro,m.maxMicro,m.fingerprint))return false;
        prior->swap(pixels);
    }
    const void* original[]{color.data(),depth.data(),motion.data()};
    const size_t lengths[]{color.size()*sizeof(uint16_t),depth.size()*sizeof(float),motion.size()*sizeof(uint32_t)};
    const UINT bpp[]{8,4,4};
    for(unsigned i=0;i<3;++i)
        if(!bytes(d,c,inputs[i].Get(),bpp[i],raw)||raw.size()!=lengths[i]||
           std::memcmp(raw.data(),original[i],raw.size()))return false;
    if(prior){
        if(!writeNrTemporalTrace("hybrid_latewarp_sr_pixels phase=%s pixels=%zu nonzero=%zu invalid=%zu varied=%zu inputs_preserved=1\n",
            phase,count,nonzero,invalid,varied))return false;
    }else std::printf("hybrid_latewarp_sr_pixels phase=%s pixels=%zu nonzero=%zu invalid=%zu varied=%zu inputs_preserved=1\n",
        phase,count,nonzero,invalid,varied);
    return invalid==0&&nonzero==count&&varied>count/100;
}
template<class Pixel> bool rgbNear(Pixel a,Pixel b)noexcept {
    if constexpr(sizeof(Pixel)==4){
        for(unsigned s=0;s<24;s+=8)if(std::abs(int((a>>s)&255)-int((b>>s)&255))>3)return false;
    }else {
        // Signed binary16 fixture: preserve the original eight-ULP bound.
        for(unsigned s=0;s<48;s+=16){
            const unsigned x=unsigned((a>>s)&65535),y=unsigned((b>>s)&65535);
            const auto order=[](unsigned v){return (v&0x8000u)?-int(v&0x7fffu):int(v);};
            if((x&0x7fffu)>=0x7c00u||(y&0x7fffu)>=0x7c00u||std::abs(order(x)-order(y))>8)return false;
        }
    }
    return true;
}
struct Score{size_t eligible{},matched{};};
template<class Pixel> Score rotationScore(const std::vector<Pixel>& scene,const std::vector<Pixel>& output,
                   const DirectX::XMFLOAT4X4& view,const DirectX::XMFLOAT4X4& projection) {
    using namespace DirectX;Score score{};
    const auto inv=XMMatrixTranspose(XMLoadFloat4x4(&view));
    for(UINT y=8;y+8<oh;++y)for(UINT x=8;x+8<ow;++x){
        const float nx=2.f*(float(x)+.5f)/float(ow)-1.f,ny=1.f-2.f*(float(y)+.5f)/float(oh);
        const auto ray=XMVector3TransformNormal(XMVectorSet(nx/projection._11,ny/projection._22,-1.f,0.f),inv);
        const float z=-XMVectorGetZ(ray);if(!(z>0.f))continue;
        const float sx=(XMVectorGetX(ray)*projection._11/z+1.f)*.5f*ow-.5f;
        const float sy=(1.f-XMVectorGetY(ray)*projection._22/z)*.5f*oh-.5f;
        if(!std::isfinite(sx)||!std::isfinite(sy)||sx<2||sy<2||sx>ow-3||sy>oh-3)continue;
        const auto k=size_t(static_cast<UINT>(sy))*ow+static_cast<UINT>(sx);
        const auto expected=scene[k];
        if(!rgbNear(expected,scene[k+1])||!rgbNear(expected,scene[k+ow])||!rgbNear(expected,scene[k+ow+1]))continue;
        const auto current=size_t(y)*ow+x;
        if(rgbNear(expected,scene[current]))continue;
        ++score.eligible;if(rgbNear(output[current],expected))++score.matched;
    }
    return score;
}
}
int wmain(int argc,wchar_t** argv) {
    if((argc!=6&&argc!=7&&argc!=10)||std::wcscmp(argv[1],L"--confirm-authorized-hybrid-warp-use"))return 2;
    const bool fp16=argc>=7&&!std::wcscmp(argv[6],L"--fp16");
    const bool photoReset=argc>=7&&!std::wcscmp(argv[6],L"--nr-photo-reset");
    const bool photoContinuous=argc>=7&&!std::wcscmp(argv[6],L"--nr-photo-continuous");
    const bool photometric=photoReset||photoContinuous;
    const bool resetOnly=photoReset||(argc>=7&&!std::wcscmp(argv[6],L"--nr-reset-only"));
    const bool continuous=photoContinuous||(argc>=7&&!std::wcscmp(argv[6],L"--nr-continuous"));
    const bool temporal=resetOnly||continuous;
    if(argc>=7&&!fp16&&!temporal)return 2;
    unsigned preset=0,passes=1;bool deferred=false;
    if(argc==10){
        if(!photometric||std::wcslen(argv[7])!=1||argv[7][0]<L'0'||argv[7][0]>L'2'||
           std::wcslen(argv[8])!=1||argv[8][0]<L'1'||argv[8][0]>L'2')return 2;
        preset=unsigned(argv[7][0]-L'0');passes=unsigned(argv[8][0]-L'0');
        if(!std::wcscmp(argv[9],L"deferred"))deferred=true;else if(std::wcscmp(argv[9],L"direct"))return 2;
    }
    const bool sr=!std::wcscmp(argv[2],L"sr"),pre=!std::wcscmp(argv[2],L"pre"),post=!std::wcscmp(argv[2],L"post");
    if((!sr&&!pre&&!post)||(fp16&&!sr)||(temporal&&sr)||(deferred&&!pre))return 2; // first HDR capability probe: SR-only
    if(!SetEnvironmentVariableW(L"FC4_ENHANCED_NGX_PROJECT_GUID",argv[3])||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_NGX_HYBRID_RUNTIME",argv[4])||
       !SetEnvironmentVariableW(L"FC4_ENHANCED_NGX_DATA",argv[5])||
       !SetEnvironmentVariableW(L"FC4_DIRECT_LATEWARP_CAPTURE",temporal?L"0":L"1")||
       !SetEnvironmentVariableW(L"FC4_DIRECT_DLAA_PRESET",L"K"))return 2;
    if(temporal&&!openNrTemporalTrace(argv[5]))fail("nr_temporal_trace_open");
    ComPtr<IDXGIFactory1> factory;ComPtr<IDXGIAdapter1> adapter;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(factory.GetAddressOf()))))return 2;
    for(UINT i=0;;++i){
        ComPtr<IDXGIAdapter1> candidate;const auto hr=factory->EnumAdapters1(i,candidate.GetAddressOf());
        if(hr==DXGI_ERROR_NOT_FOUND)break;
        if(FAILED(hr))return 2;
        DXGI_ADAPTER_DESC1 desc{};
        if(SUCCEEDED(candidate->GetDesc1(&desc))&&desc.VendorId==0x10de&&!(desc.Flags&DXGI_ADAPTER_FLAG_SOFTWARE)){
            if(adapter)return 2; // refuse ambiguous multi-NVIDIA selection
            adapter=candidate;
        }
    }
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    if(!adapter||FAILED(D3D11CreateDevice(adapter.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,0,nullptr,0,D3D11_SDK_VERSION,
        d.GetAddressOf(),nullptr,c.GetAddressOf())))return 2;
    if(photometric)setNrGuardPreferences(4,6,1); // explicit full-mix/100% bound probe
    else setNrGuardPreferences(1,1,1);
    auto* backend=temporal?createHybridNrTemporalQualification(post,continuous,photometric,preset,passes,deferred):sr?createHybridSrBackend(false):pre?createHybridPreBackend(false):createHybridPostBackend(false);
    if(!backend)return 2;
    std::array<ComPtr<Texture>,4> t;
    const DXGI_FORMAT sf[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
    for(unsigned i=0;i<4;++i)if(!texture(d.Get(),i==3?ow:rw,i==3?oh:rh,sf[i],t[i]))return 2;
    std::vector<uint16_t> sc(size_t(rw)*rh*4);
    std::vector<float> sd(size_t(rw)*rh,.05f);std::vector<uint32_t> sm(size_t(rw)*rh,0);
    for(UINT y=0;y<rh;++y)for(UINT x=0;x<rw;++x){
        const size_t k=(size_t(y)*rw+x)*4;const bool stripe=((x/23)+(y/31))&1;
        sc[k]=stripe?0x3800:0x3400;sc[k+1]=0x3600;sc[k+2]=stripe?0x3400:0x3800;sc[k+3]=0x3c00;
    }
    c->UpdateSubresource(t[0].Get(),0,nullptr,sc.data(),rw*8,0);
    c->UpdateSubresource(t[1].Get(),0,nullptr,sd.data(),rw*4,0);
    c->UpdateSubresource(t[2].Get(),0,nullptr,sm.data(),rw*4,0);
    BackendInputs si{};si.color=t[0].Get();si.depth=t[1].Get();si.motion=t[2].Get();si.output=t[3].Get();
    si.width=rw;si.height=rh;si.mvScaleX=rw;si.mvScaleY=rh;si.frameTimeMs=16.f;si.reset=true;si.physicalDesc=physical;
    if(backend->prepare(c.Get(),rw,rh,ow,oh)!=S_OK)fail("sr_prepare");
    const std::vector<uint16_t> srPoison(size_t(ow)*oh*4,0x7e00u);
    if(temporal){
        if(!writeNrTemporalTrace("hybrid_nr_temporal_mode route=%s policy=%s\n",pre?"pre":"post",continuous?"continuous":"reset"))fail("nr_temporal_trace_mode");
        std::vector<uint16_t> priorOutput;
        for(unsigned frame=0;frame<12;++frame){
            // Preserve T92's two static triples, then isolate raster offsets
            // and motion in separate triples, each starting with a hard reset.
            const int quarter=frame>=6&&frame<9?int(frame)-7:0;
            const unsigned shift=frame>=9?(frame-9)*10:0;
            si.jitterX=si.rasterX=float(quarter)*.25f;
            si.jitterY=si.rasterY=-si.rasterX;
            if(frame==0||frame==3||frame>=6){
                for(UINT y=0;y<rh;++y)for(UINT x=0;x<rw;++x){
                    const size_t k=(size_t(y)*rw+x)*4;
                    const bool stripe=(((x/23)+(y/31))&1)!=(frame==3);
                    sc[k]=stripe?0x4400:0x3400;sc[k+1]=stripe?0x3600:0x3800;
                    sc[k+2]=stripe?0x3400:0x4000;sc[k+3]=0x3c00;
                    if(frame>=6){
                        // Periodic 32-pixel ramps. Binary16 exact. Sample the
                        // continuous signal at pixel center minus jitter.
                        const unsigned u=(x+rw-shift)%32;
                        sc[k]=uint16_t(0x3800+(4*int(u)+2-quarter)*8);
                        sc[k+1]=uint16_t(0x3800+(4*int(y%32)+2+quarter)*8);
                        sc[k+2]=u<16?0x4400:0x3400;
                        // previous - current: -10/1280 = -1/128 in RG16F.
                        sm[size_t(y)*rw+x]=shift?0xa000u:0u;
                    }
                }
                c->UpdateSubresource(t[0].Get(),0,nullptr,sc.data(),rw*8,0);
            }
            if(frame>=6)c->UpdateSubresource(t[2].Get(),0,nullptr,sm.data(),rw*4,0);
            si.reset=frame%3==0;
            if(!writeNrTemporalTrace("hybrid_nr_stimulus frame=%u jitter_quarters=%d,%d motion_x=%d cut=%u\n",
                frame,quarter,-quarter,shift?-10:0,si.reset?1u:0u))fail("nr_temporal_trace_stimulus");
            c->UpdateSubresource(t[3].Get(),0,nullptr,srPoison.data(),ow*8,0);
            if(backend->evaluate(c.Get(),si)!=S_OK)fail("nr_temporal_evaluate");
            char phase[20];std::snprintf(phase,sizeof(phase),"temporal_%u",frame);
            if(!auditSrReturn(d.Get(),c.Get(),t[3].Get(),t,sc,sd,sm,phase,&priorOutput,frame))fail("nr_temporal_return");
            if(!writeNrTemporalTrace("hybrid_nr_temporal_frame frame=%u returned=1 inputs_preserved=1\n",frame))fail("nr_temporal_trace_return");
        }
        if(!finishHybridQualification(backend,c.Get()))fail("nr_temporal_shutdown");
        delete backend;
        if(!writeNrTemporalTrace("hybrid_nr_temporal_execution_positive\n")||!closeNrTemporalTrace())fail("nr_temporal_trace_close");
        return 0;
    }
    c->UpdateSubresource(t[3].Get(),0,nullptr,srPoison.data(),ow*8,0);
    if(backend->evaluate(c.Get(),si)!=S_OK)fail("sr_before");
    if(!auditSrReturn(d.Get(),c.Get(),t[3].Get(),t,sc,sd,sm,"before"))fail("sr_before_pixels");
    std::puts("hybrid_latewarp_sr_before=1");
    // Separate synthetic display scene, not actual game SR->warp proof.
    // Keep the exact original SDR test, or probe FP16 in a new process.
    auto qualifyWarp=[&](auto sample){
    using Pixel=decltype(sample);
    constexpr bool hdr=sizeof(Pixel)==8;
    constexpr UINT bpp=sizeof(Pixel);
    constexpr DXGI_FORMAT cf=hdr?DXGI_FORMAT_R16G16B16A16_FLOAT:DXGI_FORMAT_R8G8B8A8_UNORM;
    std::puts(hdr?"hybrid_latewarp_format=fp16":"hybrid_latewarp_format=rgba8");
    std::array<ComPtr<Texture>,5> w;
    const DXGI_FORMAT wf[]{cf,cf,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,cf};
    for(unsigned i=0;i<5;++i)if(!texture(d.Get(),ow,oh,wf[i],w[i]))fail("warp_texture");
    const size_t count=size_t(ow)*oh;
    std::vector<Pixel> scene(count),zero(count,0),poison(count,hdr?Pixel(0x7e007e007e007e00ull):Pixel(0x13579bdfu)),output(count);
    std::vector<float> depth(count,.05f);
    std::vector<uint32_t> zeroMotion(count,0);
    for(UINT y=0;y<oh;++y)for(UINT x=0;x<ow;++x){
        const bool stripe=((x/23)+(y/31))&1;
        if constexpr(hdr){
            // Exact half values: R/B alternate 2.0 / 4.0 and 0.5,
            // G alternates +0.25 / -0.25 to exercise signed scRGB.
            scene[size_t(y)*ow+x]=Pixel(stripe?0x3c00380034004000ull:0x3c004400b4003800ull);
        }else scene[size_t(y)*ow+x]=0xff000000u|(stripe?0x002030d0u:0x00d0a030u)|((x/16)&15);
    }
    c->UpdateSubresource(w[0].Get(),0,nullptr,scene.data(),ow*bpp,0);
    c->UpdateSubresource(w[1].Get(),0,nullptr,zero.data(),ow*bpp,0);
    c->UpdateSubresource(w[2].Get(),0,nullptr,depth.data(),ow*4,0);
    c->UpdateSubresource(w[3].Get(),0,nullptr,zeroMotion.data(),ow*4,0);
    LatewarpHdrRange hdrRange;
    ComPtr<Texture> encoded;
    std::vector<unsigned char> encodedOriginal;
    if constexpr(hdr){
        if(!hdrRange.submit(c.Get(),w[0].Get(),true,encoded)||!encoded||
           !bytes(d.Get(),c.Get(),encoded.Get(),bpp,encodedOriginal)||encodedOriginal.size()!=count*bpp)fail("hdr_encode");
        // Independent exact half fixture: (RGB+2)/16. Alpha unchanged.
        for(size_t i=0;i<count;++i){
            Pixel actual{};std::memcpy(&actual,encodedOriginal.data()+i*bpp,bpp);
            const Pixel expected=scene[i]==Pixel(0x3c00380034004000ull)?
                Pixel(0x3c00310030803400ull):Pixel(0x3c0036002f003100ull);
            if(actual!=expected)fail("hdr_encode_pixels");
        }
        std::puts("hybrid_latewarp_hdr_range affine16=1 signed_fixture=1");
    }
    using namespace DirectX;
    XMFLOAT4X4 rendered{},projection{},target{};
    XMStoreFloat4x4(&rendered,XMMatrixIdentity());
    XMStoreFloat4x4(&projection,XMMatrixPerspectiveFovRH(XMConvertToRadians(65.f),float(ow)/float(oh),100.f,.1f));
    WarpLiveBoundary b{1,true,true,true,true,true,true,true,false,true};
    b.fp16Qualification=hdr;b.poisonQualification=true;
    fc4warp::Inputs<Texture> in{hdr?encoded.Get():w[0].Get(),w[1].Get(),w[2].Get(),w[3].Get(),w[4].Get(),
        &target,&projection,&rendered,&projection,ow,oh,1,fc4warp::DepthConvention::reverseZ};
    if(!backend->prepareLatewarp(c.Get(),ow,oh,b))fail("warp_prepare");
    std::vector<unsigned char> raw;
    LatewarpFixedLayers fixed;
    bool hdrCrossPassed=true;
    // HDR only: isolate rotation from queue-only transport and the following
    // SR dispatch. Preserve the original SDR two-case sequence.
    for(unsigned frame=0;frame<(hdr?4u:2u);++frame){
        const bool rotation=hdr?(frame==1||frame==3):frame!=0;
        const bool async=hdr?frame>=2:frame!=0;
        const bool finalCase=frame==(hdr?3u:1u);
        const bool cross=hdr&&(frame==1||frame==2);
        const char* phase=rotation?"rotation":"identity";
        b.frame=in.frame=frame+1;b.synchronousQualification=!async;
        XMStoreFloat4x4(&target,XMMatrixRotationY(XMConvertToRadians(rotation?3.f:0.f)));
        c->UpdateSubresource(w[4].Get(),0,nullptr,poison.data(),ow*bpp,0);
        if(!backend->evaluateLatewarp(c.Get(),in,b))fail(async?"warp_async":"warp_sync");
        // Exercise the real next SR/NR evaluation after queue-only warp,
        // BEFORE any CPU readback of warp output.
        if(finalCase){
            si.reset=true;
            c->UpdateSubresource(t[3].Get(),0,nullptr,srPoison.data(),ow*8,0);
            if(backend->evaluate(c.Get(),si)!=S_OK)fail("sr_after_async");
            if(!auditSrReturn(d.Get(),c.Get(),t[3].Get(),t,sc,sd,sm,"after_async"))fail("sr_after_async_pixels");
            std::puts("hybrid_latewarp_sr_after_async=1");
        }
        ComPtr<Texture> restored;
        Texture* finalWarp=w[4].Get();
        if constexpr(hdr){
            if(!hdrRange.submit(c.Get(),w[4].Get(),false,restored)||!restored)fail("hdr_decode");
            finalWarp=restored.Get();
        }
        if(!bytes(d.Get(),c.Get(),finalWarp,bpp,raw)||raw.size()!=count*bpp)fail("warp_readback");
        std::memcpy(output.data(),raw.data(),raw.size());
        size_t invalid=0,identity=0,bright=0;
        for(size_t i=0;i<count;++i){
            if constexpr(hdr){
                bool finite=true,lit=false,highlight=false;
                for(unsigned sh=0;sh<48;sh+=16){
                    const unsigned v=unsigned((output[i]>>sh)&65535);
                    finite&=(v&0x7fffu)<0x7c00;lit|=(v&0x7fffu)!=0;highlight|=v>0x3c00&&v<0x7c00;
                }
                if(!finite||!lit||output[i]==poison[i])++invalid;
                if(finite&&highlight)++bright;
            }else if(!(output[i]&0xffffffu)||output[i]==poison[i])++invalid;
            if(rgbNear(output[i],scene[i]))++identity;
        }
        if(invalid)fail("invalid_or_poison");
        const auto score=rotation?rotationScore(scene,output,target,projection):Score{count,identity};
        const bool geometry=rotation?score.eligible>count/100&&score.matched*100>=score.eligible*80:identity==count;
        if constexpr(hdr){
            const bool highlights=rotation?bright*100>=count*90:bright==count;
            std::printf("hybrid_latewarp_hdr_cross transport=%s phase=%s pixels=%zu bright=%zu eligible=%zu matched=%zu invalid=%zu\n",
                async?"async":"sync",phase,count,bright,score.eligible,score.matched,invalid);
            hdrCrossPassed=hdrCrossPassed&&highlights&&geometry;
            if(!cross)std::printf("hybrid_latewarp_fp16 phase=%s pixels=%zu bright=%zu invalid=%zu\n",phase,count,bright,invalid);
        }
        if(!cross){
            if(!rotation)std::printf("hybrid_latewarp_identity pixels=%zu matched=%zu\n",count,identity);
            else std::printf("hybrid_latewarp_rotation eligible=%zu matched=%zu\n",score.eligible,score.matched);
        }
        if constexpr(!hdr){if(!geometry)fail(rotation?"rotation_pixels":"identity_pixels");}
        // Independent external composition on the actual returned warp.
        // Synthetic weapon and HUD are opaque/transparent disjoint or
        // overlapping stripes: exact pixels prove ordering and fixed placement.
        // No claim about the native Dunia viewmodel or vendor mask ABI.
        if constexpr(hdr){
            if(!cross){
            ComPtr<Texture> weapon,hud,composed;
            if(!texture(d.Get(),ow,oh,cf,weapon)||!texture(d.Get(),ow,oh,cf,hud))fail("fixed_texture");
            const Pixel weaponPixel=Pixel(0x3c003800bc004400ull); // 4,-1,.5,1
            const Pixel hudPixel=Pixel(0x3c00480034004000ull); // 2,.25,8,1
            std::vector<Pixel> weaponData(count,0),hudData(count,0);
            size_t fixedPixels=0,weaponPixels=0,hudPixels=0;
            for(size_t i=0;i<count;++i){
                const auto x=i%ow,y=i/ow;
                if(x>=ow/3&&x<2*ow/3&&y>=oh/2)weaponData[i]=weaponPixel;
                if(y>=oh*3/4&&x>=ow/2&&x<ow*3/4)hudData[i]=hudPixel;
                if(hudData[i])++hudPixels;else if(weaponData[i])++weaponPixels;else ++fixedPixels;
            }
            c->UpdateSubresource(weapon.Get(),0,nullptr,weaponData.data(),ow*bpp,0);
            c->UpdateSubresource(hud.Get(),0,nullptr,hudData.data(),ow*bpp,0);
            FixedWarpLayer wl{weapon.Get(),b.frame,false,true};
            std::array<FixedWarpLayer,4> layers{};layers[0]={hud.Get(),b.frame,false,true};
            auto stale=wl;stale.frame++;
            if(fixed.submit(c.Get(),finalWarp,b.frame,true,true,stale,layers,1,composed)||composed)fail("fixed_stale");
            if(!fixed.submit(c.Get(),finalWarp,b.frame,true,true,wl,layers,1,composed)||!composed||
                !bytes(d.Get(),c.Get(),composed.Get(),bpp,raw)||raw.size()!=count*bpp)fail("fixed_composite");
            size_t mismatch=0;
            for(size_t i=0;i<count;++i){
                Pixel actual{};std::memcpy(&actual,raw.data()+i*bpp,bpp);
                // Output is opaque. Transparent areas preserve signed RGB.
                const Pixel expected=hudData[i]?hudData[i]:weaponData[i]?weaponData[i]:
                    (output[i]&Pixel(0x0000ffffffffffffull))|Pixel(0x3c00000000000000ull);
                if(actual!=expected)++mismatch;
            }
            if(mismatch||!fixedPixels||!weaponPixels||!hudPixels)fail("fixed_pixels");
            if(!bytes(d.Get(),c.Get(),finalWarp,bpp,raw)||raw.size()!=count*bpp||
               std::memcmp(raw.data(),output.data(),raw.size()))fail("fixed_warp_modified");
            if(!bytes(d.Get(),c.Get(),weapon.Get(),bpp,raw)||raw.size()!=count*bpp||
               std::memcmp(raw.data(),weaponData.data(),raw.size()))fail("fixed_weapon_modified");
            if(!bytes(d.Get(),c.Get(),hud.Get(),bpp,raw)||raw.size()!=count*bpp||
               std::memcmp(raw.data(),hudData.data(),raw.size()))fail("fixed_hud_modified");
            std::printf("hybrid_latewarp_fixed_hdr phase=%s pixels=%zu mismatches=0 inputs_preserved=1\n",phase,count);
            }
        }
        if constexpr(hdr){
            if(!bytes(d.Get(),c.Get(),encoded.Get(),bpp,raw)||raw!=encodedOriginal)fail("encoded_input_modified");
        }
        const void* originals[]{scene.data(),zero.data(),depth.data(),zeroMotion.data()};
        const UINT widths[]{bpp,bpp,4,4};
        for(unsigned i=0;i<4;++i)if(!bytes(d.Get(),c.Get(),w[i].Get(),widths[i],raw)||raw.size()!=count*widths[i]||
            std::memcmp(raw.data(),originals[i],raw.size()))fail("warp_input_modified");
    }
    if(!backend->retireLatewarp(c.Get(),true))fail("warp_retirement_failed");
    if constexpr(hdr){if(!hdrCrossPassed)fail("fp16_cross_quality_refused");}
    };
    if(fp16)qualifyWarp(uint64_t{});else qualifyWarp(uint32_t{});
    if(!finishHybridQualification(backend,c.Get()))fail("shutdown_or_release_failed");
    delete backend;
    std::puts("hybrid_latewarp_qualification_positive");return 0;
}
