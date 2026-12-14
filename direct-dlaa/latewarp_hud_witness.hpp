#pragma once
#include "latewarp_capture.hpp"
#include "latewarp_hud_composite.hpp"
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
    enum class Status {none,pending,invalid,indeterminate,mismatch,agrees};
    struct Report {
        std::uint64_t frame{},pixels{},mismatches{},partialAlpha{},visibleChange{};
        std::array<unsigned char,32> shaderHash{};
        bool premultiplied{},guidesPrepared{},guidesNative{},gpuSubmitted{},gpuCompared{};
        unsigned guideWidth{},guideHeight{};
        std::uint64_t gpuExpectedMismatch{},gpuNativeMismatch{},gpuAlphaMismatch{};
    };
    bool pending()const noexcept{return bool(owner_);}
    void invalidate() noexcept {owner_.Reset();for(auto& p:stage_)p.Reset();guides_={};report_={};width_=height_=0;}
    bool begin(ID3D11DeviceContext* c,const LatewarpCapture& cap,std::uint64_t frame) noexcept {
        if(pending()||!c||!cap.pairedFrame(frame)||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        ID3D11Texture2D* src[]{cap.before(),cap.hudSourceCandidate(),cap.after()};
        if(!src[0]||!src[1]||!src[2]||src[0]==src[1]||src[0]==src[2]||src[1]==src[2])return false;
        Microsoft::WRL::ComPtr<ID3D11Device> d;c->GetDevice(d.GetAddressOf());if(!d)return false;
        D3D11_TEXTURE2D_DESC a{};src[0]->GetDesc(&a);
        // One bounded 4K-class diagnostic, not a per-frame CPU readback path.
        if(!a.Width||!a.Height||std::uint64_t(a.Width)*a.Height>uint64_t(3840)*2160)return false;
        for(auto* s:src){
            D3D11_TEXTURE2D_DESC b{};s->GetDesc(&b);Microsoft::WRL::ComPtr<ID3D11Device> dev;s->GetDevice(dev.GetAddressOf());
            if(dev.Get()!=d.Get()||b.Width!=a.Width||b.Height!=a.Height||b.Format!=DXGI_FORMAT_R8G8B8A8_UNORM||
               b.ArraySize!=1||b.MipLevels!=1||b.SampleDesc.Count!=1||b.SampleDesc.Quality||b.Usage!=D3D11_USAGE_DEFAULT)return false;
        }
        D3D11_TEXTURE2D_DESC st{};st.Width=a.Width;st.Height=a.Height;st.MipLevels=st.ArraySize=st.SampleDesc.Count=1;
        st.Format=DXGI_FORMAT_R8G8B8A8_UNORM;st.Usage=D3D11_USAGE_STAGING;st.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        // Allocate original CPU witness first. GPU refusal must not erase
        // that witness or claim the compositor/guide operation succeeded.
        for(unsigned i=0;i<3;++i)if(FAILED(d->CreateTexture2D(&st,nullptr,stage_[i].ReleaseAndGetAddressOf()))){invalidate();return false;}
        report_.guidesPrepared=cap.prepareDisplayGuides(c,frame,guidePass_,guides_);
        if(report_.guidesPrepared){
            D3D11_TEXTURE2D_DESC gd{};guides_.depth->GetDesc(&gd);
            report_.guideWidth=gd.Width;report_.guideHeight=gd.Height;
            report_.guidesNative=guides_.depth.Get()==cap.depth()&&guides_.motion.Get()==cap.motion();
        }
        Ptr composed;
        if(SUCCEEDED(d->CreateTexture2D(&st,nullptr,stage_[3].ReleaseAndGetAddressOf()))&&
           compositePass_.submit(c,src[0],src[1],cap.premultiplied(),composed)&&composed&&
           composed.Get()!=src[0]&&composed.Get()!=src[1]&&composed.Get()!=src[2]){
            report_.gpuSubmitted=true;
            c->CopyResource(stage_[3].Get(),composed.Get());
        }else stage_[3].Reset();
        for(unsigned i=0;i<3;++i)c->CopyResource(stage_[i].Get(),src[i]);
        owner_=c;width_=a.Width;height_=a.Height;report_.frame=frame;report_.shaderHash=cap.shaderHash();report_.premultiplied=cap.premultiplied();return true;
    }
    Status poll(ID3D11DeviceContext* c,Report& out) noexcept {
        if(!pending())return Status::none;
        if(c!=owner_.Get()){invalidate();return Status::invalid;}
        D3D11_MAPPED_SUBRESOURCE maps[4]{};
        const unsigned required=report_.gpuSubmitted?4u:3u;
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
                const auto* ui=static_cast<const unsigned char*>(maps[1].pData)+std::size_t(y)*maps[1].RowPitch;
                const auto* actual=static_cast<const unsigned char*>(maps[2].pData)+std::size_t(y)*maps[2].RowPitch;
                const auto* gpu=report_.gpuCompared?static_cast<const unsigned char*>(maps[3].pData)+std::size_t(y)*maps[3].RowPitch:nullptr;
                for(unsigned x=0;x<width_;++x,scene+=4,ui+=4,actual+=4){
                    ++report_.pixels;const unsigned a=ui[3];
                    if(a&&a<255)++report_.partialAlpha;
                    bool mismatch=false,visible=false,gpuExpectedBad=false,gpuNativeBad=false;
                    for(unsigned k=0;k<3;++k){
                        const unsigned numerator=unsigned(ui[k])*(report_.premultiplied?255u:a)+unsigned(scene[k])*(255u-a);
                        unsigned expected=(numerator+127u)/255u;if(expected>255)expected=255;
                        const int diff=int(expected)-int(actual[k]);
                        mismatch|=diff<-1||diff>1;
                        if(gpu){const int e=int(expected)-int(gpu[k]),n=int(actual[k])-int(gpu[k]);gpuExpectedBad|=e<-1||e>1;gpuNativeBad|=n<-1||n>1;}
                        const int change=int(actual[k])-int(scene[k]);visible|=change<-1||change>1;
                    }
                    if(mismatch)++report_.mismatches;if(visible)++report_.visibleChange;
                    if(gpu){report_.gpuExpectedMismatch+=gpuExpectedBad;report_.gpuNativeMismatch+=gpuNativeBad;report_.gpuAlphaMismatch+=gpu[3]!=255;gpu+=4;}
                }
            }
            result=report_.mismatches?Status::mismatch:(!report_.partialAlpha||!report_.visibleChange?Status::indeterminate:Status::agrees);
        }
        while(mapped){--mapped;c->Unmap(stage_[mapped].Get(),0);}
        if(result!=Status::pending){out=report_;invalidate();}
        return result;
    }
private:
    std::array<Ptr,4> stage_;Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    LatewarpDisplayGuides guidePass_;LatewarpDisplayGuidePair guides_;
    LatewarpHudComposite compositePass_;
    Report report_{};unsigned width_{},height_{};
};
}
