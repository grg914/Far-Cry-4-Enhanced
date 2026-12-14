#pragma once
// Same-frame, read-only capture for future Frame Warp. No inferred UI alpha,
// no generated camera or NGX call. A candidate is not a HUD-less proof.
#include "latewarp_display_guides.hpp"
#include "latewarp_historical_join.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <array>
#include <cmath>
namespace fc4direct {
inline constexpr GUID kWarpTailShaderTag={0x1d4967a3,0x052b,0x40ae,{0x97,0xb1,0x6d,0x0f,0x43,0xe2,0x9c,0x14}};
// Historical FC4 roles from audit/dunia-3dmigoto-original-map.json.
// Exact shader identity is NOT evidence of HUD-only pixels.
inline constexpr GUID kWarpHudVertexTag={0x77eac37f,0x274d,0x43bb,{0x9a,0x27,0x54,0x91,0x69,0x3b,0x6c,0x2e}};
inline constexpr unsigned char kWarpHudVertexHashes[4][32]={
    {0x1e,0x1c,0xd5,0x47,0xb3,0x1d,0x29,0x4b,0xdb,0x11,0x5f,0x86,0x04,0x17,0x48,0x2a,0x04,0x60,0xc9,0x86,0x55,0x88,0x8c,0x44,0xb4,0xde,0x39,0xa3,0x13,0x8d,0x2f,0xe4}, // crosshair_map_icons
    {0x8b,0x65,0x2c,0xdc,0x80,0x03,0x15,0x7c,0x26,0x25,0x94,0x41,0x1f,0x6c,0xac,0xbe,0x38,0x03,0xb6,0x53,0xa5,0xc0,0xf2,0xfe,0x7f,0xdd,0x1e,0x3a,0xaa,0xaa,0x39,0x25}, // weapon_sight
    {0x85,0x97,0x68,0x17,0x14,0xc8,0xc2,0x0d,0xe6,0xf5,0x14,0x9c,0xd0,0x41,0x2a,0xe4,0x5f,0xf4,0xb1,0xdc,0x42,0x16,0x51,0x18,0x6d,0x03,0x13,0x8a,0x7d,0x03,0x28,0xf4}, // bow_sight
    {0x6e,0x13,0x37,0x5b,0xc3,0xf5,0x9c,0xbd,0xf9,0xec,0xb2,0xe8,0x7d,0x8f,0x00,0x66,0x95,0x61,0xb2,0x5e,0x56,0xc7,0xf4,0x91,0x0e,0xc4,0x02,0x67,0xe1,0x7d,0xc9,0x55}, // hud_laser
};
inline constexpr unsigned kWarpHudVertexBytes[4]={1808,6364,6780,3244};
inline unsigned warpHudVertexRole(const unsigned char* digest,std::size_t bytes) noexcept {
    if(!digest)return 0;
    for(unsigned i=0;i<4;++i){
        if(bytes!=kWarpHudVertexBytes[i])continue;
        bool equal=true;for(unsigned j=0;j<32;++j)if(digest[j]!=kWarpHudVertexHashes[i][j]){equal=false;break;}
        if(equal)return 1u<<i;
    }
    return 0;
}
// This is the original game's SDR backbuffer BEFORE final grading,
// counter and DX12 transfer. Native HDR reconstruction consumes a separate
// scene/compose pair and is not qualified by an SDR witness.
struct WarpPresentationRoute {
    bool dx12{},hdrRequested{},finalPost{},hdrCaptureActive{};
    constexpr bool sdrCandidate()const noexcept {
        return !(dx12&&hdrRequested)&&!hdrCaptureActive;
    }
    constexpr bool same(const WarpPresentationRoute& b)const noexcept {
        return dx12==b.dx12&&hdrRequested==b.hdrRequested&&finalPost==b.finalPost&&hdrCaptureActive==b.hdrCaptureActive;
    }
};
inline constexpr bool warpSdrFormat(DXGI_FORMAT f)noexcept {
    return f==DXGI_FORMAT_R8G8B8A8_UNORM||f==DXGI_FORMAT_B8G8R8A8_UNORM;
}
// The native weapon/near-camera route is not established by the FOV
// resource list or the sight shaders. Restricted viewport depth is a
// useful candidate only, including under reversed-Z. No threshold or
// direction of depth alone is interpreted as foreground pixel ownership.
inline bool warpRestrictedDepthViewport(const D3D11_VIEWPORT* v,UINT n) noexcept {
    if(!v||!n||n>D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE)return false;
    for(UINT i=0;i<n;++i){
        const auto& p=v[i];
        if(std::isfinite(p.Width)&&std::isfinite(p.Height)&&p.Width>0&&p.Height>0&&
           std::isfinite(p.MinDepth)&&std::isfinite(p.MaxDepth)&&p.MinDepth>=0&&p.MaxDepth<=1&&
           p.MinDepth<p.MaxDepth&&(p.MinDepth>0||p.MaxDepth<1))return true;
    }
    return false;
}
class LatewarpCapture final {
    using Texture=ID3D11Texture2D;
    using Ptr=Microsoft::WRL::ComPtr<Texture>;
public:
    using DescReader=void(*)(Texture*,D3D11_TEXTURE2D_DESC*) noexcept;
    enum class State {empty,candidate,ambiguous,paired};
    enum class Seam {compose,engineEnlarge,finalBlit};
    static constexpr unsigned MaxHudLayers=4;
    struct TailBlendEvidence {unsigned draws{},straight{},premultiplied{},other{};};
    void invalidate() noexcept {
        foregroundSource_.Reset();foregroundCopy_.Reset();submitted_.Reset();
        layersVerified_=foregroundPremultiplied_=false;
        identity_.Reset();owner_.Reset();state_=State::empty;tailDraws_=capturedLayers_=0;
        opaque_=published_=noHudQualified_=diagnosticOnly_=false;clearHudProducers();sourceRoles_=directRoles_=0;tailBlend_={};
        for(auto& l:layers_){l.hash.fill(0);l.premultiplied=false;}
    }
    void release() noexcept {invalidate();before_.Reset();after_.Reset();depth_.Reset();motion_.Reset();for(auto& l:layers_)l.texture.Reset();}
    State state()const noexcept{return state_;}
    bool pairedFrame(std::uint64_t frame)const noexcept{return frame&&state_==State::paired&&frame_==frame;}
    std::uint64_t captureGeneration()const noexcept{return captureEpoch_;}
    bool ownsPairedFrame(ID3D11DeviceContext* c,std::uint64_t frame)const noexcept {
        return pairedFrame(frame)&&!published_&&c&&owner_.Get()==c&&thread_==GetCurrentThreadId();
    }
    bool exactTarget(ID3D11DeviceContext* c,Texture* target,std::uint64_t frame)const noexcept {
        return ownsPairedFrame(c,frame)&&target&&identity_.Get()==target;
    }
    // Called ONLY after qualified same-frame output/HUD validation and
    // isolated query-safe state. Never copies a stale or aliased surface.
    // No runtime caller currently establishes those qualifications.
    bool publishQualified(ID3D11DeviceContext* c,Texture* target,Texture* output,
                          std::uint64_t frame,DescReader describe) noexcept {
        if(!rgbaPublicationCandidate()||!exactTarget(c,target,frame)||!output||output!=submitted_.Get()||!describe||output==target||
           output==before_.Get()||output==after_.Get()||output==depth_.Get()||
           output==motion_.Get()||!hudReadyForWarp())return false;
        for(unsigned i=0;i<hudLayerCount();++i)if(output==layers_[i].texture.Get())return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK||!belongs(output,d.Get()))return false;
        Microsoft::WRL::ComPtr<ID3D11Predicate> pred;BOOL value=FALSE;c->GetPredication(pred.GetAddressOf(),&value);
        if(pred)return false;
        D3D11_TEXTURE2D_DESC a{},b{};describe(target,&a);output->GetDesc(&b);
        if(!valid(a)||!valid(b)||a.Width!=b.Width||a.Height!=b.Height||
           a.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||a.Format!=b.Format||
           !(b.BindFlags&D3D11_BIND_UNORDERED_ACCESS))return false;
        // Require a clean OM at this final private boundary; never unbind
        // game targets as a side effect of the publication primitive.
        ID3D11RenderTargetView* views[8]{};Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
        c->OMGetRenderTargets(8,views,depth.GetAddressOf());bool bound=bool(depth);
        for(auto* v:views)if(v){bound=true;v->Release();}
        if(bound)return false;
        c->CopyResource(target,output);published_=true;
        return d->GetDeviceRemovedReason()==S_OK;
    }
    Texture* before()const noexcept{return state_==State::paired?before_.Get():nullptr;}
    Texture* after()const noexcept{return state_==State::paired?after_.Get():nullptr;}
    Texture* depth()const noexcept{return state_==State::paired?depth_.Get():nullptr;}
    Texture* motion()const noexcept{return state_==State::paired?motion_.Get():nullptr;}
    // This join is usable only while the original paired capture is current.
    // Caller must retire any submitted work before the capture is reused.
    bool prepareDisplayGuides(ID3D11DeviceContext* c,std::uint64_t frame,LatewarpDisplayGuides& pass,
                              LatewarpDisplayGuidePair& out)const noexcept {
        if(!pairedFrame(frame)||!before_||!c||owner_.Get()!=c||thread_!=GetCurrentThreadId())return false;
        D3D11_TEXTURE2D_DESC d{};before_->GetDesc(&d);
        return pass.submit(c,depth_.Get(),motion_.Get(),d.Width,d.Height,frame,out);
    }
    Seam seam()const noexcept{return seam_;}
    WarpPresentationRoute presentationRoute()const noexcept{return presentationRoute_;}
    unsigned tailDraws()const noexcept{return tailDraws_;}
    const std::array<TailBlendEvidence,3>& tailBlendEvidence()const noexcept{return tailBlend_;}
    DXGI_FORMAT format()const noexcept{return format_;}
    bool diagnosticOnly()const noexcept{return diagnosticOnly_;}
    bool rgbaPublicationCandidate()const noexcept{return state_==State::paired&&!diagnosticOnly_&&presentationRoute_.sdrCandidate()&&format_==DXGI_FORMAT_R8G8B8A8_UNORM;}
    bool tailOpaque()const noexcept{return opaque_;}
    // All target-writing tail draws must qualify individually. Preserve
    // source snapshots in draw order; repeated use of the same original
    // texture is not permission to reuse its previous snapshot.
    unsigned hudLayerCount()const noexcept {
        return state_==State::paired&&!opaque_&&tailDraws_&&tailDraws_==capturedLayers_?capturedLayers_:0;
    }
    // Distinguish no observed writes from a rejected/incomplete layer list.
    // Only the exact pixel witness can establish unchanged native pixels.
    bool hudAbsentCandidate()const noexcept {
        return state_==State::paired&&!opaque_&&!tailDraws_&&!capturedLayers_;
    }
    // Zero layers are accepted only after the exact same-capture RGBA witness.
    bool hudAbsentQualified()const noexcept {return hudAbsentCandidate()&&noHudQualified_;}
    bool hudReadyForWarp()const noexcept {
        return hudAbsentQualified()||(layersVerified_&&(hudLayerCount()||(foregroundCopy_&&hudAbsentCandidate())));
    }
    Texture* hudLayer(unsigned i)const noexcept{return i<hudLayerCount()?layers_[i].texture.Get():nullptr;}
    bool layerPremultiplied(unsigned i)const noexcept{return i<hudLayerCount()&&layers_[i].premultiplied;}
    const std::array<unsigned char,32>& layerShaderHash(unsigned i)const noexcept {
        static constexpr std::array<unsigned char,32> empty{};
        return i<hudLayerCount()?layers_[i].hash:empty;
    }
    // Compatibility accessor: never present the first of several layers as
    // the complete HUD. All callers processing multiple layers use hudLayer.
    Texture* hudSourceCandidate()const noexcept {return hudLayerCount()==1?hudLayer(0):nullptr;}
    bool premultiplied()const noexcept{return layerPremultiplied(0);}
    const std::array<unsigned char,32>& shaderHash()const noexcept{return layerShaderHash(0);}
    unsigned sourceHudRoleLeads()const noexcept{return hudLayerCount()?sourceRoles_:0;}
    unsigned directHudRoleLeads()const noexcept{return state_==State::paired?directRoles_:0;}
    // Exact resource join for historical depth-inactive HUD shader roles,
    // including draws preceding scene composition. Candidate metadata only.
    void noteHudProducer(ID3D11DeviceContext* c,std::uint64_t frame,unsigned role,DescReader describe) noexcept {
        if(!c||!frame||!describe||(role!=0&&role!=1&&role!=2&&role!=4&&role!=8)||
           c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return;
        if(hudFrame_!=frame){clearHudProducers();hudFrame_=frame;hudOwner_=c;hudThread_=GetCurrentThreadId();}
        if(hudOwner_.Get()!=c||hudThread_!=GetCurrentThreadId()){clearHudProducers();return;}
        if(!role){
            bool tracked=false;for(const auto& p:hudProducers_)tracked|=bool(p.texture);
            if(!tracked)return;
        }
        ID3D11RenderTargetView* views[8]{};Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
        c->OMGetRenderTargets(8,views,dsv.GetAddressOf());
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rtv;unsigned count=0;
        for(unsigned i=0;i<8;++i)if(views[i]){++count;if(!i)rtv=views[i];}
        // Any unclassified draw, including a depth-bound sight draw or MRT,
        // may overwrite the same texture. Do not keep a stale HUD-role join.
        const auto releaseAndInvalidate=[&]() noexcept {
            for(auto*& v:views)if(v){
                Microsoft::WRL::ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
                for(auto& p:hudProducers_)if(p.texture.Get()==r.Get())p={};
                v->Release();v=nullptr;
            }
        };
        if(!role||count!=1||!rtv||dsv){releaseAndInvalidate();return;}
        D3D11_RENDER_TARGET_VIEW_DESC rv{};rtv->GetDesc(&rv);
        if(!warpSdrFormat(rv.Format)||rv.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||rv.Texture2D.MipSlice){releaseAndInvalidate();return;}
        Microsoft::WRL::ComPtr<ID3D11Resource> res;Ptr tex;rtv->GetResource(res.GetAddressOf());
        if(!res||FAILED(res.As(&tex))){releaseAndInvalidate();return;}
        D3D11_TEXTURE2D_DESC td{};describe(tex.Get(),&td);
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!valid(td)||td.Format!=rv.Format||!d||!belongs(tex.Get(),d.Get())){releaseAndInvalidate();return;}
        for(auto* v:views)if(v)v->Release();
        if(state_==State::candidate&&frame_==frame&&identity_.Get()==tex.Get())directRoles_|=role;
        for(auto& p:hudProducers_)if(p.texture.Get()==tex.Get()){p.roles|=role;return;}
        for(auto& p:hudProducers_)if(!p.texture){p.texture=tex;p.roles=role;return;}
    }
    void noteOpaque() noexcept {if(state_==State::candidate)opaque_=true;clearHudProducers();sourceRoles_=directRoles_=0;}
    void noteWrite(ID3D11Resource* r) noexcept {
        if(state_==State::candidate&&r==identity_.Get())opaque_=true;
        for(auto& p:hudProducers_)if(p.texture.Get()==r)p={};
    }
    void noteDraw(ID3D11DeviceContext* c,bool fullscreenLike,DescReader describe) noexcept {
        if(state_!=State::candidate||!c||!describe||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return;
        if(owner_.Get()!=c||thread_!=GetCurrentThreadId()){opaque_=true;return;}
        ID3D11RenderTargetView* views[8]{};
        Microsoft::WRL::ComPtr<ID3D11DepthStencilView> dsv;
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> backView;
        c->OMGetRenderTargets(8,views,dsv.GetAddressOf());
        unsigned bound=0,slot=8;
        for(unsigned i=0;i<8;++i)if(views[i]){
            ++bound;Microsoft::WRL::ComPtr<ID3D11Resource> res;views[i]->GetResource(res.GetAddressOf());
            if(res.Get()==identity_.Get()){slot=i;backView=views[i];}views[i]->Release();
        }
        if(slot==8)return;
        if(tailDraws_!=0xffffffffu)++tailDraws_;
        // Metadata only, including draws beyond the layer budget.
        Microsoft::WRL::ComPtr<ID3D11PixelShader> tailPs;c->PSGetShader(tailPs.GetAddressOf(),nullptr,nullptr);
        unsigned char digest[32]{};UINT digestSize=sizeof(digest);
        const auto role=tailPs&&SUCCEEDED(tailPs->GetPrivateData(kWarpTailShaderTag,&digestSize,digest))&&digestSize==sizeof(digest)?
            historicalTailRole(digest):HistoricalTailRole::unknown;
        auto& evidence=tailBlend_[role==HistoricalTailRole::tailA?0:role==HistoricalTailRole::tailB?1:2];
        if(evidence.draws!=0xffffffffu){
            ++evidence.draws;
            Microsoft::WRL::ComPtr<ID3D11BlendState> blend;FLOAT factors[4]{};UINT mask=0;
            c->OMGetBlendState(blend.GetAddressOf(),factors,&mask);
            D3D11_BLEND_DESC bd{};if(blend)blend->GetDesc(&bd);
            const auto& effective=bd.RenderTarget[bd.IndependentBlendEnable?slot:0];
            const bool over=blend&&(mask&1u)&&!bd.AlphaToCoverageEnable&&effective.BlendEnable&&
                effective.BlendOp==D3D11_BLEND_OP_ADD&&effective.DestBlend==D3D11_BLEND_INV_SRC_ALPHA&&
                (effective.RenderTargetWriteMask&7u)==7u;
            if(over&&effective.SrcBlend==D3D11_BLEND_SRC_ALPHA)++evidence.straight;
            else if(over&&effective.SrcBlend==D3D11_BLEND_ONE)++evidence.premultiplied;
            else ++evidence.other;
        }
        if(tailDraws_>MaxHudLayers||capturedLayers_!=tailDraws_-1||opaque_||
           !fullscreenLike||bound!=1||slot!=0||dsv)return;
        auto& layer=layers_[capturedLayers_];
        D3D11_RENDER_TARGET_VIEW_DESC rv{};backView->GetDesc(&rv);
        if(!warpSdrFormat(rv.Format)||rv.Format!=format_||rv.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||rv.Texture2D.MipSlice)return;
        D3D11_TEXTURE2D_DESC dst{};describe(identity_.Get(),&dst);
        UINT n=0;c->RSGetViewports(&n,nullptr);if(n!=1)return;
        D3D11_VIEWPORT vp{};c->RSGetViewports(&n,&vp);
        if(vp.TopLeftX!=0.f||vp.TopLeftY!=0.f||vp.Width!=float(dst.Width)||vp.Height!=float(dst.Height))return;
        Microsoft::WRL::ComPtr<ID3D11BlendState> blend;FLOAT factors[4]{};UINT mask=0;
        c->OMGetBlendState(blend.GetAddressOf(),factors,&mask);if(!blend||!(mask&1u))return;
        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);const auto& b=bd.RenderTarget[0];
        if(bd.AlphaToCoverageEnable||!b.BlendEnable||b.BlendOp!=D3D11_BLEND_OP_ADD||
           (b.SrcBlend!=D3D11_BLEND_ONE&&b.SrcBlend!=D3D11_BLEND_SRC_ALPHA)||b.DestBlend!=D3D11_BLEND_INV_SRC_ALPHA||
           (b.RenderTargetWriteMask&7u)!=7u)return;
        ID3D11ShaderResourceView* inputs[D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT]{};
        c->PSGetShaderResources(0,D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT,inputs);
        unsigned count=0;Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> source;
        for(unsigned i=0;i<D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT;++i)if(inputs[i]){
            ++count;if(i==0)source=inputs[i];inputs[i]->Release();
        }
        if(count!=1||!source)return;
        D3D11_SHADER_RESOURCE_VIEW_DESC sv{};source->GetDesc(&sv);
        if(!warpSdrFormat(sv.Format)||sv.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           sv.Texture2D.MostDetailedMip||sv.Texture2D.MipLevels!=1)return;
        Microsoft::WRL::ComPtr<ID3D11Resource> res;Ptr tex;source->GetResource(res.GetAddressOf());
        if(!res||res.Get()==identity_.Get()||FAILED(res.As(&tex)))return;
        D3D11_TEXTURE2D_DESC src{};describe(tex.Get(),&src);
        Microsoft::WRL::ComPtr<ID3D11Device> dev;c->GetDevice(dev.GetAddressOf());
        if(!valid(src)||src.Format!=sv.Format||!warpSdrFormat(dst.Format)||src.Width!=dst.Width||src.Height!=dst.Height||
           std::uint64_t(src.Width)*src.Height>std::uint64_t(3840)*2160||
           !dev||!belongs(tex.Get(),dev.Get())||!allocate(dev.Get(),src,layer.texture))return;
        c->CopyResource(layer.texture.Get(),tex.Get());++capturedLayers_;
        if(hudFrame_==frame_&&hudOwner_.Get()==c&&hudThread_==GetCurrentThreadId())
            for(const auto& p:hudProducers_)if(p.texture.Get()==tex.Get())sourceRoles_|=p.roles;
        layer.premultiplied=b.SrcBlend==D3D11_BLEND_ONE;
        Microsoft::WRL::ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        UINT bytes=UINT(layer.hash.size());
        if(!ps||FAILED(ps->GetPrivateData(kWarpTailShaderTag,&bytes,layer.hash.data()))||bytes!=layer.hash.size())layer.hash.fill(0);
    }
    bool capture(ID3D11DeviceContext* c,Texture* scene,Texture* backbuffer,Texture* depth,Texture* motion,
                 std::uint64_t frame,Seam seam,DescReader describe,WarpPresentationRoute route={},bool diagnosticOnly=false) noexcept {
        if(state_!=State::empty){identity_.Reset();state_=State::ambiguous;return false;}
        if((!route.sdrCandidate()&&!diagnosticOnly)||!c||!scene||scene!=backbuffer||!depth||!motion||!describe||scene==depth||scene==motion||depth==motion)return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;
        c->GetDevice(d.GetAddressOf());
        if(!d||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
           !belongs(scene,d.Get())||!belongs(depth,d.Get())||!belongs(motion,d.Get()))return false;
        D3D11_TEXTURE2D_DESC a{},b{},m{};
        describe(scene,&a);describe(depth,&b);describe(motion,&m);
        if(!valid(a)||!valid(b)||!valid(m)||!warpSdrFormat(a.Format)||
           b.Format!=DXGI_FORMAT_R32_FLOAT||m.Format!=DXGI_FORMAT_R16G16_FLOAT||
           b.Width!=m.Width||b.Height!=m.Height||b.Width>a.Width||b.Height>a.Height)return false;
        if(!allocate(d.Get(),a,before_)||!allocate(d.Get(),a,after_)||
           !allocate(d.Get(),b,depth_)||!allocate(d.Get(),m,motion_))return false;
        c->CopyResource(before_.Get(),scene);
        c->CopyResource(depth_.Get(),depth);c->CopyResource(motion_.Get(),motion);
        ++captureEpoch_;noHudQualified_=false;
        identity_=scene;owner_=c;thread_=GetCurrentThreadId();frame_=frame;seam_=seam;format_=a.Format;diagnosticOnly_=diagnosticOnly||!route.sdrCandidate();presentationRoute_=route;state_=State::candidate;return true;
    }
    bool finish(ID3D11DeviceContext* c,Texture* backbuffer,std::uint64_t frame,DescReader describe,WarpPresentationRoute route={}) noexcept {
        if((!route.sdrCandidate()&&!diagnosticOnly_)||!presentationRoute_.same(route)||state_!=State::candidate||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||!describe||!backbuffer||backbuffer!=identity_.Get()||frame!=frame_||owner_.Get()!=c||thread_!=GetCurrentThreadId()){
            invalidate();return false;
        }
        D3D11_TEXTURE2D_DESC a{},b{};describe(backbuffer,&a);after_->GetDesc(&b);
        if(!valid(a)||a.Width!=b.Width||a.Height!=b.Height||a.Format!=b.Format){invalidate();return false;}
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||!belongs(backbuffer,d.Get())||!belongs(after_.Get(),d.Get())){invalidate();return false;}
        c->CopyResource(after_.Get(),backbuffer);state_=State::paired;return true;
    }
