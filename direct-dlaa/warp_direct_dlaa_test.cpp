// WARP integration test of the direct DLAA runtime with a mock backend.
// Exercises the real hooks (MinHook on d3d11/dxgi), the real compute pass,
// state isolation, viewport jitter tracking, copy-back and the state machine.
#include "direct_dlaa_runtime.hpp"
#include "af16_scope.hpp"
#include "depth_standin_policy.hpp"
#include "motion_census.hpp"
#include "motion_producer_probe.hpp"
#include "motion_hybrid_shader.hpp"
#include "motion_validity_histogram.hpp"
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

using Microsoft::WRL::ComPtr;
using namespace fc4direct;

static int failures = 0;
#define CHECK(c) do { if(!(c)) { std::fprintf(stderr, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++failures; } } while(0)
#define REQUIRE(c) do { if(!(c)) { std::fprintf(stderr, "FATAL %s:%d %s\n", __FILE__, __LINE__, #c); return 1; } } while(0)

constexpr UINT W = 128, H = 72;

static float motionHalfToFloat(uint16_t h) noexcept {
    const unsigned exp=(h>>10)&31u, mantissa=h&1023u;
    if(exp==31u) return std::numeric_limits<float>::quiet_NaN();
    const float v=exp?std::ldexp(1.f+float(mantissa)/1024.f,int(exp)-15):std::ldexp(float(mantissa),-24);
    return h&0x8000u?-v:v;
}
static int testMotionHybridShader(ID3D11Device* d,ID3D11DeviceContext* c) {
    constexpr UINT mw=9,mh=7; constexpr size_t pixels=size_t(mw)*mh;
    float depth[pixels]; for(auto& z:depth)z=.25f;
    uint16_t raw[pixels*2]{};
    raw[0]=0x8000; raw[1]=0x0000;             // signed zero -> camera fallback
    raw[2]=0x3400; raw[3]=0xb800;             // (.25,-.5) -> object + jitter/extent
    raw[4]=0xa800; raw[5]=0x2800;             // (-1/32,+1/32) -> zero AFTER correction
    raw[6]=0x7e00; raw[7]=0x3400;             // NaN -> invalid zero, not camera fallback
    raw[8]=0x0000; raw[9]=0x3400;             // one zero component is still an object vector
    raw[10]=0x4500; raw[11]=0x0000;           // 5 UV -> rejected out-of-range native vector
    D3D11_TEXTURE2D_DESC td{}; td.Width=mw; td.Height=mh; td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32_FLOAT; td.Usage=D3D11_USAGE_IMMUTABLE; td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{depth,mw*sizeof(float),0};
    ComPtr<ID3D11Texture2D> depthTex,rawTex,motionOut,depthOut,validityOut,motionRead,depthRead,validityRead;
    ComPtr<ID3D11ShaderResourceView> depthSrv,rawSrv;
    ComPtr<ID3D11UnorderedAccessView> motionUav,depthUav,validityUav;
    if(FAILED(d->CreateTexture2D(&td,&init,depthTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(depthTex.Get(),nullptr,depthSrv.GetAddressOf())))return 1;
    td.Format=DXGI_FORMAT_R16G16_FLOAT; init.pSysMem=raw; init.SysMemPitch=mw*4;
    if(FAILED(d->CreateTexture2D(&td,&init,rawTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(rawTex.Get(),nullptr,rawSrv.GetAddressOf())))return 2;
    td.Usage=D3D11_USAGE_DEFAULT; td.BindFlags=D3D11_BIND_UNORDERED_ACCESS; td.CPUAccessFlags=0;
    if(FAILED(d->CreateTexture2D(&td,nullptr,motionOut.GetAddressOf())))return 3;
    td.Format=DXGI_FORMAT_R32_FLOAT;
    if(FAILED(d->CreateTexture2D(&td,nullptr,depthOut.GetAddressOf())))return 4;
    td.Format=DXGI_FORMAT_R32_UINT;
    if(FAILED(d->CreateTexture2D(&td,nullptr,validityOut.GetAddressOf())))return 5;
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;
    ud.Format=DXGI_FORMAT_R16G16_FLOAT;
    if(FAILED(d->CreateUnorderedAccessView(motionOut.Get(),&ud,motionUav.GetAddressOf())))return 6;
    ud.Format=DXGI_FORMAT_R32_FLOAT;
    if(FAILED(d->CreateUnorderedAccessView(depthOut.Get(),&ud,depthUav.GetAddressOf())))return 7;
    ud.Format=DXGI_FORMAT_R32_UINT;
    if(FAILED(d->CreateUnorderedAccessView(validityOut.Get(),&ud,validityUav.GetAddressOf())))return 8;
    D3D11_TEXTURE2D_DESC staging{}; motionOut->GetDesc(&staging);
    staging.Usage=D3D11_USAGE_STAGING; staging.BindFlags=0; staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&staging,nullptr,motionRead.GetAddressOf())))return 9;
    depthOut->GetDesc(&staging); staging.Usage=D3D11_USAGE_STAGING; staging.BindFlags=0; staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&staging,nullptr,depthRead.GetAddressOf())))return 10;
    validityOut->GetDesc(&staging); staging.Usage=D3D11_USAGE_STAGING; staging.BindFlags=0; staging.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(d->CreateTexture2D(&staging,nullptr,validityRead.GetAddressOf())))return 11;
    ComPtr<ID3DBlob> blob; ComPtr<ID3D11ComputeShader> shader;
    if(FAILED(D3DCompile(kPrepareShader,sizeof(kPrepareShader)-1,"fc4_motion_hybrid_warp",nullptr,nullptr,
        "main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),nullptr))||
       FAILED(d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,shader.GetAddressOf())))return 12;
    D3D11_BUFFER_DESC cbd{}; cbd.ByteWidth=sizeof(MotionHybridParams); cbd.Usage=D3D11_USAGE_DEFAULT; cbd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> paramsCb,engineCb;
    if(FAILED(d->CreateBuffer(&cbd,nullptr,paramsCb.GetAddressOf())))return 13;
    float engine[16]{1,0,0,.25f, 0,1,0,-.125f, 0,0,1,0, 0,0,0,1};
    cbd.ByteWidth=sizeof(engine); D3D11_SUBRESOURCE_DATA engineInit{engine,0,0};
    if(FAILED(d->CreateBuffer(&cbd,&engineInit,engineCb.GetAddressOf())))return 14;
    auto dispatch=[&](UINT useNative,UINT correct,UINT writeMask,float* result,uint32_t* mask,UINT zeroValid=0)->int {
        if(writeMask && !mask)return 1;
        MotionHybridParams p{}; p.jitterX=9.f/32.f; p.jitterY=-7.f/32.f;
        p.width=mw; p.height=mh; p.useNativeMotion=useNative; p.correctObjectJitter=correct; p.writeValidity=writeMask; p.nativeZeroValid=zeroValid;
        c->UpdateSubresource(paramsCb.Get(),0,nullptr,&p,0,0);
        ID3D11Buffer* cbs[]{paramsCb.Get(),engineCb.Get()};
        ID3D11ShaderResourceView* srvs[]{depthSrv.Get(),rawSrv.Get()};
        ID3D11UnorderedAccessView* uavs[]{motionUav.Get(),depthUav.Get(),writeMask?validityUav.Get():nullptr};
        c->CSSetShader(shader.Get(),nullptr,0); c->CSSetConstantBuffers(0,2,cbs);
        c->CSSetShaderResources(0,2,srvs); c->CSSetUnorderedAccessViews(0,3,uavs,nullptr);
        c->Dispatch((mw+7)/8,(mh+7)/8,1);
        ID3D11ShaderResourceView* noSrvs[2]{}; ID3D11UnorderedAccessView* noUavs[3]{};
        c->CSSetShaderResources(0,2,noSrvs); c->CSSetUnorderedAccessViews(0,3,noUavs,nullptr);
        c->CopyResource(motionRead.Get(),motionOut.Get()); c->CopyResource(depthRead.Get(),depthOut.Get());
        if(writeMask)c->CopyResource(validityRead.Get(),validityOut.Get());
        c->Flush(); D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=c->Map(motionRead.Get(),0,D3D11_MAP_READ,0,&m); if(FAILED(hr))return 2;
        for(UINT y=0;y<mh;++y)for(UINT x=0;x<mw;++x){
            uint16_t bits[2]{}; std::memcpy(bits,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4,4);
            const size_t i=(size_t(y)*mw+x)*2; result[i]=motionHalfToFloat(bits[0]); result[i+1]=motionHalfToFloat(bits[1]);
        }
        c->Unmap(motionRead.Get(),0);
        if(FAILED(c->Map(depthRead.Get(),0,D3D11_MAP_READ,0,&m)))return 3;
        for(UINT y=0;y<mh;++y)for(UINT x=0;x<mw;++x){float z{};std::memcpy(&z,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4,4);if(std::abs(z-.25f)>.0001f){c->Unmap(depthRead.Get(),0);return 4;}}
        c->Unmap(depthRead.Get(),0);
        if(writeMask) {
            if(FAILED(c->Map(validityRead.Get(),0,D3D11_MAP_READ,0,&m)))return 5;
            for(UINT y=0;y<mh;++y)for(UINT x=0;x<mw;++x){uint32_t v{};std::memcpy(&v,static_cast<const unsigned char*>(m.pData)+y*m.RowPitch+x*4,4);mask[size_t(y)*mw+x]=v;}
            c->Unmap(validityRead.Get(),0);
        }
        return 0;
    };
    auto close=[](float a,float b){return std::isfinite(a)&&std::abs(a-b)<.001f;};
    float result[pixels*2]{}; uint32_t mask[pixels]{};
    c->ClearState();
    if(dispatch(1,1,1,result,mask)!=0)return 15;
    if(!close(result[0],.125f)||!close(result[1],.0625f))return 16;
    for(size_t i=6;i<pixels;++i)if(!close(result[2*i],.125f)||!close(result[2*i+1],.0625f))return 17;
    if(!close(result[2],.28125f)||!close(result[3],-.53125f))return 18;
    if(!close(result[4],0.f)||!close(result[5],0.f))return 19;
    if(!close(result[6],0.f)||!close(result[7],0.f))return 20;
    if(!close(result[8],.03125f)||!close(result[9],.21875f))return 21;
    if(!close(result[10],0.f)||!close(result[11],0.f))return 22;
    if(mask[0]!=2 || mask[1]!=3 || mask[2]!=3 || mask[3]!=4 || mask[4]!=3 || mask[5]!=4 || mask[6]!=2)return 23;
    if(dispatch(1,0,1,result,mask)!=0)return 24;
    if(!close(result[2],.25f)||!close(result[3],-.5f)||
       !close(result[4],-.03125f)||!close(result[5],.03125f)||
       !close(result[8],0.f)||!close(result[9],.25f))return 25;
    if(dispatch(0,0,1,result,mask)!=0)return 26;
    if(!close(result[2],.125f)||!close(result[3],.0625f))return 27;
    for(size_t i=0;i<pixels;++i)if(mask[i]!=1)return 28;
    if(dispatch(1,1,0,result,nullptr)!=0)return 29;
    if(!close(result[2],.28125f)||!close(result[3],-.53125f))return 30;
    if(dispatch(1,0,1,result,mask,1)!=0)return 31;
    if(!close(result[0],0.f)||!close(result[1],0.f)||mask[0]!=3)return 32;
    for(size_t i=6;i<pixels;++i)if(!close(result[2*i],0.f)||!close(result[2*i+1],0.f)||mask[i]!=3)return 33;
    if(mask[1]!=3||mask[2]!=3||mask[3]!=4||mask[4]!=3||mask[5]!=4)return 34;
    if(!close(result[2],.25f)||!close(result[3],-.5f)||
       !close(result[6],0.f)||!close(result[7],0.f)||!close(result[10],0.f)||!close(result[11],0.f))return 35;
    if(dispatch(1,1,1,result,mask,1)!=0)return 36;
    if(!close(result[0],.03125f)||!close(result[1],-.03125f)||mask[0]!=3)return 37;
    if(!close(result[4],0.f)||!close(result[5],0.f)||mask[2]!=3)return 38;
    if(dispatch(0,0,1,result,mask,1)!=0)return 39;
    for(size_t i=0;i<pixels;++i)if(mask[i]!=1||!close(result[2*i],.125f)||!close(result[2*i+1],.0625f))return 40;
    if(dispatch(1,0,0,result,nullptr,1)!=0||!close(result[0],0.f)||!close(result[1],0.f))return 41;
    c->ClearState();
    std::puts("motion_hybrid_shader: object, camera, both zero conventions, invalid and provenance-mask cases passed");
    return 0;
}

