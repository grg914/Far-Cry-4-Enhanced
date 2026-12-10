#pragma once
#include "native_hooks.hpp"
#include "shader_reflection_scope.hpp"
#include "full_scissor.hpp"
#include "fc4_camera_fields.hpp"
#include "material_screen_dependencies.hpp"
#include "native_geometry_warmup.hpp"
#include <wrl/client.h>
#include <cmath>
#include <array>
#include <cstring>
#include <string_view>
#include <d3d11_1.h>
#include <d3d11shader.h>
#include <d3dcompiler.h>
namespace fc4native {
// Exact archived static shader candidates; not a complete geometry allowlist.
// Shared with the existing diagnostic to keep digest ordering identical.
inline constexpr std::string_view objectShaders[]{"3b202fdb2805d19301c6dacde9d8be1e772abc0c4a2711c7c383da5b49d7a449",
"865199386217214a52004939e872254ff78f48168c9a62d8b94a5d7ed12589d8",
"1cf946ef4596b47ae3a63dabfde219554b01589b2b238cb29bcf79cbe23f7bff",
"14ffd8b67bac84e9280c90cb909c0f1cf4852f5e4a618796b17b6019fbd7687a",
"bf2fdec3e3fc5eec50762352efc327bc5013b1a0a98d38915ea238cc26266770",
"1cfffc42f2038c1578eb5705ea51c44ccdf87b47f3caab0d60efbcad28635f85",
"597b7def3cac0015e6c52b8cc4df17b00f9f04205114e68b15140fb4513cfb55",
"6d5cd9953c90fe12c27136c95a275ecd7edce115bc0e378961a841d81f4cb263",
"baf028b5fa6b33745e10c0280b9ad52641d73b91b1dbb3dc27c871768c72235e"};
inline constexpr std::string_view archivedPositionShader="79df77a96ab80b1af5b9df89c96079a8047dea9b46cc7dd6e30848f255396586";
inline bool archivedMotionPixel(std::string_view digest) noexcept {
    for(auto sha:objectShaders)if(digest==sha)return true;
    return false;
}
// Private projection interval contract. A successful preflight and an
// actual jittered submission cannot coexist in the same frame. Failed
// draws do not change the phase or establish a new interval.
struct ProjectionDrawPhase {
    UINT64 interval{},lastOrdinal{},draws{};
    UINT width{},height{};
    float x{},y{};
    bool known{},preflight{},sealed{};
    void reset() noexcept {*this={};}
    bool begin(UINT64 i,UINT w,UINT h,float jx,float jy) noexcept {
        // A failed or repeated begin must not erase a submitted phase.
        if(!i||i<=interval||!w||!h||!std::isfinite(jx)||!std::isfinite(jy)||
           std::abs(jx)>.5f||std::abs(jy)>.5f)return false;
        reset();
        interval=i;width=w;height=h;x=jx;y=jy;return true;
    }
    bool matches(const FC4NativeGeometryDraw& info) const noexcept {
        return interval&&(sealed||draws!=UINT64(-1))&&info.interval==interval&&info.width==width&&info.height==height&&
            info.ordinal>lastOrdinal&&info.fixedJitter==TRUE&&
            (info.preflightOnly==FALSE||info.preflightOnly==TRUE)&&
            (info.depthOnlyVerified==FALSE||info.depthOnlyVerified==TRUE)&&
            (info.viewportZeroVerified==FALSE||info.viewportZeroVerified==TRUE)&&
            info.jitter[0]==x&&info.jitter[1]==y&&(!known||preflight==(info.preflightOnly==TRUE));
    }
    void submitted(const FC4NativeGeometryDraw& info,HRESULT result) noexcept {
        if(result==S_OK&&matches(info)){
            known=true;preflight=info.preflightOnly==TRUE;lastOrdinal=info.ordinal;
            if(!sealed)++draws;
        }
    }
    bool canSeal(UINT64 i,const float* j) const noexcept {
        return known&&!sealed&&draws&&interval&&i==interval&&j&&j[0]==x&&j[1]==y;
    }
    bool seal(UINT64 i,const float* j,UINT64 count) noexcept {
        if(!canSeal(i,j)||count!=draws)return false;
        sealed=true;return true;
    }
    bool canCompose(UINT64 i) const noexcept {
        return sealed&&known&&!preflight&&interval&&i==interval;
    }
};
enum class MotionPairRefusal : unsigned { none, identity, vertexClass, vertexDigest, stage, pixelDigest };
inline MotionPairRefusal archivedMotionPairRefusal(const FC4NativeGeometryDraw& info) noexcept {
    if(info.vertexSha256[64]||info.pixelSha256[64]||!info.vertexSha256[0])return MotionPairRefusal::identity;
    if(info.vertexClass==1){
        if(std::string_view(info.vertexSha256,64)!=archivedPositionShader)return MotionPairRefusal::vertexDigest;
    }else if(info.vertexClass==5){
        if(!info.geometry||info.depthOnlyVerified||info.viewportZeroVerified!=TRUE)return MotionPairRefusal::stage;
    }else if(info.vertexClass==10||info.vertexClass==14){
        if(bool(info.geometry)!=(info.vertexClass==14)||!info.projectionHull||!info.projectionDomain||!info.pixel||
           info.depthOnlyVerified!=FALSE||info.viewportZeroVerified!=TRUE||
           info.projectionTopology<D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST||
           info.projectionTopology>D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST)return MotionPairRefusal::stage;
    }else if(info.vertexClass!=3)return MotionPairRefusal::vertexClass;
    return archivedMotionPixel(std::string_view(info.pixelSha256,64))?MotionPairRefusal::none:MotionPairRefusal::pixelDigest;
}
inline bool archivedMotionPair(const FC4NativeGeometryDraw& info) noexcept {
    return archivedMotionPairRefusal(info)==MotionPairRefusal::none;
}
// Single-sample RG targets must receive both components without blending
// or logic operations. Reuse the same contract for MRT4 and native copies.
// Use a single synchronous OM blend snapshot when the caller already
// obtained it for this draw. No mutable state is cached across draws.
inline bool motionRgOverwriteSnapshot(ID3D11BlendState* blend,const D3D11_BLEND_DESC& bd,UINT mask,UINT slot) noexcept {
    using Microsoft::WRL::ComPtr;
    if(slot>=D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT||!(mask&1))return false;
    if(blend){
        const auto& b=bd.RenderTarget[bd.IndependentBlendEnable?slot:0];
        constexpr UINT rg=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN;
        if(bd.AlphaToCoverageEnable||b.BlendEnable||(b.RenderTargetWriteMask&rg)!=rg)return false;
        ComPtr<ID3D11BlendState1> extended;
        if(SUCCEEDED(blend->QueryInterface(IID_PPV_ARGS(extended.GetAddressOf())))){
            D3D11_BLEND_DESC1 ex{};extended->GetDesc1(&ex);
            if(ex.RenderTarget[ex.IndependentBlendEnable?slot:0].LogicOpEnable)return false;
        }
    }
    return true;
}
inline bool motionRgOverwriteState(ID3D11DeviceContext* c,UINT slot) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||slot>=D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT)return false;
    ComPtr<ID3D11BlendState> blend;UINT mask{};
    c->OMGetBlendState(blend.GetAddressOf(),nullptr,&mask);
    D3D11_BLEND_DESC bd{};if(blend)blend->GetDesc(&bd);
    return motionRgOverwriteSnapshot(blend.Get(),bd,mask,slot);
}
// D3D11.1+ exposes 64 OM UAV slots; the SDK getter SAL annotation
// still describes the original eight. CI475's FL11_1 WARP regression
// bound slot 63 and verified ledger invalidation. Keep the exception
// local to this fixed-capacity, feature-level-gated call. The caller
// owns each returned COM reference.
inline UINT readOutputUavs(ID3D11DeviceContext* c,D3D_FEATURE_LEVEL level,
    ID3D11UnorderedAccessView* (&views)[D3D11_1_UAV_SLOT_COUNT]) noexcept {
    if(!c||level<D3D_FEATURE_LEVEL_11_0)return 0;
    if(level>=D3D_FEATURE_LEVEL_11_1){
#if defined(_MSC_VER)
#pragma warning(suppress:28020) // legacy getter SAL; verified extended range
#endif
        c->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,0,D3D11_1_UAV_SLOT_COUNT,views);
        return D3D11_1_UAV_SLOT_COUNT;
    }
    c->OMGetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,0,D3D11_PS_CS_UAV_REGISTER_COUNT,views);
    return D3D11_PS_CS_UAV_REGISTER_COUNT;
}
// Visit the same feature-level-gated compute UAV bindings for both
// scene provenance and pending temporal input invalidation. The retained
// view and resource stay alive across the synchronous visitor call.
template<class Visitor> void visitComputeUavResources(ID3D11DeviceContext* c,
    D3D_FEATURE_LEVEL level,Visitor&& visitor) noexcept {
    if(!c||level<D3D_FEATURE_LEVEL_11_0)return;
    const UINT slots=level>=D3D_FEATURE_LEVEL_11_1?D3D11_1_UAV_SLOT_COUNT:D3D11_PS_CS_UAV_REGISTER_COUNT;
    ID3D11UnorderedAccessView* raw[D3D11_1_UAV_SLOT_COUNT]{};
    c->CSGetUnorderedAccessViews(0,slots,raw);
    for(UINT i=0;i<slots;++i){
        Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> view;view.Attach(raw[i]);
        if(!view)continue;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        if(resource)visitor(resource.Get());
    }
}
// Private temporal fullscreen outputs: exact RT0, no other RTV, DSV or
// OM UAV. This attests only bound output state, not actual pixel coverage.
inline bool nativeMotionOutputState(ID3D11DeviceContext* c) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!motionRgOverwriteState(c,0))return false;
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,raw,depth.GetAddressOf());
    bool clean=raw[0]&&!depth;
    for(UINT i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i){
        if(raw[i]){if(i)clean=false;raw[i]->Release();}
    }
    if(!clean)return false;
    ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
    if(!d||d->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return false;
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT]{};
    const UINT n=readOutputUavs(c,d->GetFeatureLevel(),uavs);
    for(UINT i=0;i<n;++i)if(uavs[i]){clean=false;uavs[i]->Release();}
    return clean;
}
// Verify actual MRT4 binding and ordinary RG overwrite state. The caller
// still owns exact shader field-use, whole-frame coverage and semantics.
inline Microsoft::WRL::ComPtr<IUnknown> motionTargetResourceIdentity(ID3D11RenderTargetView* view,const D3D11_RENDER_TARGET_VIEW_DESC& vd,UINT width,UINT height) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!view||!width||!height||vd.Format!=DXGI_FORMAT_R16G16_FLOAT||
       vd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice)return {};
    ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
    ComPtr<ID3D11Texture2D> tex;
    if(!r||FAILED(r.As(&tex)))return {};
    D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
    if(d.Width!=width||d.Height!=height||d.MipLevels!=1||d.ArraySize!=1||
       d.SampleDesc.Count!=1||d.SampleDesc.Quality||d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||
       (d.Format!=DXGI_FORMAT_R16G16_FLOAT&&d.Format!=DXGI_FORMAT_R16G16_TYPELESS))return {};
    ComPtr<IDXGIResource> dx;DXGI_USAGE usage{};
    ComPtr<IUnknown> id;
    if(FAILED(tex.As(&dx))||FAILED(dx->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER)||FAILED(tex.As(&id)))return {};
    return id;
}
inline Microsoft::WRL::ComPtr<IUnknown> motionTargetIdentity(ID3D11DeviceContext* c,ID3D11RenderTargetView* view,UINT width,UINT height) noexcept {
    if(!c||!view||!width||!height)return {};
    D3D11_RENDER_TARGET_VIEW_DESC vd{};view->GetDesc(&vd);
    if(vd.Format!=DXGI_FORMAT_R16G16_FLOAT||vd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice||
       !motionRgOverwriteState(c,4))return {};
    return motionTargetResourceIdentity(view,vd,width,height);
}
inline Microsoft::WRL::ComPtr<IUnknown> archivedMotionTarget(const FC4NativeGeometryDraw& info) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!archivedMotionPair(info)||!info.context||!info.width||!info.height||
       !info.interval||!info.ordinal||!info.elements||!info.instances)return {};
    ID3D11RenderTargetView* raw[5]{};
    info.context->OMGetRenderTargets(5,raw,nullptr);
    std::array<ComPtr<ID3D11RenderTargetView>,5> rt;
    for(unsigned i=0;i<5;++i)rt[i].Attach(raw[i]);
    return motionTargetIdentity(info.context,rt[4].Get(),info.width,info.height);
}
// Exact offline trial join: three screen-space publication/lighting VS and
// three Fire UI VS. No original shader instructions are retained.
// Passthrough and generic transformed primitives are NOT classified here.
inline constexpr std::string_view archivedNonCameraVertices[]{
    "39b88963fec388a430c27a5b55b44540be40b1ce9226d951912d0bd2bbf32172",
    "f67aa05b4045ac5882c6d2d6667ebfbd2561dbab363f264c86895f1396c96874",
    "6a05c49fe7aef09dddb6e976501fa633f639ab21ff33f148eed6253bae42c975",
    "7b308974ced279d56f4d899abd3c426201018a8e4aaeb8a056521961f48d8236",
    "1e1cd547b31d294bdb115f860417482a0460c98655888c44b4de39a3138d2fe4",
    "d14c8f795520b743306e94d157d8da0726652320ab63f4b8cfcc730ee324766e"
};
inline bool archivedNonCameraVertex(std::string_view sha) noexcept {
    for(auto known:archivedNonCameraVertices)if(known==sha)return true;
    return false;
}
// Attachment identity alone is not participation in the 3D raster pass.
// A positively classified screen/UI pass may remain native without counting
// as submitted geometry only when it cannot write depth or stencil, has
// a single ordinary color output (not the audited RG16 motion route), and
// has no other raster stages, stream-output or OM UAVs. Fail closed.
// A non-KEEP operation only matters if its test outcome is reachable.
// Both faces remain conservative; never assume which face is rasterized.
// Only unconditional ALWAYS/NEVER comparisons narrow the possible outcomes.
inline bool stencilFaceMayWrite(const D3D11_DEPTH_STENCIL_DESC& ds,const D3D11_DEPTH_STENCILOP_DESC& face) noexcept {
    if(face.StencilFunc!=D3D11_COMPARISON_ALWAYS&&face.StencilFailOp!=D3D11_STENCIL_OP_KEEP)return true;
    if(face.StencilFunc==D3D11_COMPARISON_NEVER)return false;
    if(ds.DepthEnable&&ds.DepthFunc!=D3D11_COMPARISON_ALWAYS&&face.StencilDepthFailOp!=D3D11_STENCIL_OP_KEEP)return true;
    return (!ds.DepthEnable||ds.DepthFunc!=D3D11_COMPARISON_NEVER)&&face.StencilPassOp!=D3D11_STENCIL_OP_KEEP;
}
inline bool stencilMayWrite(const D3D11_DEPTH_STENCIL_DESC& ds,UINT viewFlags) noexcept {
    return ds.StencilEnable&&ds.StencilWriteMask&&!(viewFlags&D3D11_DSV_READ_ONLY_STENCIL)&&
        (stencilFaceMayWrite(ds,ds.FrontFace)||stencilFaceMayWrite(ds,ds.BackFace));
}
// Only comparisons backed by an actually bound component can reject
// every sample. An absent depth/stencil component always passes.
inline bool rasterTestsRejectAll(const D3D11_DEPTH_STENCIL_DESC& ds,bool hasStencil) noexcept {
    return (ds.DepthEnable&&ds.DepthFunc==D3D11_COMPARISON_NEVER)||
        (hasStencil&&ds.StencilEnable&&ds.FrontFace.StencilFunc==D3D11_COMPARISON_NEVER&&
         ds.BackFace.StencilFunc==D3D11_COMPARISON_NEVER);
}
inline bool boundRasterTestsRejectAll(ID3D11DeviceContext* c,ID3D11DepthStencilView* depth) noexcept {
    if(!c||!depth)return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC dv{};depth->GetDesc(&dv);
    const bool stencil=dv.Format==DXGI_FORMAT_D32_FLOAT_S8X24_UINT||dv.Format==DXGI_FORMAT_D24_UNORM_S8_UINT;
    if(!stencil&&dv.Format!=DXGI_FORMAT_D32_FLOAT&&dv.Format!=DXGI_FORMAT_D16_UNORM)return false;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> state;
    c->OMGetDepthStencilState(state.GetAddressOf(),nullptr);
    if(!state)return false; // default LESS is not an unconditional rejection
    D3D11_DEPTH_STENCIL_DESC ds{};state->GetDesc(&ds);
    return rasterTestsRejectAll(ds,stencil);
}
// Depth/stencil side effects are independent of PS color output. Only
// reachable operations on writable, actually present components count.
// 1 depth, 2 stencil, 4 unknown format. Preserve the conservative
// boolean gate; expose only the classification for diagnosis.
inline unsigned rasterDepthStencilWriteMask(ID3D11DeviceContext* c,ID3D11DepthStencilView* view) noexcept {
    if(!c||!view)return 0;
    D3D11_DEPTH_STENCIL_VIEW_DESC dv{};view->GetDesc(&dv);
    const bool stencil=dv.Format==DXGI_FORMAT_D32_FLOAT_S8X24_UINT||dv.Format==DXGI_FORMAT_D24_UNORM_S8_UINT;
    if(!stencil&&dv.Format!=DXGI_FORMAT_D32_FLOAT&&dv.Format!=DXGI_FORMAT_D16_UNORM)return 4;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> state;c->OMGetDepthStencilState(state.GetAddressOf(),nullptr);
    D3D11_DEPTH_STENCIL_DESC ds{};
    ds.DepthEnable=TRUE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_LESS;
    if(state)state->GetDesc(&ds);
    const bool depthWrite=ds.DepthEnable&&ds.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ZERO&&
        !(dv.Flags&D3D11_DSV_READ_ONLY_DEPTH)&&!rasterTestsRejectAll(ds,stencil);
    return (depthWrite?1u:0u)|((stencil&&stencilMayWrite(ds,dv.Flags))?2u:0u);
}
inline bool rasterDepthStencilMayWrite(ID3D11DeviceContext* c,ID3D11DepthStencilView* view) noexcept {
    return rasterDepthStencilWriteMask(c,view)!=0;
}
// Only a CPU-read-only unbound staging texture can qualify as readback.
inline bool prototypePresentReadback(ID3D11Resource* r) noexcept {
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Texture2D> tex;
    if(!r||FAILED(r->QueryInterface(IID_PPV_ARGS(tex.GetAddressOf())))||!tex)return false;
    D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
    return d.Usage==D3D11_USAGE_STAGING&&!d.BindFlags&&
        d.CPUAccessFlags==D3D11_CPU_ACCESS_READ&&!d.MiscFlags;
}
// Prove absence of actual output paths, independent of shader digests.
// Zero masks for all bound color targets, no UAV/SO or predication.
inline unsigned prototypePresentDrawRefusals(ID3D11DeviceContext* c) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return 32u;
    ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return 32u;
    unsigned mask=0;
    ComPtr<ID3D11Predicate> pred;BOOL value{};c->GetPredication(pred.GetAddressOf(),&value);
    if(pred)mask|=16u;
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    for(auto* b:so)if(b){mask|=8u;b->Release();}
    ID3D11UnorderedAccessView* uav[D3D11_1_UAV_SLOT_COUNT]{};
    const UINT n=readOutputUavs(c,device->GetFeatureLevel(),uav);
    for(UINT i=0;i<n;++i)if(uav[i]){mask|=4u;uav[i]->Release();}
    ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    ComPtr<ID3D11BlendState> blend;c->OMGetBlendState(blend.GetAddressOf(),nullptr,nullptr);
    D3D11_BLEND_DESC bd{};if(blend)blend->GetDesc(&bd);
    for(UINT i=0;i<8;++i)if(raw[i]){
        if(!blend||bd.RenderTarget[bd.IndependentBlendEnable?i:0].RenderTargetWriteMask)mask|=1u;
        raw[i]->Release();
    }
    if(depth&&rasterDepthStencilMayWrite(c,depth.Get()))mask|=2u;
    return mask;
}
// Pass116: the observed native Present tail writes a separate FP16 allocation.
// This is not non-image work. Only the completed prototype blit's scoped
// witness may admit it; no claim about semantic role or target contents.
// Descriptor checks concern the bound mip-0 subresource, not whether
// the allocation contains additional mips. No draw implicitly generates
// mipmaps; shared, tiled and other unknown resource flags remain refused.
inline bool prototypePresentOffscreenAllocation(const D3D11_TEXTURE2D_DESC& d,UINT width,UINT height) noexcept {
    return d.Format==DXGI_FORMAT_R16G16B16A16_FLOAT&&d.Width==width&&d.Height==height&&
        d.MipLevels>=1&&d.ArraySize==1&&d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&
        d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags&&
        !(d.MiscFlags&~UINT(D3D11_RESOURCE_MISC_GENERATE_MIPS))&&
        (!(d.MiscFlags&D3D11_RESOURCE_MISC_GENERATE_MIPS)||(d.BindFlags&D3D11_BIND_SHADER_RESOURCE))&&
        (d.BindFlags&D3D11_BIND_RENDER_TARGET);
}
// Exact canonical source identity. The Pass119 private disassembly proves
// the DXGI PS reads SdrSource at t0; binding alone is still not proof of
// actual display or of the color-space conversion parameters.
inline bool prototypePresentBridgeBinding(ID3D11DeviceContext* c,ID3D11Texture2D* source,
    ID3D11Resource* destination,UINT inputSlot,UINT width,UINT height) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!source||!destination||!width||!height||inputSlot>=D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
    D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
    if(d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||d.Width!=width||d.Height!=height||
       d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||
       d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags)return false;
    ComPtr<IUnknown> srcId,dstId,readId;
    if(FAILED(source->QueryInterface(IID_PPV_ARGS(srcId.GetAddressOf())))||!srcId||
       FAILED(destination->QueryInterface(IID_PPV_ARGS(dstId.GetAddressOf())))||!dstId||
       srcId.Get()==dstId.Get())return false;
    ComPtr<ID3D11ShaderResourceView> srv;c->PSGetShaderResources(inputSlot,1,srv.GetAddressOf());
    if(!srv)return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC v{};srv->GetDesc(&v);
    if(v.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
       v.Texture2D.MostDetailedMip||v.Texture2D.MipLevels!=1)return false;
    ComPtr<ID3D11Resource> resource;srv->GetResource(resource.GetAddressOf());
    return resource&&SUCCEEDED(resource.As(&readId))&&readId&&readId.Get()==srcId.Get();
}
// Scalar-only witness for the first refusal. No addresses or retained COM.
struct PrototypePresentOffscreenDetails {
    unsigned reason=9; // caller guard not satisfied
    D3D11_TEXTURE2D_DESC texture{};
    D3D11_RENDER_TARGET_VIEW_DESC view{};
    DXGI_USAGE dxgiUsage{};
    HRESULT usageResult=E_PENDING;
};
inline bool prototypePresentOffscreenTail(ID3D11DeviceContext* c,unsigned refusals,
    UINT width,UINT height,std::string_view vs,std::string_view ps,
    PrototypePresentOffscreenDetails* details=nullptr) noexcept {
    using Microsoft::WRL::ComPtr;
    auto fail=[&](unsigned reason) noexcept {if(details)details->reason=reason;return false;};
    if(details)*details={};
    if(!c||refusals!=1u||!width||!height||
       vs!="9b308968c6040bf34c446d1462010b8d76c8af39305b762519aa26e314cc7ee0"||
       ps!="11fbd79683230e08de1d91c5fde7f0b85a403179b6f4dd071fc4575f759c5b86")return fail(1);
    ID3D11RenderTargetView* raw[8]{};
    ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,8> targets;
    for(UINT i=0;i<8;++i)targets[i].Attach(raw[i]);
    if(depth||!targets[0])return fail(2);
    for(UINT i=1;i<8;++i)if(targets[i])return fail(3);
    D3D11_RENDER_TARGET_VIEW_DESC vd{};targets[0]->GetDesc(&vd);
    if(details)details->view=vd;
    if(vd.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       vd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice)return fail(4);
    ComPtr<ID3D11Resource> resource;targets[0]->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;ComPtr<IDXGIResource> dxgi;
    if(!resource||FAILED(resource.As(&texture))||!texture)return fail(5);
    D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
    if(details)details->texture=d;
    if(FAILED(resource.As(&dxgi))||!dxgi)return fail(6);
    DXGI_USAGE usage{};
    const HRESULT usageResult=dxgi->GetUsage(&usage);
    if(details){details->usageResult=usageResult;details->dxgiUsage=usage;}
    if(FAILED(usageResult)||(usage&DXGI_USAGE_BACK_BUFFER))return fail(7);
    if(!prototypePresentOffscreenAllocation(d,width,height))return fail(8);
    if(details)details->reason=0;
    return true;
}
// Pass119: the exact system shader is a downstream SDR-to-HDR consumer,
// not an ordinary offscreen scene writer. Keep the previous offscreen
// predicate only for descriptor regression tests; no live fallback to it.
enum class PrototypeDxgiTail : unsigned { rejected, unjoined, joined };
// The exact procedural quad consumes SV_VertexID only. One non-indexed
// instance with zero offsets is equivalent to the direct four-vertex draw.
// This is only a command-shape gate; the shader/resource/state guards remain.
inline constexpr bool prototypeDxgiDrawShape(FC4DrawKind kind,UINT count,UINT start,
    UINT instances,UINT firstInstance) noexcept {
    return (kind==FC4DrawDirect||kind==FC4DrawInstanced)&&count==4&&start==0&&
        instances==1&&firstInstance==0;
}
inline constexpr bool prototypeDxgiDestinationUsage(DXGI_USAGE usage) noexcept {
    return usage==(DXGI_USAGE_SHADER_INPUT|DXGI_USAGE_RENDER_TARGET_OUTPUT|DXGI_USAGE_BACK_BUFFER);
}
// Exact system quad writes SV_Position only, and its PS loads t0 using
// integer SV_Position.xy. No depth attachment, depth output or viewport
// index exists in this path. The first viewport/scissor is authoritative;
// unused array elements and legal depth ranges do not change XY coverage.
// Keep full integer-aligned coverage (including a containing viewport).
inline bool prototypeDxgiViewport(const D3D11_VIEWPORT& vp,UINT n,UINT width,UINT height) noexcept {
    constexpr UINT capacity=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    if(!n||n>capacity||!width||!height||width>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||
       height>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION)return false;
    for(float v:{vp.TopLeftX,vp.TopLeftY,vp.Width,vp.Height,vp.MinDepth,vp.MaxDepth})
        if(!std::isfinite(v))return false;
    if(vp.MinDepth<0.f||vp.MaxDepth>1.f||vp.MinDepth>vp.MaxDepth)return false;
    const double x=vp.TopLeftX,y=vp.TopLeftY,w=vp.Width,h=vp.Height;
    return x>=D3D11_VIEWPORT_BOUNDS_MIN&&y>=D3D11_VIEWPORT_BOUNDS_MIN&&
        x<=0&&y<=0&&w>0&&h>0&&x+w<=D3D11_VIEWPORT_BOUNDS_MAX&&y+h<=D3D11_VIEWPORT_BOUNDS_MAX&&
        x+w>=width&&y+h>=height&&std::floor(x)==x&&std::floor(y)==y&&std::floor(w)==w&&std::floor(h)==h;
}
// Only a full-screen quad from the exact shader pair, one distinct
// native FP16 RTV and no other output path. No mutation of native state.
// The unjoined classification is structurally bounded, never publication.
inline PrototypeDxgiTail prototypePresentDxgiBindings(ID3D11DeviceContext* c,
    ID3D11Texture2D* composed,ID3D11Texture2D* destination,UINT width,UINT height,
    UINT count,UINT start,DXGI_USAGE usage,unsigned* reason=nullptr) noexcept {
    using Microsoft::WRL::ComPtr;
    using Result=PrototypeDxgiTail;
    auto reject=[&](unsigned code) noexcept {if(reason)*reason=code;return Result::rejected;};
    if(reason)*reason=0;
    if(!c||!composed||!destination||count!=4||start||
       !prototypeDxgiDestinationUsage(usage)||prototypePresentDrawRefusals(c)!=1u)return reject(1);
    D3D11_TEXTURE2D_DESC dst{};destination->GetDesc(&dst);
    if(!prototypePresentOffscreenAllocation(dst,width,height)||dst.MipLevels!=1||dst.MiscFlags)return reject(2);
    // Check actual view identity, including when called by a WARP fixture.
    ID3D11RenderTargetView* raw[8]{};
    ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,8> targets;
    for(UINT i=0;i<8;++i)targets[i].Attach(raw[i]);
    if(depth||!targets[0])return reject(3);
    for(UINT i=1;i<8;++i)if(targets[i])return reject(3);
    D3D11_RENDER_TARGET_VIEW_DESC vd{};targets[0]->GetDesc(&vd);
    if(vd.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       vd.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||vd.Texture2D.MipSlice)return reject(4);
    ComPtr<ID3D11Resource> target;targets[0]->GetResource(target.GetAddressOf());
    ComPtr<IUnknown> targetId,dstId,composedId;
    if(!target||FAILED(target.As(&targetId))||!targetId||
       FAILED(destination->QueryInterface(IID_PPV_ARGS(dstId.GetAddressOf())))||!dstId||targetId.Get()!=dstId.Get()||
       FAILED(composed->QueryInterface(IID_PPV_ARGS(composedId.GetAddressOf())))||!composedId||
       composedId.Get()==dstId.Get())return reject(5);
    D3D11_TEXTURE2D_DESC src{};composed->GetDesc(&src);
    if(src.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||src.Width!=width||src.Height!=height||
       src.MipLevels!=1||src.ArraySize!=1||src.SampleDesc.Count!=1||src.SampleDesc.Quality||
       src.Usage!=D3D11_USAGE_DEFAULT||src.CPUAccessFlags)return reject(6);
    ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11GeometryShader> gs;
    c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
    c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    if(hs||ds||gs)return reject(7);
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    if(topology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)return reject(8);
    D3D11_VIEWPORT views[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT n=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;c->RSGetViewports(&n,views);
    if(!prototypeDxgiViewport(views[0],n,width,height))return reject(9);
    ComPtr<ID3D11RasterizerState> raster;c->RSGetState(raster.GetAddressOf());
    if(raster){
        D3D11_RASTERIZER_DESC rd{};raster->GetDesc(&rd);
        if(rd.FillMode!=D3D11_FILL_SOLID||
           (rd.CullMode!=D3D11_CULL_NONE&&!(rd.CullMode==D3D11_CULL_BACK&&!rd.FrontCounterClockwise))||
           (rd.ScissorEnable&&!fullScissorRects(c,width,height,1,true)))return reject(10);
    }
    ComPtr<ID3D11BlendState> blend;UINT sampleMask{};c->OMGetBlendState(blend.GetAddressOf(),nullptr,&sampleMask);
    if(!(sampleMask&1u))return reject(11);
    if(blend){
        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);
        if(bd.AlphaToCoverageEnable||bd.RenderTarget[0].BlendEnable||
           bd.RenderTarget[0].RenderTargetWriteMask!=D3D11_COLOR_WRITE_ENABLE_ALL)return reject(11);
        ComPtr<ID3D11BlendState1> extended;
        if(SUCCEEDED(blend.As(&extended))&&extended){
            D3D11_BLEND_DESC1 bd1{};extended->GetDesc1(&bd1);
            if(bd1.RenderTarget[0].LogicOpEnable)return reject(11);
        }
    }
    ComPtr<ID3D11ShaderResourceView> lut;c->PSGetShaderResources(1,1,lut.GetAddressOf());
    ComPtr<ID3D11SamplerState> sampler;c->PSGetSamplers(1,1,sampler.GetAddressOf());
    if(!lut||!sampler)return reject(12);
    D3D11_SHADER_RESOURCE_VIEW_DESC lv{};lut->GetDesc(&lv);
    if(lv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE3D)return reject(12);
    ComPtr<ID3D11Resource> lutResource;lut->GetResource(lutResource.GetAddressOf());
    ComPtr<ID3D11Texture3D> lutTexture;
    if(!lutResource||FAILED(lutResource.As(&lutTexture))||!lutTexture)return reject(12);
    // Authenticated original shader uses a texture load at t0 and a 3D
    // lookup at t1. Never infer which resource t0 denotes from its format.
    if(prototypePresentBridgeBinding(c,composed,destination,0,width,height))return Result::joined;
    ComPtr<ID3D11ShaderResourceView> actual;c->PSGetShaderResources(0,1,actual.GetAddressOf());
    ComPtr<ID3D11Resource> actualResource;ComPtr<ID3D11Texture2D> actualTexture;ComPtr<IUnknown> actualId;
    if(!actual)return reject(13);
    actual->GetResource(actualResource.GetAddressOf());
    if(!actualResource||FAILED(actualResource.As(&actualTexture))||!actualTexture||
       FAILED(actualResource.As(&actualId))||!actualId||actualId.Get()==composedId.Get()||
       !prototypePresentBridgeBinding(c,actualTexture.Get(),destination,0,width,height))return reject(14);
    // Same proven DXGI conversion with a different valid SDR source:
    // no write to the composed resource, but no history/publication proof.
    return Result::unjoined;
}
inline PrototypeDxgiTail prototypePresentDxgiTail(ID3D11DeviceContext* c,ID3D11Texture2D* composed,
    unsigned refusals,UINT width,UINT height,UINT count,UINT start,
    std::string_view vs,std::string_view ps,unsigned* reason=nullptr) noexcept {
    using Microsoft::WRL::ComPtr;
    using Result=PrototypeDxgiTail;
    auto reject=[&](unsigned code) noexcept {if(reason)*reason=code;return Result::rejected;};
    if(reason)*reason=0;
    if(!c||!composed||refusals!=1u||
       vs!="9b308968c6040bf34c446d1462010b8d76c8af39305b762519aa26e314cc7ee0"||
       ps!="11fbd79683230e08de1d91c5fde7f0b85a403179b6f4dd071fc4575f759c5b86")return reject(15);
    ComPtr<ID3D11RenderTargetView> rtv;c->OMGetRenderTargets(1,rtv.GetAddressOf(),nullptr);
    if(!rtv)return reject(16);
    ComPtr<ID3D11Resource> resource;rtv->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;ComPtr<IDXGIResource> dxgi;
    DXGI_USAGE usage{};
    if(!resource||FAILED(resource.As(&texture))||!texture||FAILED(resource.As(&dxgi))||!dxgi||
       dxgi->GetUsage(&usage)!=S_OK)return reject(17);
    return prototypePresentDxgiBindings(c,composed,texture.Get(),width,height,count,start,usage,reason);
}
inline bool nonCameraColorPass(ID3D11DeviceContext* c,ID3D11DepthStencilView* expected,
    std::string_view sha) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!expected||!archivedNonCameraVertex(sha))return false;
    ComPtr<ID3D11DepthStencilState> state;
    UINT ref{};c->OMGetDepthStencilState(state.GetAddressOf(),&ref);
    // The default state writes depth; do not infer a disabled test.
    if(!state)return false;
    D3D11_DEPTH_STENCIL_DESC ds{};state->GetDesc(&ds);
    D3D11_DEPTH_STENCIL_VIEW_DESC dv{};expected->GetDesc(&dv);
    if(ds.DepthEnable&&ds.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ZERO&&
       !(dv.Flags&D3D11_DSV_READ_ONLY_DEPTH))return false;
    if(stencilMayWrite(ds,dv.Flags))return false;
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,raw,depth.GetAddressOf());
    bool clean=depth.Get()==expected&&raw[0];
    for(UINT i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i){
        ComPtr<ID3D11RenderTargetView> rt;rt.Attach(raw[i]);
        if(!rt)continue;
        if(i){clean=false;continue;}
        D3D11_RENDER_TARGET_VIEW_DESC d{};rt->GetDesc(&d);
        if(d.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice||
           (d.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT&&d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM&&
            d.Format!=DXGI_FORMAT_R8G8B8A8_UNORM_SRGB&&d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM&&
            d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM_SRGB))clean=false;
    }
    if(!clean)return false;
    ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> dsStage;ComPtr<ID3D11GeometryShader> gs;
    c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
    c->DSGetShader(dsStage.GetAddressOf(),nullptr,nullptr);
    c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    if(hs||dsStage||gs)return false;
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    for(auto* b:so)if(b){clean=false;b->Release();}
    if(!clean)return false;
    ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return false;
    ID3D11UnorderedAccessView* uav[D3D11_1_UAV_SLOT_COUNT]{};
    const UINT n=readOutputUavs(c,device->GetFeatureLevel(),uav);
    for(UINT i=0;i<n;++i)if(uav[i]){clean=false;uav[i]->Release();}
    return clean;
}
// Per-draw RTV write liveness shared by viewport classification and the
// scene writer ledger. A null PS or zero color write mask cannot modify
// an RTV; UAV/depth/opaque writes are handled separately by their callers.
// This is not a positive proof of actual shader output or full coverage.
// D3D11.3 spec 16.9.1: an entirely undeclared output register
// cannot modify its RTV. Do not infer anything about individual missing
// components of a declared register. Unknown reflection stays conservative.
inline constexpr unsigned unknownPixelColorSlots=0xffu;
inline unsigned reflectPixelColorSlots(const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
    ShaderReflectionScope local(bytes,size);
    auto* reflection=shaderReflection(bytes,size,16*1024*1024,shared,local);
    if(!reflection)return unknownPixelColorSlots;
    D3D11_SHADER_DESC desc{};
    if(FAILED(reflection->GetDesc(&desc))||D3D11_SHVER_GET_TYPE(desc.Version)!=D3D11_SHVER_PIXEL_SHADER)
        return unknownPixelColorSlots;
    unsigned mask=0;
    for(UINT i=0;i<desc.OutputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(reflection->GetOutputParameterDesc(i,&p)))return unknownPixelColorSlots;
        switch(p.SystemValueType){
        case D3D_NAME_TARGET:
            if(p.SemanticIndex>=D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT||p.Register!=p.SemanticIndex||!p.Mask)
                return unknownPixelColorSlots;
            mask|=1u<<p.SemanticIndex;
            break;
        case D3D_NAME_DEPTH:case D3D_NAME_COVERAGE:
        case D3D_NAME_DEPTH_GREATER_EQUAL:case D3D_NAME_DEPTH_LESS_EQUAL:
            break;
        default:return unknownPixelColorSlots;
        }
    }
    return mask;
}
using PixelColorSlotsLookup=unsigned(*)(ID3D11PixelShader*) noexcept;
struct RasterColorWriteSnapshot {
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixel;
    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;
    D3D11_BLEND_DESC desc{};
    UINT sampleMask{};
    unsigned colorSlots=unknownPixelColorSlots;
    void capture(ID3D11DeviceContext* c,PixelColorSlotsLookup lookup=nullptr,
        ID3D11DepthStencilView* boundDepth=nullptr,unsigned reflectedSlots=0) noexcept {
        pixel.Reset();blend.Reset();desc={};sampleMask=0;colorSlots=unknownPixelColorSlots;
        c->PSGetShader(pixel.GetAddressOf(),nullptr,nullptr);
        if(pixel&&reflectedSlots)colorSlots=reflectedSlots;
        else if(pixel&&lookup)colorSlots=lookup(pixel.Get());
        c->OMGetBlendState(blend.GetAddressOf(),nullptr,&sampleMask);
        if(blend)blend->GetDesc(&desc);
        // Applies to RTV writes only: UAV and stencil side effects are
        // independently handled and must not be hidden by a failed test.
        if(pixel&&colorSlots&&boundRasterTestsRejectAll(c,boundDepth))colorSlots=0;
    }
    // D3D11.3 section 17.17: the sample mask applies even at 1x.
    // Only an independently known single-sample target may use bit zero
    // alone; otherwise only an entirely zero mask proves no color writes.
    bool writes(UINT slot,bool singleSample=false) const noexcept {
        return slot<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT&&pixel&&(colorSlots&(1u<<slot))&&
            (singleSample?(sampleMask&1u):sampleMask)&&
            (!blend||desc.RenderTarget[desc.IndependentBlendEnable?slot:0].RenderTargetWriteMask);
    }
    UINT boundWriters(UINT boundMask,bool singleSample=false) const noexcept {
        UINT n=0;
        for(UINT slot=0;slot<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++slot)
            if((boundMask&(1u<<slot))&&writes(slot,singleSample))++n;
        return n;
    }
    // Extra live MRTs do not change the independent RT0 overwrite
    // predicate. In the new multi-output case require actual reflected
    // o0 liveness, not the unknown-signature conservative mask. The caller
    // still checks typed RT0 identity, full overwrite, raster and no UAV/DSV.
    // Private projection diagnostic retains a single active color output.
    bool singleSceneSlotZeroCandidate(UINT writers) const noexcept {
        return writes(0,true)&&writers==1;
    }
    bool sceneSlotZeroCandidate(UINT writers) const noexcept {
        return writes(0,true)&&(writers==1||(writers>1&&colorSlots!=unknownPixelColorSlots));
    }
};
// The raster domain of an ordinary color attachment is its bound mip,
// not the base allocation. Depth and the actual motion source retain
// their stricter full-resource identity/extent contracts.
inline bool viewportColorExtent(const D3D11_TEXTURE2D_DESC& d,UINT mip,UINT width,UINT height) noexcept {
    if(!d.Width||!d.Height||!width||!height||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||
       mip>=d.MipLevels||mip>=32)return false;
    const UINT w=d.Width>>mip,h=d.Height>>mip;
    return (w?w:1)==width&&(h?h:1)==height;
}
// State-based viewport route candidate. No shader digests or per-material
// constants are required. This is deliberately a private trial hypothesis:
// depth-tested light volumes and procedural overlays can share these states.
enum class ViewportPassRole : unsigned { ambiguous,scene,nativeOverlay };
// An RG16 typeless-family view can address the same allocation as
// the audited R16G16_FLOAT motion SRV. Other typed families cannot.
inline bool motionFormatFamily(DXGI_FORMAT format) noexcept {
    switch(format){
    case DXGI_FORMAT_R16G16_TYPELESS:case DXGI_FORMAT_R16G16_FLOAT:
    case DXGI_FORMAT_R16G16_UNORM:case DXGI_FORMAT_R16G16_UINT:
    case DXGI_FORMAT_R16G16_SNORM:case DXGI_FORMAT_R16G16_SINT:return true;
    default:return false;
    }
}
struct ViewportPassState {
    ViewportPassRole role{};
    bool depthWrites{},stencilWrites{},otherMotionFamily{},nativeInputReadOnly{};
    UINT colorCount{};
    Microsoft::WRL::ComPtr<IUnknown> motion;
    // Projection mode may keep a proven nonwriter native, but must not
    // borrow the viewport trial's broader screen-space overlay hypothesis.
    bool noRasterWrites() const noexcept {
        return role==ViewportPassRole::nativeOverlay&&!colorCount&&!depthWrites&&!stencilWrites&&!motion&&!otherMotionFamily;
    }
    // Before the native depth conversion, an admitted material may
    // write both scene color and raster depth. This is not a motion
    // producer; after the seal even the same material must be read-only.
    bool materialRaster(bool beforeSeal=false) const noexcept {
        return role==ViewportPassRole::scene&&(beforeSeal||!depthWrites)&&!stencilWrites&&!motion&&!otherMotionFamily&&colorCount>0;
    }
    bool lateNativeColorOnly() const noexcept {return materialRaster();}
    bool lateColorOnly() const noexcept {
        return lateNativeColorOnly()&&colorCount==1;
    }
};
// Optional diagnostic: identifies the last validation stage reached.
// A complete state can still refuse the narrower material policy.
enum class RasterProofStage:unsigned { contract,device,predication,streamOutput,uav,depthIdentity,depthView,depthExtent,tests,rtView,motionView,motionBlend,motionIdentity,rtExtent,sampleMask,complete };
inline ViewportPassState viewportPassState(ID3D11DeviceContext* c,ID3D11DepthStencilView* expected,UINT width,UINT height,
    PixelColorSlotsLookup lookup=nullptr,unsigned reflectedSlots=0,RasterProofStage* proof=nullptr) noexcept {
    const auto stage=[&](RasterProofStage s)noexcept{if(proof)*proof=s;};
    stage(RasterProofStage::contract);
    using Microsoft::WRL::ComPtr;
    if(!c||!expected||!width||!height||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return {};
    stage(RasterProofStage::device);
    ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return {};
    stage(RasterProofStage::predication);
    ComPtr<ID3D11Predicate> pred;BOOL predValue{};c->GetPredication(pred.GetAddressOf(),&predValue);
    if(pred)return {};
    stage(RasterProofStage::streamOutput);
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool clean=true;for(auto* b:so)if(b){clean=false;b->Release();}
    if(!clean)return {};
    // Preserve the existing feature-level UAV observation contract; no
    // output-UAV pass is classified as ordinary scene rasterization.
    stage(RasterProofStage::uav);
    ID3D11UnorderedAccessView* uavs[D3D11_1_UAV_SLOT_COUNT]{};
    const UINT slots=readOutputUavs(c,device->GetFeatureLevel(),uavs);
    for(UINT i=0;i<slots;++i)if(uavs[i]){clean=false;uavs[i]->Release();}
    if(!clean)return {};
    ID3D11RenderTargetView* raw[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,raw,depth.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> rt;
    for(UINT i=0;i<rt.size();++i)rt[i].Attach(raw[i]);
    stage(RasterProofStage::depthIdentity);
    if(depth.Get()!=expected)return {};
    stage(RasterProofStage::depthView);
    D3D11_DEPTH_STENCIL_VIEW_DESC dv{};depth->GetDesc(&dv);
    if(dv.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||dv.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||dv.Texture2D.MipSlice)return {};
    auto full=[&](ID3D11View* v,UINT mip,bool strict) noexcept {
        ComPtr<ID3D11Resource> resource;v->GetResource(resource.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex;if(!resource||FAILED(resource.As(&tex)))return false;
        D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
        return (!strict||(mip==0&&d.MipLevels==1))&&viewportColorExtent(d,mip,width,height);
    };
    stage(RasterProofStage::depthExtent);
    if(!full(depth.Get(),0,true))return {};
    stage(RasterProofStage::tests);
    D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;ds.DepthFunc=D3D11_COMPARISON_LESS;
    ComPtr<ID3D11DepthStencilState> state;UINT ref{};c->OMGetDepthStencilState(state.GetAddressOf(),&ref);
    if(state)state->GetDesc(&ds);
    // A sample can never pass if depth is unconditionally NEVER or
    // both stencil faces unconditionally fail. Depth/color cannot be
    // modified, but reachable stencil fail operations still matter.
    // Predication, stream-output and OM UAVs were already excluded.
    if(rasterTestsRejectAll(ds,true)){
        if(stencilMayWrite(ds,dv.Flags))return {};
        ViewportPassState noOutput{};noOutput.role=ViewportPassRole::nativeOverlay;
        stage(RasterProofStage::complete);
        return noOutput; // preserve original draw, including query effects
    }
    // A bound attachment is not necessarily writable. Only actual possible
    // color writers need the format/extent contract; masked or undeclared
    // outputs cannot affect the raster color or the typed motion input.
    // Depth/stencil, predication, SO and UAV guards remain independent.
    RasterColorWriteSnapshot outputs;outputs.capture(c,lookup,nullptr,reflectedSlots);
    ViewportPassState result{};
    for(UINT i=0;i<rt.size();++i)if(rt[i]&&outputs.writes(i,true)){
        D3D11_RENDER_TARGET_VIEW_DESC v{};rt[i]->GetDesc(&v);
        stage(RasterProofStage::rtView);
        if(v.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D)return {};
        if(i==4&&motionFormatFamily(v.Format)){
            stage(RasterProofStage::motionView);
            if(v.Texture2D.MipSlice)return {};
            // The motion resource predicate already includes every full()
            // extent/sample check. Reuse the current view and blend snapshots.
            stage(RasterProofStage::motionBlend);
            if(!motionRgOverwriteSnapshot(outputs.blend.Get(),outputs.desc,outputs.sampleMask,4))return {};
            stage(RasterProofStage::motionIdentity);
            result.motion=motionTargetResourceIdentity(rt[i].Get(),v,width,height);
            if(!result.motion)return {};
        }else{
            // A non-RG16 typed RTV at slot four is an ordinary color
            // attachment, not a witness for the audited motion texture.
            // Other RG16 writers cannot qualify as late native overlays.
            stage(RasterProofStage::rtExtent);
            if(!full(rt[i].Get(),v.Texture2D.MipSlice,false))return {};
            if(motionFormatFamily(v.Format))result.otherMotionFamily=true;
        }
        ++result.colorCount;
    }
    result.depthWrites=ds.DepthEnable&&ds.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ZERO&&!(dv.Flags&D3D11_DSV_READ_ONLY_DEPTH);
    result.stencilWrites=stencilMayWrite(ds,dv.Flags);
    // Only after all descriptors, UAVs, stream output and write masks
    // are checked: an ambiguous render role can still prove no writes
    // to the typed temporal inputs. This is not a coverage witness.
    result.nativeInputReadOnly=!result.depthWrites&&!result.stencilWrites&&!result.motion&&!result.otherMotionFamily;
    // A depth-tested draw with no writable color/depth/stencil has no
    // scene output to jitter (for example an occlusion query draw).
    // Keep it native; do not reject the whole frame for an absent writer.
    stage(RasterProofStage::complete);
    if(!result.colorCount&&!result.depthWrites&&!result.stencilWrites){result.role=ViewportPassRole::nativeOverlay;return result;}
    stage(RasterProofStage::sampleMask);
    if(!(outputs.sampleMask&1u))return {};
    stage(RasterProofStage::complete); // do not infer coverage from a masked sample
    const bool depthTest=ds.DepthEnable&&ds.DepthFunc!=D3D11_COMPARISON_ALWAYS;
    if(result.depthWrites||depthTest){
        result.role=ViewportPassRole::scene;return result;
    }
    // A pass that cannot change depth/stencil, is not depth-tested and
    // has at most one ordinary color output stays native. Do not classify
    // ambiguous MRT/no-depth geometry or stencil writers as overlays.
    if(!result.stencilWrites&&!result.motion&&!result.otherMotionFamily&&result.colorCount<=1){
        result.role=ViewportPassRole::nativeOverlay;return result;
    }
    // Keep the completed read-only witness independently of the role.
    // All other ambiguous states retain the original empty refusal.
    return result.nativeInputReadOnly?result:ViewportPassState{};
}
// Private projection uses the same positive nonwriter proof regardless of
// camera shader recognition. The cheap depth/stencil check only rejects
// possible writers; the full state proof still excludes predication, SO,
// OM UAVs, and every possible color/motion write.
inline bool projectionNativeNonwriter(ID3D11DeviceContext* c,ID3D11DepthStencilView* depth,
    UINT width,UINT height,PixelColorSlotsLookup lookup=nullptr) noexcept {
    return c&&depth&&!rasterDepthStencilMayWrite(c,depth)&&
        viewportPassState(c,depth,width,height,lookup).noRasterWrites();
}
// Owner corpus 4867ded: these exact ancillary vectors are widespread
// in PS b0 and lie outside every projection/offset word changed by
// prepareDuniaRasterJitter. No reconstruction matrices or unknown
// fields are admitted. Type, name, offset and size are checked below.
inline constexpr FullCameraField invariantMaterialFields[]{
    {"_AmbientColorMultiplier",0,4},
    {"_BloomAdaptationFactor",32,4},
    {"_FogParams",272,4},
    {"_FogSHB",288,4},
    {"_FogSHG",304,4},
    {"_FogSHR",320,4},
    {"_HeightFogParams",336,4},
    {"_EnvironmentMapColorOffset",896,3},
    {"_EnvironmentMapColorScale",912,3},
};
static_assert(fullCameraFieldCount+sizeof(invariantMaterialFields)/sizeof(invariantMaterialFields[0])<=32);
// Only exact reflected invariant vectors and view-space matrices.
// Projection matrices, arrays, unknown fields and unproven motion
// offset consumers remain refused.
inline bool reflectMaterialCameraB0(ID3D11ShaderReflection* ref,const D3D11_SHADER_INPUT_BIND_DESC& binding,bool compensatedXY=false) noexcept {
    constexpr char provider[]="CViewportShaderParameterProvider";
    if(!ref||binding.BindPoint||binding.BindCount!=1||!binding.Name||std::strcmp(binding.Name,provider))return false;
    auto* cb=ref->GetConstantBufferByName(provider);D3D11_SHADER_BUFFER_DESC bd{};
    if(!cb||FAILED(cb->GetDesc(&bd))||bd.Type!=D3D_CT_CBUFFER||bd.Size!=928||!bd.Variables||bd.Variables>128)return false;
    unsigned used=0;
    for(UINT i=0;i<bd.Variables;++i){
        auto* var=cb->GetVariableByIndex(i);D3D11_SHADER_VARIABLE_DESC v{};
        if(!var||FAILED(var->GetDesc(&v))||!v.Name||!v.Size||v.StartOffset>bd.Size||v.Size>bd.Size-v.StartOffset)return false;
        if(!(v.uFlags&D3D_SVF_USED))continue;
        unsigned bit=0,components=0;
        bool matrix=false;
        for(unsigned j=0;j<(compensatedXY?13u:12u);++j){
            if(j==2)continue; // view-projection is not a view-space invariant consumer proof
            const auto& f=fullCameraFields[j];
            if(!std::strcmp(v.Name,f.name)&&v.StartOffset==f.offset&&v.Size==f.words*4){
                bit=1u<<j;matrix=j<2;components=f.words;
            }
        }
        for(unsigned j=0;j<sizeof(invariantMaterialFields)/sizeof(invariantMaterialFields[0]);++j){
            const auto& f=invariantMaterialFields[j];
            if(!std::strcmp(v.Name,f.name)&&v.StartOffset==f.offset&&v.Size==f.words*4){
                bit=1u<<(fullCameraFieldCount+j);components=f.words;
            }
        }
        auto* type=var->GetType();D3D11_SHADER_TYPE_DESC t{};
        if(!bit||(used&bit)||!type||FAILED(type->GetDesc(&t))||t.Type!=D3D_SVT_FLOAT||t.Elements||t.Members||
           (matrix?(t.Class!=D3D_SVC_MATRIX_COLUMNS||t.Rows!=4||t.Columns!=4):
                   (t.Class!=D3D_SVC_VECTOR||t.Rows!=1||t.Columns!=components)))return false;
        used|=bit;
    }
    return used!=0&&(!compensatedXY||(used&(1u<<12)));
}
// Immutable shader metadata: ordinary interpolants, scalar front-face
// orientation, Z/W-only or proven compensated XY raster position, float
// MRT outputs (including sparse nonzero slots) and no dynamic linkage or UAV access; b0
// requires an explicit proof.
// Do not infer this from an absent motion attachment or a shader name.
enum class MaterialReflectionRefusal : unsigned { none, unavailable, descriptor, output, input, screenMask, screenProof, resource, cameraBuffer };
// The owner's exact private archive analysis proves that this SM4 PS
// uses screen XY exclusively for native G-buffer chroma parity. Leave
// screen coordinates and Metal b0 untouched: subtracting jitter here
// would break the pixel-addressed decoder. Identity is supplied only by
// the shader creation hook after hashing the actual bytecode. This is
// immutable shader evidence, never an exemption from live OM validation.
inline constexpr std::string_view auditedMetalCheckerboard="f20a17bae73ec31e6daa728faa2dbd1b21d858ac682202f3d9adaaba1c7d425c";
// Owner cf8935a exact disassembly: same pixel-addressed chroma encoder
// across four material layouts. Dither variants additionally sample a
// screen-fixed noise mask using the invariant viewport reciprocal.
// Do not apply this contract to the distinct five-output motion shader.
struct AuditedNativeChroma {
    std::string_view sha;
    const char* material;
    UINT bytes;
    bool dither;
};
inline constexpr AuditedNativeChroma nativeChromaShaders[]{
    {"008bf4a2695e64389f1b3fc36cda932d687ceaf7efe01f54660556a988bcd86e","Generic_FC3",304,false},
    {"664f8ae6a46bbd1c9db23407380d1e6db1e3c3313482bb0c43fd062646570dd9","Metal",272,false},
    {"6967227beeea76eafa7140d2708f104f1bf0ae91dee115fa848392bb91924359","Generic_FC3",304,false},
    {"6c902c7fd0614d37b32a33f29f48cd68bc1407722d99def88e99bf916ee3ccb7","Metal",272,false},
    {"9afde4dd72602a280462cd4ebbbe563a0370ccebdf7b04036b7b527451275a6a","Metal",272,false},
    {"abcd073284a6ec26e1b826930a9279d15aef8456ab5b95ac50e903d02b15d8e9","Metal",272,false},
    {"b1b47742591bc40f1f3ce238674971c8ab8646138977988902df8c54b8ec761b","Simple",96,false},
    {"b4aecb84b87429d874c62a02e519a37e63d79c2d29375bb0f7ed1b00d62b9feb","Cloth_FC3",192,false},
    {"cd5c736dc19a6de0f59fb437ee3ebed94ff38dd4a1ecff224b4014e002aa4267","Simple",96,false},
    {"d057d35714ae40e1b78d72bb05730794ef3239cc4bc187640cc418aaaf3840d5","Generic_FC3",304,false},
    {"d6cf42d4437b08561afddd924d9114bcf993d18322498a5f0b4c10c0939afc9b","Simple",96,false},
    {"e9f1f52521a6aca36a4ba5134ab13ea20e2325450d5053126bf8b9f296116486","Generic_FC3",304,false},
    {"f01f046dfb2f72c96555218eb6265770341590c1b9a0770b90ce66676f7bf259","Generic_FC3",304,false},
    {"f20a17bae73ec31e6daa728faa2dbd1b21d858ac682202f3d9adaaba1c7d425c","Metal",272,false},
    {"17672ccf02f099be0ad411a09b3a5f7eab56cb9b4772118b16fdcc6ec0bf427c","Simple",96,true},
    {"287354f3f0c3c92bd3f13c458fee21c8946f4b019d7e9a767e1be2ebba4fe1ec","Simple",96,true},
    {"51d8dc1cd6c4c392dfdf8a119234c73f4c58e1febb9caeec2f6def539fc8ff54","Simple",96,true},
    {"900b7fb775f57fbfe70d1be0c825955ca354b8e927ec7ef7d9a58f9b1d5bd9f5","Generic_FC3",304,true},
    {"f0320e5a1a4f2bc9d000d8fc48e5d85455776224004ff99c346483302fdd4e08","Simple",96,true},
};
inline const AuditedNativeChroma* nativeChromaProof(std::string_view sha) noexcept {
    for(const auto& entry:nativeChromaShaders)if(entry.sha==sha)return &entry;
    return nullptr;
}
inline bool nativeChromaBuffer(ID3D11ShaderReflection* ref,const D3D11_SHADER_INPUT_BIND_DESC& b,
    const char* name,UINT bytes) noexcept {
    D3D11_SHADER_BUFFER_DESC bd{};
    auto* cb=b.Name?ref->GetConstantBufferByName(b.Name):nullptr;
    return b.BindCount==1&&b.Name&&!std::strcmp(b.Name,name)&&cb&&SUCCEEDED(cb->GetDesc(&bd))&&
        bd.Type==D3D_CT_CBUFFER&&bd.Size==bytes;
}
// Independent offline buffer-layout qualification. Match the already
// audited material families without using their shader digests. This is
// NOT an admission predicate: reflection cannot establish actual bindings,
// aliasing, viewport reciprocity or chroma/dither semantics.
enum class ChromaBufferProof : unsigned {
    notAttempted, passed, descriptor, resource, material, camera, dither, missing
};
inline ChromaBufferProof reflectNativeChromaBuffers(ID3D11ShaderReflection* ref,bool dither,UINT* materialBytes=nullptr) noexcept {
    if(materialBytes)*materialBytes=0;
    UINT candidateBytes=0;
    using R=ChromaBufferProof;
    D3D11_SHADER_DESC d{};
    if(!ref||FAILED(ref->GetDesc(&d))||D3D11_SHVER_GET_TYPE(d.Version)!=D3D11_SHVER_PIXEL_SHADER||
       ref->GetNumInterfaceSlots()||ref->IsSampleFrequencyShader()||
       d.OutputParameters!=4||d.BoundResources>128)return R::descriptor;
    unsigned outputs=0;
    for(UINT i=0;i<d.OutputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(ref->GetOutputParameterDesc(i,&p))||p.SystemValueType!=D3D_NAME_TARGET||
           p.SemanticIndex>=4||p.Register!=p.SemanticIndex||p.Mask!=15||p.Stream||
           p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||(outputs&(1u<<p.SemanticIndex)))return R::descriptor;
        outputs|=1u<<p.SemanticIndex;
    }
    unsigned seen=0;
    for(UINT i=0;i<d.BoundResources;++i){
        D3D11_SHADER_INPUT_BIND_DESC b{};
        if(FAILED(ref->GetResourceBindingDesc(i,&b))||!b.BindCount)return R::resource;
        if(b.Type==D3D_SIT_TEXTURE||b.Type==D3D_SIT_SAMPLER){
            const UINT limit=b.Type==D3D_SIT_TEXTURE?128u:16u;
            if(b.BindPoint>=limit||b.BindCount!=1)return R::resource;
            continue;
        }
        if(b.Type!=D3D_SIT_CBUFFER||b.BindCount!=1||b.BindPoint>(dither?2u:0u)||
           (seen&(1u<<b.BindPoint)))return R::resource;
        if(dither&&b.BindPoint==0){
            if(!reflectMaterialCameraB0(ref,b,false))return R::camera;
            // The screen-grid proof reads cb0[52].zw. Require reflection
            // to identify that precise used field, not just another invariant.
            auto* cb=ref->GetConstantBufferByName(b.Name);
            auto* v=cb?cb->GetVariableByName("_ViewportSize"):nullptr;
            D3D11_SHADER_VARIABLE_DESC vd{};
            if(!v||FAILED(v->GetDesc(&vd))||vd.StartOffset!=832||vd.Size!=16||
               !(vd.uFlags&D3D_SVF_USED))return R::camera;
        }else if(dither&&b.BindPoint==2){
            if(!nativeChromaBuffer(ref,b,"CDitheringEffect",16))return R::dither;
        }else{
            bool known=false;
            for(const auto& family:nativeChromaShaders){
                if(family.dither==dither&&nativeChromaBuffer(ref,b,family.material,family.bytes)){
                    known=true;candidateBytes=family.bytes;break;
                }
            }
            if(!known)return R::material;
        }
        seen|=1u<<b.BindPoint;
    }
    if(seen!=(dither?7u:1u))return R::missing;
    if(materialBytes)*materialBytes=candidateBytes;
    return R::passed;
}
// Initial digest-independent private candidate: preserve the exact SM4.0
// plain signature contract. Dither, other SM versions and extra resources
// need separate proof. The shader stays native; only geometry is shifted.
inline UINT reflectPlainNativeChroma(const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
    ShaderReflectionScope local(bytes,size);
    auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
    UINT materialBytes{};
    if(reflectNativeChromaBuffers(ref,false,&materialBytes)!=ChromaBufferProof::passed)return 0;
    D3D11_SHADER_DESC d{};
    if(FAILED(ref->GetDesc(&d))||D3D11_SHVER_GET_MAJOR(d.Version)!=4||D3D11_SHVER_GET_MINOR(d.Version)!=0||
       d.InputParameters>32)return 0;
    bool position=false,clip=false,face=false;
    for(UINT i=0;i<d.InputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(ref->GetInputParameterDesc(i,&p))||!p.SemanticName||!p.Mask||(p.Mask&~15u)||p.Stream||p.Register>=32)return 0;
        if(p.SystemValueType==D3D_NAME_POSITION){
            if(position||p.SemanticIndex||p.Register||p.Mask!=15||p.ReadWriteMask!=3||
               p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||_stricmp(p.SemanticName,"SV_Position"))return 0;
            position=true;
        }else if(p.SystemValueType==D3D_NAME_CLIP_DISTANCE){
            if(clip||p.SemanticIndex||!p.Register||p.ReadWriteMask||
               p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||_stricmp(p.SemanticName,"SV_ClipDistance"))return 0;
            clip=true;
        }else if(p.SystemValueType==D3D_NAME_IS_FRONT_FACE){
            if(face||p.SemanticIndex||!p.Register||(p.Mask&(p.Mask-1))||
               p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32||_stricmp(p.SemanticName,"SV_IsFrontFace"))return 0;
            face=true;
        }else if(p.SystemValueType!=D3D_NAME_UNDEFINED||!p.Register||
                 !_strnicmp(p.SemanticName,"SV_",3))return 0;
    }
    if(!position||!clip)return 0;
    Microsoft::WRL::ComPtr<ID3DBlob> text;
    NativeParityDiagnostic diagnostic{};
    if(FAILED(D3DDisassemble(bytes,size,0,nullptr,text.GetAddressOf()))||!text||
       !materialNativeParity(std::string_view(static_cast<const char*>(text->GetBufferPointer()),text->GetBufferSize()),
           0,&diagnostic,false,32,3,true)||diagnostic.dither)return 0;
    return materialBytes;
}
// Mutable bindings must be checked independently at the draw and in the
// synchronous private host. No readback, upload, allocation or GPU wait.
inline bool plainNativeChromaBinding(ID3D11DeviceContext* c,ID3D11Buffer* source,UINT bytes,UINT width,UINT height) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!source||!width||!height||(bytes!=96&&bytes!=192&&bytes!=272&&bytes!=304)||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
    ComPtr<ID3D11DeviceContext1> c1;
    if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))||!c1)return false;
    ComPtr<ID3D11Buffer> pixel;UINT first{},count{};
    c1->PSGetConstantBuffers1(0,1,pixel.GetAddressOf(),&first,&count);
    if(!pixel||pixel.Get()==source||first||count<bytes/16)return false;
    D3D11_BUFFER_DESC bd{};pixel->GetDesc(&bd);
    if(bd.ByteWidth!=bytes||bd.BindFlags!=D3D11_BIND_CONSTANT_BUFFER||bd.MiscFlags)return false;
    ComPtr<ID3D11Device> pd,sd,cd;
    pixel->GetDevice(pd.GetAddressOf());source->GetDevice(sd.GetAddressOf());c->GetDevice(cd.GetAddressOf());
    if(!cd||pd.Get()!=cd.Get()||sd.Get()!=cd.Get())return false;
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT n=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;c->RSGetViewports(&n,vp);
    return n==1&&vp[0].TopLeftX==0.f&&vp[0].TopLeftY==0.f&&vp[0].Width==float(width)&&
        vp[0].Height==float(height)&&vp[0].MinDepth==0.f&&vp[0].MaxDepth==1.f;
}
inline bool reflectProjectionMaterialPixel(const void* bytes,SIZE_T size,bool* cameraB0=nullptr,bool* compensatedXY=nullptr,
    MaterialReflectionRefusal* refusal=nullptr,std::string_view digest={},ShaderReflectionScope* shared=nullptr) noexcept {
    const auto stage=[&](MaterialReflectionRefusal reason) noexcept {if(refusal)*refusal=reason;};
    stage(MaterialReflectionRefusal::unavailable);
    if(cameraB0)*cameraB0=false;
    if(compensatedXY)*compensatedXY=false;
    bool screenXY=false;UINT screenRegister=32;
    bool usesCameraB0=false;
    unsigned chromaBuffers=0;
    const auto* chroma=nativeChromaProof(digest);
    const bool checkerboard=chroma!=nullptr;
    using Microsoft::WRL::ComPtr;
    ShaderReflectionScope local(bytes,size);
    auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
    if(!ref)return false;
    stage(MaterialReflectionRefusal::descriptor);
    D3D11_SHADER_DESC d{};
    if(FAILED(ref->GetDesc(&d))||D3D11_SHVER_GET_TYPE(d.Version)!=D3D11_SHVER_PIXEL_SHADER||
       ref->GetNumInterfaceSlots()||ref->IsSampleFrequencyShader()||!d.OutputParameters||
       d.OutputParameters>D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT)return false;
    stage(MaterialReflectionRefusal::output);
    D3D11_SIGNATURE_PARAMETER_DESC p{};
    unsigned slots=0;
    for(UINT i=0;i<d.OutputParameters;++i){
        if(FAILED(ref->GetOutputParameterDesc(i,&p))||p.SystemValueType!=D3D_NAME_TARGET||
           p.SemanticIndex>=D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT||p.Register!=p.SemanticIndex||
           p.Stream||!p.Mask||(p.Mask&~15u)||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32)return false;
        const unsigned bit=1u<<p.SemanticIndex;if(slots&bit)return false;slots|=bit;
    }
    if(!slots||(checkerboard&&(slots!=15u||D3D11_SHVER_GET_MAJOR(d.Version)!=4||
       D3D11_SHVER_GET_MINOR(d.Version)!=0)))return false;
    stage(MaterialReflectionRefusal::input);
    bool facingSeen=false,positionSeen=false;unsigned unusedClip=0;
    for(UINT i=0;i<d.InputParameters;++i){
        if(FAILED(ref->GetInputParameterDesc(i,&p))||!p.SemanticName||!p.Mask||(p.Mask&~15u)||p.Stream||p.Register>=32)return false;
        if(p.SystemValueType==D3D_NAME_IS_FRONT_FACE){
            // Homogeneous XY translation preserves primitive orientation;
            // do not generalize this to screen XY or sample index.
            if(facingSeen||p.SemanticIndex||p.ComponentType!=D3D_REGISTER_COMPONENT_UINT32||
               (p.Mask&(p.Mask-1))||_stricmp(p.SemanticName,"SV_IsFrontFace"))return false;
            facingSeen=true;continue;
        }
        if(p.SystemValueType==D3D_NAME_CLIP_DISTANCE){
            if(p.SemanticIndex>1||(unusedClip&(1u<<p.SemanticIndex))||
               p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||p.ReadWriteMask||
               _stricmp(p.SemanticName,"SV_ClipDistance"))return false;
            unusedClip|=1u<<p.SemanticIndex;continue;
        }
        if(p.SystemValueType==D3D_NAME_POSITION){
            // The patch translates clip XY by W; at the corresponding
            // surface point Z/W and reciprocal W do not change. Do not
            // admit screen XY consumers or relax the stage linkage proof.
            if(positionSeen||p.SemanticIndex||p.ComponentType!=D3D_REGISTER_COMPONENT_FLOAT32||
               _stricmp(p.SemanticName,"SV_Position")||
               (p.ReadWriteMask&~p.Mask))return false;
            if(p.ReadWriteMask&3u){
                if(p.ReadWriteMask!=3u||(!checkerboard&&(!cameraB0||!compensatedXY))||
                   (checkerboard&&(p.Register!=0||p.Mask!=15u))){stage(MaterialReflectionRefusal::screenMask);return false;}
                screenXY=true;screenRegister=p.Register;
            }
            positionSeen=true;continue;
        }
        if(p.SystemValueType!=D3D_NAME_UNDEFINED)return false;
        const char* n=p.SemanticName;
        if((n[0]=='S'||n[0]=='s')&&(n[1]=='V'||n[1]=='v')&&n[2]=='_')return false;
    }
    if(checkerboard&&(!screenXY||unusedClip!=1u))return false;
    if(screenXY){
        stage(MaterialReflectionRefusal::screenProof);
        for(UINT i=0;i<d.InputParameters;++i){
            if(FAILED(ref->GetInputParameterDesc(i,&p))||(p.Register==screenRegister&&p.SystemValueType!=D3D_NAME_POSITION))return false;
        }
        if(!checkerboard){
            ComPtr<ID3DBlob> text;
            if(FAILED(D3DDisassemble(bytes,size,0,nullptr,text.GetAddressOf()))||!text||
               !materialScreenSubtraction(std::string_view(static_cast<const char*>(text->GetBufferPointer()),text->GetBufferSize()),screenRegister))return false;
        }
    }
    stage(MaterialReflectionRefusal::resource);
    for(UINT i=0;i<d.BoundResources;++i){
        D3D11_SHADER_INPUT_BIND_DESC b{};
        if(FAILED(ref->GetResourceBindingDesc(i,&b))||!b.BindCount)return false;
        if(b.Type==D3D_SIT_CBUFFER){
            if(chroma){
                stage(MaterialReflectionRefusal::cameraBuffer);
                if(b.BindPoint>(chroma->dither?2u:0u)||(chromaBuffers&(1u<<b.BindPoint)))return false;
                if(chroma->dither&&!b.BindPoint){
                    if(!cameraB0||!reflectMaterialCameraB0(ref,b,false))return false;
                    usesCameraB0=true;
                }else if(chroma->dither&&b.BindPoint==2){
                    if(!nativeChromaBuffer(ref,b,"CDitheringEffect",16))return false;
                }else if(!nativeChromaBuffer(ref,b,chroma->material,chroma->bytes))return false;
                chromaBuffers|=1u<<b.BindPoint;
                stage(MaterialReflectionRefusal::resource);
            }else if(!b.BindPoint){
                stage(MaterialReflectionRefusal::cameraBuffer);
                if(!cameraB0||usesCameraB0||!reflectMaterialCameraB0(ref,b,screenXY))return false;
                usesCameraB0=true;
                stage(MaterialReflectionRefusal::resource);
            }
        }else if(b.Type!=D3D_SIT_TEXTURE&&b.Type!=D3D_SIT_SAMPLER)return false;
    }
    if((chroma&&chromaBuffers!=(chroma->dither?7u:1u))||(!checkerboard&&screenXY&&!usesCameraB0)){
        stage(MaterialReflectionRefusal::cameraBuffer);return false;
    }
    if(cameraB0)*cameraB0=usesCameraB0;
    if(compensatedXY)*compensatedXY=screenXY&&!checkerboard;
    stage(MaterialReflectionRefusal::none);
    return true;
}
// Require a zero-based full view and the expected original allocation.
// A private separate candidate is checked by the synchronous adapter.
// PS normally remains bound natively. Compensated XY uses the existing
// full-allocation scratch and therefore requires its full 60-register view.
inline bool projectionMaterialCameraBinding(ID3D11DeviceContext* c,ID3D11Buffer* source,bool compensatedXY=false,bool allowSeparateCandidate=false) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!source)return false;
    ComPtr<ID3D11DeviceContext1> c1;if(FAILED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))||!c1)return false;
    ComPtr<ID3D11Buffer> pixel;UINT first{},count{};c1->PSGetConstantBuffers1(0,1,pixel.GetAddressOf(),&first,&count);
    if(!pixel||(!allowSeparateCandidate&&pixel.Get()!=source)||first||count<(compensatedXY?60u:58u))return false;
    const auto valid=[](ID3D11Buffer* b) noexcept {D3D11_BUFFER_DESC d{};b->GetDesc(&d);
        return d.ByteWidth==960&&d.BindFlags==D3D11_BIND_CONSTANT_BUFFER&&!d.MiscFlags;};
    if(!valid(source))return false;
    if(pixel.Get()==source)return true;
    ComPtr<ID3D11Device> pd,sd,cd;pixel->GetDevice(pd.GetAddressOf());source->GetDevice(sd.GetAddressOf());c->GetDevice(cd.GetAddressOf());
    // This is structural candidacy ONLY. The synchronous adapter must
    // independently require fresh complete uploads and compare decoder
    // fields when the PS receives substituted bytes.
    return cd&&pd.Get()==cd.Get()&&sd.Get()==cd.Get()&&valid(pixel.Get());
}
// Class 7 is a private creation-time VS/PS proof, not a motion witness.
// The host independently rechecks the mutable output and depth state.
struct MaterialRasterEvidence {
    RasterProofStage stage{};
    unsigned role{},colors{};
    bool depthWrites{},stencilWrites{},motion{},otherMotion{},nativeReadOnly{};
};
inline bool projectionMaterialColorCandidate(ID3D11DeviceContext* c,ID3D11DepthStencilView* depth,
    UINT width,UINT height,ID3D11PixelShader* pixel,unsigned reflectedSlots,MaterialRasterEvidence* evidence=nullptr,bool beforeSeal=false) noexcept {
    if(evidence)*evidence={};
    if(!c||!depth||!pixel||!reflectedSlots||(reflectedSlots&~0xffu))return false;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> actual;
    c->PSGetShader(actual.GetAddressOf(),nullptr,nullptr);
    if(actual.Get()!=pixel)return false;
    // Exact creation-time reflected output mask, supplied only by the
    // private material registry. All live MRTs must satisfy the scene
    // extent and phase-specific temporal-input policy. No motion or stencil
    // writer is admitted; depth writes are allowed only before the seal.
    // The state predicate
    // requires at least one actually bound, reflected, writable color
    // attachment. A material need not write RT0 specifically.
    RasterProofStage proof{};
    const auto pass=viewportPassState(c,depth,width,height,nullptr,reflectedSlots,evidence?&proof:nullptr);
    if(evidence)*evidence={proof,unsigned(pass.role),pass.colorCount,pass.depthWrites,pass.stencilWrites,
        bool(pass.motion),pass.otherMotionFamily,pass.nativeInputReadOnly};
    return pass.materialRaster(beforeSeal);
}
inline bool projectionMaterialPair(const FC4NativeGeometryDraw& info,bool beforeSeal=false) noexcept {
    return (info.vertexClass==7||(info.vertexClass==9&&info.projectionHull&&info.projectionDomain&&!info.geometry)||
        (info.vertexClass==11&&info.geometry&&!info.projectionHull&&!info.projectionDomain)||
        (info.vertexClass==13&&info.geometry&&info.projectionHull&&info.projectionDomain&&
         info.projectionTopology>=D3D11_PRIMITIVE_TOPOLOGY_1_CONTROL_POINT_PATCHLIST&&
         info.projectionTopology<=D3D11_PRIMITIVE_TOPOLOGY_32_CONTROL_POINT_PATCHLIST))&&
        info.viewportZeroVerified==TRUE&&!info.depthOnlyVerified&&
        info.vertex&&info.vertexSha256[0]&&!info.vertexSha256[64]&&
        info.pixelSha256[0]&&!info.pixelSha256[64]&&info.interval&&info.ordinal&&info.elements&&info.instances&&
        (info.projectionMaterialCompensatedXY==FALSE||(info.projectionMaterialCompensatedXY==TRUE&&info.projectionMaterialCameraB0==TRUE))&&
        (info.projectionMaterialCameraB0==FALSE||(info.projectionMaterialCameraB0==TRUE&&projectionMaterialCameraBinding(info.context,info.source,info.projectionMaterialCompensatedXY==TRUE,true)))&&
        (!info.projectionMaterialNativeChromaBytes||
         (info.projectionMaterialSlots==15u&&info.projectionMaterialCameraB0==FALSE&&info.projectionMaterialCompensatedXY==FALSE&&
          plainNativeChromaBinding(info.context,info.source,info.projectionMaterialNativeChromaBytes,info.width,info.height)))&&
        projectionMaterialColorCandidate(info.context,info.depth,info.width,info.height,info.pixel,info.projectionMaterialSlots,nullptr,beforeSeal);
}
// An audited motion shader pair can also be used for ordinary color,
// before or after the temporal seal. The same camera patch is required.
// Never reinterpret a writable or ambiguous temporal output as color-only.
// Keep the conservative unknown-color-slot mask across hook and host.
inline bool projectionMotionColorCandidate(const FC4NativeGeometryDraw& info) noexcept {
    if(info.depthOnlyVerified||!info.context||!info.depth||!info.vertex||!info.pixel||
       !info.interval||!info.ordinal||!info.elements||!info.instances||!archivedMotionPair(info))return false;
    using Microsoft::WRL::ComPtr;
    if(info.vertexClass==10||info.vertexClass==14){
        // The same final-stage linkage, previous-clip field use and
        // live identity checks apply before and after the seal. Only the
        // strictly read-only temporal-output predicate below can admit
        // this invocation as color-only; it is never a motion witness.
        ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11HullShader> hs;
        ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11GeometryShader> gs;
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        info.context->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        info.context->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        info.context->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        info.context->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        info.context->IAGetPrimitiveTopology(&topology);
        if(vs.Get()!=info.vertex||hs.Get()!=info.projectionHull||ds.Get()!=info.projectionDomain||
           gs.Get()!=info.geometry||topology!=info.projectionTopology)return false;
    }
    ComPtr<ID3D11PixelShader> actual;
    info.context->PSGetShader(actual.GetAddressOf(),nullptr,nullptr);
    return actual.Get()==info.pixel&&viewportPassState(info.context,info.depth,info.width,info.height).lateNativeColorOnly();
}
inline bool projectionLateColorCandidate(const FC4NativeGeometryDraw& info) noexcept {
    return projectionMotionColorCandidate(info);
}
// A camera-only diagnostic has no required object-motion producer.
// The same exact archived pair and read-only temporal bindings must
// still be proven, including depth/stencil/UAV/stream-output checks.
inline bool projectionLateColorAllowed(const FC4NativeGeometryDraw& info,bool hasMotionTarget,bool cameraOnlyDiagnostic) noexcept {
    return (hasMotionTarget||cameraOnlyDiagnostic)&&projectionLateColorCandidate(info);
}
struct ProjectionMotionAdmission {
    Microsoft::WRL::ComPtr<IUnknown> target;
    bool readOnlyColor{};
};
inline ProjectionMotionAdmission projectionMotionAdmission(const FC4NativeGeometryDraw& info,bool allowReadOnlyColor) noexcept {
    ProjectionMotionAdmission result{};
    result.target=archivedMotionTarget(info);
    if(!result.target&&allowReadOnlyColor)result.readOnlyColor=projectionMotionColorCandidate(info);
    return result;
}
// With no PS or stream-output, ordinary user varyings are not consumed.
// System outputs can affect clipping/rasterization and still require
// unchanged dependencies. A coverage PS always requires stable varyings.
inline bool depthOnlyShaderCandidate(bool viewportZero,bool positionOnly,bool stableVaryings,
    bool hasPixel,bool pixelIdentity,bool coverageOnly,bool onlyUserVaryings=false) noexcept {
    return viewportZero&&(!hasPixel?(positionOnly||stableVaryings||onlyUserVaryings):(pixelIdentity&&coverageOnly&&stableVaryings));
}
// Narrow private depth-only candidate: a separately reflected VS,
// null or separately verified coverage-only PS, no writable RTV/UAV/
// stream-output, and actual enabled depth writes. Bound RTVs are allowed
// for a null PS or an explicitly attested no-output coverage PS; otherwise
// retain the conservative zero-color-mask requirement. The caller's
// immutable reflection and exact linkage proof is independent of OM state.
// Not a whole-scene or object-motion attestation. Never change OM state.
inline bool depthOnlyRasterState(ID3D11DeviceContext* c,ID3D11DepthStencilView* expected,ID3D11PixelShader* expectedPixel=nullptr,
    bool noColorOutputVerified=false) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!c||!expected)return false;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(ps.Get()!=expectedPixel||(noColorOutputVerified&&!ps))return false;
    // On the single-sample scene route, bit zero must be enabled even
    // without a PS. Do not count an occlusion-only/masked draw as depth.
    ComPtr<ID3D11BlendState> blend;UINT mask{};
    c->OMGetBlendState(blend.GetAddressOf(),nullptr,&mask);
    D3D11_BLEND_DESC b{};if(blend)blend->GetDesc(&b);
    if(!(mask&1)||(blend&&b.AlphaToCoverageEnable))return false;
    ComPtr<ID3D11DepthStencilView> depth;
    ID3D11RenderTargetView* rt[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    c->OMGetRenderTargets(D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT,rt,depth.GetAddressOf());
    bool clean=depth.Get()==expected;
    for(UINT i=0;i<D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT;++i)if(rt[i]){
        // Neither a null PS nor a proven no-output PS writes an RTV.
        // Unattested callers retain the original conservative mask gate.
        if(ps&&!noColorOutputVerified&&(!blend||b.RenderTarget[b.IndependentBlendEnable?i:0].RenderTargetWriteMask))clean=false;
        rt[i]->Release();
    }
    if(!clean)return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC vd{};depth->GetDesc(&vd);
    if(vd.Flags&D3D11_DSV_READ_ONLY_DEPTH)return false;
    ComPtr<ID3D11DepthStencilState> ds;UINT ref{};c->OMGetDepthStencilState(ds.GetAddressOf(),&ref);
    if(ds){D3D11_DEPTH_STENCIL_DESC d{};ds->GetDesc(&d);
        // Read-only stencil tests and unreachable stencil write ops do
        // not make a depth-only pass a stencil writer. Reject tests that
        // unconditionally fail, and every reachable stencil mutation.
        if(!d.DepthEnable||d.DepthWriteMask!=D3D11_DEPTH_WRITE_MASK_ALL||
           rasterTestsRejectAll(d,vd.Format==DXGI_FORMAT_D32_FLOAT_S8X24_UINT||vd.Format==DXGI_FORMAT_D24_UNORM_S8_UINT)||
           stencilMayWrite(d,vd.Flags))return false;}
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    for(auto* streamBuffer:so)if(streamBuffer){clean=false;streamBuffer->Release();}
    if(!clean)return false;
    ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return false;
    ID3D11UnorderedAccessView* uav[D3D11_1_UAV_SLOT_COUNT]{};
    const UINT n=readOutputUavs(c,device->GetFeatureLevel(),uav);
    for(UINT i=0;i<n;++i)if(uav[i]){clean=false;uav[i]->Release();}
    return clean;
}
// Archived descriptor-only color lead, not established shader semantics.
inline constexpr std::string_view archivedFp16Writer="d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c";
// The archived digest is a descriptor-only lead, not a proven producer.
// For the explicit private viewport hypothesis, accept a positively tracked
// actual writer with the same strict fullscreen/overwrite state predicate.
// This is structural provenance only, not a radiometric or coverage proof.
inline bool structuralSceneWriterCandidate(const FC4NativeSceneWriter& writer) noexcept {
    if(!writer.interval||!writer.ordinal||writer.depthBound||writer.instances!=1||
       (writer.vertices!=3&&writer.vertices!=4)||!writer.fullscreenStateCandidate||writer.pixelSha256[64])return false;
    for(unsigned i=0;i<64;++i){
        const char c=writer.pixelSha256[i];
        if(!((c>='0'&&c<='9')||(c>='a'&&c<='f')))return false;
    }
    return true;
}
inline bool archivedSceneWriterCandidate(const FC4NativeSceneWriter& writer) noexcept {
    return structuralSceneWriterCandidate(writer)&&std::string_view(writer.pixelSha256,64)==archivedFp16Writer;
}
// Restrict to a direct triangle/strip candidate with an ordinary full
// viewport and overwrite state. Does not establish actual vertex positions,
// shader discard, coverage, radiometry or pre-exposure.
inline bool sceneWriterRasterState(ID3D11DeviceContext* c,UINT w,UINT h,UINT vertices,UINT start,bool viewportZeroVerified=false,
    bool prototypeNativeColor=false,const char** rejection=nullptr) noexcept {
    using Microsoft::WRL::ComPtr;
    auto reject=[&](const char* reason) noexcept {if(rejection)*rejection=reason;return false;};
    if(rejection)*rejection="none";
    if(!c||!w||!h||start||(vertices!=3&&vertices!=4))return reject("draw");
    // A native composition may blend with existing scene color. This
    // private hypothesis never authorizes a depth-bound pass.
    if(prototypeNativeColor){
        ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());
        if(depth)return reject("depth");
    }
    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);
    if((vertices==3&&topology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST&&topology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)||
       (vertices==4&&topology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP))return reject("topology");
    constexpr UINT capacity=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    D3D11_VIEWPORT vp[capacity]{};UINT n=capacity;c->RSGetViewports(&n,vp);
    if(!n||n>capacity)return reject("viewport_count");
    auto full=[&](const D3D11_VIEWPORT& v) noexcept {
        return v.TopLeftX==0&&v.TopLeftY==0&&v.Width==float(w)&&v.Height==float(h)&&
            (prototypeNativeColor?(std::isfinite(v.MinDepth)&&std::isfinite(v.MaxDepth)&&v.MinDepth>=0&&v.MaxDepth<=1&&v.MinDepth<=v.MaxDepth):
                (v.MinDepth==0&&v.MaxDepth==1));
    };
    if(!full(vp[0]))return reject("viewport_extent_or_range");
    // With a reflected absent viewport-index output and no HS/DS/GS
    // (checked below), rasterization uses viewport 0. Otherwise require
    // every possible viewport to have the exact same full extent.
    if(!viewportZeroVerified)for(UINT i=1;i<n;++i)if(!full(vp[i]))return reject("secondary_viewport");
    ComPtr<ID3D11Predicate> pred;BOOL predValue{};c->GetPredication(pred.GetAddressOf(),&predValue);
    ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11GeometryShader> gs;
    c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    if(pred||hs||ds||gs)return reject("predication_or_stage");
    // A fullscreen-shaped submission is not a structural color producer
    // with an absent shader or stream-output state. These checks still do
    // not prove that the actual shader covers every pixel.
    ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
    c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
    c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(!vs||!ps)return reject("shader");
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool noSO=true;for(auto* b:so)if(b){noSO=false;b->Release();}
    if(!noSO)return reject("stream_output");
    ComPtr<ID3D11RasterizerState> raster;c->RSGetState(raster.GetAddressOf());
    if(raster){
        D3D11_RASTERIZER_DESC d{};raster->GetDesc(&d);
        if(d.FillMode!=D3D11_FILL_SOLID||
           (d.ScissorEnable&&!fullScissorRects(c,w,h,viewportZeroVerified?1u:n,prototypeNativeColor)))return reject("raster_or_scissor");
    }
    ComPtr<ID3D11BlendState> blend;UINT mask{};c->OMGetBlendState(blend.GetAddressOf(),nullptr,&mask);
    if(!(mask&1))return reject("sample_mask");
    if(blend){
        D3D11_BLEND_DESC d{};blend->GetDesc(&d);
        // On the exact observed prototype producer, consume native composed
        // color, not a claim that the last draw independently overwrote it.
        // Retain full write mask, no alpha-to-coverage and no logic operation.
        if(d.AlphaToCoverageEnable||(!prototypeNativeColor&&d.RenderTarget[0].BlendEnable)||
           d.RenderTarget[0].RenderTargetWriteMask!=D3D11_COLOR_WRITE_ENABLE_ALL)return reject("blend_or_mask");
        ComPtr<ID3D11BlendState1> extended;
        if(SUCCEEDED(blend.As(&extended))){D3D11_BLEND_DESC1 ex{};extended->GetDesc1(&ex);if(ex.RenderTarget[0].LogicOpEnable)return reject("logic_op");}
    }
    return true;
}
// For a one-mip, one-array-slice surface (validated independently),
// only an exact whole base-subresource copy can transport provenance.
inline bool fullSceneCopyRegion(UINT w,UINT h,UINT sub,UINT x,UINT y,UINT z,UINT srcSub,
    const D3D11_BOX* box) noexcept {
    return w&&h&&!sub&&!x&&!y&&!z&&!srcSub&&(!box||
        (!box->left&&!box->top&&!box->front&&box->right==w&&box->bottom==h&&box->back==1));
}
// Bounded same-interval output-binding provenance. Eviction removes all
// evidence for that identity; a later actual write can establish a new row.
// Missing or opaque rows never qualify. A candidate is not a full-write proof.
class NativeSceneWriterLedger {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    struct Row {
        Identity id;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        UINT width{},height{};
        FC4NativeSceneWriter writer{};bool opaque{};
        void update(const FC4NativeSceneWriter* value) noexcept {
            writer=value?*value:FC4NativeSceneWriter{};
            opaque=!value||!value->pixelSha256[0];
        }
    };
    std::array<Row,16> rows_{};
    size_t nextVictim_{};
    bool overflow_{};
public:
    void reset() noexcept {for(auto& row:rows_)row={};nextVictim_=0;overflow_=false;}
    void record(ID3D11Resource* resource,UINT w,UINT h,const FC4NativeSceneWriter* writer) noexcept {
        if(!resource||overflow_)return;
        // Reuse only a positively classified retained interface at the exact
        // extent. Never cache mutable bindings or reject by raw address alone.
        for(auto& row:rows_)if(row.resource.Get()==resource&&row.width==w&&row.height==h){row.update(writer);return;}
        D3D11_RESOURCE_DIMENSION type{};resource->GetType(&type);
        if(type!=D3D11_RESOURCE_DIMENSION_TEXTURE2D)return;
        Microsoft::WRL::ComPtr<ID3D11Texture2D> t;
        if(FAILED(resource->QueryInterface(IID_PPV_ARGS(t.GetAddressOf())))){overflow_=true;return;}
        D3D11_TEXTURE2D_DESC d{};t->GetDesc(&d);
        if(d.Width!=w||d.Height!=h||d.SampleDesc.Count!=1||d.ArraySize!=1||d.MipLevels!=1||
           (d.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT&&d.Format!=DXGI_FORMAT_R16G16B16A16_TYPELESS))return;
        Microsoft::WRL::ComPtr<IDXGIResource> dx;DXGI_USAGE usage{};
        Identity id;
        if(FAILED(t.As(&dx))||FAILED(dx->GetUsage(&usage))||FAILED(t.As(&id))){overflow_=true;return;}
        if(usage&DXGI_USAGE_BACK_BUFFER)return;
        Row* slot=nullptr;
        for(auto& row:rows_){if(row.id.Get()==id.Get()){slot=&row;break;}if(!row.id&&!slot)slot=&row;}
        // Capacity pressure does not make unrelated retained identities
        // ambiguous. Remove the entire victim; a later lookup of an evicted
        // resource must fail unless a new observed write established it.
        // Descriptor/identity observation failures remain globally sticky.
        if(!slot){slot=&rows_[nextVictim_];nextVictim_=(nextVictim_+1)%rows_.size();}
        slot->id=id;slot->resource=resource;slot->width=w;slot->height=h;
        slot->update(writer);
    }
    // Pixel/OM UAV writes are opaque even when a known RTV producer is
    // bound. Inspect the actual bindings at submission, not at bind time.
    template<class Visitor> bool recordOutputUavs(ID3D11DeviceContext* c,D3D_FEATURE_LEVEL level,
        UINT w,UINT h,Visitor&& onWrite) noexcept {
        if(!c){overflow_=true;return true;}
        if(level<D3D_FEATURE_LEVEL_11_0)return false;
        ID3D11UnorderedAccessView* raw[D3D11_1_UAV_SLOT_COUNT]{};
        const UINT slots=readOutputUavs(c,level,raw);
        bool any=false;
        for(UINT i=0;i<slots;++i){
            Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> view;view.Attach(raw[i]);
            if(!view)continue;
            any=true;
            Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
            if(!resource){overflow_=true;continue;}
            onWrite(resource.Get());
            record(resource.Get(),w,h,nullptr);
        }
        return any;
    }
    bool recordOutputUavs(ID3D11DeviceContext* c,D3D_FEATURE_LEVEL level,UINT w,UINT h) noexcept {
        return recordOutputUavs(c,level,w,h,[](ID3D11Resource*) noexcept {});
    }
    bool read(ID3D11Resource* resource,UINT64 interval,UINT64 before,FC4NativeSceneWriter& out) const noexcept {
        if(!resource||overflow_||!interval||!before)return false;
        Identity id;if(FAILED(resource->QueryInterface(IID_PPV_ARGS(id.GetAddressOf()))))return false;
        for(const auto& row:rows_)if(row.id.Get()==id.Get()){
            if(row.opaque||row.writer.interval!=interval||!row.writer.ordinal||row.writer.ordinal>=before)return false;
            out=row.writer;return true;
        }
        return false;
    }
    // The caller already invalidated the destination for the native API
    // write. A complete, unconditional, bit-preserving copy of a retained
    // same-interval producer may recover its structural origin. The
    // original raster ordinal is retained, not a fictitious shader draw.
    // No GPU work or proof of GPU completion is introduced.
    bool recoverFullCopy(ID3D11DeviceContext* c,ID3D11Resource* dst,ID3D11Resource* src,
        UINT w,UINT h,UINT64 interval,UINT64 before) noexcept {
        using Microsoft::WRL::ComPtr;
        if(!c||!dst||!src||!w||!h||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        FC4NativeSceneWriter origin{};
        if(!read(src,interval,before,origin)||!structuralSceneWriterCandidate(origin))return false;
        Identity sourceId,destId;
        if(FAILED(src->QueryInterface(IID_PPV_ARGS(sourceId.GetAddressOf())))||
           FAILED(dst->QueryInterface(IID_PPV_ARGS(destId.GetAddressOf())))||sourceId.Get()==destId.Get())return false;
        ComPtr<ID3D11Texture2D> source,dest;
        if(FAILED(src->QueryInterface(IID_PPV_ARGS(source.GetAddressOf())))||
           FAILED(dst->QueryInterface(IID_PPV_ARGS(dest.GetAddressOf()))))return false;
        const auto exact=[&](ID3D11Texture2D* t) noexcept {
            D3D11_TEXTURE2D_DESC d{};t->GetDesc(&d);
            if(d.Width!=w||d.Height!=h||d.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||
               d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||
               d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags)return false;
            ComPtr<IDXGIResource> dx;DXGI_USAGE usage{};
            return SUCCEEDED(t->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf())))&&
                SUCCEEDED(dx->GetUsage(&usage))&&!(usage&DXGI_USAGE_BACK_BUFFER);
        };
        if(!exact(source.Get())||!exact(dest.Get()))return false;
        ComPtr<ID3D11Device> owner,sourceDevice,destDevice;
        c->GetDevice(owner.GetAddressOf());source->GetDevice(sourceDevice.GetAddressOf());dest->GetDevice(destDevice.GetAddressOf());
        if(!owner||owner.Get()!=sourceDevice.Get()||owner.Get()!=destDevice.Get())return false;
        ComPtr<ID3D11Predicate> pred;BOOL value{};
        c->GetPredication(pred.GetAddressOf(),&value);
        if(pred)return false;
        record(dst,w,h,&origin);
        FC4NativeSceneWriter confirmed{};
        return read(dst,interval,before,confirmed)&&confirmed.ordinal==origin.ordinal;
    }
    // Join the exact typed, base-mip scene view consumed by composition.
    // Same-sized or differently typed views are not interchangeable.
    bool readSceneInput(ID3D11DeviceContext* c,UINT w,UINT h,UINT64 interval,UINT64 before,
        FC4NativeSceneWriter& out) const noexcept {
        if(!c||!w||!h)return false;
        Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;
        c->PSGetShaderResources(0,1,view.GetAddressOf());
        if(!view)return false;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{};view->GetDesc(&vd);
        if(vd.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT||vd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           vd.Texture2D.MostDetailedMip||vd.Texture2D.MipLevels!=1)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
        if(!resource||FAILED(resource.As(&tex)))return false;
        D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
        if(d.Width!=w||d.Height!=h||d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||
           d.SampleDesc.Quality||d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags)return false;
        return read(resource.Get(),interval,before,out);
    }
};
// Private trial: a prior-frame candidate, not evidence of all raster writers.
// Learn only an exact depth-conversion -> adjacent motion input pair and
// require two consecutive successful selected-chain native publications.
// Retain canonical identities; never guess a replacement by dimensions.
class NativeMainDepthSelection {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    Identity pending_,current_,previous_,selected_;
    UINT64 ordinal_{};
    bool ambiguous_{};
public:
    void reset() noexcept {pending_.Reset();current_.Reset();previous_.Reset();selected_.Reset();ordinal_=0;ambiguous_=false;}
    void depth(IUnknown* id,UINT64 ordinal) noexcept {
        pending_.Reset();ordinal_=0;
        if(id&&ordinal){pending_=id;ordinal_=ordinal;}
    }
    bool motion(IUnknown* id,UINT64 ordinal) noexcept {
        const bool matched=pending_&&id&&id==pending_.Get()&&ordinal>ordinal_&&ordinal-ordinal_==1;
        if(matched){
            if(current_&&current_.Get()!=id){
                ambiguous_=true;selected_.Reset();previous_.Reset();
            }else{
                // A newly verified adjacent depth/motion pair supersedes the
                // prior resource immediately. Never keep drawing against a
                // stale primary depth while the next Present requalifies it.
                if(selected_&&selected_.Get()!=id){selected_.Reset();previous_.Reset();}
                current_=id;
            }
        }
        pending_.Reset();ordinal_=0;return matched;
    }
    void present(bool verifiedPublication) noexcept {
        selected_.Reset();
        if(verifiedPublication&&!ambiguous_&&current_){
            if(previous_.Get()==current_.Get())selected_=current_;
            previous_=current_;
        }else previous_.Reset();
        pending_.Reset();current_.Reset();ordinal_=0;ambiguous_=false;
    }
    bool ready() const noexcept {return bool(selected_);}
    // Evidence of an exact typed pair, independent of admission or the
    // prior-frame identity. Not a claim of main-depth selection.
    bool currentPairObserved() const noexcept {return bool(current_);}
    // The prior-frame selection is insufficient if a new pair in this
    // interval has already made the scene ambiguous. Check before compose.
    bool currentMatchesSelection() const noexcept {
        return selected_&&current_&&selected_.Get()==current_.Get()&&!ambiguous_;
    }
    bool matches(ID3D11DepthStencilView* v) const noexcept {
        if(!selected_||!v)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
        Identity id;return r&&SUCCEEDED(r.As(&id))&&id.Get()==selected_.Get();
    }
};
// Prior native preflight is a liveness/safety filter, not proof about
// future draws. If a real interval fails to compose, require a fresh
// native-only interval before retrying. Owner-thread only.
// The built-in viewport caller supplies a typed, exact MRT4 identity
// from the synchronous pass classifier. A layout-only S_FALSE before
// seal is not a shifted submission, but the original draw still runs.
// Preserve this structural native input witness independently of
// coverage. Never replace a conflicting identity or accept hard errors.
inline bool retainViewportMotionCandidate(Microsoft::WRL::ComPtr<IUnknown>& target,IUnknown* candidate,
    HRESULT outcome,bool nativePreflight,bool late) noexcept {
    if(!candidate||late||(outcome!=S_OK&&!(nativePreflight&&outcome==S_FALSE))||
       (target&&target.Get()!=candidate))return false;
    target=candidate;
    return true;
}
// Functional viewport GPU capture requires a covered seal at every stage.
// Nonviewport routes (including explicit evaluation-only) are unchanged.
constexpr bool nativeFunctionalCaptureAllowed(bool viewport,bool covered) noexcept {
    return !viewport||covered;
}
// Explicit jitter-only trial: do not reuse a single successful preflight
// as a sustained safety gate. No retry after a shifted interval fails.
// Submissions already executed cannot be rolled back within that frame.
class NativeJitterOnlyGate {
    unsigned nativeFrames_{},shiftedFrames_{};
    bool failed_{};
public:
    static constexpr unsigned required=600;
    bool armed()const noexcept{return !failed_&&nativeFrames_==required&&shiftedFrames_<required;}
    bool completed()const noexcept{return !failed_&&shiftedFrames_==required;}
    bool failed()const noexcept{return failed_;}
    unsigned nativeFrames()const noexcept{return nativeFrames_;}
    unsigned shiftedFrames()const noexcept{return shiftedFrames_;}
    void reset()noexcept{*this={};}
    void present(bool covered,bool submitted,bool refused)noexcept{
        if(failed_||completed())return;
        if(armed()){
            if(!covered||!submitted||refused){failed_=true;return;}
            ++shiftedFrames_;return;
        }
        if(submitted){failed_=true;return;}
        if(!covered||refused){nativeFrames_=0;return;}
        if(nativeFrames_<required)++nativeFrames_;
    }
};
// First hard refusal is sticky for the entire interval. The reason is
// attribution only: no new admission or recovery is based on it.
enum class GeometryFirstRefusal : unsigned {
    none=0, explicitGuard=1, rasterBoundary=2, closedRaster=3,
    opaqueDepthWrite=4, sealedDepthWrite=5, invalidDepthIdentity=6
};
class NativeGeometryFrame {
    GeometryFirstRefusal firstRefusal_{GeometryFirstRefusal::none};
    Microsoft::WRL::ComPtr<IUnknown> depth_;
    // Only unhandled draws on candidate-sized depth surfaces are recorded.
    // Retain canonical identities until the boundary; never infer aliasing
    // from a recycled address. Overflow makes the whole epoch ineligible.
    std::array<Microsoft::WRL::ComPtr<IUnknown>,8> uncovered_{};
    UINT64 submitted_{},nativeWitnesses_{},interval_{};
    UINT width_{},height_{};
    bool missed(IUnknown* id) const noexcept {
        for(const auto& entry:uncovered_)if(entry.Get()==id)return true;
        return false;
    }
    bool begun_{},rejected_{},sealed_{},unjittered_{},viewport_{},viewportClosed_{},viewportCoverageMiss_{};
    bool observationOnly_{},observationMiss_{},diagnostic_{},retiredDepth_{};
    float jitter_[2]{};
public:
    void reset(bool observationOnly=false,bool diagnostic=false) noexcept {firstRefusal_=GeometryFirstRefusal::none;depth_.Reset();for(auto& entry:uncovered_)entry.Reset();submitted_=nativeWitnesses_=interval_=0;width_=height_=0;begun_=rejected_=sealed_=unjittered_=viewport_=viewportClosed_=viewportCoverageMiss_=observationMiss_=false;observationOnly_=observationOnly;diagnostic_=diagnostic;retiredDepth_=false;jitter_[0]=jitter_[1]=0;}
    void reject(GeometryFirstRefusal reason=GeometryFirstRefusal::explicitGuard) noexcept {
        if(!rejected_)firstRefusal_=reason;
        rejected_=true;
    }
    GeometryFirstRefusal firstRefusal() const noexcept {return firstRefusal_;}
    // A selected scene raster boundary must remain admissible for the
    // entire interval. A later safe observation cannot undo a refusal
    // or repair a native draw that has already been forwarded.
    bool requireRasterBoundary(bool safe) noexcept {
        if(!safe)reject(GeometryFirstRefusal::rasterBoundary);
        return !rejected_;
    }
    bool begin(const FC4NativeCombinedGeometry& c,UINT64 interval,UINT w,UINT h) noexcept {
        if(rejected_||sealed_)return false;
        if((observationOnly_||diagnostic_)&&(c.viewportTrial||c.unjitteredEvaluationOnly||c.privateSrComposition)){reject();return false;}
        if(begun_){
            // A repeated begin may reuse the cached jitter only for the
            // exact logical frame and native extent already accepted.
            if(interval_!=interval||width_!=w||height_!=h||
               unjittered_!=(c.unjitteredEvaluationOnly==TRUE)||viewport_!=(c.viewportTrial==TRUE))reject();
            return !rejected_;
        }
        if((c.viewportTrial&&c.unjitteredEvaluationOnly)||(viewportCoverageMiss_&&!c.viewportTrial)){reject();return false;}
        if(!c.begin||!interval||!w||!h||c.begin(c.draw.user,interval,w,h,jitter_)!=S_OK||
           !std::isfinite(jitter_[0])||!std::isfinite(jitter_[1])||
           std::abs(jitter_[0])>.5f||std::abs(jitter_[1])>.5f){reject();return false;}
        unjittered_=c.unjitteredEvaluationOnly==TRUE;viewport_=c.viewportTrial==TRUE;
        if(unjittered_&&(jitter_[0]!=0.f||jitter_[1]!=0.f)){reject();return false;}
        interval_=interval;width_=w;height_=h;begun_=true;return true;
    }
    // A classification miss during an entirely native, nonpublishing
    // viewport preflight is a coverage failure, NOT a failed input join.
    // Keep the miss sticky through Present, even if isolated NGX succeeds.
    // Once sealed, or on a jittered/nonviewport path, preserve hard refusal.
    void viewportClassificationMiss(ID3D11DepthStencilView* view,bool nativePreflight) noexcept {
        if(nativePreflight&&!sealed_&&(!begun_||viewport_)){viewportCoverageMiss_=true;return;}
        uncovered(view);
    }
    // S_FALSE is reserved by the built-in private preflight adapter for
    // an incompatible viewport layout. No draw or state mutation occurred.
    void viewportPreflightRefused(ID3D11DepthStencilView* view,HRESULT hr,bool nativePreflight) noexcept {
        if(hr==S_FALSE)viewportClassificationMiss(view,nativePreflight);
        else uncovered(view);
    }
    // Only the caller's positively checked late pass with no writes to
    // typed temporal inputs may take this path. Native preflight never
    // shifted its raster.
    // Keep the sealed native inputs available for isolated evaluation;
    // a missed viewport still makes the entire interval ineligible to arm.
    void viewportLatePreflightRefused(ID3D11DepthStencilView* view,HRESULT hr,bool nativePreflight) noexcept {
        if(nativePreflight&&hr==S_FALSE&&canViewportLate(view)){
            viewportCoverageMiss_=true;return;
        }
        uncovered(view);
    }
    // Step 3 of the incoming-motion route means depth and motion have
    // been copied into private textures and the adjacent native copy
    // identity has joined. A later native raster submission cannot
    // mutate those private textures. It can still break scene coverage
    // and temporal semantics, so NEVER arm or publish from this miss.
    // This is only for isolated zero-jitter evaluation, not a bypass of
    // hard callback failures, opaque API writes or competing depth pairs.
    bool viewportCapturedRasterMiss(ID3D11DepthStencilView* view,bool nativePreflight,bool inputsIsolated) noexcept {
        if(!nativePreflight||!inputsIsolated||!canViewportLate(view))return false;
        viewportCoverageMiss_=true;return true;
    }
    bool coverageMiss()const noexcept{return viewportCoverageMiss_||observationMiss_;}
    // A native camera witness seals an unshifted snapshot, not full-scene raster coverage.
    bool coverageReady()const noexcept{return ready()&&!unjittered_&&!diagnostic_&&!coverageMiss();}
    // Distinct private result: NEVER a strict covered raster witness.
    bool diagnosticReady()const noexcept{return diagnostic_&&ready()&&!unjittered_&&!viewport_;}
    // Historical seal only, for refusal attribution; never grants readiness.
    bool diagnosticSealObserved()const noexcept{return diagnostic_&&sealed_;}
    void uncovered(ID3D11DepthStencilView* view) noexcept {
        if(rejected_)return;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;
        if(view)view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> id;
        if(!r||FAILED(r.As(&id))||!id){reject(GeometryFirstRefusal::invalidDepthIdentity);return;}
        // Only selected-depth, nonpublishing Stage A invokes this path.
        // A refusal remains sticky for coverage but must not prevent
        // subsequent validate-only callbacks on the same allocation.
        if(diagnostic_){
            // Auxiliary native draws on other depth surfaces are not part
            // of the selected scene raster. They remain untouched and must
            // not poison its partial-raster diagnostic. Actual submissions,
            // late writes and sealing still require the committed identity.
            if(viewportClosed_){reject(GeometryFirstRefusal::closedRaster);return;}
            if(depth_&&id.Get()!=depth_.Get())return;
            observationMiss_=true;return;
        }
        if(observationOnly_){observationMiss_=true;return;}
        if(id.Get()==depth_.Get()){reject();return;}
        if(missed(id.Get()))return;
        for(auto& entry:uncovered_)if(!entry){entry=id;return;}
        reject();
    }
    // Do not commit the main depth identity before a draw actually submits.
    // A skipped auxiliary depth surface is tracked, not treated as a miss
    // on the chosen scene. Never permit a previously uncovered main depth.
    bool canAttempt(ID3D11DepthStencilView* view) noexcept {
        if(rejected_)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;
        if(view)view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> id;
        if(!r||FAILED(r.As(&id))||!id){reject();return false;}
        if(sealed_||(depth_&&depth_.Get()!=id.Get())||missed(id.Get())){
            uncovered(view);return false;
        }
        return true;
    }
    bool admit(ID3D11DepthStencilView* view) noexcept {
        if(!begun_||rejected_||sealed_||!view){reject();return false;}
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(!r||FAILED(r.As(&identity))||!identity||missed(identity.Get())||(depth_&&depth_.Get()!=identity.Get())){reject();return false;}
        depth_=identity;return true;
    }
    // Stack-local ticket for the synchronous adapter callback. Resolve and
    // retain the identity before submission, commit only on success.
    // Not transferable across intervals or reusable after commit.
    class PreparedRaster {
        friend class NativeGeometryFrame;
        Microsoft::WRL::ComPtr<IUnknown> identity_;
        const NativeGeometryFrame* owner_{};
        UINT64 interval_{},count_{};
        bool late_{};
    public:
        PreparedRaster() noexcept=default;
        PreparedRaster(const PreparedRaster&)=delete;
        PreparedRaster& operator=(const PreparedRaster&)=delete;
    };
    bool prepareRaster(ID3D11DepthStencilView* view,bool late,PreparedRaster& ticket) noexcept {
        if(ticket.identity_||!begun_||rejected_||unjittered_||!view||
           (late?(!sealed_||viewportClosed_||!depth_):(sealed_||submitted_==UINT64(-1)))){
            reject();return false;
        }
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> id;
        if(!r||FAILED(r.As(&id))||!id||missed(id.Get())||(depth_&&depth_.Get()!=id.Get())){
            reject();return false;
        }
        ticket.identity_=id;ticket.owner_=this;ticket.interval_=interval_;
        ticket.count_=submitted_;ticket.late_=late;return true;
    }
    bool commitRaster(PreparedRaster& ticket) noexcept {
        auto id=std::move(ticket.identity_);
        if(!id||ticket.owner_!=this||ticket.interval_!=interval_||ticket.count_!=submitted_||
           !begun_||rejected_||unjittered_||
           (ticket.late_?(!sealed_||viewportClosed_||!depth_):(sealed_||submitted_==UINT64(-1)))||
           missed(id.Get())||(depth_&&depth_.Get()!=id.Get())){
            reject();return false;
        }
        if(!ticket.late_){depth_=std::move(id);++submitted_;}
        return true;
    }
    void submitted(bool issued,bool consistent) noexcept {
        if(unjittered_||!issued||!consistent||!begun_||sealed_||!depth_||submitted_==UINT64(-1)){reject();return;}
        ++submitted_;
    }
    // This counts an observed native camera draw, not a jitter submission
    // or an assertion of full-scene shader coverage. No draw is suppressed.
    bool observeNative(ID3D11DepthStencilView* view) noexcept {
        if(!unjittered_||nativeWitnesses_==UINT64(-1)||!admit(view)){reject();return false;}
        ++nativeWitnesses_;return true;
    }
    // After the depth seal, only a separately classified read-only
    // ordinary color-only draw may follow before native composition. Never
    // add a depth/motion witness or reopen a completed interval.
    void closeViewport() noexcept {viewportClosed_=true;}
    bool viewportClosed() const noexcept {return viewportClosed_;}
    bool canViewportLate(ID3D11DepthStencilView* view) const noexcept {
        if(!viewport_||!sealed_||rejected_||viewportClosed_||!view)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        return matchesDepth(r.Get());
    }
    bool canProjectionLate(ID3D11DepthStencilView* view) const noexcept {
        if(viewport_||unjittered_||!sealed_||rejected_||viewportClosed_||!view)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        return matchesDepth(r.Get());
    }
    // Exact canonical identity only. Auxiliary conversions must not consume
    // or poison the already committed main-depth seal.
    bool matchesDepth(ID3D11Resource* r) const noexcept {
        Microsoft::WRL::ComPtr<IUnknown> id;
        return depth_&&r&&SUCCEEDED(r->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))&&id.Get()==depth_.Get();
    }
    // Only a typed clear of the exact retired main DSV, after the caller
    // proves completed native compose AND the adjacent blit. This is not
    // a new raster admission: the seal stays closed, and all other opaque
    // writes/late geometry continue to be refused by their existing guards.
    bool prototypeRetiredDepthClear(ID3D11DepthStencilView* view,UINT flags,bool completedBlit) const noexcept {
        if(!completedBlit||!diagnosticReady()||!viewportClosed_||!view||
           !(flags&D3D11_CLEAR_DEPTH)||(flags&~(D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL)))return false;
        D3D11_DEPTH_STENCIL_VIEW_DESC d{};view->GetDesc(&d);
        if(d.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||d.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||
           d.Texture2D.MipSlice||d.Flags&D3D11_DSV_READ_ONLY_DEPTH||
           ((flags&D3D11_CLEAR_STENCIL)&&(d.Flags&D3D11_DSV_READ_ONLY_STENCIL)))return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        return matchesDepth(r.Get());
    }
    // Record a successful, positively classified retirement in this interval.
    // A closed seal never reopens, and an earlier refusal remains sticky.
    bool notePrototypeRetiredDepth(ID3D11DepthStencilView* view,UINT flags,bool completedBlit) noexcept {
        if(!prototypeRetiredDepthClear(view,flags,completedBlit))return false;
        retiredDepth_=true;return true;
    }
    // Exact retired DSV plus a native stencil-only pass. Require explicitly
    // disabled depth test and zero RTV0 write mask, a single typed BGRA8
    // attachment, no predication, GS/HS/DS, stream output or output UAV.
    // The caller separately checks exact shader pair and completed blit.
    bool prototypeRetiredStencilPass(ID3D11DeviceContext* c,ID3D11DepthStencilView* view) const noexcept {
        using Microsoft::WRL::ComPtr;
        if(!c||!retiredDepth_||!diagnosticReady()||!viewportClosed_||!view)return false;
        ComPtr<ID3D11Resource> depthResource;view->GetResource(depthResource.GetAddressOf());
        if(!matchesDepth(depthResource.Get()))return false;
        ComPtr<ID3D11DepthStencilState> state;c->OMGetDepthStencilState(state.GetAddressOf(),nullptr);
        if(!state)return false;
        D3D11_DEPTH_STENCIL_DESC ds{};state->GetDesc(&ds);
        if(ds.DepthEnable||!ds.StencilEnable)return false;
        ComPtr<ID3D11BlendState> blend;c->OMGetBlendState(blend.GetAddressOf(),nullptr,nullptr);
        if(!blend)return false;
        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);
        if(bd.RenderTarget[0].RenderTargetWriteMask)return false;
        ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> bound;
        c->OMGetRenderTargets(8,raw,bound.GetAddressOf());
        bool clean=bound.Get()==view&&raw[0];
        for(UINT i=0;i<8;++i){
            ComPtr<ID3D11RenderTargetView> rt;rt.Attach(raw[i]);if(!rt)continue;
            D3D11_RENDER_TARGET_VIEW_DESC d{};rt->GetDesc(&d);
            if(i||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
               d.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice)clean=false;
        }
        if(!clean)return false;
        ComPtr<ID3D11Predicate> pred;c->GetPredication(pred.GetAddressOf(),nullptr);
        ComPtr<ID3D11GeometryShader> gs;c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11HullShader> hs;c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11DomainShader> domain;c->DSGetShader(domain.GetAddressOf(),nullptr,nullptr);
        if(pred||gs||hs||domain)return false;
        ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
        for(auto* b:so)if(b){clean=false;b->Release();}
        ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
        if(!clean||!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return false;
        ID3D11UnorderedAccessView* uav[D3D11_1_UAV_SLOT_COUNT]{};
        const UINT n=readOutputUavs(c,device->GetFeatureLevel(),uav);
        for(UINT i=0;i<n;++i)if(uav[i]){clean=false;uav[i]->Release();}
        return clean;
    }
    // Opaque writes after admission can invalidate the submitted jitter.
    // Initial clears and unrelated depth surfaces remain native.
    void opaqueDepthWrite(ID3D11Resource* r) noexcept {
        if(!rejected_&&matchesDepth(r))reject(GeometryFirstRefusal::opaqueDepthWrite);
    }
    // Explicit prototype can observe a native late writer without claiming
    // coverage, ONLY when the route owes a fresh depth copy before compose.
    bool notePrototypeLateDepth(ID3D11DeviceContext* c,ID3D11DepthStencilView* view) noexcept {
        if(!diagnosticReady()||viewportClosed_||!view)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        if(!matchesDepth(r.Get())||!rasterDepthStencilMayWrite(c,view))return false;
        observationMiss_=true;return true;
    }
    // Before native composition, a writable alias of sealed main depth
    // is a late temporal writer even if no geometry classifier admitted it.
    // Ordinary pre-seal geometry and post-compose native draws are unchanged.
    bool observeSealedDepthWrite(ID3D11DeviceContext* c,ID3D11DepthStencilView* view) noexcept {
        if(!ready()||viewportClosed_||!view)return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        if(!matchesDepth(resource.Get())||!rasterDepthStencilMayWrite(c,view))return false;
        reject(GeometryFirstRefusal::sealedDepthWrite);return true;
    }
    // Only a positively validated native conversion candidate may consume
    // the seal. Absent and auxiliary candidates leave the frame untouched.
    bool sealCandidate(const FC4NativeCombinedGeometry& c,UINT64 interval,IUnknown* candidate) noexcept {
        if(!candidate||candidate!=depth_.Get())return false;
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;
        if(FAILED(candidate->QueryInterface(IID_PPV_ARGS(resource.GetAddressOf())))||!resource)return false;
        return seal(c,interval,resource.Get());
    }
    bool seal(const FC4NativeCombinedGeometry& c,UINT64 interval,ID3D11Resource* r) noexcept {
        // Never call the host seal on an incompletely observed frame.
        // Keep inspecting the remaining native draws without claiming
        // that they belong to a sealed/publishable interval.
        if(observationOnly_&&observationMiss_&&!diagnostic_)return false;
        Microsoft::WRL::ComPtr<IUnknown> identity;
        const auto count=unjittered_?nativeWitnesses_:submitted_;
        if(rejected_||!begun_||sealed_||interval_!=interval||unjittered_!=(c.unjitteredEvaluationOnly==TRUE)||viewport_!=(c.viewportTrial==TRUE)||!count||!r||FAILED(r->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))||
           identity.Get()!=depth_.Get()||!c.seal||c.seal(c.draw.user,interval,r,count,jitter_)!=S_OK){reject();return false;}
        sealed_=true;return true;
    }
    bool ready()const noexcept{return sealed_&&!rejected_;}
    bool rejected()const noexcept{return rejected_;}
    const float* jitter()const noexcept{return jitter_;}
};
}
