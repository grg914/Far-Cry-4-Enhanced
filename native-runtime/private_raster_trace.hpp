#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <cstdio>
#include <cstring>
#include <cwchar>
namespace fc4native {
// Private observation only. No GPU readback, OM change, raw addresses,
// or retained resource references across logical frame boundaries.
using RasterSurfaceWords=std::array<UINT,12>;
// [alias, view format, view dimension, mip, first slice, slice count,
//  resource format, allocation width, height, samples, quality, flags]
inline void rasterSurfaceResource(ID3D11View* view,RasterSurfaceWords& words,
    Microsoft::WRL::ComPtr<IUnknown>& identity) noexcept {
    Microsoft::WRL::ComPtr<ID3D11Resource> resource;
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    if(!view)return;
    view->GetResource(resource.GetAddressOf());
    if(!resource||FAILED(resource.As(&identity)))return;
    if(FAILED(resource.As(&tex))||!tex)return;
    D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
    words[6]=unsigned(d.Format);words[7]=d.Width;words[8]=d.Height;
    words[9]=d.SampleDesc.Count;words[10]=d.SampleDesc.Quality;
}
inline RasterSurfaceWords rasterDepthWords(ID3D11DepthStencilView* view,
    Microsoft::WRL::ComPtr<IUnknown>& id) noexcept {
    RasterSurfaceWords w{};
    if(!view)return w;
    D3D11_DEPTH_STENCIL_VIEW_DESC d{};view->GetDesc(&d);
    w[1]=unsigned(d.Format);w[2]=unsigned(d.ViewDimension);w[11]=d.Flags;
    switch(d.ViewDimension){
    case D3D11_DSV_DIMENSION_TEXTURE2D:w[3]=d.Texture2D.MipSlice;w[5]=1;break;
    case D3D11_DSV_DIMENSION_TEXTURE2DARRAY:w[3]=d.Texture2DArray.MipSlice;w[4]=d.Texture2DArray.FirstArraySlice;w[5]=d.Texture2DArray.ArraySize;break;
    case D3D11_DSV_DIMENSION_TEXTURE2DMS:w[5]=1;break;
    case D3D11_DSV_DIMENSION_TEXTURE2DMSARRAY:w[4]=d.Texture2DMSArray.FirstArraySlice;w[5]=d.Texture2DMSArray.ArraySize;break;
    default:w[3]=UINT(-1);break;
    }
    rasterSurfaceResource(view,w,id);return w;
}
inline RasterSurfaceWords rasterColorWords(ID3D11RenderTargetView* view,
    Microsoft::WRL::ComPtr<IUnknown>& id) noexcept {
    RasterSurfaceWords w{};
    if(!view)return w;
    D3D11_RENDER_TARGET_VIEW_DESC d{};view->GetDesc(&d);
    w[1]=unsigned(d.Format);w[2]=unsigned(d.ViewDimension);
    switch(d.ViewDimension){
    case D3D11_RTV_DIMENSION_TEXTURE2D:w[3]=d.Texture2D.MipSlice;w[5]=1;break;
    case D3D11_RTV_DIMENSION_TEXTURE2DARRAY:w[3]=d.Texture2DArray.MipSlice;w[4]=d.Texture2DArray.FirstArraySlice;w[5]=d.Texture2DArray.ArraySize;break;
    case D3D11_RTV_DIMENSION_TEXTURE2DMS:w[5]=1;break;
    case D3D11_RTV_DIMENSION_TEXTURE2DMSARRAY:w[4]=d.Texture2DMSArray.FirstArraySlice;w[5]=d.Texture2DMSArray.ArraySize;break;
    default:w[3]=UINT(-1);break;
    }
    rasterSurfaceResource(view,w,id);return w;
}
struct PrivateRasterBindings {
    std::array<RasterSurfaceWords,9> surfaces{}; // DSV then RTV0..7
    // actual bound DSV equals selected view; depth enable/write/func,
    // stencil enable/write mask, sample mask, RTV color write masks.
    std::array<UINT,15> state{};
    bool operator==(const PrivateRasterBindings& b)const noexcept {
        return surfaces==b.surfaces&&state==b.state;
    }
};
inline PrivateRasterBindings observeRasterBindingsFromViews(ID3D11DeviceContext* c,
    ID3D11DepthStencilView* depth,ID3D11RenderTargetView* const (&raw)[8],bool selected) noexcept {
    PrivateRasterBindings b{};
    if(!c)return b;
    using Microsoft::WRL::ComPtr;
    std::array<ComPtr<IUnknown>,9> ids{};
    b.surfaces[0]=rasterDepthWords(depth,ids[0]);
    for(unsigned i=0;i<8;++i)b.surfaces[i+1]=rasterColorWords(raw[i],ids[i+1]);
    // Alias IDs are exact within THIS snapshot only, not persistent
    // resource IDs. Aggregate by descriptors and canonical alias pattern.
    for(unsigned i=0;i<ids.size();++i)if(ids[i]){
        unsigned first=i;
        for(unsigned j=0;j<i;++j)if(ids[j].Get()==ids[i].Get()){first=j;break;}
        b.surfaces[i][0]=first+1;
    }
    b.state[0]=selected&&depth?1u:0u;
    D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=TRUE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
    ds.DepthFunc=D3D11_COMPARISON_LESS;ds.StencilWriteMask=D3D11_DEFAULT_STENCIL_WRITE_MASK;
    ComPtr<ID3D11DepthStencilState> depthState;c->OMGetDepthStencilState(depthState.GetAddressOf(),nullptr);
    if(depthState)depthState->GetDesc(&ds);
    b.state[1]=unsigned(ds.DepthEnable);b.state[2]=unsigned(ds.DepthWriteMask);b.state[3]=unsigned(ds.DepthFunc);
    b.state[4]=unsigned(ds.StencilEnable);b.state[5]=ds.StencilWriteMask;
    ComPtr<ID3D11BlendState> blend;UINT sampleMask{};
    c->OMGetBlendState(blend.GetAddressOf(),nullptr,&sampleMask);b.state[6]=sampleMask;
    D3D11_BLEND_DESC bd{};
    for(auto& rt:bd.RenderTarget)rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    if(blend)blend->GetDesc(&bd);
    for(unsigned i=0;i<8;++i)b.state[7+i]=bd.RenderTarget[bd.IndependentBlendEnable?i:0].RenderTargetWriteMask;
    return b;
}
inline PrivateRasterBindings observeRasterBindings(ID3D11DeviceContext* c,
    ID3D11DepthStencilView* expected,bool selected) noexcept {
    if(!c)return {};
    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;
    ID3D11RenderTargetView* raw[8]{};
    c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    const auto result=observeRasterBindingsFromViews(c,depth.Get(),raw,selected&&depth.Get()==expected);
    for(auto* v:raw)if(v)v->Release();
    return result;
}
inline void saturatingRasterCount(UINT64& n)noexcept{if(n!=UINT64(-1))++n;}
template<unsigned Capacity=128> class PrivateRasterAggregate {
    static_assert(Capacity>0&&(Capacity&(Capacity-1))==0,"power-of-two capacity");
    struct Entry {char vs[65]{},ps[65]{};unsigned stage{};PrivateRasterBindings bindings{};UINT64 count{};};
    std::array<Entry,Capacity> entries_{};
    // Index table stores insertion index+1. Keep report ordering and exact
    // comparison; hash collisions are never treated as equal evidence.
    std::array<unsigned,Capacity*2> index_{};
    unsigned used_{};UINT64 total_{},overflow_{};
    HANDLE file_=INVALID_HANDLE_VALUE;bool tried_{};
    static UINT64 key(const char* vs,const char* ps,unsigned stage,const PrivateRasterBindings& b)noexcept{
        UINT64 h=14695981039346656037ull;
        const auto mix=[&](UINT n)noexcept{h=(h^n)*1099511628211ull;};
        for(unsigned i=0;i<65;++i){mix(static_cast<unsigned char>(vs[i]));mix(static_cast<unsigned char>(ps[i]));}
        mix(stage);for(auto n:b.state)mix(n);for(const auto& surface:b.surfaces)for(auto n:surface)mix(n);
        return h;
    }
public:
    void hit(const char* vs,const char* ps,unsigned stage,const PrivateRasterBindings& b)noexcept{
        saturatingRasterCount(total_);
        auto slot=unsigned(key(vs,ps,stage,b))&unsigned(index_.size()-1);
        for(unsigned probe=0;probe<index_.size();++probe,slot=(slot+1)&unsigned(index_.size()-1)){
            const auto i=index_[slot];
            if(!i){
                if(used_==entries_.size())break;
                auto& e=entries_[used_];std::memcpy(e.vs,vs,65);std::memcpy(e.ps,ps,65);
                e.stage=stage;e.bindings=b;e.count=1;index_[slot]=++used_;return;
            }
            auto& e=entries_[i-1];
            if(e.stage==stage&&!std::memcmp(e.vs,vs,65)&&!std::memcmp(e.ps,ps,65)&&e.bindings==b){
                saturatingRasterCount(e.count);return;
            }
        }
        saturatingRasterCount(overflow_);
    }
    UINT64 countAt(unsigned i)const noexcept{return i<used_?entries_[i].count:0;}
    UINT64 total()const noexcept{return total_;}
    unsigned stageAt(unsigned i)const noexcept{return i<used_?entries_[i].stage:UINT(-1);}
    UINT64 overflow()const noexcept{return overflow_;}
    void snapshot(UINT64 present,bool census=false,bool structural=false)noexcept{
        if(!tried_){
            tried_=true;wchar_t path[1024]{};
            const auto len=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
            const wchar_t* suffix=structural?L".ngx-structural.log":census?L".ngx-pairs.log":L".ngx-raster.log";
            const auto suffixLength=std::wcslen(suffix)+1;
            if(len>=4&&len<1024&&len+suffixLength<=1024&&path[1]==L':'&&path[2]==L'\\'){
                std::wmemcpy(path+len,suffix,suffixLength);
                file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
            }
        }
        if(file_==INVALID_HANDLE_VALUE)return;
        LARGE_INTEGER zero{};if(!SetFilePointerEx(file_,zero,nullptr,FILE_BEGIN))return;
        char line[2048]{};
        auto write=[&](int n)noexcept{DWORD written{};
            return n>0&&n<int(sizeof(line))&&WriteFile(file_,line,static_cast<DWORD>(n),&written,nullptr)&&written==static_cast<DWORD>(n);
        };
        if(!write(std::snprintf(line,sizeof(line),"present=%llu total=%llu overflow=%llu%s\n",
            static_cast<unsigned long long>(present),static_cast<unsigned long long>(total_),static_cast<unsigned long long>(overflow_),
            structural?" structural=1":census?" disposition=1":"")))return;
        for(unsigned i=0;i<used_;++i){const auto& e=entries_[i];
            int n=std::snprintf(line,sizeof(line),"vs=%.64s ps=%.64s stage=%u count=%llu state=",
                e.vs,e.ps,e.stage,static_cast<unsigned long long>(e.count));
            auto append=[&](const char* fmt,unsigned value)noexcept{
                if(n<0||n>=int(sizeof(line)))return;
                const auto written=std::snprintf(line+n,sizeof(line)-n,fmt,value);
                if(written<0||written>=int(sizeof(line))-n)n=-1;else n+=written;
            };
            for(unsigned k=0;k<e.bindings.state.size();++k)append(k?",%u":"%u",e.bindings.state[k]);
            for(unsigned slot=0;slot<e.bindings.surfaces.size();++slot){
                append(" slot%u=",slot);
                for(unsigned k=0;k<e.bindings.surfaces[slot].size();++k)
                    append(k?",%u":"%u",e.bindings.surfaces[slot][k]);
            }
            if(n<0||n>=int(sizeof(line))-1)return;line[n++]='\n';if(!write(n))return;
        }
        SetEndOfFile(file_);
    }
};
using PrivateRasterRefusals=PrivateRasterAggregate<512>;
using PrivateRasterCensus=PrivateRasterAggregate<512>;
// Orthogonal creation-time metadata classes for every observed owner draw.
// The key still identifies the upstream VS/PS, not an inferred GS/DS digest.
// A candidate is not linkage, raster state, fresh upload or admission proof.
enum class StructuralRaster : unsigned { opaque, vsUnknown, vsCandidate, gsUnknown, gsCandidate,
    incompleteTessellation, dsUnknown, dsCandidate };
enum class StructuralPixel : unsigned { absent, unknown, coverage, material, motion, other };
constexpr unsigned structuralRasterCode(StructuralRaster raster,StructuralPixel pixel) noexcept {
    return raster==StructuralRaster::opaque?0u:8u*static_cast<unsigned>(raster)+static_cast<unsigned>(pixel);
}
// Exactly one terminal disposition per observed draw; independent of frame
// coverage and callback HRESULT. Capture original bindings before any callback.
enum class RasterDisposition : unsigned { notReached=5, preflightAccepted=6, opaqueCount=7,
    exemptNonwriter=8, rejected=9, noPrimaryDepth=10, otherDepth=11, pipelineBlocked=12,
    noSceneExtent=13, outsideProjection=14, diagnosticSubmitted=15 };
template<unsigned Capacity=512> class PrivateRasterDraw {
    PrivateRasterAggregate<Capacity>& aggregate_;
    char vs_[65]{},ps_[65]{};
    PrivateRasterBindings bindings_{};
    RasterDisposition disposition_=RasterDisposition::notReached;
    bool captured_{};
public:
    explicit PrivateRasterDraw(PrivateRasterAggregate<Capacity>& aggregate) noexcept:aggregate_(aggregate){}
    PrivateRasterDraw(const PrivateRasterDraw&)=delete;
    PrivateRasterDraw& operator=(const PrivateRasterDraw&)=delete;
    ~PrivateRasterDraw(){if(captured_)aggregate_.hit(vs_,ps_,static_cast<unsigned>(disposition_),bindings_);}
    void capture(const char* vs,const char* ps,const PrivateRasterBindings& bindings,bool opaque) noexcept {
        if(captured_)return;
        std::memcpy(vs_,vs,65);std::memcpy(ps_,ps,65);bindings_=bindings;
        disposition_=opaque?RasterDisposition::opaqueCount:RasterDisposition::notReached;captured_=true;
    }
    void set(RasterDisposition disposition) noexcept {if(captured_)disposition_=disposition;}
};
// Per-frame depth frequency is diagnostic, never an admission rule.
// Retain at most 16 canonical resource identities within the interval.
class PrivateDepthUsage {
    struct Entry {Microsoft::WRL::ComPtr<IUnknown> id;RasterSurfaceWords words{};UINT64 count{};bool selected{};};
    std::array<Entry,16> entries_{};UINT64 overflow_{};
public:
    struct Sample {RasterSurfaceWords words{};UINT64 count{};bool selected{};};
    struct Report {std::array<Sample,3> top{};UINT64 overflow{};};
    void observe(ID3D11DepthStencilView* depth,bool selected)noexcept{
        if(!depth)return;
        Microsoft::WRL::ComPtr<IUnknown> id;
        auto words=rasterDepthWords(depth,id);
        if(!id){saturatingRasterCount(overflow_);return;}
        for(auto& e:entries_)if(e.id.Get()==id.Get()){
            saturatingRasterCount(e.count);e.selected|=selected;return;
        }
        for(unsigned i=0;i<entries_.size();++i)if(!entries_[i].id){
            words[0]=i+1;entries_[i]={id,words,1,selected};return;
        }
        saturatingRasterCount(overflow_);
    }
    Report finish()noexcept{
        Report result{};result.overflow=overflow_;
        for(auto& e:entries_)if(e.id){
            Sample candidate{e.words,e.count,e.selected};
            for(auto& top:result.top)if(candidate.count>top.count){auto previous=top;top=candidate;candidate=previous;}
            e={};
        }
        overflow_=0;return result;
    }
};
}