static int testMotionValidityHistogram(ID3D11Device* d,ID3D11DeviceContext* c) {
    constexpr UINT mw=19,mh=17; constexpr size_t pixels=size_t(mw)*mh;
    uint32_t data[pixels]{}; for(size_t i=0;i<pixels;++i)data[i]=uint32_t(i%5);
    D3D11_TEXTURE2D_DESC td{}; td.Width=mw; td.Height=mh; td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;
    td.Format=DXGI_FORMAT_R32_UINT; td.Usage=D3D11_USAGE_DEFAULT; td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init{data,mw*4,0};
    ComPtr<ID3D11Texture2D> maskTex,dummySrvTex,dummyUavTex;
    ComPtr<ID3D11ShaderResourceView> maskSrv,dummySrv;
    ComPtr<ID3D11UnorderedAccessView> dummyUav;
    if(FAILED(d->CreateTexture2D(&td,&init,maskTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(maskTex.Get(),nullptr,maskSrv.GetAddressOf())))return 1;
    td.Usage=D3D11_USAGE_DEFAULT; td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    if(FAILED(d->CreateTexture2D(&td,nullptr,dummySrvTex.GetAddressOf()))||
       FAILED(d->CreateShaderResourceView(dummySrvTex.Get(),nullptr,dummySrv.GetAddressOf())))return 2;
    td.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    if(FAILED(d->CreateTexture2D(&td,nullptr,dummyUavTex.GetAddressOf())))return 3;
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.Format=DXGI_FORMAT_R32_UINT; ud.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;
    if(FAILED(d->CreateUnorderedAccessView(dummyUavTex.Get(),&ud,dummyUav.GetAddressOf())))return 4;
    static constexpr char dummySource[]="RWTexture2D<uint> D:register(u0); [numthreads(1,1,1)] void main(uint3 p:SV_DispatchThreadID){D[p.xy]=0;}";
    ComPtr<ID3DBlob> blob; ComPtr<ID3D11ComputeShader> dummyCs;
    if(FAILED(D3DCompile(dummySource,sizeof(dummySource)-1,"fc4_histogram_state_fixture",nullptr,nullptr,
       "main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),nullptr))||
       FAILED(d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,dummyCs.GetAddressOf())))return 4;
    c->ClearState(); c->CSSetShader(dummyCs.Get(),nullptr,0);
    c->CSSetShaderResources(0,1,dummySrv.GetAddressOf());
    ID3D11UnorderedAccessView* u=dummyUav.Get(); c->CSSetUnorderedAccessViews(0,1,&u,nullptr);
    MotionValidityHistogram histogram;
    if(histogram.prepare(d,mw,mh)!=S_OK)return 5;
    if(histogram.submit(c,maskSrv.Get(),73)!=S_OK)return 6;
    if(histogram.submit(c,maskSrv.Get(),74)!=S_FALSE)return 7;
    ComPtr<ID3D11ComputeShader> restoredCs; ComPtr<ID3D11ShaderResourceView> restoredSrv;
    ComPtr<ID3D11UnorderedAccessView> restoredUav;
    c->CSGetShader(restoredCs.GetAddressOf(),nullptr,nullptr);
    c->CSGetShaderResources(0,1,restoredSrv.GetAddressOf());
    c->CSGetUnorderedAccessViews(0,1,restoredUav.GetAddressOf());
    if(restoredCs.Get()!=dummyCs.Get()||restoredSrv.Get()!=dummySrv.Get()||restoredUav.Get()!=dummyUav.Get())return 8;
    c->Flush(); MotionValidityHistogramResult result{}; HRESULT hr=S_FALSE;
    for(unsigned i=0;i<1000&&hr==S_FALSE;++i){hr=histogram.poll(c,result);if(hr==S_FALSE)Sleep(1);}
    if(hr!=S_OK)return 9;
    if(result.frame!=73||result.width!=mw||result.height!=mh||result.pixels!=pixels||
       result.invalidCamera!=65||result.cameraOnly!=65||result.nativeZeroFallback!=65||
       result.nativeObject!=64||result.invalidNative!=64)return 10;
    if(histogram.poll(c,result)!=S_FALSE)return 11;
    histogram.reset(); c->ClearState();
    std::puts("motion_validity_histogram: async provenance counts and CS state restoration passed");
    return 0;
}

struct Env {
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> ctx; ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11Texture2D> depth, shadow, scene, motionRt, ldr;
    ComPtr<ID3D11DepthStencilView> dsv, shadowDsv;
    ComPtr<ID3D11ShaderResourceView> depthSrv, sceneSrv;
    ComPtr<ID3D11RenderTargetView> sceneRtv, motionRtv, ldrRtv;
    ComPtr<ID3D11Buffer> engineCb;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> motionPs, anchorPs, composePs, otherPs;
};
static Env e;

class MockBackend final : public Backend {
public:
    UINT prepares{}, evaluations{}, releases{};
    bool fail{}, checkReentrancy{true}, reentrancyOk{true};
    BackendInputs last{};
    float motionX{-99}, motionY{-99}, depthValue{-99}, colorValue{-99};
    bool engineResourceSeen{};
    HRESULT prepare(ID3D11DeviceContext*, UINT w, UINT h, UINT, UINT) noexcept override { ++prepares; return w == W && h == H ? S_OK : E_INVALIDARG; }
    void release(ID3D11DeviceContext*) noexcept override { ++releases; }
    HRESULT evaluate(ID3D11DeviceContext* c, const BackendInputs& in) noexcept override {
        ++evaluations; last = in;
        // NGX must only ever see runtime-owned resources (it caches views).
        if (in.color == e.scene.Get() || in.output == e.scene.Get() || in.depth == e.depth.Get()) engineResourceSeen = true;
        if (checkReentrancy) {
            // Like NGX (DLSS guide 5.2.5), the mock preserves the immediate
            // context state around its own pipeline calls.
            ComPtr<ID3D11DeviceContext1> c1; ComPtr<ID3D11Device> dev; c->GetDevice(dev.GetAddressOf());
            ComPtr<ID3D11Device1> d1; ComPtr<ID3DDeviceContextState> own, saved;
            const D3D_FEATURE_LEVEL level = dev->GetFeatureLevel();
            if (FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf()))) || FAILED(dev.As(&d1)) ||
                FAILED(d1->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, own.GetAddressOf())))
                return E_FAIL;
            c1->SwapDeviceContextState(own.Get(), saved.GetAddressOf());
            // Calls made by the backend must not be observed or jittered.
            D3D11_VIEWPORT full{0, 0, float(W), float(H), 0, 1}, got{}; UINT n = 1;
            c->OMSetRenderTargets(0, nullptr, e.dsv.Get());
            c->RSSetViewports(1, &full);
            c->RSGetViewports(&n, &got);
            if (n != 1 || got.TopLeftX != 0.f || got.TopLeftY != 0.f) reentrancyOk = false;
            c->PSSetShader(e.anchorPs.Get(), nullptr, 0);
            c->Draw(0, 0);
            c->ClearState();
            c1->SwapDeviceContextState(saved.Get(), nullptr);
        }
        readMotionAndDepth(c, in);
        if (fail) return E_FAIL;
        ComPtr<ID3D11Device> d; c->GetDevice(d.GetAddressOf());
        ComPtr<ID3D11UnorderedAccessView> uav;
        if (FAILED(d->CreateUnorderedAccessView(in.output, nullptr, uav.GetAddressOf()))) return E_FAIL;
        const float marker[4]{1, 2, 3, 4};
        c->ClearUnorderedAccessViewFloat(uav.Get(), marker);
        return S_OK;
    }
    void readMotionAndDepth(ID3D11DeviceContext* c, const BackendInputs& in) noexcept {
        ComPtr<ID3D11Device> d; c->GetDevice(d.GetAddressOf());
        auto read = [&](ID3D11Texture2D* t, DXGI_FORMAT f, UINT bytes, void* out) {
            D3D11_TEXTURE2D_DESC desc{}; desc.Width = W; desc.Height = H; desc.MipLevels = desc.ArraySize = 1; desc.Format = f;
            desc.SampleDesc.Count = 1; desc.Usage = D3D11_USAGE_STAGING; desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> s; if (FAILED(d->CreateTexture2D(&desc, nullptr, s.GetAddressOf()))) return;
            c->CopyResource(s.Get(), t);
            D3D11_MAPPED_SUBRESOURCE m{};
            if (SUCCEEDED(c->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) {
                std::memcpy(out, static_cast<const char*>(m.pData) + m.RowPitch * (H / 2) + bytes * (W / 2), bytes);
                c->Unmap(s.Get(), 0);
            }
        };
        uint16_t mv[2]{}; float z = -1;
        read(in.motion, DXGI_FORMAT_R16G16_FLOAT, 4, mv);
        read(in.depth, DXGI_FORMAT_R32_FLOAT, 4, &z);
        uint16_t rgba[4]{};
        read(in.color, DXGI_FORMAT_R16G16B16A16_FLOAT, 8, rgba);
        motionX = half(mv[0]); motionY = half(mv[1]); depthValue = z; colorValue = half(rgba[0]);
    }
    static float half(uint16_t h) noexcept {
        const int s = h >> 15, ex = (h >> 10) & 31, m = h & 1023;
        float v = ex == 0 ? std::ldexp(float(m), -24) : std::ldexp(float(m | 1024), ex - 25);
        return s ? -v : v;
    }
};
static MockBackend mock;

