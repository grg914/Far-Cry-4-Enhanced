#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cmath>

namespace fc4native {
// Both jitter routes reject bound stream-output targets before submission.
// SOGetTargets returns retained interfaces; release every nonnull result.
inline bool noRasterStreamOutput(ID3D11DeviceContext* c) noexcept {
    if(!c)return false;
    ID3D11Buffer* so[D3D11_SO_BUFFER_SLOT_COUNT]{};
    c->SOGetTargets(D3D11_SO_BUFFER_SLOT_COUNT,so);
    bool clean=true;for(auto* buffer:so)if(buffer){clean=false;buffer->Release();}
    return clean;
}
// The implicit scissor floors both edges. Equal edges on either axis
// cover no pixels, independently of the valid depth interval or origin.
inline bool emptyRasterViewport(const D3D11_VIEWPORT& v) noexcept {
    return std::isfinite(v.TopLeftX)&&std::isfinite(v.TopLeftY)&&
        std::isfinite(v.Width)&&std::isfinite(v.Height)&&
        v.Width>=0.f&&v.Height>=0.f&&(v.Width==0.f||v.Height==0.f)&&
        v.TopLeftX>=D3D11_VIEWPORT_BOUNDS_MIN&&v.TopLeftY>=D3D11_VIEWPORT_BOUNDS_MIN&&
        v.TopLeftX<=D3D11_VIEWPORT_BOUNDS_MAX&&v.TopLeftY<=D3D11_VIEWPORT_BOUNDS_MAX&&
        double(v.TopLeftX)+v.Width<=D3D11_VIEWPORT_BOUNDS_MAX&&
        double(v.TopLeftY)+v.Height<=D3D11_VIEWPORT_BOUNDS_MAX&&
        std::isfinite(v.MinDepth)&&std::isfinite(v.MaxDepth)&&
        v.MinDepth>=0.f&&v.MinDepth<=v.MaxDepth&&v.MaxDepth<=1.f;
}
// Controlled-host raster translation, not scene classification or a motion
// contract. Caller must establish owner, exact scene/depth/color phase and
// motion convention independently. Never shift post-FX/UI or shadow maps.
// No shader reflection, constant-buffer edits, allocation or GPU readback.
// All potentially used viewports must cover the same full extent; empty slots stay empty.
// A borrowed, independently reflected bound VS with no viewport index can
// prove slot zero only when no HS/DS/GS is bound. A verified final GS
// may follow a complete tessellation pair. Never infer from extent alone.
inline HRESULT scopedViewportJitter(ID3D11DeviceContext* c, ID3D11DepthStencilView* expectedDepth,
    UINT width, UINT height, float x, float y, bool sceneVerified,
    void (*submit)(void*) noexcept, void* user, bool preflight=false,
    ID3D11VertexShader* verifiedViewportZero=nullptr,bool separatePreflightCoverage=false,
    ID3D11GeometryShader* verifiedGeometryZero=nullptr,
    ID3D11DomainShader* verifiedDomainZero=nullptr) noexcept {
    using Microsoft::WRL::ComPtr;
    // A zero offset still constitutes a scoped substitution; reject nested
    // viewport invocations before inspecting or altering the outer state.
    static thread_local bool submitting=false;
    if(submitting)return E_UNEXPECTED;
    if(!c||!expectedDepth||!sceneVerified||!submit||!width||!height||
       width>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||height>D3D11_REQ_TEXTURE2D_U_OR_V_DIMENSION||
       !std::isfinite(x)||!std::isfinite(y)||std::abs(x)>.5f||std::abs(y)>.5f||
       c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return E_INVALIDARG;
    ComPtr<ID3D11Device> device;c->GetDevice(device.GetAddressOf());
    if(!device||device->GetFeatureLevel()<D3D_FEATURE_LEVEL_11_0)return E_INVALIDARG;
    ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());
    if(depth.Get()!=expectedDepth)return E_INVALIDARG;
    D3D11_DEPTH_STENCIL_VIEW_DESC view{};depth->GetDesc(&view);
    if(view.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||
       view.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||view.Texture2D.MipSlice)return E_INVALIDARG;
    ComPtr<ID3D11Resource> resource;depth->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if(!resource||FAILED(resource.As(&texture)))return E_INVALIDARG;
    D3D11_TEXTURE2D_DESC desc{};texture->GetDesc(&desc);
    if(desc.Width!=width||desc.Height!=height||desc.ArraySize!=1||desc.MipLevels!=1||
       desc.SampleDesc.Count!=1||desc.SampleDesc.Quality)return E_INVALIDARG;
    ComPtr<ID3D11Predicate> predicate;BOOL predicateValue{};c->GetPredication(predicate.GetAddressOf(),&predicateValue);
    if(predicate)return E_INVALIDARG;
    if(!noRasterStreamOutput(c))return E_INVALIDARG;
    constexpr UINT capacity=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
    std::array<D3D11_VIEWPORT,capacity> original{};UINT count=capacity;
    c->RSGetViewports(&count,original.data());
    // A soft miss is only available for the explicitly nonpublishing
    // private preflight. Context, resource and exact VS failures stay hard.
    const HRESULT layoutMiss=preflight&&separatePreflightCoverage?S_FALSE:E_INVALIDARG;
    if(!count||count>capacity)return layoutMiss;
    const auto full=[&](const D3D11_VIEWPORT& v) noexcept {
        return v.TopLeftX==0&&v.TopLeftY==0&&v.Width==float(width)&&v.Height==float(height)&&v.MinDepth==0&&v.MaxDepth==1;
    };
    if(!full(original[0]))return layoutMiss;
    bool mixed=false;
    for(UINT i=1;i<count;++i)if(!full(original[i])&&!emptyRasterViewport(original[i]))mixed=true;
    const unsigned proofs=unsigned(bool(verifiedViewportZero))+unsigned(bool(verifiedGeometryZero))+unsigned(bool(verifiedDomainZero));
    if(proofs>1)return E_INVALIDARG;
    // An explicit final-stage proof is a live identity contract even for
    // one viewport or homogeneous extents. Without a proof, only the
    // original homogeneous/empty layout is eligible.
    if(mixed||proofs){
        if(!proofs)return layoutMiss;
        ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11HullShader> hs;
        ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11GeometryShader> gs;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        if(verifiedGeometryZero){
            if(gs.Get()!=verifiedGeometryZero)return E_INVALIDARG;
            // The verified GS feeds the rasterizer, including when a
            // complete tessellation pair precedes it. Its output determines
            // viewport routing, independently of upstream shader semantics.
            if(!vs||bool(hs)!=bool(ds))return layoutMiss;
        }else if(verifiedDomainZero){
            if(ds.Get()!=verifiedDomainZero)return E_INVALIDARG;
            if(!vs||!hs||gs)return layoutMiss;
        }else{
            if(vs.Get()!=verifiedViewportZero)return E_INVALIDARG;
            if(hs||ds||gs)return layoutMiss;
        }
    }
    auto shifted=original;
    for(UINT i=0;i<(proofs?1u:count);++i)if(full(original[i])){
        shifted[i].TopLeftX=x;shifted[i].TopLeftY=y;
    }
    if(preflight)return S_OK;
    // The synchronous callback submits exactly one original draw, without
    // changing raster state or reentrancy. Restore every viewport afterwards.
    struct SubmissionScope {bool& active;explicit SubmissionScope(bool& a) noexcept:active(a){active=true;}~SubmissionScope(){active=false;}} scope{submitting};
    c->RSSetViewports(count,shifted.data());
    submit(user);
    c->RSSetViewports(count,original.data());
    return S_OK;
}
}