private:
    friend class LatewarpHudWitness;
    friend class LatewarpPresentPass;
    // Pin both identity and pixels. The game may reuse a source texture
    // between witness submission and the private dispatch.
    Ptr foregroundSource_,foregroundCopy_,submitted_;
    bool layersVerified_{},foregroundPremultiplied_{};
    // Only the completed pixel witness can mark this particular capture.
    void qualifyNoHud(ID3D11DeviceContext* c,std::uint64_t frame,std::uint64_t epoch)noexcept {
        if(rgbaPublicationCandidate()&&ownsPairedFrame(c,frame)&&captureEpoch_==epoch&&hudAbsentCandidate())noHudQualified_=true;
    }
    std::uint64_t captureEpoch_{};bool noHudQualified_{};
    struct HudProducer {Ptr texture;unsigned roles{};};
    std::array<HudProducer,8> hudProducers_{};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> hudOwner_;
    std::uint64_t hudFrame_{};DWORD hudThread_{};unsigned sourceRoles_{},directRoles_{};
    void clearHudProducers() noexcept {for(auto& p:hudProducers_)p={};hudOwner_.Reset();hudFrame_=0;hudThread_=0;}
    static bool belongs(Texture* t,ID3D11Device* d) noexcept {
        Microsoft::WRL::ComPtr<ID3D11Device> owner;t->GetDevice(owner.GetAddressOf());return owner.Get()==d;
    }
    static bool valid(const D3D11_TEXTURE2D_DESC& d) noexcept {
        return d.Width&&d.Height&&d.Width<=16384&&d.Height<=16384&&d.MipLevels==1&&d.ArraySize==1&&
            d.SampleDesc.Count==1&&!d.SampleDesc.Quality&&d.Usage==D3D11_USAGE_DEFAULT;
    }
    static bool allocate(ID3D11Device* d,const D3D11_TEXTURE2D_DESC& source,Ptr& p) noexcept {
        if(p){D3D11_TEXTURE2D_DESC a{};p->GetDesc(&a);
            if(belongs(p.Get(),d)&&a.Width==source.Width&&a.Height==source.Height&&a.Format==source.Format)return true;
            p.Reset();}
        D3D11_TEXTURE2D_DESC a{};a.Width=source.Width;a.Height=source.Height;a.Format=source.Format;
        a.MipLevels=a.ArraySize=a.SampleDesc.Count=1;a.Usage=D3D11_USAGE_DEFAULT;a.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        return SUCCEEDED(d->CreateTexture2D(&a,nullptr,p.GetAddressOf()));
    }
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;DWORD thread_{};
    struct HudLayer {Ptr texture;std::array<unsigned char,32> hash{};bool premultiplied{};};
    std::array<HudLayer,MaxHudLayers> layers_{};
    std::array<TailBlendEvidence,3> tailBlend_{};DXGI_FORMAT format_{DXGI_FORMAT_UNKNOWN};
    Ptr identity_,before_,after_,depth_,motion_;unsigned tailDraws_{},capturedLayers_{};bool opaque_{},published_{},diagnosticOnly_{};std::uint64_t frame_{};Seam seam_{};WarpPresentationRoute presentationRoute_{};State state_{};
};
}
