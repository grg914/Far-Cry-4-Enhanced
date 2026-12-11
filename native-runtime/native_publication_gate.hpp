#pragma once
#include <d3d11.h>
#include <dxgi.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <utility>
#include "../src/render_geometry.hpp"
namespace fc4native {
// A successful canonical device mismatch proves an alternate Present cannot
// be a boundary of this D3D11 context. Unknown identities remain conservative.
inline bool independentPresentDevice(IDXGISwapChain* chain,ID3D11Device* expected) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!chain||!expected)return false;
    ComPtr<ID3D11Device> device;ComPtr<IUnknown> actual,wanted;
    return SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(device.GetAddressOf())))&&device&&
        SUCCEEDED(device.As(&actual))&&SUCCEEDED(expected->QueryInterface(IID_PPV_ARGS(wanted.GetAddressOf())))&&
        actual&&wanted&&actual.Get()!=wanted.Get();
}
// Only terminal device failures; ordinary presentation interruptions are
// not a reason to permanently poison a session.
inline bool terminalDeviceFailure(HRESULT hr) noexcept {
    return hr==DXGI_ERROR_DEVICE_REMOVED||hr==DXGI_ERROR_DEVICE_RESET||
        hr==DXGI_ERROR_DEVICE_HUNG||hr==DXGI_ERROR_DRIVER_INTERNAL_ERROR;
}
// Used only on a terminal failure, never as another per-frame COM query.
// Unknown identity does not prove that a different chain lost our device.
inline bool samePresentDevice(IDXGISwapChain* chain,ID3D11Device* expected) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!chain||!expected)return false;
    ComPtr<ID3D11Device> device;ComPtr<IUnknown> actual,wanted;
    return SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(device.GetAddressOf())))&&device&&
        SUCCEEDED(device.As(&actual))&&SUCCEEDED(expected->QueryInterface(IID_PPV_ARGS(wanted.GetAddressOf())))&&
        actual&&wanted&&actual.Get()==wanted.Get();
}
// In the explicit private trial, a positively distinct same-device
// swapchain/backbuffer on the selected owner is not the selected frame
// boundary. Only ordinary or TEST calls qualify; caller must still forward
// and check the real HRESULT before retaining the interval.
inline bool privateAlternatePresent(IDXGISwapChain* chain,IDXGISwapChain* selected,
    ID3D11Device* expected,UINT flags,bool owner) noexcept {
    using Microsoft::WRL::ComPtr;
    if(!owner||!chain||!selected||chain==selected||!expected||
       (flags!=0&&flags!=DXGI_PRESENT_TEST))return false;
    ComPtr<IUnknown> a,b,wanted,actual,selectedDevice,backA,backB;
    ComPtr<ID3D11Device> da,db;
    ComPtr<ID3D11Texture2D> ta,tb;
    return SUCCEEDED(chain->QueryInterface(IID_PPV_ARGS(a.GetAddressOf())))&&
        SUCCEEDED(selected->QueryInterface(IID_PPV_ARGS(b.GetAddressOf())))&&a&&b&&a.Get()!=b.Get()&&
        SUCCEEDED(expected->QueryInterface(IID_PPV_ARGS(wanted.GetAddressOf())))&&
        SUCCEEDED(chain->GetDevice(IID_PPV_ARGS(da.GetAddressOf())))&&da&&SUCCEEDED(da.As(&actual))&&
        SUCCEEDED(selected->GetDevice(IID_PPV_ARGS(db.GetAddressOf())))&&db&&SUCCEEDED(db.As(&selectedDevice))&&
        wanted&&actual.Get()==wanted.Get()&&selectedDevice.Get()==wanted.Get()&&
        SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(ta.GetAddressOf())))&&ta&&SUCCEEDED(ta.As(&backA))&&
        SUCCEEDED(selected->GetBuffer(0,IID_PPV_ARGS(tb.GetAddressOf())))&&tb&&SUCCEEDED(tb.As(&backB))&&
        backA&&backB&&backA.Get()!=backB.Get();
}
// A pure TEST on the already selected chain cannot publish an image.
// Only the selected owner can preserve the private viewport interval;
// callers still forward once and require exact S_OK and unchanged safety
// guards after the original Present.
inline bool privateSelectedTestPresent(IDXGISwapChain* chain,IDXGISwapChain* selected,UINT flags,bool owner) noexcept {
    return owner&&chain&&chain==selected&&flags==DXGI_PRESENT_TEST;
}
// A same-device alternate or selected TEST is nonlogical only while
// the selected interval and the observed query witness remain valid.
// Refusal follows the existing conservative interrupted-boundary path.
inline bool privateNonlogicalPresentPreserves(bool candidate,HRESULT status,bool stable,
    bool queryClearBefore,bool queryClearAfter) noexcept {
    return candidate&&status==S_OK&&stable&&queryClearBefore&&queryClearAfter;
}
// A private activation attempt is consumed before invoking SDK code, even
// on failure. Selection/ownership and GPU quiescence are separate gates.
class NativePublicationActivationOnce {
    bool armed_{},attempted_{};
public:
    bool arm() noexcept {if(armed_||attempted_)return false;armed_=true;return true;}
    bool claim(bool selected,bool ordinarySuccess,bool owner) noexcept {
        if(!armed_||attempted_||!selected||!ordinarySuccess||!owner)return false;
        attempted_=true;armed_=false;return true;
    }
};
// One selected private trial chain, retained by the caller. A resize attempt
// (even one that fails or preserves the extent) permanently suspends this
// trial. The atomic latch is safe to set from an unexpected DXGI thread;
// touching render-owned resources still requires the external owner contract.
class NativePublicationResizeGuard {
    // Borrowed canonical identity: the selected chain is retained by the
    // caller until quiescent cleanup. No backbuffer reference is retained.
    std::atomic<IUnknown*> identity_{nullptr};
    std::atomic<bool> suspended_{false};
public:
    bool arm(IDXGISwapChain* chain) noexcept {
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(!chain||FAILED(chain->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))||!identity)return false;
        IUnknown* empty=nullptr;
        return identity_.compare_exchange_strong(empty,identity.Get());
    }
    bool suspend(IDXGISwapChain* chain) noexcept {
        auto* selected=identity_.load();
        if(!chain||!selected||suspended_.load())return false;
        Microsoft::WRL::ComPtr<IUnknown> identity;
        return SUCCEEDED(chain->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))&&
            identity.Get()==selected&&!suspended_.exchange(true);
    }
    bool suspended() const noexcept {return suspended_.load();}
    // Only during quiescent hook cleanup; never reset during a trial.
    void reset() noexcept {identity_=nullptr;suspended_=false;}
};
// Stack-owned backbuffer for the exact Present tail. Only the acquiring
// thread may retire it before a reentrant selected resize, and never while
// a draw or internal callback can be using its borrowed pointer.
class ScopedPresentBackbuffer {
    Microsoft::WRL::ComPtr<ID3D11Texture2D> source_;
    const DWORD owner_{GetCurrentThreadId()};
public:
    explicit ScopedPresentBackbuffer(IDXGISwapChain* chain) noexcept {
        if(chain&&chain->GetBuffer(0,IID_PPV_ARGS(source_.GetAddressOf()))!=S_OK)source_.Reset();
    }
    ScopedPresentBackbuffer(const ScopedPresentBackbuffer&)=delete;
    ScopedPresentBackbuffer& operator=(const ScopedPresentBackbuffer&)=delete;
    ID3D11Texture2D* get() const noexcept {return GetCurrentThreadId()==owner_?source_.Get():nullptr;}
    bool retireForResize(bool insideDraw,bool internal) noexcept {
        if(GetCurrentThreadId()!=owner_||insideDraw||internal||!source_)return false;
        source_.Reset();return true;
    }
    void reset() noexcept {if(GetCurrentThreadId()==owner_)source_.Reset();}
};
// Selected render-owner only. The prior successful native publication is a
// necessary runtime corroboration of an explicitly pre-selected chain, NOT
// selection before use, complete write provenance or actual raster proof.
class NativePublicationGate {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    Identity source_;
    UINT64 ordinal_{};
    UINT inspected_{};
    UINT renderWidth_{},renderHeight_{},outputWidth_{},outputHeight_{};
    bool ready_{},seenCompose_{},matched_{},ambiguous_{};
    // Explicit fixed subresolution contract; default stays native-sized.
    // Never infer a render extent from a bound texture or swapchain alone.
    bool sourceExtent(const D3D11_TEXTURE2D_DESC& back,D3D11_TEXTURE2D_DESC& wanted) const noexcept {
        wanted=back;
        if(!renderWidth_)return true;
        if(back.Width!=outputWidth_||back.Height!=outputHeight_)return false;
        wanted.Width=renderWidth_;wanted.Height=renderHeight_;return true;
    }
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    static bool extent(ID3D11Texture2D* t,D3D11_TEXTURE2D_DESC& d) noexcept {
        if(!t)return false;t->GetDesc(&d);
        return d.Width&&d.Height&&d.MipLevels==1&&d.ArraySize==1&&d.SampleDesc.Count==1&&
            !d.SampleDesc.Quality&&d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags;
    }
    static Identity viewIdentity(ID3D11View* view,DXGI_FORMAT fmt,const D3D11_TEXTURE2D_DESC& wanted,bool nonBackbuffer) noexcept {
        if(!view)return {};
        Ptr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        Ptr<ID3D11Texture2D> t;D3D11_TEXTURE2D_DESC d{};
        if(!r||FAILED(r.As(&t))||!extent(t.Get(),d)||d.Width!=wanted.Width||d.Height!=wanted.Height||
            (d.Format!=fmt&&!(fmt==DXGI_FORMAT_B8G8R8A8_UNORM&&d.Format==DXGI_FORMAT_B8G8R8A8_TYPELESS)&&
            !(fmt==DXGI_FORMAT_R8_UNORM&&d.Format==DXGI_FORMAT_R8_TYPELESS)))return {};
        if(nonBackbuffer){
            Ptr<IDXGIResource> dx;DXGI_USAGE usage{};
            if(FAILED(r.As(&dx))||FAILED(dx->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return {};
        }
        Identity id;if(FAILED(r.As(&id)))return {};return id;
    }
    static Identity rtv(ID3D11RenderTargetView* v,DXGI_FORMAT fmt,const D3D11_TEXTURE2D_DESC& d,bool nonBackbuffer) noexcept {
        if(!v)return {};
        D3D11_RENDER_TARGET_VIEW_DESC desc{};v->GetDesc(&desc);
        if(desc.Format!=fmt||desc.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||desc.Texture2D.MipSlice)return {};
        return viewIdentity(v,fmt,d,nonBackbuffer);
    }
    static Identity srv(ID3D11ShaderResourceView* v,const D3D11_TEXTURE2D_DESC& d) noexcept {
        if(!v)return {};
        D3D11_SHADER_RESOURCE_VIEW_DESC desc{};v->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||desc.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           desc.Texture2D.MostDetailedMip||desc.Texture2D.MipLevels!=1)return {};
        return viewIdentity(v,desc.Format,d,true);
    }
    static bool bindings(ID3D11DeviceContext* c,std::array<Ptr<ID3D11RenderTargetView>,8>& views,UINT wanted) noexcept {
        if(!c)return false;
        Ptr<ID3D11Predicate> pred;BOOL value{};c->GetPredication(pred.GetAddressOf(),&value);
        if(pred)return false;
        ID3D11RenderTargetView* raw[8]{};Ptr<ID3D11DepthStencilView> depth;
        c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
        bool valid=!depth;
        for(UINT i=0;i<8;++i){views[i].Attach(raw[i]);valid=valid&&(bool(views[i])==(i<wanted));}
        return valid;
    }
public:
    bool ready() const noexcept{return ready_;}
    // Current interval, not the previous native discovery witness.
    bool matchedCurrent() const noexcept{return matched_&&!ambiguous_;}
    // Before first inspection; changing geometry requires a fresh gate.
    bool configureSubresolution(UINT rw,UINT rh,UINT ow,UINT oh) noexcept {
        if(renderWidth_||seenCompose_||matched_||ready_||ambiguous_||inspected_||
           ow>16384||oh>16384||!fc4::compatibleRenderGeometry(rw,rh,ow,oh))return false;
        renderWidth_=rw;renderHeight_=rh;outputWidth_=ow;outputHeight_=oh;return true;
    }
    bool inspect() noexcept {
        if(inspected_>=16384){ambiguous_=true;ready_=false;source_.Reset();return false;}
        ++inspected_;return true;
    }
    // Both calls receive the exact selected chain's current backbuffer,
    // borrowed for this call only. Never retain a backbuffer reference.
    bool compose(ID3D11DeviceContext* c,ID3D11Texture2D* back,UINT64 ordinal) noexcept {
        source_.Reset();ordinal_=0;
        if(ambiguous_)return false;
        if(seenCompose_){ambiguous_=true;ready_=false;return false;}
        seenCompose_=true;
        D3D11_TEXTURE2D_DESC d{};Identity backId;
        std::array<Ptr<ID3D11RenderTargetView>,8> views;
        if(!ordinal||!extent(back,d)||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
           FAILED(back->QueryInterface(IID_PPV_ARGS(backId.GetAddressOf())))||!bindings(c,views,2))return false;
        D3D11_TEXTURE2D_DESC wanted{};
        if(!sourceExtent(d,wanted))return false;
        auto color=rtv(views[0].Get(),d.Format,wanted,true);
        auto luma=rtv(views[1].Get(),DXGI_FORMAT_R8_UNORM,wanted,true);
        if(!color||!luma||color.Get()==backId.Get()||luma.Get()==backId.Get()||color.Get()==luma.Get())return false;
        source_=std::move(color);ordinal_=ordinal;return true;
    }
    bool blit(ID3D11DeviceContext* c,ID3D11Texture2D* back,UINT64 ordinal) noexcept {
        if(matched_){ambiguous_=true;ready_=false;return false;}
        auto source=std::move(source_);const auto prior=ordinal_;ordinal_=0;
        if(!source||!prior||ordinal<=prior||ordinal-prior!=1||ambiguous_)return false;
        D3D11_TEXTURE2D_DESC d{};Identity backId;
        std::array<Ptr<ID3D11RenderTargetView>,8> views;
        if(!extent(back,d)||d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||
           FAILED(back->QueryInterface(IID_PPV_ARGS(backId.GetAddressOf())))||!bindings(c,views,1))return false;
        Ptr<ID3D11ShaderResourceView> input;c->PSGetShaderResources(0,1,input.GetAddressOf());
        D3D11_TEXTURE2D_DESC wanted{};
        if(!sourceExtent(d,wanted))return false;
        auto from=srv(input.Get(),wanted);auto to=rtv(views[0].Get(),d.Format,d,false);
        matched_=from&&to&&from.Get()==source.Get()&&to.Get()==backId.Get()&&from.Get()!=to.Get();
        return matched_;
    }
    // Opaque work invalidates even a previously matched compose/blit. Keep
    // the interval poisoned until Present; do not reset fixed geometry.
    void invalidateInterval() noexcept {
        ready_=false;ambiguous_=true;source_.Reset();ordinal_=0;
    }
    void present(bool selectedOrdinarySuccess) noexcept {
        ready_=selectedOrdinarySuccess&&matched_&&!ambiguous_;
        source_.Reset();ordinal_=0;inspected_=0;seenCompose_=matched_=ambiguous_=false;
    }
};
// Direct NGX can select AFTER creation. Candidate chains are learned from
// ordinary successful Present on the exact immediate-context owner, never
// selected by creation order. Require two consecutive exact publication
// pairs to the same real backbuffer, each closed by that chain's Present.
// Only chain references retained, never a backbuffer beyond a draw check.
class LatePublicationSelection {
    using Chain=Microsoft::WRL::ComPtr<IDXGISwapChain>;
    struct Candidate {Chain chain;NativePublicationGate gate;bool cameraMatched{};UINT renderWidth{},renderHeight{},outputWidth{},outputHeight{};};
    struct Extent {UINT width{},height{};};
    std::array<Extent,4> cameraExtents_{};
    bool cameraOverflow_{};
    std::array<Candidate,8> candidates_{};
    Chain prior_,selected_;
    UINT priorRenderWidth_{},priorRenderHeight_{},priorOutputWidth_{},priorOutputHeight_{};
    UINT count_{},streak_{},inspections_{};
    bool ambiguous_{},blocked_{},qualityDiscovery_{},selectedObserving_{};
public:
    // Separate read-only startup discovery contract. Observe real MRT
    // dimensions near 2:3; never choose or resize the game allocation.
    bool configureQualityDiscovery() noexcept {
        if(count_||selected_||blocked_||qualityDiscovery_)return false;
        qualityDiscovery_=true;return true;
    }
    bool qualityDiscovery() const noexcept{return qualityDiscovery_;}
    // Frozen observed geometry only after two successful equal intervals.
    bool selectedQualityGeometry(UINT& rw,UINT& rh,UINT& ow,UINT& oh) const noexcept {
        rw=rh=ow=oh=0;
        if(!selected_||!qualityDiscovery_)return false;
        rw=priorRenderWidth_;rh=priorRenderHeight_;ow=priorOutputWidth_;oh=priorOutputHeight_;
        return fc4::qualityRenderGeometry(rw,rh,ow,oh);
    }
    IDXGISwapChain* selected() const noexcept{return selected_.Get();}
    bool blocked() const noexcept{return blocked_;}
    bool inspecting() const noexcept{return !blocked_&&(!selected_||selectedObserving_)&&count_!=0;}
    // Prototype-only continuation of the same read-only witness; never
    // select another chain or retain a backbuffer during the delay.
    bool beginSelectedObservation() noexcept {
        if(!selected_||qualityDiscovery_||selectedObserving_||count_)return false;
        candidates_[0].chain=selected_;count_=1;selectedObserving_=true;return true;
    }
    bool selectedInterval(IDXGISwapChain* chain,bool ordinarySuccess) noexcept {
        if(!selectedObserving_)return false;
        auto& entry=candidates_[0];
        entry.gate.present(ordinarySuccess&&chain==selected_.Get()&&!ambiguous_);
        const bool matched=entry.gate.ready()&&entry.cameraMatched&&!cameraOverflow_;
        entry.cameraMatched=false;cameraExtents_={};cameraOverflow_=false;
        ambiguous_=false;inspections_=0;return matched;
    }
    void endSelectedObservation() noexcept {
        if(!selectedObserving_)return;
        selectedObserving_=false;candidates_={};count_=0;cameraExtents_={};
        cameraOverflow_=ambiguous_=false;inspections_=0;
    }
    // Additional private activation prerequisite only: an exact archived
    // camera draw on a native-shaped depth attachment before composition.
    // Extent is corroboration, NOT a proof of depth or chain identity.
    bool camera(UINT width,UINT height) noexcept {
        if(!inspecting()||!width||!height||cameraOverflow_)return false;
        for(auto& e:cameraExtents_)if(e.width==width&&e.height==height)return true;
        for(auto& e:cameraExtents_)if(!e.width){e={width,height};return true;}
        cameraOverflow_=true;return false;
    }
    // Called for bounded direct fullscreen draws on the candidate owner.
    // Other observed draw/dispatch commands advance the caller's ordinal.
    void draw(ID3D11DeviceContext* c,UINT64 ordinal,bool compose,bool blit) noexcept {
        if(!inspecting())return;
        if(++inspections_>16384){ambiguous_=true;return;}
        if(!compose&&!blit)return;
        unsigned matches=0;
        for(UINT i=0;i<count_;++i){
            auto& entry=candidates_[i];
            Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
            if(FAILED(entry.chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()))))continue;
            if(qualityDiscovery_&&!entry.renderWidth){
                if(!compose)continue;
                // Obtain a candidate only from the actual bound native
                // color resource, then require the gate's full MRT proof.
                Microsoft::WRL::ComPtr<ID3D11RenderTargetView> rt;
                Microsoft::WRL::ComPtr<ID3D11Resource> resource;
                Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
                c->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
                if(!rt)continue;rt->GetResource(resource.GetAddressOf());
                if(!resource||FAILED(resource.As(&texture)))continue;
                D3D11_TEXTURE2D_DESC rd{},od{};texture->GetDesc(&rd);back->GetDesc(&od);
                if(!fc4::qualityRenderGeometry(rd.Width,rd.Height,od.Width,od.Height)||
                   !entry.gate.configureSubresolution(rd.Width,rd.Height,od.Width,od.Height))continue;
                entry.renderWidth=rd.Width;entry.renderHeight=rd.Height;
                entry.outputWidth=od.Width;entry.outputHeight=od.Height;
            }
            if(!entry.gate.inspect()){ambiguous_=true;continue;}
            if(compose){
                entry.cameraMatched=false;
                D3D11_TEXTURE2D_DESC d{};back->GetDesc(&d);
                const UINT w=qualityDiscovery_?entry.renderWidth:d.Width;
                const UINT h=qualityDiscovery_?entry.renderHeight:d.Height;
                if(!cameraOverflow_)for(const auto& e:cameraExtents_)
                    if(e.width&&e.width==w&&e.height==h)entry.cameraMatched=true;
                entry.gate.compose(c,back.Get(),ordinal);
            }else if(entry.gate.blit(c,back.Get(),ordinal))++matches;
        }
        if(matches>1)ambiguous_=true;
    }
    // Caller independently checks COM device, actual successful ordinary
    // Present, same owner and context conflict. Other boundaries clear all
    // provisional routes. No callback or SDK invocation here.
    IDXGISwapChain* present(IDXGISwapChain* chain,bool ordinarySuccess,bool requireCamera=false) noexcept {
        if(blocked_||selected_)return selected_.Get();
        Candidate* candidate=nullptr;
        for(UINT i=0;i<count_;++i)if(candidates_[i].chain.Get()==chain)candidate=&candidates_[i];
        for(UINT i=0;i<count_;++i)candidates_[i].gate.present(ordinarySuccess&&!ambiguous_&& &candidates_[i]==candidate);
        const bool matched=candidate&&candidate->gate.ready()&&
            (!(requireCamera||qualityDiscovery_)||(!cameraOverflow_&&candidate->cameraMatched));
        for(UINT i=0;i<count_;++i)candidates_[i].cameraMatched=false;
        cameraExtents_={};cameraOverflow_=false;
        ambiguous_=false;inspections_=0;
        if(matched){
            const bool sameGeometry=!qualityDiscovery_||
                (candidate->renderWidth==priorRenderWidth_&&candidate->renderHeight==priorRenderHeight_&&
                 candidate->outputWidth==priorOutputWidth_&&candidate->outputHeight==priorOutputHeight_);
            if(prior_.Get()==chain&&sameGeometry)++streak_;else {prior_=chain;streak_=1;}
            priorRenderWidth_=candidate->renderWidth;priorRenderHeight_=candidate->renderHeight;
            priorOutputWidth_=candidate->outputWidth;priorOutputHeight_=candidate->outputHeight;
            if(streak_>=2){
                selected_=chain;prior_.Reset();
                candidates_={};count_=0;return selected_.Get();
            }
        }else{prior_.Reset();streak_=0;}
        // During read-only discovery, new intervals may observe different
        // rounding. Require two matching extents, not just chain identity.
        if(qualityDiscovery_)for(UINT i=0;i<count_;++i){
            auto& entry=candidates_[i];entry.gate={};
            entry.renderWidth=entry.renderHeight=entry.outputWidth=entry.outputHeight=0;
        }
        if(ordinarySuccess&&chain&&!candidate){
            if(count_==candidates_.size()){blocked_=true;candidates_={};count_=0;return nullptr;}
            Candidate next;next.chain=chain;
            if(qualityDiscovery_){
                Microsoft::WRL::ComPtr<ID3D11Texture2D> back;
                D3D11_TEXTURE2D_DESC d{};
                if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||!back)return nullptr;
                back->GetDesc(&d);
                if(d.Width>16384||d.Height>16384||d.Width<96||d.Height<96||
                   d.Format!=DXGI_FORMAT_B8G8R8A8_UNORM||d.SampleDesc.Count!=1||d.SampleDesc.Quality)return nullptr;
            }
            candidates_[count_++]=std::move(next);
        }
        return nullptr;
    }
};
}
