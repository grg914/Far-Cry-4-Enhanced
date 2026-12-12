#pragma once
// Bounded asynchronous histogram of the optional per-pixel motion provenance mask.
// No pixel coordinates or raw mask data leave the GPU.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
#include <limits>

namespace fc4direct {
struct MotionValidityHistogramResult {
    uint64_t frame{},pixels{},invalidCamera{},cameraOnly{},nativeZeroFallback{},nativeObject{},invalidNative{};
    UINT width{},height{};
};
class MotionValidityHistogram {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11ComputeShader> cs_;
    Ptr<ID3D11Buffer> groups_,staging_;
    Ptr<ID3D11UnorderedAccessView> uav_;
    UINT width_{},height_{},gx_{},gy_{};
    uint64_t frame_{};
    bool pending_{};
    static constexpr char source_[]=R"(
Texture2D<uint> Mask : register(t0);
RWStructuredBuffer<uint4> Counts : register(u0);
groupshared uint P0[256],P1[256],P2[256],P3[256];
[numthreads(16,16,1)]
void main(uint3 p:SV_DispatchThreadID,uint3 g:SV_GroupID,uint i:SV_GroupIndex) {
    uint w,h; Mask.GetDimensions(w,h);
    bool inside=p.x<w && p.y<h;
    uint m=inside?Mask.Load(int3(p.xy,0)):0;
    P0[i]=inside && m==0;
    P1[i]=inside && m==1;
    P2[i]=inside && m==2;
    P3[i]=inside && m==3;
    GroupMemoryBarrierWithGroupSync();
    for(uint s=128;s>0;s>>=1) {
        if(i<s) { P0[i]+=P0[i+s]; P1[i]+=P1[i+s]; P2[i]+=P2[i+s]; P3[i]+=P3[i+s]; }
        GroupMemoryBarrierWithGroupSync();
    }
    if(i==0) Counts[g.y*((w+15)/16)+g.x]=uint4(P0[0],P1[0],P2[0],P3[0]);
}
)";
public:
    bool pending() const noexcept { return pending_; }
    bool ready(UINT w,UINT h) const noexcept { return cs_&&groups_&&staging_&&uav_&&width_==w&&height_==h; }
    void reset() noexcept {
        pending_=false; frame_=0; width_=height_=gx_=gy_=0;
        staging_.Reset(); groups_.Reset(); uav_.Reset(); cs_.Reset();
    }
    HRESULT prepare(ID3D11Device* d,UINT w,UINT h) noexcept {
        if(!d||!w||!h||w>8192||h>8192) return E_INVALIDARG;
        if(ready(w,h)) return S_OK;
        reset();
        Ptr<ID3DBlob> blob;
        HRESULT hr=D3DCompile(source_,sizeof(source_)-1,"fc4_motion_validity_histogram",nullptr,nullptr,
            "main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),nullptr);
        if(SUCCEEDED(hr)) hr=d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,cs_.GetAddressOf());
        gx_=(w+15)/16; gy_=(h+15)/16;
        const uint64_t bytes=uint64_t(gx_)*gy_*16u;
        if(bytes>(std::numeric_limits<UINT>::max)()) hr=E_OUTOFMEMORY;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth=static_cast<UINT>(bytes); bd.Usage=D3D11_USAGE_DEFAULT;
        bd.BindFlags=D3D11_BIND_UNORDERED_ACCESS; bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; bd.StructureByteStride=16;
        if(SUCCEEDED(hr)) hr=d->CreateBuffer(&bd,nullptr,groups_.GetAddressOf());
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.Format=DXGI_FORMAT_UNKNOWN; ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
        ud.Buffer.FirstElement=0; ud.Buffer.NumElements=gx_*gy_;
        if(SUCCEEDED(hr)) hr=d->CreateUnorderedAccessView(groups_.Get(),&ud,uav_.GetAddressOf());
        bd.Usage=D3D11_USAGE_STAGING; bd.BindFlags=0; bd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        bd.MiscFlags=0; bd.StructureByteStride=0;
        if(SUCCEEDED(hr)) hr=d->CreateBuffer(&bd,nullptr,staging_.GetAddressOf());
        if(FAILED(hr)) { reset(); return hr; }
        width_=w; height_=h; return S_OK;
    }
    HRESULT submit(ID3D11DeviceContext* c,ID3D11ShaderResourceView* mask,uint64_t frame) noexcept {
        if(!c||!mask) return E_INVALIDARG;
        if(pending_||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE) return S_FALSE;
        if(!ready(width_,height_)) return E_INVALIDARG;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; mask->GetDesc(&vd);
        if(vd.Format!=DXGI_FORMAT_R32_UINT||vd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||
           vd.Texture2D.MostDetailedMip||vd.Texture2D.MipLevels!=1) return E_INVALIDARG;
        Ptr<ID3D11Resource> res; mask->GetResource(res.GetAddressOf());
        Ptr<ID3D11Texture2D> tex;
        if(!res||FAILED(res.As(&tex))) return E_INVALIDARG;
        D3D11_TEXTURE2D_DESC td{}; tex->GetDesc(&td);
        if(td.Width!=width_||td.Height!=height_||td.MipLevels!=1||td.ArraySize!=1||
           td.SampleDesc.Count!=1||td.Usage!=D3D11_USAGE_DEFAULT||td.CPUAccessFlags) return E_INVALIDARG;
        Ptr<ID3D11Device> owner,maskDevice; c->GetDevice(owner.GetAddressOf()); mask->GetDevice(maskDevice.GetAddressOf());
        if(owner.Get()!=maskDevice.Get()) return E_INVALIDARG;
        Ptr<ID3D11Predicate> pred; BOOL predValue=FALSE; c->GetPredication(pred.GetAddressOf(),&predValue);
        if(pred) return S_FALSE;
        Ptr<ID3D11ComputeShader> oldCs;
        ID3D11ClassInstance* instances[256]{}; UINT count=256;
        c->CSGetShader(oldCs.GetAddressOf(),instances,&count);
        if(count) { for(UINT i=0;i<count&&i<256;++i) if(instances[i]) instances[i]->Release(); return S_FALSE; }
        Ptr<ID3D11ShaderResourceView> oldSrv; c->CSGetShaderResources(0,1,oldSrv.GetAddressOf());
        Ptr<ID3D11UnorderedAccessView> oldUav; c->CSGetUnorderedAccessViews(0,1,oldUav.GetAddressOf());
        c->CSSetShader(cs_.Get(),nullptr,0);
        c->CSSetShaderResources(0,1,&mask);
        ID3D11UnorderedAccessView* u=uav_.Get(); UINT keep=UINT(-1);
        c->CSSetUnorderedAccessViews(0,1,&u,&keep);
        c->Dispatch(gx_,gy_,1);
        ID3D11ShaderResourceView* noSrv=nullptr; ID3D11UnorderedAccessView* noUav=nullptr;
        c->CSSetShaderResources(0,1,&noSrv); c->CSSetUnorderedAccessViews(0,1,&noUav,&keep);
        c->CSSetShader(oldCs.Get(),nullptr,0);
        c->CSSetShaderResources(0,1,oldSrv.GetAddressOf());
        c->CSSetUnorderedAccessViews(0,1,oldUav.GetAddressOf(),&keep);
        c->CopyResource(staging_.Get(),groups_.Get());
        frame_=frame; pending_=true; return S_OK;
    }
    HRESULT poll(ID3D11DeviceContext* c,MotionValidityHistogramResult& out) noexcept {
        if(!c||!pending_) return S_FALSE;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=c->Map(staging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return S_FALSE;
        pending_=false;
        if(FAILED(hr)) return hr;
        MotionValidityHistogramResult r{}; r.frame=frame_; r.width=width_; r.height=height_;
        r.pixels=uint64_t(width_)*height_;
        const auto* data=static_cast<const unsigned char*>(m.pData);
        for(UINT i=0;i<gx_*gy_;++i) {
            uint32_t counts[4]{}; std::memcpy(counts,data+size_t(i)*16,16);
            r.invalidCamera+=counts[0]; r.cameraOnly+=counts[1];
            r.nativeZeroFallback+=counts[2]; r.nativeObject+=counts[3];
        }
        c->Unmap(staging_.Get(),0);
        const uint64_t counted=r.invalidCamera+r.cameraOnly+r.nativeZeroFallback+r.nativeObject;
        if(counted>r.pixels) return E_FAIL;
        r.invalidNative=r.pixels-counted; out=r; return S_OK;
    }
};
}
