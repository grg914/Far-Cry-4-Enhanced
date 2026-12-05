#pragma once
#include "native_hooks.hpp"
#include <wrl/client.h>
#include <cmath>
#include <array>
namespace fc4native {
class NativeGeometryFrame {
    Microsoft::WRL::ComPtr<IUnknown> depth_;
    // Only unhandled draws on candidate-sized depth surfaces are recorded.
    // Retain canonical identities until the boundary; never infer aliasing
    // from a recycled address. Overflow makes the whole epoch ineligible.
    std::array<Microsoft::WRL::ComPtr<IUnknown>,8> uncovered_{};
    UINT64 submitted_{};
    bool missed(IUnknown* id) const noexcept {
        for(const auto& entry:uncovered_)if(entry.Get()==id)return true;
        return false;
    }
    bool begun_{},rejected_{},sealed_{};
    float jitter_[2]{};
public:
    void reset() noexcept {depth_.Reset();for(auto& entry:uncovered_)entry.Reset();submitted_=0;begun_=rejected_=sealed_=false;jitter_[0]=jitter_[1]=0;}
    void reject() noexcept {rejected_=true;}
    bool begin(const FC4NativeCombinedGeometry& c,UINT64 interval,UINT w,UINT h) noexcept {
        if(rejected_||sealed_)return false;
        if(begun_)return true;
        if(!c.begin||!interval||!w||!h||c.begin(c.draw.user,interval,w,h,jitter_)!=S_OK||
           !std::isfinite(jitter_[0])||!std::isfinite(jitter_[1])||
           std::abs(jitter_[0])>.5f||std::abs(jitter_[1])>.5f){reject();return false;}
        begun_=true;return true;
    }
    void uncovered(ID3D11DepthStencilView* view) noexcept {
        if(rejected_)return;
        Microsoft::WRL::ComPtr<ID3D11Resource> r;
        if(view)view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> id;
        if(!r||FAILED(r.As(&id))||!id||id.Get()==depth_.Get()){reject();return;}
        if(missed(id.Get()))return;
        for(auto& entry:uncovered_)if(!entry){entry=id;return;}
        reject();
    }
    bool admit(ID3D11DepthStencilView* view) noexcept {
        if(!begun_||rejected_||sealed_||!view){reject();return false;}
        Microsoft::WRL::ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(!r||FAILED(r.As(&identity))||!identity||missed(identity.Get())||(depth_&&depth_.Get()!=identity.Get())){reject();return false;}
        depth_=identity;return true;
    }
    void submitted(bool issued,bool consistent) noexcept {
        if(!issued||!consistent||!begun_||sealed_||!depth_||submitted_==UINT64(-1)){reject();return;}
        ++submitted_;
    }
    bool seal(const FC4NativeCombinedGeometry& c,UINT64 interval,ID3D11Resource* r) noexcept {
        Microsoft::WRL::ComPtr<IUnknown> identity;
        if(rejected_||!begun_||sealed_||!submitted_||!r||FAILED(r->QueryInterface(IID_PPV_ARGS(identity.GetAddressOf())))||
           identity.Get()!=depth_.Get()||!c.seal||c.seal(c.draw.user,interval,r,submitted_,jitter_)!=S_OK){reject();return false;}
        sealed_=true;return true;
    }
    bool ready()const noexcept{return sealed_&&!rejected_;}
    bool rejected()const noexcept{return rejected_;}
    const float* jitter()const noexcept{return jitter_;}
};
}
