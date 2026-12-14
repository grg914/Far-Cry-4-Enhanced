#pragma once
#include "latewarp_capture.hpp"
#include "latewarp_fixed_layers.hpp"
#include <array>
#include <cstdint>
namespace fc4direct {
// Diagnostic only. Reuse the RTX-qualified compositor on the actual paired
// pre-HUD scene, NOT a warped scene. Compare private GPU output and CPU
// algebra against the actual native final image. No inferred alpha, no NGX,
// no live publication. Caller owns the query-safe immediate-context boundary.
class LatewarpHudWitness final {
    using Ptr=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
public:
    enum class Status {none,pending,invalid,indeterminate,mismatch,agrees,noHudAgrees};
    struct Report {
        std::uint64_t frame{},pixels{},mismatches{},partialAlpha{},visibleChange{};
        std::array<unsigned char,32> shaderHash{};
        std::array<std::array<unsigned char,32>,LatewarpCapture::MaxHudLayers> layerHashes{};
        std::array<bool,LatewarpCapture::MaxHudLayers> layerPremultiplied{};
        unsigned layers{},contributingMask{};
        bool foreground{},premultiplied{},guidesPrepared{},guidesNative{},gpuSubmitted{},gpuCompared{},preHdrDiagnostic{};
        unsigned guideWidth{},guideHeight{};
        std::uint64_t gpuExpectedMismatch{},gpuNativeMismatch{},gpuAlphaMismatch{};
    };
    bool pending()const noexcept{return bool(owner_);}
    void invalidate() noexcept {foregroundSource_.Reset();foregroundCopy_.Reset();owner_.Reset();for(auto& p:stage_)p.Reset();guides_={};report_={};width_=height_=0;capture_=nullptr;captureEpoch_=0;}
    bool begin(ID3D11DeviceContext* c,const LatewarpCapture& cap,std::uint64_t frame,const FixedWarpLayer* fixed=nullptr) noexcept {
        if(pending()||!c||!cap.ownsPairedFrame(c,frame)||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        const auto layers=cap.hudLayerCount();
        if((!layers&&!cap.hudAbsentCandidate())||layers>LatewarpCapture::MaxHudLayers)return false;
        if(fixed&&(!fixed->coverageVerified||!fixed->texture||fixed->frame!=frame||
                   cap.exactTarget(c,fixed->texture,frame)))return false;
        const unsigned offset=fixed?1u:0u,total=layers+offset;
        const unsigned nativeIndex=total+1,gpuIndex=total+2;
        std::array<ID3D11Texture2D*,LatewarpCapture::MaxHudLayers+3> src{};
        src[0]=cap.before();src[nativeIndex]=cap.after();
        if(fixed)src[1]=fixed->texture;
        for(unsigned i=0;i<layers;++i)src[i+1+offset]=cap.hudLayer(i);
        for(unsigned i=0;i<=nativeIndex;++i){
            if(!src[i])return false;
            for(unsigned j=0;j<i;++j)if(src[i]==src[j])return false;
        }
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());if(!d)return false;
        D3D11_TEXTURE2D_DESC a{};src[0]->GetDesc(&a);
        // One bounded 4K-class diagnostic, not a per-frame CPU readback path.
        if(!a.Width||!a.Height||std::uint64_t(a.Width)*a.Height>uint64_t(3840)*2160)return false;
        for(unsigned i=0;i<=nativeIndex;++i){
            auto* s=src[i];D3D11_TEXTURE2D_DESC b{};s->GetDesc(&b);Microsoft::WRL::ComPtr<ID3D11Device> dev;s->GetDevice(dev.GetAddressOf());
            if(dev.Get()!=d.Get()||b.Width!=a.Width||b.Height!=a.Height||!warpSdrFormat(b.Format)||
               b.ArraySize!=1||b.MipLevels!=1||b.SampleDesc.Count!=1||b.SampleDesc.Quality||b.Usage!=D3D11_USAGE_DEFAULT)return false;
        }
        D3D11_TEXTURE2D_DESC st{};st.Width=a.Width;st.Height=a.Height;st.MipLevels=st.ArraySize=st.SampleDesc.Count=1;
        st.Format=a.Format;st.Usage=D3D11_USAGE_STAGING;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        // Allocate original CPU witness first. GPU refusal must not erase
        // that witness or claim the compositor/guide operation succeeded.
        for(unsigned i=0;i<=nativeIndex;++i){
            D3D11_TEXTURE2D_DESC b{};src[i]->GetDesc(&b);formats_[i]=st.Format=b.Format;
            if(FAILED(d->CreateTexture2D(&st,nullptr,stage_[i].ReleaseAndGetAddressOf()))){invalidate();return false;}
        }
        if(fixed){
            D3D11_TEXTURE2D_DESC desc{};fixed->texture->GetDesc(&desc);
            if(!(desc.BindFlags&D3D11_BIND_SHADER_RESOURCE)){invalidate();return false;}
            desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;desc.MiscFlags=0;
            if(FAILED(d->CreateTexture2D(&desc,nullptr,foregroundCopy_.GetAddressOf()))){invalidate();return false;}
            foregroundSource_=fixed->texture;foregroundPremultiplied_=fixed->premultiplied;
            c->CopyResource(foregroundCopy_.Get(),fixed->texture);
            src[1]=foregroundCopy_.Get();report_.foreground=true;
        }
        report_.guidesPrepared=cap.prepareDisplayGuides(c,frame,guidePass_,guides_);
        if(report_.guidesPrepared){
            D3D11_TEXTURE2D_DESC gd{};guides_.depth->GetDesc(&gd);
            report_.guideWidth=gd.Width;report_.guideHeight=gd.Height;
            report_.guidesNative=guides_.depth.Get()==cap.depth()&&guides_.motion.Get()==cap.motion();
        }
        Ptr composed=src[0];
        formats_[gpuIndex]=st.Format=total?DXGI_FORMAT_R8G8B8A8_UNORM:a.Format;
        bool good=SUCCEEDED(d->CreateTexture2D(&st,nullptr,stage_[gpuIndex].ReleaseAndGetAddressOf()));
        for(unsigned i=0;i<total&&good;++i){
            Ptr next;good=compositePass_.submit(c,composed.Get(),src[i+1],i<offset?foregroundPremultiplied_:cap.layerPremultiplied(i-offset),next)&&bool(next);
            if(good)composed=next;
        }
        if(good){
            report_.gpuSubmitted=true;
            c->CopyResource(stage_[gpuIndex].Get(),composed.Get());
        }else stage_[gpuIndex].Reset();
        for(unsigned i=0;i<=nativeIndex;++i)c->CopyResource(stage_[i].Get(),src[i]);
        owner_=c;width_=a.Width;height_=a.Height;report_.frame=frame;report_.layers=layers;
        capture_=&cap;captureEpoch_=cap.captureEpoch_;
        for(unsigned i=0;i<layers;++i){report_.layerHashes[i]=cap.layerShaderHash(i);report_.layerPremultiplied[i]=cap.layerPremultiplied(i);}
        report_.shaderHash=cap.shaderHash();report_.premultiplied=cap.premultiplied();
        report_.preHdrDiagnostic=!cap.presentationRoute().sdrCandidate();return true;
    }
    // Optional same-frame private qualification; normal diagnostic polling
    // does not grant publication rights. Never dereference a retained pointer.
    Status poll(ID3D11DeviceContext* c,Report& out,LatewarpCapture* qualify=nullptr) noexcept {
        if(!pending())return Status::none;
        if(c!=owner_.Get()){invalidate();return Status::invalid;}
        D3D11_MAPPED_SUBRESOURCE maps[LatewarpCapture::MaxHudLayers+4]{};
        const unsigned offset=report_.foreground?1u:0u,total=report_.layers+offset;
        const unsigned nativeIndex=total+1,gpuIndex=total+2;
        const unsigned required=report_.gpuSubmitted?gpuIndex+1:nativeIndex+1;
        unsigned mapped=0;Status result=Status::pending;
        for(unsigned i=0;i<required;++i){
            const auto hr=c->Map(stage_[i].Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&maps[i]);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING)break;
            if(FAILED(hr)){result=Status::invalid;break;}
            ++mapped;
            if(!maps[i].pData||maps[i].RowPitch<width_*4u){result=Status::invalid;break;}
        }
        if(mapped==required&&result!=Status::invalid){
            report_.gpuCompared=report_.gpuSubmitted;
            for(unsigned y=0;y<height_;++y){
                const auto* scene=static_cast<const unsigned char*>(maps[0].pData)+std::size_t(y)*maps[0].RowPitch;
                const auto* actual=static_cast<const unsigned char*>(maps[nativeIndex].pData)+std::size_t(y)*maps[nativeIndex].RowPitch;
                const auto* gpu=report_.gpuCompared?static_cast<const unsigned char*>(maps[gpuIndex].pData)+std::size_t(y)*maps[gpuIndex].RowPitch:nullptr;
                for(unsigned x=0;x<width_;++x,scene+=4,actual+=4){
                    ++report_.pixels;bool partial=false;unsigned contributors=0;
                    unsigned rgb[]{scene[channel(0,formats_[0])],scene[1],scene[channel(2,formats_[0])]};
                    // Quantize each intermediate to the native UNORM8
                    // destination before the next layer, not just once.
                    for(unsigned i=0;i<total;++i){
                        const auto* ui=static_cast<const unsigned char*>(maps[i+1].pData)+std::size_t(y)*maps[i+1].RowPitch+std::size_t(x)*4;
                        const unsigned a=ui[3];partial|=i>=offset&&a&&a<255;
                        if(a==255)contributors=0; // fully occluded by a later layer
                        const bool premult=i<offset?foregroundPremultiplied_:report_.layerPremultiplied[i-offset];
                        for(unsigned k=0;k<3;++k){
                            const unsigned numerator=unsigned(ui[channel(k,formats_[i+1])])*(premult?255u:a)+rgb[k]*(255u-a);
                            const unsigned value=(numerator+127u)/255u;
                            const unsigned clipped=value>255?255:value;
                            if(a&&clipped!=rgb[k])contributors|=1u<<i;
                            rgb[k]=clipped;
                        }
                    }
                    report_.contributingMask|=contributors;
                    if(partial)++report_.partialAlpha;
                    bool mismatch=false,visible=false,gpuExpectedBad=false,gpuNativeBad=false;
                    for(unsigned k=0;k<3;++k){
                        const unsigned expected=rgb[k];
                        const auto nativeChannel=channel(k,formats_[nativeIndex]);
                        const int diff=int(expected)-int(actual[nativeChannel]);
                        mismatch|=diff<-1||diff>1;
                        if(gpu){const int g=int(gpu[channel(k,formats_[gpuIndex])]);const int e=int(expected)-g,n=int(actual[nativeChannel])-g;gpuExpectedBad|=e<-1||e>1;gpuNativeBad|=n<-1||n>1;}
                        const int change=int(actual[nativeChannel])-int(scene[channel(k,formats_[0])]);visible|=change<-1||change>1;
                    }
                    if(!total){
                        // A no-HUD candidate has no blend/rounding tolerance:
                        // require exact RGBA equality at every native pixel.
                        for(unsigned k=0;k<4;++k){
                            mismatch|=scene[k]!=actual[k];
                            visible|=scene[k]!=actual[k];
                            if(gpu){gpuExpectedBad|=scene[k]!=gpu[k];gpuNativeBad|=actual[k]!=gpu[k];}
                        }
                    }
                    if(mismatch)++report_.mismatches;if(visible)++report_.visibleChange;
                    if(gpu){
                        report_.gpuExpectedMismatch+=gpuExpectedBad;report_.gpuNativeMismatch+=gpuNativeBad;
                        report_.gpuAlphaMismatch+=gpu[3]!=(total?255:scene[3])||gpu[3]!=actual[3];gpu+=4;
                    }
                }
            }
            if(!total){
                result=report_.mismatches||report_.gpuExpectedMismatch||report_.gpuNativeMismatch||report_.gpuAlphaMismatch?
                    Status::mismatch:report_.gpuCompared?Status::noHudAgrees:Status::indeterminate;
            }else if(report_.mismatches||report_.gpuExpectedMismatch||report_.gpuNativeMismatch||report_.gpuAlphaMismatch)
                result=Status::mismatch;
            else result=report_.gpuCompared&&(!report_.layers||report_.partialAlpha)&&
                report_.contributingMask==((1u<<total)-1)&&report_.visibleChange?Status::agrees:Status::indeterminate;
        }
        while(mapped){--mapped;c->Unmap(stage_[mapped].Get(),0);}
        if(result!=Status::pending){
            if(result==Status::noHudAgrees&&report_.guidesPrepared&&qualify&&qualify==capture_)
                qualify->qualifyNoHud(c,report_.frame,captureEpoch_);
            if(result==Status::agrees&&report_.guidesPrepared&&qualify&&qualify==capture_&&qualify->rgbaPublicationCandidate()&&
               qualify->ownsPairedFrame(c,report_.frame)&&qualify->captureEpoch_==captureEpoch_&&
               !qualify->layersVerified_&&qualify->hudLayerCount()==report_.layers){
                qualify->foregroundSource_=foregroundSource_;qualify->foregroundCopy_=foregroundCopy_;
                qualify->foregroundPremultiplied_=foregroundPremultiplied_;qualify->layersVerified_=true;
            }
            out=report_;invalidate();
        }
        return result;
    }
private:
    static constexpr unsigned channel(unsigned k,DXGI_FORMAT f)noexcept{return f==DXGI_FORMAT_B8G8R8A8_UNORM&&(k==0||k==2)?2-k:k;}
    std::array<DXGI_FORMAT,LatewarpCapture::MaxHudLayers+4> formats_{};
    std::array<Ptr,LatewarpCapture::MaxHudLayers+4> stage_;Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    LatewarpDisplayGuides guidePass_;LatewarpDisplayGuidePair guides_;
    LatewarpHudComposite compositePass_;
    Ptr foregroundSource_,foregroundCopy_;bool foregroundPremultiplied_{};
    Report report_{};unsigned width_{},height_{};
    const LatewarpCapture* capture_{};std::uint64_t captureEpoch_{};
};
}
