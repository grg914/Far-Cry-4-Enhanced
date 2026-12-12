#pragma once
// Optional, sampled raw incoming motion census. No writes to engine inputs,
// no blocking readback, no history inference from zero/nonzero counts.
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>

namespace fc4direct {
struct MotionCensusResult {
    uint64_t frame{}, pixels{}, nonzero{}, invalid{};
    UINT width{}, height{};
};
class MotionCensus {
    using Blob = Microsoft::WRL::ComPtr<ID3DBlob>;
    template<class T> using Ptr = Microsoft::WRL::ComPtr<T>;
    Ptr<ID3D11ComputeShader> cs_;
    Ptr<ID3D11Buffer> groups_, staging_;
    Ptr<ID3D11UnorderedAccessView> uav_;
    UINT w_{}, h_{}, gx_{}, gy_{};
    uint64_t frame_{};
    bool pending_{};
public:
    void reset() noexcept {
        pending_=false; w_=h_=gx_=gy_=0; groups_.Reset(); staging_.Reset(); uav_.Reset(); cs_.Reset();
    }
    bool ready(UINT w, UINT h) const noexcept { return cs_ && groups_ && staging_ && uav_ && w_==w && h_==h; }
    HRESULT prepare(ID3D11Device* d, UINT w, UINT h) noexcept {
        if (!d || !w || !h || w>8192 || h>8192) return E_INVALIDARG;
        if (ready(w,h)) return S_OK;
        reset();
        static constexpr char source[] = R"(
Texture2D<float2> Raw : register(t0);
RWStructuredBuffer<uint2> Counts : register(u0);
groupshared uint2 Part[256];
[numthreads(16,16,1)]
void main(uint3 p:SV_DispatchThreadID,uint3 g:SV_GroupID,uint i:SV_GroupIndex) {
    uint w,h; Raw.GetDimensions(w,h);
    uint2 v=0;
    if(p.x<w && p.y<h) {
        // Inspect IEEE-754 bits after the typed FP16 -> FP32 load.
        // Ignore the sign bit for +/- zero; exponent 255 covers Inf/NaN.
        uint2 bits=asuint(Raw.Load(int3(p.xy,0))) & 0x7fffffffu;
        bool bad=any(bits>=0x7f800000u);
        v=uint2(!bad && any(bits!=0u) ? 1u : 0u,bad ? 1u : 0u);
    }
    Part[i]=v;
    GroupMemoryBarrierWithGroupSync();
    for(uint stride=128;stride>0;stride>>=1) {
        if(i<stride) Part[i]+=Part[i+stride];
        GroupMemoryBarrierWithGroupSync();
    }
    if(i==0) Counts[g.y*((w+15)/16)+g.x]=Part[0];
}
)";
        Blob blob;
        HRESULT hr=D3DCompile(source,sizeof(source)-1,"fc4_motion_census",nullptr,nullptr,"main","cs_5_0",D3DCOMPILE_OPTIMIZATION_LEVEL3,0,blob.GetAddressOf(),nullptr);
        if(SUCCEEDED(hr)) hr=d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,cs_.GetAddressOf());
        gx_=(w+15)/16; gy_=(h+15)/16;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth=gx_*gy_*8; bd.Usage=D3D11_USAGE_DEFAULT;
        bd.BindFlags=D3D11_BIND_UNORDERED_ACCESS; bd.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED; bd.StructureByteStride=8;
        if(SUCCEEDED(hr)) hr=d->CreateBuffer(&bd,nullptr,groups_.GetAddressOf());
        D3D11_UNORDERED_ACCESS_VIEW_DESC ud{}; ud.Format=DXGI_FORMAT_UNKNOWN; ud.ViewDimension=D3D11_UAV_DIMENSION_BUFFER; ud.Buffer.NumElements=gx_*gy_;
        if(SUCCEEDED(hr)) hr=d->CreateUnorderedAccessView(groups_.Get(),&ud,uav_.GetAddressOf());
        bd.Usage=D3D11_USAGE_STAGING; bd.BindFlags=0; bd.MiscFlags=0; bd.StructureByteStride=0; bd.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(SUCCEEDED(hr)) hr=d->CreateBuffer(&bd,nullptr,staging_.GetAddressOf());
        if(FAILED(hr)) { reset(); return hr; }
        w_=w; h_=h; return S_OK;
    }
    // Execute before native draw and before view substitution. A bound PS SRV
    // is already a read view. No OM mutation, no private resource aliases.
    HRESULT submit(ID3D11DeviceContext* c, ID3D11ShaderResourceView* raw, uint64_t frame,
                   const D3D11_TEXTURE2D_DESC* actual=nullptr) noexcept {
        if(!c || !raw || !ready(w_,h_) || pending_ || c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE) return S_FALSE;
        D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; raw->GetDesc(&vd);
        if(vd.Format!=DXGI_FORMAT_R16G16_FLOAT || vd.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D || vd.Texture2D.MostDetailedMip) return E_INVALIDARG;
        Ptr<ID3D11Resource> res; raw->GetResource(res.GetAddressOf());
        Ptr<ID3D11Texture2D> tex;
        if(!res || FAILED(res.As(&tex))) return E_INVALIDARG;
        D3D11_TEXTURE2D_DESC td{};
        // Live caller supplies the exact native descriptor from realDesc on
        // this resource; controlled callers use ordinary GetDesc.
        if(actual) td=*actual; else tex->GetDesc(&td);
        if(td.Width!=w_ || td.Height!=h_ || td.SampleDesc.Count!=1 || td.ArraySize!=1 ||
           (td.Format!=DXGI_FORMAT_R16G16_FLOAT && td.Format!=DXGI_FORMAT_R16G16_TYPELESS)) return E_INVALIDARG;
        Ptr<ID3D11Device> owner, viewDevice; c->GetDevice(owner.GetAddressOf()); raw->GetDevice(viewDevice.GetAddressOf());
        if(owner.Get()!=viewDevice.Get()) return E_INVALIDARG;
        Ptr<ID3D11Predicate> pred; BOOL value=FALSE; c->GetPredication(pred.GetAddressOf(),&value);
        if(pred) return S_FALSE;
        Ptr<ID3D11ComputeShader> oldCs;
        ID3D11ClassInstance* instances[256]{}; UINT count=256;
        c->CSGetShader(oldCs.GetAddressOf(),instances,&count);
        if(count) { for(UINT i=0;i<count && i<256;++i) if(instances[i]) instances[i]->Release(); return S_FALSE; }
        Ptr<ID3D11ShaderResourceView> oldSrv; c->CSGetShaderResources(0,1,oldSrv.GetAddressOf());
        Ptr<ID3D11UnorderedAccessView> oldUav; c->CSGetUnorderedAccessViews(0,1,oldUav.GetAddressOf());
        c->CSSetShader(cs_.Get(),nullptr,0);
        c->CSSetShaderResources(0,1,&raw);
        ID3D11UnorderedAccessView* u=uav_.Get(); UINT keep=UINT(-1);
        c->CSSetUnorderedAccessViews(0,1,&u,&keep);
        c->Dispatch(gx_,gy_,1);
        ID3D11ShaderResourceView* noSrv=nullptr; ID3D11UnorderedAccessView* noUav=nullptr;
        c->CSSetShaderResources(0,1,&noSrv); c->CSSetUnorderedAccessViews(0,1,&noUav,&keep);
        c->CopyResource(staging_.Get(),groups_.Get());
        c->CSSetShader(oldCs.Get(),nullptr,0);
        c->CSSetShaderResources(0,1,oldSrv.GetAddressOf());
        c->CSSetUnorderedAccessViews(0,1,oldUav.GetAddressOf(),&keep);
        frame_=frame; pending_=true; return S_OK;
    }
    HRESULT poll(ID3D11DeviceContext* c, MotionCensusResult& out) noexcept {
        if(!c || !pending_) return S_FALSE;
        D3D11_MAPPED_SUBRESOURCE m{};
        HRESULT hr=c->Map(staging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
        if(hr==DXGI_ERROR_WAS_STILL_DRAWING) return S_FALSE;
        pending_=false;
        if(FAILED(hr)) return hr;
        MotionCensusResult r{}; r.frame=frame_; r.width=w_; r.height=h_; r.pixels=uint64_t(w_)*h_;
        const auto* p=static_cast<const unsigned char*>(m.pData);
        for(UINT i=0;i<gx_*gy_;++i) { uint32_t pair[2]; std::memcpy(pair,p+i*8,8); r.nonzero+=pair[0]; r.invalid+=pair[1]; }
        c->Unmap(staging_.Get(),0);
        if(r.nonzero+r.invalid>r.pixels) return E_FAIL;
        out=r; return S_OK;
    }
};
}