static std::string sha(ID3DBlob* b) {
    unsigned char digest[32]{};
    static BCRYPT_ALG_HANDLE alg = [] { BCRYPT_ALG_HANDLE a{}; BCryptOpenAlgorithmProvider(&a, BCRYPT_SHA256_ALGORITHM, nullptr, 0); return a; }();
    BCryptHash(alg, nullptr, 0, static_cast<PUCHAR>(b->GetBufferPointer()), ULONG(b->GetBufferSize()), digest, 32);
    static const char* hex = "0123456789abcdef";
    std::string s; for (auto x : digest) { s += hex[x >> 4]; s += hex[x & 15]; }
    return s;
}
static ComPtr<ID3DBlob> compile(const char* src, const char* target) {
    ComPtr<ID3DBlob> b, err;
    if (FAILED(D3DCompile(src, std::strlen(src), nullptr, nullptr, nullptr, "main", target, 0, 0, b.GetAddressOf(), err.GetAddressOf()))) {
        if (err) std::fprintf(stderr, "%s\n", static_cast<const char*>(err->GetBufferPointer()));
        return nullptr;
    }
    return b;
}

static int testDepthStandInPolicy(ID3D11Device* device) {
    if (!device) return 1;
    // Null OMSetDepthStencilState selects D3D11's default writable depth state.
    CHECK(depthStencilStateMayWrite(nullptr));

    D3D11_DEPTH_STENCIL_DESC d{};
    d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ALL;
    d.DepthFunc = D3D11_COMPARISON_LESS;
    d.StencilReadMask = 0xff; d.StencilWriteMask = 0xff;
    d.FrontFace.StencilFailOp = d.FrontFace.StencilDepthFailOp = d.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    d.BackFace.StencilFailOp = d.BackFace.StencilDepthFailOp = d.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    d.FrontFace.StencilFunc = d.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    ComPtr<ID3D11DepthStencilState> state;
    REQUIRE(SUCCEEDED(device->CreateDepthStencilState(&d, state.GetAddressOf())));
    CHECK(depthStencilStateMayWrite(state.Get()));

    d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    state.Reset();
    REQUIRE(SUCCEEDED(device->CreateDepthStencilState(&d, state.GetAddressOf())));
    CHECK(!depthStencilStateMayWrite(state.Get()));

    // Stencil KEEP on both faces is read-only even with a nonzero write mask.
    d.DepthEnable = FALSE; d.StencilEnable = TRUE;
    d.StencilReadMask = 0xff; d.StencilWriteMask = 0xff;
    d.FrontFace.StencilFailOp = d.FrontFace.StencilDepthFailOp = d.FrontFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    d.BackFace.StencilFailOp = d.BackFace.StencilDepthFailOp = d.BackFace.StencilPassOp = D3D11_STENCIL_OP_KEEP;
    d.FrontFace.StencilFunc = d.BackFace.StencilFunc = D3D11_COMPARISON_ALWAYS;
    state.Reset();
    REQUIRE(SUCCEEDED(device->CreateDepthStencilState(&d, state.GetAddressOf())));
    CHECK(!depthStencilStateMayWrite(state.Get()));

    // A depth-fail stencil op is unreachable while depth testing is disabled.
    d.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_INCR;
    CHECK(!depthStencilDescriptorMayWrite(d));
    d.DepthEnable = TRUE; d.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    d.DepthFunc = D3D11_COMPARISON_NEVER;
    CHECK(depthStencilDescriptorMayWrite(d));

    // A stencil pass op can write even when depth testing is disabled.
    d.DepthEnable = FALSE;
    d.BackFace.StencilDepthFailOp = D3D11_STENCIL_OP_KEEP;
    d.BackFace.StencilPassOp = D3D11_STENCIL_OP_REPLACE;
    state.Reset();
    REQUIRE(SUCCEEDED(device->CreateDepthStencilState(&d, state.GetAddressOf())));
    CHECK(depthStencilStateMayWrite(state.Get()));

    // A zero write mask makes even non-KEEP stencil operations non-mutating.
    d.StencilWriteMask = 0;
    state.Reset();
    REQUIRE(SUCCEEDED(device->CreateDepthStencilState(&d, state.GetAddressOf())));
    CHECK(!depthStencilStateMayWrite(state.Get()));

    // Only source-depth draws invalidate a clean matching stand-in. Indirect
    // draws are deliberately conservative even when the bound state is read-only.
    CHECK(depthStandInNeedsRefresh(true, true, false, false, true));
    CHECK(!depthStandInNeedsRefresh(true, true, false, false, false));
    CHECK(depthStandInNeedsRefresh(true, true, false, true, false));
    CHECK(!depthStandInNeedsRefresh(false, true, false, true, true));
    CHECK(!depthStandInNeedsRefresh(true, false, false, true, true));
    CHECK(!depthStandInNeedsRefresh(true, true, true, true, true));
    return 0;
}

