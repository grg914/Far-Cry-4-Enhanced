#pragma once
#include "direct_dlaa_runtime.hpp"
#include "latewarp_capture.hpp"
#include "latewarp_fixed_layers.hpp"
#include "latewarp_query_boundary.hpp"
#include "../private-ngx/latewarp_parameter_contract.hpp"
#include <array>
#include <cmath>
namespace fc4direct {
// A complete D3D11 private dispatch seam for a FUTURE qualified producer.
// The actual game currently supplies no verified independent late pose or
// HUD/guide ABI. Do not call this with the diagnostic camera observation.
// The backend owns SDK retirement; the caller also owns the downstream
// composition, query epoch, full state isolation and same-frame publication.
// The source scene AND guides must already exclude the fixed foreground.
// Adding a second copy on top of an image containing the original creates
// a warped ghost. Unknown foreground coverage always rejects the frame.
enum class Foreground {unknown,absent,separate};
struct WarpSceneProof {
    NativeLatePoseStamp rendered{},late{};
    WarpCameraWords renderedWords{},lateWords{};
    std::uint64_t presentSequence{},generation{};
    Foreground foreground{};
    FixedWarpLayer viewmodel{};
    bool worldOnly{};
};
// Final private SDR publication join. Caller must obtain output completion
// from its actual backend; these checks cannot manufacture that evidence.
struct WarpPublicationStamp {
    std::uint64_t frame{},generation{},queryEpoch{};
};
inline bool beginWarpPublication(ID3D11DeviceContext* c,ID3D11DeviceContext* observed,
    const fc4native::NativeActiveQueries& queries,const LatewarpCapture& cap,
    std::uint64_t frame,WarpPublicationStamp& stamp) noexcept {
    if(stamp.frame||!cap.rgbaPublicationCandidate()||!cap.ownsPairedFrame(c,frame)||!cap.hudReadyForWarp())return false;
    std::uint64_t epoch{};
    if(!latewarpQueryBoundary(c,observed,queries,epoch))return false;
    stamp={frame,cap.captureGeneration(),epoch};return true;
}
inline bool finishWarpPublication(ID3D11DeviceContext* c,ID3D11DeviceContext* observed,
    const fc4native::NativeActiveQueries& queries,LatewarpCapture& cap,
    ID3D11Texture2D* target,ID3D11Texture2D* output,const WarpPublicationStamp& stamp,
    bool outputComplete,LatewarpCapture::DescReader describe) noexcept {
    std::uint64_t epoch{};
    return outputComplete&&stamp.frame&&stamp.generation==cap.captureGeneration()&&
        cap.exactTarget(c,target,stamp.frame)&&latewarpQueryBoundary(c,observed,queries,epoch)&&
        epoch==stamp.queryEpoch&&cap.publishQualified(c,target,output,stamp.frame,describe);
}
class LatewarpPresentPass final {
    using Ptr=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
public:
    bool submit(ID3D11DeviceContext* c,Backend& backend,LatewarpCapture& cap,
                const WarpLiveBoundary& boundary,QualifiedWarpMatrices& m,const WarpSceneProof& scene,Ptr& composed) noexcept {
        if(composed||cap.submitted_||!cap.rgbaPublicationCandidate()||!boundary.verified()||boundary.fp16Qualification||
           boundary.poisonQualification||boundary.synchronousQualification||!cap.ownsPairedFrame(c,boundary.frame)||
           !cap.hudReadyForWarp()||!c||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        if(!scene.worldOnly||scene.generation!=cap.captureGeneration()||
           !nativeLatePoseFresh(scene.rendered,scene.late,boundary.frame,scene.presentSequence))return false;
        auto fixed=scene.viewmodel;
        if(fixed.texture!=cap.foregroundSource_.Get())return false;
        const bool separate=scene.foreground==Foreground::separate;
        if(separate){
            if(!cap.foregroundCopy_||cap.foregroundPremultiplied_!=fixed.premultiplied||!fixed.coverageVerified||fixed.frame!=boundary.frame||!fixed.texture||
               fixed.texture==cap.before()||fixed.texture==cap.after()||fixed.texture==cap.motion()||
               fixed.texture==cap.depth()||cap.exactTarget(c,fixed.texture,boundary.frame))return false;
            for(unsigned i=0;i<cap.hudLayerCount();++i)if(fixed.texture==cap.hudLayer(i))return false;
            fixed.texture=cap.foregroundCopy_.Get();
        }else if(scene.foreground!=Foreground::absent||fixed.texture)return false;
        if(!cap.presentationRoute().sdrCandidate())return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());
        if(!d||d->GetDeviceRemovedReason()!=S_OK)return false;
        D3D11_TEXTURE2D_DESC a{};cap.before()->GetDesc(&a);
        if(!warpMatricesMatchSources(m,scene.renderedWords,scene.lateWords,a.Width,a.Height))return false;
        if(boundary.nativeWithoutSr){
            // Native mode cannot reuse an upscaled capture or a hybrid session.
            D3D11_TEXTURE2D_DESC depth{};cap.depth()->GetDesc(&depth);
            if(depth.Width!=a.Width||depth.Height!=a.Height)return false;
        }
        if(separate){
            D3D11_TEXTURE2D_DESC layer{};fixed.texture->GetDesc(&layer);
            Microsoft::WRL::ComPtr<ID3D11Device> owner;fixed.texture->GetDevice(owner.GetAddressOf());
            if(owner.Get()!=d.Get()||!warpSdrFormat(layer.Format)||layer.Width!=a.Width||layer.Height!=a.Height||
               layer.MipLevels!=1||layer.ArraySize!=1||layer.SampleDesc.Count!=1||
               !(layer.BindFlags&D3D11_BIND_SHADER_RESOURCE))return false;
        }
        if(!backend.prepareLatewarp(c,a.Width,a.Height,boundary))return false;
        LatewarpDisplayGuidePair guides{};
        if(!cap.prepareDisplayGuides(c,boundary.frame,guidePass_,guides))return false;
        D3D11_TEXTURE2D_DESC td{};td.Width=a.Width;td.Height=a.Height;td.ArraySize=td.MipLevels=td.SampleDesc.Count=1;
        td.Format=DXGI_FORMAT_R8G8B8A8_UNORM;td.Usage=D3D11_USAGE_DEFAULT;
        td.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        Ptr ui,warped;Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> u;
        if(FAILED(d->CreateTexture2D(&td,nullptr,ui.GetAddressOf()))||
           FAILED(d->CreateTexture2D(&td,nullptr,warped.GetAddressOf()))||
           FAILED(d->CreateUnorderedAccessView(ui.Get(),nullptr,u.GetAddressOf())))return false;
        // T52 demonstrated transparent NGX UI + separate external HUD.
        const FLOAT clear[4]{};c->ClearUnorderedAccessViewFloat(u.Get(),clear);
        fc4warp::Inputs<ID3D11Texture2D> in{cap.before(),ui.Get(),guides.depth.Get(),guides.motion.Get(),warped.Get(),
            m.targetView.data(),m.targetProjection.data(),m.renderedView.data(),m.renderedProjection.data(),
            a.Width,a.Height,boundary.frame,fc4warp::DepthConvention::reverseZ};
        if(!backend.evaluateLatewarp(c,in,boundary)||d->GetDeviceRemovedReason()!=S_OK)return false;
        if(!separate&&!cap.hudLayerCount()){cap.submitted_=composed=warped;return true;}
        std::array<FixedWarpLayer,4> hud{};
        for(unsigned i=0;i<cap.hudLayerCount();++i)
            hud[i]={cap.hudLayer(i),boundary.frame,cap.layerPremultiplied(i),true};
        if(!layers_.submit(c,warped.Get(),boundary.frame,false,separate,fixed,hud,cap.hudLayerCount(),composed))return false;
        cap.submitted_=composed;return true;
        // Return only a submitted private output. Never write back here.
        // Actual output completeness and current query/target identity
        // must be established before publishQualified.
    }
private:
    LatewarpDisplayGuides guidePass_;LatewarpFixedLayers layers_;
};
}