static D3D11_VIEWPORT currentViewport() {
    D3D11_VIEWPORT v{}; UINT n = 1; e.ctx->RSGetViewports(&n, &v); return v;
}

struct FrameResult { D3D11_VIEWPORT mainVp{}, shadowVp{}, backToMainVp{}, uiVp{}; float scene[4]{}; bool stateKept{}; };

static void readScene(float (&out)[4]) {
    D3D11_TEXTURE2D_DESC d{}; e.scene->GetDesc(&d);
    d.Usage = D3D11_USAGE_STAGING; d.BindFlags = 0; d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> s; e.device->CreateTexture2D(&d, nullptr, s.GetAddressOf());
    e.ctx->CopyResource(s.Get(), e.scene.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    if (SUCCEEDED(e.ctx->Map(s.Get(), 0, D3D11_MAP_READ, 0, &m))) {
        const auto* p = reinterpret_cast<const uint16_t*>(static_cast<const char*>(m.pData) + m.RowPitch * 3) + 4 * 5;
        for (int i = 0; i < 4; ++i) out[i] = MockBackend::half(p[i]);
        e.ctx->Unmap(s.Get(), 0);
    }
}

// mainDepth=false: the scene geometry is drawn without the main depth bound,
// so no viewport is shifted during the frame.
static FrameResult frame(bool motion = true, bool anchor = true, ID3D11PixelShader* anchorPs = nullptr, bool mainDepth = true) {
    FrameResult r{};
    auto* c = e.ctx.Get();
    const float sceneClear[4]{9, 9, 9, 9};
    c->ClearRenderTargetView(e.sceneRtv.Get(), sceneClear); // then overwritten by the 0.75 geometry draw
    c->ClearDepthStencilView(e.dsv.Get(), D3D11_CLEAR_DEPTH, 1.0f, 0);
    D3D11_VIEWPORT full{0, 0, float(W), float(H), 0, 1}, shadowVp{0, 0, 64, 64, 0, 1};
    c->RSSetViewports(1, &full);                         // viewport first,
    c->OMSetRenderTargets(1, e.sceneRtv.GetAddressOf(), mainDepth ? e.dsv.Get() : nullptr); // then the main depth
    r.mainVp = currentViewport();
    c->VSSetShader(e.vs.Get(), nullptr, 0);
    c->PSSetShader(e.otherPs.Get(), nullptr, 0);
    c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    c->Draw(3, 0);
    c->OMSetRenderTargets(0, nullptr, e.shadowDsv.Get());
    c->RSSetViewports(1, &full);
    r.shadowVp = currentViewport();                       // other depth: never shifted
    c->RSSetViewports(1, &shadowVp);
    c->RSSetViewports(1, &full);
    c->OMSetRenderTargets(1, e.sceneRtv.GetAddressOf(), mainDepth ? e.dsv.Get() : nullptr);
    r.backToMainVp = currentViewport();
    if (motion) {
        c->OMSetRenderTargets(1, e.motionRtv.GetAddressOf(), nullptr);
        c->PSSetShader(e.motionPs.Get(), nullptr, 0);
        c->PSSetShaderResources(0, 1, e.depthSrv.GetAddressOf());
        c->PSSetConstantBuffers(0, 1, e.engineCb.GetAddressOf());
        c->Draw(3, 0);
    }
    if (anchor) {
        ID3D11ShaderResourceView* none[1]{};
        c->PSSetShaderResources(0, 1, none);
        c->OMSetRenderTargets(1, e.ldrRtv.GetAddressOf(), nullptr);
        c->PSSetShaderResources(0, 1, e.sceneSrv.GetAddressOf());
        c->PSSetShader(anchorPs ? anchorPs : e.anchorPs.Get(), nullptr, 0);
        c->Draw(3, 0);
        // The runtime's work at this draw must leave the game's bindings intact.
        ComPtr<ID3D11RenderTargetView> rtv; ComPtr<ID3D11ShaderResourceView> srv; ComPtr<ID3D11PixelShader> ps;
        c->OMGetRenderTargets(1, rtv.GetAddressOf(), nullptr);
        c->PSGetShaderResources(0, 1, srv.GetAddressOf());
        c->PSGetShader(ps.GetAddressOf(), nullptr, nullptr);
        r.stateKept = rtv.Get() == e.ldrRtv.Get() && srv.Get() == e.sceneSrv.Get() && ps.Get() == (anchorPs ? anchorPs : e.anchorPs.Get());
        c->PSSetShaderResources(0, 1, none);
        // UI after the resolved scene, even with the main depth bound: never shifted.
        c->OMSetRenderTargets(1, e.ldrRtv.GetAddressOf(), e.dsv.Get());
        c->RSSetViewports(1, &full);
        r.uiVp = currentViewport();
        c->OMSetRenderTargets(0, nullptr, nullptr);
    }
    readScene(r.scene);
    e.chain->Present(0, 0);
    return r;
}

static bool sameVp(const D3D11_VIEWPORT& a, float x, float y) { return a.TopLeftX == x && a.TopLeftY == y && a.Width == float(W) && a.Height == float(H); }

int main() {
    // ---------------------------------------------------------------- Pass 240 depth stand-in policy
    // ---------------------------------------------------------------- device
    WNDCLASSW wc{}; wc.lpfnWndProc = DefWindowProcW; wc.hInstance = GetModuleHandleW(nullptr); wc.lpszClassName = L"fc4_direct_dlaa_test";
    RegisterClassW(&wc);
    HWND hwnd = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
    REQUIRE(hwnd);
    DXGI_SWAP_CHAIN_DESC sd{}; sd.BufferCount = 2; sd.BufferDesc.Width = W; sd.BufferDesc.Height = H;
    sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM; sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd; sd.SampleDesc.Count = 1; sd.Windowed = TRUE; sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;
    const D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    REQUIRE(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &sd,
        e.chain.GetAddressOf(), e.device.GetAddressOf(), nullptr, e.ctx.GetAddressOf())));
    REQUIRE(testDepthStandInPolicy(e.device.Get()) == 0);

    // ---------------------------------------------------------------- shaders (identities from bytecode)
    auto vsb = compile("float4 main(uint id:SV_VertexID):SV_Position{float2 uv=float2((id<<1)&2,id&2);return float4(uv*float2(2,-2)+float2(-1,1),0.5,1);}", "vs_5_0");
    auto mb = compile("Texture2D<float> D:register(t0);cbuffer E:register(b0){float4 m[4];};float2 main(float4 p:SV_Position):SV_Target{return float2(D.Load(int3(p.xy,0)),m[0].x);}", "ps_5_0");
    auto ab = compile("Texture2D<float4> S:register(t0);float4 main(float4 p:SV_Position):SV_Target{return S.Load(int3(p.xy,0))*0.5;}", "ps_5_0");
    auto cb = compile("Texture2D<float4> S:register(t0);float4 main(float4 p:SV_Position):SV_Target{return S.Load(int3(p.xy,0))*0.25;}", "ps_5_0");
    auto ob = compile("float4 main(float4 p:SV_Position):SV_Target{return 0.75;}", "ps_5_0");
    REQUIRE(vsb && mb && ab && cb && ob);
    static std::string hm = sha(mb.Get()), ha = sha(ab.Get()), hc = sha(cb.Get());

    RuntimeConfig cfg{};
    cfg.jitterScene = false; // this scene checks the depth scope: its shadow pass uses a full-extent viewport
    cfg.shaders = {hm.c_str(), ha.c_str(), hc.c_str()};
    cfg.logInterval = 0;
    REQUIRE(SUCCEEDED(install(e.device.Get(), e.chain.Get(), &mock, cfg)));
    REQUIRE(FAILED(install(e.device.Get(), e.chain.Get(), &mock, cfg))); // once per process

    // AF16: actual WARP sampler objects, scoped binding and exact restoration.
    {
        D3D11_SAMPLER_DESC desc{};
        desc.Filter = D3D11_FILTER_ANISOTROPIC;
        desc.AddressU = desc.AddressV = desc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        desc.MaxAnisotropy = 4; desc.ComparisonFunc = D3D11_COMPARISON_NEVER;
        desc.MaxLOD = D3D11_FLOAT32_MAX; desc.MipLODBias = -0.25f;
        ComPtr<ID3D11SamplerState> original, point, comparison;
        REQUIRE(SUCCEEDED(e.device->CreateSamplerState(&desc, original.GetAddressOf())));
        desc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        REQUIRE(SUCCEEDED(e.device->CreateSamplerState(&desc, point.GetAddressOf())));
        desc.Filter = D3D11_FILTER_COMPARISON_ANISOTROPIC;
        desc.ComparisonFunc = D3D11_COMPARISON_LESS_EQUAL;
        REQUIRE(SUCCEEDED(e.device->CreateSamplerState(&desc, comparison.GetAddressOf())));
        ID3D11SamplerState* initial[]{original.Get(), point.Get(), comparison.Get()};
        e.ctx->PSSetSamplers(0, 3, initial);
        Af16Cache cache;
        {
            Af16Scope disabled(e.ctx.Get(), e.device.Get(), cache, false);
            CHECK(disabled.changed() == 0);
        }
        for (int repeat = 0; repeat < 2; ++repeat) {
            {
                Af16Scope scope(e.ctx.Get(), e.device.Get(), cache, true);
                CHECK(scope.changed() == 1);
                ComPtr<ID3D11SamplerState> a, b, c;
                e.ctx->PSGetSamplers(0, 1, a.GetAddressOf());
                e.ctx->PSGetSamplers(1, 1, b.GetAddressOf());
                e.ctx->PSGetSamplers(2, 1, c.GetAddressOf());
                REQUIRE(a);
                D3D11_SAMPLER_DESC actual{}; a->GetDesc(&actual);
                CHECK(actual.MaxAnisotropy == 16 && actual.MipLODBias == -0.25f);
                CHECK(actual.Filter == D3D11_FILTER_ANISOTROPIC && actual.AddressU == D3D11_TEXTURE_ADDRESS_WRAP);
                CHECK(b.Get() == point.Get() && c.Get() == comparison.Get());
            }
            ComPtr<ID3D11SamplerState> restored;
            e.ctx->PSGetSamplers(0, 1, restored.GetAddressOf());
            CHECK(restored.Get() == original.Get());
        }
        ID3D11SamplerState* empty[3]{};
        e.ctx->PSSetSamplers(0, 3, empty);
    }

    // Created after install so the identity hook sees them.
    REQUIRE(SUCCEEDED(e.device->CreateVertexShader(vsb->GetBufferPointer(), vsb->GetBufferSize(), nullptr, e.vs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(mb->GetBufferPointer(), mb->GetBufferSize(), nullptr, e.motionPs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ab->GetBufferPointer(), ab->GetBufferSize(), nullptr, e.anchorPs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(cb->GetBufferPointer(), cb->GetBufferSize(), nullptr, e.composePs.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ob->GetBufferPointer(), ob->GetBufferSize(), nullptr, e.otherPs.GetAddressOf())));

    // ---------------------------------------------------------------- resources (FC4 formats)
    auto tex = [&](UINT w, UINT h, DXGI_FORMAT f, UINT bind, ComPtr<ID3D11Texture2D>& t) {
        D3D11_TEXTURE2D_DESC d{}; d.Width = w; d.Height = h; d.MipLevels = d.ArraySize = 1; d.Format = f; d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_DEFAULT; d.BindFlags = bind;
        return SUCCEEDED(e.device->CreateTexture2D(&d, nullptr, t.GetAddressOf()));
    };
    REQUIRE(tex(W, H, DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_DEPTH_STENCIL | D3D11_BIND_SHADER_RESOURCE, e.depth));
    REQUIRE(tex(64, 64, DXGI_FORMAT_R32G8X24_TYPELESS, D3D11_BIND_DEPTH_STENCIL, e.shadow));
    REQUIRE(tex(W, H, DXGI_FORMAT_R16G16B16A16_FLOAT, D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE, e.scene));
    REQUIRE(tex(W, H, DXGI_FORMAT_R16G16_FLOAT, D3D11_BIND_RENDER_TARGET, e.motionRt));
    REQUIRE(tex(W, H, DXGI_FORMAT_B8G8R8A8_UNORM, D3D11_BIND_RENDER_TARGET, e.ldr));
    D3D11_DEPTH_STENCIL_VIEW_DESC dd{}; dd.Format = DXGI_FORMAT_D32_FLOAT_S8X24_UINT; dd.ViewDimension = D3D11_DSV_DIMENSION_TEXTURE2D;
    REQUIRE(SUCCEEDED(e.device->CreateDepthStencilView(e.depth.Get(), &dd, e.dsv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateDepthStencilView(e.shadow.Get(), &dd, e.shadowDsv.GetAddressOf())));
    D3D11_SHADER_RESOURCE_VIEW_DESC sv{}; sv.Format = DXGI_FORMAT_R32_FLOAT_X8X24_TYPELESS; sv.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; sv.Texture2D.MipLevels = 1;
    REQUIRE(SUCCEEDED(e.device->CreateShaderResourceView(e.depth.Get(), &sv, e.depthSrv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateShaderResourceView(e.scene.Get(), nullptr, e.sceneSrv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.scene.Get(), nullptr, e.sceneRtv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.motionRt.Get(), nullptr, e.motionRtv.GetAddressOf())));
    REQUIRE(SUCCEEDED(e.device->CreateRenderTargetView(e.ldr.Get(), nullptr, e.ldrRtv.GetAddressOf())));
    // Engine reprojection matrix, native column-by-column storage. Identity
    // plus a clip-space X translation of 0.2 => expected UV motion (+0.1, 0).
    float words[16]{1, 0, 0, 0.2f, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 64; bd.Usage = D3D11_USAGE_DYNAMIC; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER; bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    D3D11_SUBRESOURCE_DATA init{words};
    REQUIRE(SUCCEEDED(e.device->CreateBuffer(&bd, &init, e.engineCb.GetAddressOf())));

    // ---------------------------------------------------------------- 1. learning: native, no jitter, no evaluation
    // The runtime binds at the first Present; frames 2-4 are observed natively.
    for (int i = 0; i < 4; ++i) {
        auto r = frame();
        CHECK(sameVp(r.mainVp, 0, 0) && sameVp(r.shadowVp, 0, 0) && r.scene[0] == 0.75f);
    }
    CHECK(mock.prepares == 1 && mock.evaluations == 0);
    CHECK(stats().mode == Mode::learning && stats().width == W && stats().height == H && stats().motionCaptures == 3 && stats().anchors == 3);
    auto r = frame(); // arms at this Present
    CHECK(stats().mode == Mode::armed && mock.evaluations == 0);

    // ---------------------------------------------------------------- 2. armed: jitter only on the main depth, publication
    const auto j0 = haltonJitter(0, 8);
    r = frame();
    CHECK(sameVp(r.mainVp, j0.x, j0.y));          // viewport set before the DSV: re-issued shifted
    CHECK(sameVp(r.shadowVp, 0, 0));              // other depth: original viewport
    CHECK(sameVp(r.backToMainVp, j0.x, j0.y));
    CHECK(mock.evaluations == 1 && mock.last.reset && mock.last.width == W && mock.last.mvScaleX == float(W));
    CHECK(r.stateKept); // no context-state swap: the game's bindings survive the evaluated draw
    CHECK(sameVp(r.uiVp, 0, 0));                  // nothing after the anchor is jittered
    CHECK(mock.last.jitterX == j0.x && mock.last.jitterY == j0.y);
    CHECK(!mock.engineResourceSeen && mock.last.color != nullptr && mock.colorValue == 0.75f); // private copy of the engine scene
    CHECK(r.scene[0] == 1.f && r.scene[1] == 2.f && r.scene[2] == 3.f && r.scene[3] == 4.f); // copied back before the native draw
    CHECK(std::fabs(mock.motionX - 0.1f) < 2e-3f && std::fabs(mock.motionY) < 2e-3f);
    CHECK(mock.depthValue == 0.5f); // geometry pass wrote z=0.5 over the 1.0 clear
    CHECK(mock.reentrancyOk);
    for (int i = 0; i < 20; ++i) {
        const auto j = haltonJitter(uint64_t(i + 1), 8);
        r = frame();
        CHECK(sameVp(r.mainVp, j.x, j.y) && r.scene[0] == 1.f && !mock.last.reset);
    }
    CHECK(stats().controller.consecutive == 21 && stats().copies == 21);

    // ---------------------------------------------------------------- 3. compose fallback anchor and present test flag
    r = frame(true, true, e.composePs.Get());
    CHECK(r.scene[0] == 1.f && stats().controller.consecutive == 22);
    const auto presents = stats().controller.presents;
    e.chain->Present(0, DXGI_PRESENT_TEST);
    CHECK(stats().controller.presents == presents);

    // ---------------------------------------------------------------- 4. missing anchor: reset, then fallback
    frame(true, false);
    r = frame();
    CHECK(mock.last.reset && r.scene[0] == 1.f);
    frame(true, false); frame(true, false); frame(true, false);
    CHECK(stats().mode == Mode::fallback);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    for (int i = 0; i < 130 && stats().mode != Mode::armed; ++i) frame();
    CHECK(stats().mode == Mode::armed);

    // ---------------------------------------------------------------- 5. backend failure leaves the scene untouched
    mock.fail = true;
    r = frame();
    CHECK(r.scene[0] == 0.75f && stats().controller.backendFailures == 1 && stats().mode == Mode::armed);
    mock.fail = false;
    r = frame();
    CHECK(r.scene[0] == 1.f && mock.last.reset);

    // ---------------------------------------------------------------- 6. resize: everything released, back to learning
    const auto releases = mock.releases;
    e.ctx->ClearState();
    REQUIRE(SUCCEEDED(e.chain->ResizeBuffers(0, W, H, DXGI_FORMAT_UNKNOWN, 0)));
    CHECK(mock.releases == releases + 1 && stats().mode == Mode::learning && stats().width == 0);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    for (int i = 0; i < 4; ++i) frame();
    CHECK(stats().mode == Mode::armed);
    r = frame();
    CHECK(r.scene[0] == 1.f);

    // ---------------------------------------------------------------- 6b. no shifted viewport this frame: never published as jittered
    {
        const auto evals = mock.evaluations;
        const auto unjittered = stats().unjitteredFrames;
        r = frame(true, true, nullptr, false);
        CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
        CHECK(mock.evaluations == evals && stats().unjitteredFrames == unjittered + 1 && stats().mode == Mode::armed);
        r = frame();
        CHECK(r.scene[0] == 1.f && mock.last.reset); // the miss requested a history reset
    }

    // ---------------------------------------------------------------- 6c. the same bytecode created twice: both instances recognized
    {
        ComPtr<ID3D11PixelShader> anchor2;
        REQUIRE(SUCCEEDED(e.device->CreatePixelShader(ab->GetBufferPointer(), ab->GetBufferSize(), nullptr, anchor2.GetAddressOf())));
        r = frame(true, true, e.anchorPs.Get());
        CHECK(r.scene[0] == 1.f); // the first instance is still an anchor
        r = frame(true, true, anchor2.Get());
        CHECK(r.scene[0] == 1.f);
    }

    // ---------------------------------------------------------------- 6d. Present from another device: ignored, never terminal
    {
        HWND other = CreateWindowW(wc.lpszClassName, L"", WS_OVERLAPPEDWINDOW, 0, 0, W, H, nullptr, nullptr, wc.hInstance, nullptr);
        REQUIRE(other);
        DXGI_SWAP_CHAIN_DESC od = sd; od.OutputWindow = other;
        ComPtr<IDXGISwapChain> otherChain; ComPtr<ID3D11Device> otherDevice;
        REQUIRE(SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, &fl, 1, D3D11_SDK_VERSION, &od,
            otherChain.GetAddressOf(), otherDevice.GetAddressOf(), nullptr, nullptr)));
        const auto foreign = stats().foreignPresents, presents0 = stats().controller.presents;
        otherChain->Present(0, 0);
        CHECK(stats().foreignPresents == foreign + 1 && stats().controller.presents == presents0 && stats().mode == Mode::armed);
        r = frame();
        CHECK(r.scene[0] == 1.f && stats().mode == Mode::armed);
        otherChain.Reset(); otherDevice.Reset();
        DestroyWindow(other);
    }

    // ---------------------------------------------------------------- 7. repeated failures: terminal native passthrough
    mock.fail = true;
    frame(); frame();
    CHECK(stats().mode == Mode::dead);
    r = frame();
    CHECK(sameVp(r.mainVp, 0, 0) && r.scene[0] == 0.75f);
    const auto evaluations = mock.evaluations;
    for (int i = 0; i < 5; ++i) frame();
    CHECK(mock.evaluations == evaluations);

    // Raw census: odd extent crosses group boundaries; negative zero,
    // one finite nonzero, Inf and NaN. Verify exact counts and CS binding restoration.
    {
        ComPtr<ID3D11Device> censusDevice; ComPtr<ID3D11DeviceContext> censusContext;
        REQUIRE(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&fl,1,D3D11_SDK_VERSION,
            censusDevice.GetAddressOf(),nullptr,censusContext.GetAddressOf())));
        constexpr UINT mw=19,mh=17;
        uint16_t data[mw*mh*2]{};
        data[0]=0x8000; data[2*(mw*mh-1)]=0x3c00;
        data[2*16]=0x7c00; data[2*(mw+1)+1]=0x7e00;
        D3D11_TEXTURE2D_DESC td{}; td.Width=mw; td.Height=mh; td.MipLevels=td.ArraySize=1;
        td.Format=DXGI_FORMAT_R16G16_FLOAT; td.SampleDesc.Count=1; td.Usage=D3D11_USAGE_IMMUTABLE; td.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA init{data,mw*4,0};
        ComPtr<ID3D11Texture2D> tex; ComPtr<ID3D11ShaderResourceView> srv;
        REQUIRE(SUCCEEDED(censusDevice->CreateTexture2D(&td,&init,tex.GetAddressOf())));
        REQUIRE(SUCCEEDED(censusDevice->CreateShaderResourceView(tex.Get(),nullptr,srv.GetAddressOf())));
        censusContext->CSSetShaderResources(0,1,srv.GetAddressOf());
        MotionCensus probe; REQUIRE(probe.prepare(censusDevice.Get(),mw,mh)==S_OK);
        REQUIRE(probe.submit(censusContext.Get(),srv.Get(),17)==S_OK);
        CHECK(probe.submit(censusContext.Get(),srv.Get(),18)==S_FALSE);
        ComPtr<ID3D11ShaderResourceView> restored; censusContext->CSGetShaderResources(0,1,restored.GetAddressOf());
        CHECK(restored.Get()==srv.Get());
        censusContext->Flush(); MotionCensusResult result{}; HRESULT hr=S_FALSE;
        for(unsigned i=0;i<1000 && hr==S_FALSE;++i) { hr=probe.poll(censusContext.Get(),result); if(hr==S_FALSE) Sleep(1); }
        REQUIRE(hr==S_OK);
        std::fprintf(stderr,"motion census frame=%llu pixels=%llu nonzero=%llu invalid=%llu\n",(unsigned long long)result.frame,(unsigned long long)result.pixels,(unsigned long long)result.nonzero,(unsigned long long)result.invalid);
        CHECK(result.frame==17 && result.pixels==mw*mh && result.nonzero==1 && result.invalid==2);
        CHECK(probe.poll(censusContext.Get(),result)==S_FALSE);
        probe.reset(); CHECK(probe.submit(censusContext.Get(),srv.Get(),19)==S_FALSE);
        // Actual GPU CB copy: data must be from submission, not the later update.
        uint32_t words[240]{};
        for(UINT i=0;i<8;++i) words[208+i]=0x3f800000u+i;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth=sizeof(words); bd.Usage=D3D11_USAGE_DEFAULT; bd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        D3D11_SUBRESOURCE_DATA ci{words,0,0};
        ComPtr<ID3D11Buffer> cb;
        REQUIRE(SUCCEEDED(censusDevice->CreateBuffer(&bd,&ci,cb.GetAddressOf())));
        ProducerReadback reader; ProducerSample sample{}; sample.frame=20; sample.width=mw; sample.height=mh; sample.patched=1;
        CHECK(reader.submit(censusContext.Get(),cb.Get(),tex.Get(),1,60,sample)==E_INVALIDARG);
        CHECK(reader.submit(censusContext.Get(),cb.Get(),tex.Get(),0,53,sample)==E_INVALIDARG);
        REQUIRE(reader.submit(censusContext.Get(),cb.Get(),tex.Get(),0,60,sample)==S_OK);
        CHECK(reader.submit(censusContext.Get(),cb.Get(),tex.Get(),0,60,sample)==S_FALSE);
        reader.join(19,tex.Get()); reader.join(20,tex.Get());
        uint32_t later[240]{}; censusContext->UpdateSubresource(cb.Get(),0,nullptr,later,0,0);
        censusContext->Flush(); ProducerSample out{}; hr=S_FALSE;
        for(unsigned i=0;i<1000 && hr==S_FALSE;++i) { hr=reader.poll(censusContext.Get(),out); if(hr==S_FALSE) Sleep(1); }
        REQUIRE(hr==S_OK);
        CHECK(out.frame==20 && out.bytes==960 && out.joined==1 && out.patched==1);
        for(UINT i=0;i<8;++i) CHECK(out.words[i]==words[208+i]);
        CHECK(reader.poll(censusContext.Get(),out)==S_FALSE);
        reader.reset(); CHECK(!reader.pending());
        MotionProducerFrameGate gate;
        CHECK(gate.note(2,31,tex.Get())); CHECK(gate.matches(31,tex.Get()));
        CHECK(!gate.matches(30,tex.Get())); CHECK(gate.note(2,31,cb.Get()));
        CHECK(gate.matches(31,tex.Get()) && gate.matches(31,cb.Get()));
        gate.reset(); CHECK(!gate.matches(31,tex.Get()));
        CHECK(testMotionHybridShader(censusDevice.Get(),censusContext.Get())==0);
        CHECK(testMotionValidityHistogram(censusDevice.Get(),censusContext.Get())==0);
        ID3D11ShaderResourceView* none=nullptr; censusContext->CSSetShaderResources(0,1,&none);
    }

    DestroyWindow(hwnd);
    if (failures) { std::fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    std::puts("warp_direct_dlaa: all tests passed");
    return 0;
}
