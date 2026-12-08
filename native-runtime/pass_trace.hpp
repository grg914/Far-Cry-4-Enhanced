#pragma once
#include "native_hooks.hpp"
#include "sampled_view.hpp"
#include "shader_reflection_scope.hpp"
#include <array>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>
#include <d3dcompiler.h>
#include <d3d11shader.h>
#include <d3d11_1.h>
#include <wrl/client.h>
namespace fc4native {
// Diagnostic-only, same-segment canonical COM identity. Never exports pointers,
// retains swapchain buffers, reads pixels, or proves last writer / actual access.
// Segment ends at Present or pause/chain change; maximum 3 nonempty segments.
// Optional discovery-only registry. Retain shader objects (never bytecode or
// swapchain resources) to prevent pointer reuse from forging an identity.
enum class ViewportIndexOutput {unknown,absent,present};
// Reflect only the output signature; never retain or export original DXBC.
// A failed or incomplete reflection is unknown, not absence.
inline ViewportIndexOutput reflectViewportIndexOutput(const void* bytes,SIZE_T size,bool* positionOnly=nullptr,bool* onlyUserVaryings=nullptr) noexcept {
    if(positionOnly)*positionOnly=false;
    if(onlyUserVaryings)*onlyUserVaryings=false;
    if(!bytes||size<32||size>16*1024*1024)return ViewportIndexOutput::unknown;
    Microsoft::WRL::ComPtr<ID3D11ShaderReflection> ref;
    if(FAILED(D3DReflect(bytes,size,__uuidof(ID3D11ShaderReflection),reinterpret_cast<void**>(ref.GetAddressOf()))))return ViewportIndexOutput::unknown;
    D3D11_SHADER_DESC desc{};
    if(FAILED(ref->GetDesc(&desc))||!desc.OutputParameters||desc.OutputParameters>64)return ViewportIndexOutput::unknown;
    bool found=false,onlyPosition=desc.OutputParameters==1;
    bool userVaryings=D3D11_SHVER_GET_TYPE(desc.Version)==D3D11_SHVER_VERTEX_SHADER;
    unsigned positions=0;
    for(UINT i=0;i<desc.OutputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC p{};
        if(FAILED(ref->GetOutputParameterDesc(i,&p))||!p.SemanticName)return ViewportIndexOutput::unknown;
        // Also check the semantic spelling, including compiler versions that
        // might not classify it as a predefined system value for this stage.
        constexpr std::string_view target="sv_viewportarrayindex";
        std::string_view name(p.SemanticName);
        bool matches=name.size()==target.size();
        if(matches)for(size_t j=0;j<name.size();++j){
            char ch=name[j];if(ch>='A'&&ch<='Z')ch=static_cast<char>(ch-'A'+'a');
            if(ch!=target[j]){matches=false;break;}
        }
        found=found||matches||p.SystemValueType==D3D_NAME_VIEWPORT_ARRAY_INDEX;
        onlyPosition=onlyPosition&&p.SystemValueType==D3D_NAME_POSITION&&p.Mask==15;
        // Unknown system semantics must not be mistaken for inert user
        // varyings, even if this compiler reports D3D_NAME_UNDEFINED.
        const auto lower=[](char ch) noexcept {return ch>='A'&&ch<='Z'?char(ch-'A'+'a'):ch;};
        const bool systemName=name.size()>=3&&lower(name[0])=='s'&&lower(name[1])=='v'&&name[2]=='_';
        if(p.SystemValueType==D3D_NAME_POSITION&&p.Mask==15&&p.ComponentType==D3D_REGISTER_COMPONENT_FLOAT32)++positions;
        else if(p.SystemValueType!=D3D_NAME_UNDEFINED||systemName||name.empty())userVaryings=false;
    }
    if(positionOnly)*positionOnly=onlyPosition&&!found;
    if(onlyUserVaryings)*onlyUserVaryings=userVaryings&&positions==1&&!found;
    return found?ViewportIndexOutput::present:ViewportIndexOutput::absent;
}
// A depth coverage PS may discard fragments but cannot export color,
// depth, coverage or UAV side effects. Reject consumed system inputs
// (screen-space dithering, sample masks, front face, etc.), unknown reflection and dynamic
// interfaces. Read-only textures/samplers/CBs retain original bindings.
inline bool reflectCoverageOnlyPixel(const void* bytes,SIZE_T size,ShaderReflectionScope* shared=nullptr) noexcept {
    ShaderReflectionScope local(bytes,size);
    auto* ref=shaderReflection(bytes,size,1024*1024,shared,local);
    if(!ref)return false;
    D3D11_SHADER_DESC d{};
    if(FAILED(ref->GetDesc(&d))||D3D11_SHVER_GET_TYPE(d.Version)!=D3D11_SHVER_PIXEL_SHADER||
       d.OutputParameters||d.InputParameters>32||d.BoundResources>128||ref->GetNumInterfaceSlots()||ref->IsSampleFrequencyShader())return false;
    for(UINT i=0;i<d.InputParameters;++i){
        D3D11_SIGNATURE_PARAMETER_DESC s{};
        if(FAILED(ref->GetInputParameterDesc(i,&s))||!s.SemanticName||!*s.SemanticName||
           s.Stream||s.Register>=32||!s.Mask||(s.Mask&~15u)||(s.ReadWriteMask&~s.Mask))return false;
        // DXBC signatures can retain SV_Position and SV_IsFrontFace even
        // when the executable never reads them (FC4 water coverage PS).
        // Only actual input reads can affect discard/coverage. Keep all
        // consumed system semantics refused, including position and face.
        if(!s.ReadWriteMask)continue;
        if(s.SystemValueType!=D3D_NAME_UNDEFINED)return false;
        std::string_view n(s.SemanticName);
        if(n.size()>=3&&(n[0]=='s'||n[0]=='S')&&(n[1]=='v'||n[1]=='V')&&n[2]=='_')return false;
    }
    for(UINT i=0;i<d.BoundResources;++i){
        D3D11_SHADER_INPUT_BIND_DESC b{};
        if(FAILED(ref->GetResourceBindingDesc(i,&b))||
           (b.Type!=D3D_SIT_CBUFFER&&b.Type!=D3D_SIT_TEXTURE&&b.Type!=D3D_SIT_SAMPLER))return false;
    }
    return true;
}
inline constexpr std::string_view nativeComposeVertex="39b88963fec388a430c27a5b55b44540be40b1ce9226d951912d0bd2bbf32172";
class VertexIdentityRegistry {
public:
    struct Identity {std::array<char,65> sha{};ViewportIndexOutput viewportIndex{};bool positionOnly{},onlyUserVaryings{};};
private:
    struct Entry {Microsoft::WRL::ComPtr<ID3D11VertexShader> shader;Identity identity;};
    static constexpr size_t capacity=8192;
    std::array<Entry,capacity> entries_{};
    std::mutex mutex_;
    // Open addressing, no deletion until quiescent reset. Retained COM
    // objects prevent pointer reuse. Mix aligned pointer bits before lookup.
    static size_t bucket(ID3D11VertexShader* shader) noexcept {
        auto x=reinterpret_cast<std::uintptr_t>(shader)>>4;
        x^=x>>12;x^=x>>24;
        return static_cast<size_t>(x)&(capacity-1);
    }
public:
    void add(ID3D11VertexShader* shader,const std::array<char,65>& sha,const void* bytes=nullptr,SIZE_T size=0) noexcept {
        if(!shader||!sha[0])return;
        std::lock_guard<std::mutex> lock(mutex_);
        const auto start=bucket(shader);
        for(size_t i=0;i<entries_.size();++i){
            auto& e=entries_[(start+i)&(entries_.size()-1)];
            if(e.shader.Get()==shader)return;
            if(!e.shader){e.shader=shader;e.identity.sha=sha;e.identity.viewportIndex=reflectViewportIndexOutput(bytes,size,&e.identity.positionOnly,&e.identity.onlyUserVaryings);return;}
        }
    }
    Identity lookup(ID3D11VertexShader* shader) noexcept {
        if(!shader)return {};
        std::lock_guard<std::mutex> lock(mutex_);
        const auto start=bucket(shader);
        for(size_t i=0;i<entries_.size();++i){const auto& e=entries_[(start+i)&(entries_.size()-1)];if(!e.shader)break;if(e.shader.Get()==shader)return e.identity;}
        return {};
    }
    // Same exact archived shader signature and runtime stage checks.
    // Borrowed context; caller receives one owning VS reference.
    HRESULT composeVertex(ID3D11DeviceContext* c,UINT width,UINT height,ID3D11VertexShader** out) noexcept {
        if(!c||!out||*out||!width||!height)return E_INVALIDARG;
        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;
        Microsoft::WRL::ComPtr<ID3D11HullShader> hs;
        Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;
        Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
        c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
        c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
        const auto id=lookup(vs.Get());
        if(!vs||hs||ds||gs||std::string_view(id.sha.data(),64)!=nativeComposeVertex||
           id.viewportIndex!=ViewportIndexOutput::absent)return E_INVALIDARG;
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        c->IAGetPrimitiveTopology(&topology);
        if(topology!=D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP)return E_INVALIDARG;
        UINT count=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
        D3D11_VIEWPORT vps[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        c->RSGetViewports(&count,vps);
        if(!count||count>D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE)return E_INVALIDARG;
        const auto& v=vps[0];
        if(v.TopLeftX!=0||v.TopLeftY!=0||v.Width!=float(width)||v.Height!=float(height)||
           v.MinDepth!=0||v.MaxDepth!=1)return E_INVALIDARG;
        *out=vs.Detach();return S_OK;
    }
    void reset() noexcept {std::lock_guard<std::mutex> lock(mutex_);for(auto& e:entries_)e={};}
};
// Original direct/instanced Draw arguments; diagnostic-only.
struct TraceDraw {FC4DrawKind kind{};UINT elements{},instances{},start{};INT base{};UINT firstInstance{};};
class PassTrace {
    using Unknown=Microsoft::WRL::ComPtr<IUnknown>;
    using Resource=Microsoft::WRL::ComPtr<ID3D11Resource>;
    using Texture=Microsoft::WRL::ComPtr<ID3D11Texture2D>;
public:
    struct Binding {UINT id{},slot{};FC4TargetInfo desc{};};
    struct RasterSnapshot {
        bool present{},producer{},scissorEnabled{},samplerBound{},geometryShaderBound{},hullShaderBound{},domainShaderBound{},depthBound{};
        std::array<char,65> vertexSha{};
        ViewportIndexOutput vertexViewportIndex{};
        UINT topology{},viewportCount{},scissorCount{},filter{},addressU{},addressV{},addressW{};
        // Sample mask, alpha-to-coverage, independent blend, effective
        // blend/logic masks (RT0/RT1), write masks RT0/RT1, fill, predicate.
        std::array<UINT,9> outputPolicy{};
        std::array<std::array<UINT,6>,16> viewports{};
        std::array<D3D11_RECT,16> scissors{};
    };
    struct Event {RasterSnapshot raster{};TraceDraw draw{};UINT segment{};UINT64 ordinal{};bool compute{};UINT backbufferMask{},viewportCount{},startupPresentSeq{};std::array<char,65> sha{};std::array<Binding,16> inputs{};std::array<Binding,8> outputs{};};
    static constexpr unsigned maxEvents=96,maxIds=128,maxSegments=3;
    struct ResolveLead {UINT segment{},sourceId{};UINT64 producerOrdinal{},ordinal{};FC4TargetInfo source{},destination{};UINT format{};bool backbuffer{};};
    unsigned resolveCount()const noexcept{return resolveCount_;}
    const ResolveLead& resolveLead(unsigned i)const noexcept{return resolves_[i];}
    struct Declaration {std::array<char,97> name{};UINT type{},slot{},count{},dimension{},returnType{};};
    struct Layout {std::array<char,65> sha{};bool compute{},available{},truncated{};UINT count{};std::array<Declaration,64> bindings{};};
    // Additional native-resolution candidates already in the exact registry.
    // Descriptors alone do not establish producer/consumer identity.
    static constexpr std::string_view singleSampleBlit="1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d";
    static constexpr std::string_view nativeMsaaBlit="e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2";
    static bool msaaPublicationCandidate(std::string_view sha) noexcept {
        if(sha==nativeMsaaBlit)return true;
        return sha=="d44dfe8af1bf1a227a1a28ed1a22f52b1c06e84e8eb815df2770999ea66c0874"||
               sha=="e2e8aff3c6009bf558672b685e332c9043718da1e37cc96bd10dca870d5cc89a";
    }
    static bool selected(std::string_view sha,bool compute) noexcept {
        if(compute)return sha=="10811a0e64f9fa3334933c9ccd7adc9ec58cfc2052b95da201863071a3c704e1"||sha=="9de8d342dd2c3f07d6c9d8cf8c2437f74b238374334d54bc372c8c0d7335787b";
        if(sha==nativeMsaaBlit)return true;
        constexpr std::string_view keys[]{"390f2145462da63d9db415f56f6be30171b833e38ef18cd048d6474f945891c5",
            "d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c",
            "37e4554b974755b5bb8138b4b76f7562c0ee42dee212d19bfe0a0656a5aa2efa",
            "333405084b10e592ff7707d7247fbe3b2915d44ce94316a834e61740990455a6",
            "02c2635b7292536a48de2a758abe99a35ef460581d82700ebe00f587343e29be",
            "e2e8aff3c6009bf558672b685e332c9043718da1e37cc96bd10dca870d5cc89a",
            "e7d0d852e737b39a2212e9590cc126a6da5cf77248720e18917e978e17e5bc58",
            "10a4e4ae9d76ebc262455d6c758394bf5b8eda743e79a5cbdb7f6d7433986a2f",
            "d44dfe8af1bf1a227a1a28ed1a22f52b1c06e84e8eb815df2770999ea66c0874",
            "e93204fe42471468c0f79dab72bf261e73881077fc5675d873de7d881e53572d",
            "cdc0d2c33b047b4fb5768caf5a6d54d4465162c71e89756858c46cbf00817fc6",
            "886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7",
            "130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5", // post-FX producer, exact v0.55 identity
            "1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d",
            "26f839760f5befbd4a793996d06dc3e8e9c22a121d2f0ac3f308a5c54f86cccb",
            "91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20",
            "f2ce2065e10dec235d49c707056594c57ec859ac3ecdb827fe8c5ed40f6a491d",
            "ef8da748538e72e6d1ec7ff13ef2bba25f9e4cef5464d81ed4bbfc14549a62c5",
            "785227afd8a5882f4fc1df9aa4d611bd3105927831d00684eae304aab2ae3aef",
            "3dc6eeb977dffbc77fea2c7a0b9797bab1b3de1b90ba5631700a20761c89c6ef",
            "d5f156e4275eb70cce703169b620e87c340721e1b4976fb3dc79e4f1a06f5aa2"};
        for(auto k:keys)if(sha==k)return true;
        return false;
    }
    // Opt-in native HDR leads: once per exact shader per segment, before compose.
    // Reuse the existing 32-event discovery budget; no new resource copies.
    bool preComposeLead(std::string_view sha) const noexcept {
        if(tailProducer_||!discoveryEnabled())return false;
        // Observed native FP16 output descriptor in seven archived captures;
        // exact shader semantics and identity of the final scene are unknown.
        constexpr std::string_view keys[]{"d1ae1b5e2af45a024b1316508d73e05fb5e60315fa1c43516f2aee071d34ed9c",
            "91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20",
            "df5f15eb5c9363d32b3dc1a259f147ad1988d9f9e8de821d670accd1c4a3adc8",
            "214023b74e078a53ea34d6de737962203ef17fcca3985178c8210db957d3351a",
            "127568d4e06916810b5e9825433de072a5143abc34afad2282910948414889e7",
            "ea2a798dbc7da2221bfe7adb11cff4b3361511e4bf4d84ac51a674a8433395e7",
            "e4873d55fb234c937cd19331ed8b5d7b321cb05bfde0ca721db7d1fa8f5e8359"};
        bool known=false;for(auto k:keys)if(k==sha){known=true;break;}
        if(!known)return false;
        for(unsigned i=count_;i>0;--i){
            const auto& e=events_[i-1];if(e.segment!=segment_)break;
            if(std::string_view(e.sha.data(),64)==sha)return false;
        }
        return true;
    }
    bool enabled() const noexcept {return segment_<=maxSegments&&count_<maxEvents;}
    bool discoveryEnabled() const noexcept {return enabled()&&segmentEvents_<32;}
    unsigned count()const noexcept{return count_;}
    const Event& event(unsigned i)const noexcept{return events_[i];}
    // Find the exact adjacent compose/publication pair in the current segment.
    // Binding identity is not actual pixel coverage, last writer or ownership.
    Event* publicationPair() noexcept {
        if(dropped_)return nullptr;
        for(unsigned i=count_;i>=2;--i){
            auto& blit=events_[i-1];const auto& producer=events_[i-2];
            if(blit.segment!=segment_)break;
            const std::string_view blitKey(blit.sha.data(),64);
            const UINT samples=blitKey==nativeMsaaBlit?2u:(blitKey==singleSampleBlit?1u:0u);
            if(!samples)continue;
            if(producer.segment!=segment_||producer.ordinal+1!=blit.ordinal||
               producer.compute||blit.compute||producer.backbufferMask||blit.backbufferMask!=1||
               std::string_view(producer.sha.data(),64)!="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5"||
               !producer.outputs[0].id||producer.outputs[0].id!=blit.inputs[0].id||
               producer.outputs[0].desc.format!=87||producer.outputs[0].desc.samples!=samples||
               blit.inputs[0].desc.format!=87||blit.inputs[0].desc.samples!=samples||
               producer.outputs[0].desc.width!=blit.inputs[0].desc.width||
               producer.outputs[0].desc.height!=blit.inputs[0].desc.height||
               producer.draw.kind!=FC4DrawDirect||blit.draw.kind!=FC4DrawDirect||
               producer.draw.elements!=4||blit.draw.elements!=4||
               producer.draw.instances!=1||blit.draw.instances!=1||
               producer.draw.start||blit.draw.start)continue;
            return blit.startupPresentSeq?nullptr:&blit;
        }
        return nullptr;
    }
    void boundary() noexcept {
        // Release only occupied identity slots; no 128-slot walk every Present.
        for(unsigned i=0;i<idCount_;++i)ids_[i].Reset();
        idCount_=0;segmentEvents_=0;tailInspections_=0;tailLimitHit_=false;tailProducer_=0;
        if(nonempty_){++segment_;nonempty_=false;}
    }
    void reset() noexcept {boundary();count_=0;segment_=1;dropped_=0;events_={};layouts_={};layoutCount_=0;resolves_={};resolveCount_=0;tailTotal_=tailLimitedSegments_=0;}
    unsigned layoutCount()const noexcept{return layoutCount_;}
    const Layout& layout(unsigned i)const noexcept{return layouts_[i];}
    // Call with the registry mutex held at shader creation; no bytecode retained.
    void reflect(const void* bytes,SIZE_T size,const std::array<char,65>& sha,bool compute,ShaderReflectionScope* shared=nullptr) noexcept {
        if(!selected(std::string_view(sha.data(),64),compute)||!bytes||size<32||size>16*1024*1024)return;
        for(unsigned i=0;i<layoutCount_;++i)if(layouts_[i].sha==sha)return;
        if(layoutCount_>=layouts_.size())return;
        auto& row=layouts_[layoutCount_++];row.sha=sha;row.compute=compute;
        ShaderReflectionScope local(bytes,size);
        auto* ref=shaderReflection(bytes,size,16*1024*1024,shared,local);
        if(!ref)return;
        D3D11_SHADER_DESC desc{};if(FAILED(ref->GetDesc(&desc)))return;
        const auto stage=D3D11_SHVER_GET_TYPE(desc.Version);
        if(stage!=(compute?D3D11_SHVER_COMPUTE_SHADER:D3D11_SHVER_PIXEL_SHADER))return;
        row.available=true;row.truncated=desc.BoundResources>row.bindings.size();
        for(UINT i=0;i<desc.BoundResources&&i<row.bindings.size();++i){
            D3D11_SHADER_INPUT_BIND_DESC d{};if(FAILED(ref->GetResourceBindingDesc(i,&d))||!d.Name){row.truncated=true;continue;}
            auto& b=row.bindings[row.count++];b.type=d.Type;b.slot=d.BindPoint;b.count=d.BindCount;b.dimension=d.Dimension;b.returnType=d.ReturnType;
            unsigned j=0;for(;j<96&&d.Name[j];++j){const unsigned char ch=d.Name[j];b.name[j]=ch>=32&&ch<=126&&ch!='\\'&&ch!='"'?static_cast<char>(ch):'_';}
            if(j==96&&d.Name[j])row.truncated=true;
        }
    }
    void capture(ID3D11DeviceContext* c,const std::array<char,65>& sha,UINT64 ordinal,bool compute,bool discovery=false,IDXGISwapChain* chain=nullptr,VertexIdentityRegistry* vertices=nullptr,const TraceDraw& draw={}) noexcept {
        if(!enabled()||!c||!ordinal||!sha[0]||(discovery?!discoveryEnabled():!selected(std::string_view(sha.data(),64),compute)))return;
        ++segmentEvents_;auto& e=events_[count_++];e={};e.segment=segment_;e.ordinal=ordinal;e.compute=compute;e.sha=sha;nonempty_=true;if(!compute)e.draw=draw;
        ID3D11ShaderResourceView* raw[16]{};
        if(compute)c->CSGetShaderResources(0,16,raw);else c->PSGetShaderResources(0,16,raw);
        for(UINT i=0;i<16;++i){
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> v;v.Attach(raw[i]);
            auto d=describeSampledView(v.Get());if(d.width)e.inputs[i]=binding(v.Get(),i,d);
        }
        if(compute){
            ID3D11UnorderedAccessView* rawOut[8]{};c->CSGetUnorderedAccessViews(0,8,rawOut);
            for(UINT i=0;i<8;++i){
                Microsoft::WRL::ComPtr<ID3D11UnorderedAccessView> v;v.Attach(rawOut[i]);if(!v)continue;
                D3D11_UNORDERED_ACCESS_VIEW_DESC d{};v->GetDesc(&d);
                if(d.ViewDimension==D3D11_UAV_DIMENSION_TEXTURE2D&&!d.Texture2D.MipSlice)e.outputs[i]=output(v.Get(),i,d.Format);
            }
        }else{
            // Compare transient canonical identity to the actual selected chain's
            // buffer zero. Never retain a swapchain buffer in the trace registry.
            Unknown backbuffer;
            if(chain){Texture tex;if(SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(tex.GetAddressOf()))))tex.As(&backbuffer);}
            c->RSGetViewports(&e.viewportCount,nullptr);
            ID3D11RenderTargetView* rawOut[8]{};c->OMGetRenderTargets(8,rawOut,nullptr);
            for(UINT i=0;i<8;++i){
                Microsoft::WRL::ComPtr<ID3D11RenderTargetView> v;v.Attach(rawOut[i]);if(!v)continue;
                D3D11_RENDER_TARGET_VIEW_DESC d{};v->GetDesc(&d);
                if(backbuffer){Resource res;v->GetResource(res.GetAddressOf());Unknown id;if(res&&SUCCEEDED(res.As(&id))&&id.Get()==backbuffer.Get())e.backbufferMask|=1u<<i;}
                if((d.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&!d.Texture2D.MipSlice)||d.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS)e.outputs[i]=output(v.Get(),i,d.Format);
            }
            if(e.outputs[0].id&&std::string_view(sha.data(),64)=="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5")tailProducer_=count_;
            // Exact producer with tracked RT0, or exact selected backbuffer
            // blit. No unrelated per-draw raster snapshots.
            const bool producer=e.outputs[0].id&&e.backbufferMask==0&&
                std::string_view(sha.data(),64)=="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5";
            if(producer||(e.backbufferMask==1&&(std::string_view(sha.data(),64)=="1f572a8b21b1d07e4afdcb038aac09162766e1dbce32e43cc519c6254d925b1d"||std::string_view(sha.data(),64)==nativeMsaaBlit))){
                auto& r=e.raster;r.producer=producer;
                D3D11_VIEWPORT vps[16]{};UINT n=16;c->RSGetViewports(&n,vps);
                UINT sc=16;c->RSGetScissorRects(&sc,r.scissors.data());
                if(n<=16&&sc<=16&&n==e.viewportCount){
                    r.present=true;r.viewportCount=n;r.scissorCount=sc;
                    for(UINT i=0;i<n;++i){
                        const float values[]{vps[i].TopLeftX,vps[i].TopLeftY,vps[i].Width,vps[i].Height,vps[i].MinDepth,vps[i].MaxDepth};
                        static_assert(sizeof(values)==6*sizeof(UINT));
                        std::memcpy(r.viewports[i].data(),values,sizeof(values));
                    }
                    Microsoft::WRL::ComPtr<ID3D11RasterizerState> raster;c->RSGetState(raster.GetAddressOf());
                    auto& p=r.outputPolicy;
                    p[7]=D3D11_FILL_SOLID;
                    if(raster){D3D11_RASTERIZER_DESC desc{};raster->GetDesc(&desc);r.scissorEnabled=desc.ScissorEnable!=FALSE;p[7]=desc.FillMode;}
                    Microsoft::WRL::ComPtr<ID3D11BlendState> blend;FLOAT factors[4]{};
                    c->OMGetBlendState(blend.GetAddressOf(),factors,&p[0]);
                    p[5]=p[6]=D3D11_COLOR_WRITE_ENABLE_ALL;
                    if(blend){
                        D3D11_BLEND_DESC bd{};blend->GetDesc(&bd);
                        p[1]=!!bd.AlphaToCoverageEnable;p[2]=!!bd.IndependentBlendEnable;
                        for(UINT i=0;i<2;++i){
                            const auto& rt=bd.RenderTarget[p[2]?i:0];
                            if(rt.BlendEnable)p[3]|=1u<<i;
                            p[5+i]=rt.RenderTargetWriteMask;
                        }
                        Microsoft::WRL::ComPtr<ID3D11BlendState1> blend1;
                        if(SUCCEEDED(blend.As(&blend1))){
                            D3D11_BLEND_DESC1 bd1{};blend1->GetDesc1(&bd1);
                            for(UINT i=0;i<2;++i)if(bd1.RenderTarget[bd1.IndependentBlendEnable?i:0].LogicOpEnable)p[4]|=1u<<i;
                        }
                    }
                    Microsoft::WRL::ComPtr<ID3D11Predicate> predicate;BOOL predicateValue=FALSE;
                    c->GetPredication(predicate.GetAddressOf(),&predicateValue);p[8]=predicate?1u:0u;
                    Microsoft::WRL::ComPtr<ID3D11SamplerState> sampler;c->PSGetSamplers(0,1,sampler.GetAddressOf());
                    if(sampler){D3D11_SAMPLER_DESC desc{};sampler->GetDesc(&desc);r.samplerBound=true;r.filter=desc.Filter;r.addressU=desc.AddressU;r.addressV=desc.AddressV;r.addressW=desc.AddressW;}
                    D3D11_PRIMITIVE_TOPOLOGY topology{};c->IAGetPrimitiveTopology(&topology);r.topology=topology;
                    Microsoft::WRL::ComPtr<ID3D11GeometryShader> gs;c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);r.geometryShaderBound=!!gs;
                    if(vertices){
                        Microsoft::WRL::ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
                        const auto identity=vertices->lookup(vs.Get());r.vertexSha=identity.sha;r.vertexViewportIndex=identity.viewportIndex;
                    }
                    Microsoft::WRL::ComPtr<ID3D11HullShader> hs;c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);r.hullShaderBound=!!hs;
                    Microsoft::WRL::ComPtr<ID3D11DomainShader> ds;c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);r.domainShaderBound=!!ds;
                    Microsoft::WRL::ComPtr<ID3D11DepthStencilView> depth;c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());r.depthBound=!!depth;
                }
            }
        }
    }
    // Inspect a bounded tail after the audited producer, irrespective of
    // draw size or shader digest. Do not intern unrelated resources merely
    // to test a match; only capture a draw with a producer RT0/RT1 SRV or a
    // selected-chain RTV. This does not prove shader access or coverage.
    bool publicationTail(ID3D11DeviceContext* c,IDXGISwapChain* chain,UINT64 ordinal) noexcept {
        if(!enabled()||!c||!chain||!ordinal)return false;
        // Owner-only monotonic command ordinals. Avoid reverse scanning the
        // event array on every draw before the producer or after the cap.
        if(!tailProducer_||tailLimitHit_)return false;
        const auto* producer=&events_[tailProducer_-1];
        if(producer->ordinal>=ordinal||events_[count_-1].ordinal==ordinal)return false;
        if(tailInspections_>=128||!discoveryEnabled()){
            if(!tailLimitHit_){tailLimitHit_=true;++tailLimitedSegments_;}
            return false;
        }
        ++tailInspections_;++tailTotal_;
        ID3D11ShaderResourceView* raw[16]{};c->PSGetShaderResources(0,16,raw);
        bool source=false;
        for(auto* ptr:raw){
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> v;v.Attach(ptr);
            if(v&&!source){Resource res;v->GetResource(res.GetAddressOf());Unknown id;
                if(res&&SUCCEEDED(res.As(&id))){
                    const auto luminance=producer->outputs[1].id;
                    source=id.Get()==ids_[producer->outputs[0].id-1].Get()||
                        (luminance&&id.Get()==ids_[luminance-1].Get());
                }}
        }
        if(source)return true;
        Texture back;Unknown identity;
        if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf())))||FAILED(back.As(&identity)))return false;
        ID3D11RenderTargetView* targets[8]{};c->OMGetRenderTargets(8,targets,nullptr);
        bool destination=false;
        for(auto* ptr:targets){
            Microsoft::WRL::ComPtr<ID3D11RenderTargetView> v;v.Attach(ptr);
            if(v&&!destination){Resource res;v->GetResource(res.GetAddressOf());Unknown id;
                destination=res&&SUCCEEDED(res.As(&id))&&id.Get()==identity.Get();}
        }
        return destination;
    }
    // Only observe whole, typed color resolves sourced from the exact
    // producer's RT0 in the same segment. No GPU reads or destination retention.
    void resolve(ID3D11Resource* dst,UINT ds,ID3D11Resource* src,UINT ss,DXGI_FORMAT format,UINT64 ordinal,IDXGISwapChain* chain) noexcept {
        if(!src||!dst||ds||ss||!ordinal||segment_>maxSegments||resolveCount_>=resolves_.size()||format!=DXGI_FORMAT_B8G8R8A8_UNORM)return;
        Unknown sid,did;if(FAILED(src->QueryInterface(IID_PPV_ARGS(sid.GetAddressOf())))||FAILED(dst->QueryInterface(IID_PPV_ARGS(did.GetAddressOf())))||sid.Get()==did.Get())return;
        UINT id=0;for(UINT i=0;i<idCount_;++i)if(ids_[i].Get()==sid.Get()){id=i+1;break;}if(!id)return;
        const Event* producer=nullptr;
        for(unsigned i=count_;i>0;--i){
            const auto& e=events_[i-1];if(e.segment!=segment_)break;
            if(e.ordinal>=ordinal||e.compute||std::string_view(e.sha.data(),64)!="130fccec962f039c6103e73c605a77c53ad71cf9329348f466bbf5af7dddd0b5")continue;
            if(e.outputs[0].id==id){producer=&e;break;}
        }
        if(!producer)return;
        Texture a,b;if(FAILED(src->QueryInterface(IID_PPV_ARGS(a.GetAddressOf())))||FAILED(dst->QueryInterface(IID_PPV_ARGS(b.GetAddressOf()))))return;
        D3D11_TEXTURE2D_DESC x{},y{};a->GetDesc(&x);b->GetDesc(&y);
        if(x.ArraySize!=1||y.ArraySize!=1||x.MipLevels!=1||y.MipLevels!=1||x.SampleDesc.Count<=1||y.SampleDesc.Count!=1||
           x.Width!=y.Width||x.Height!=y.Height||x.Format!=format||y.Format!=format||y.Usage!=D3D11_USAGE_DEFAULT)return;
        const auto& prior=producer->outputs[0].desc;
        if(prior.width!=x.Width||prior.height!=x.Height||prior.samples!=x.SampleDesc.Count||prior.format!=format)return;
        bool back=false;Texture buf;Unknown bid;
        if(chain&&SUCCEEDED(chain->GetBuffer(0,IID_PPV_ARGS(buf.GetAddressOf())))&&SUCCEEDED(buf.As(&bid)))back=bid.Get()==did.Get();
        resolves_[resolveCount_++]={segment_,id,producer->ordinal,ordinal,{x.Width,x.Height,x.SampleDesc.Count,static_cast<UINT>(x.Format)},{y.Width,y.Height,y.SampleDesc.Count,static_cast<UINT>(y.Format)},static_cast<UINT>(format),back};
    }
    std::string json()const {
        std::string s="{\"schema\":1,\"identity_dropped\":"+std::to_string(dropped_)+",\"events\":[";
        auto views=[&](const auto& items){
            s+='[';bool first=true;
            for(const auto& b:items){if(!b.id)continue;if(!first)s+=',';first=false;
                s+="["+std::to_string(b.slot)+","+std::to_string(b.id)+","+std::to_string(b.desc.width)+","+std::to_string(b.desc.height)+","+std::to_string(b.desc.samples)+","+std::to_string(b.desc.format)+"]";
            }s+=']';
        };
        for(unsigned i=0;i<count_;++i){const auto& e=events_[i];if(i)s+=',';
            s+="{\"segment\":"+std::to_string(e.segment)+",\"ordinal\":"+std::to_string(e.ordinal)+",\"stage\":\""+(e.compute?"compute":"pixel")+"\",\"sha256\":\""+std::string(e.sha.data())+"\",\"inputs\":";
            views(e.inputs);s+=",\"outputs\":";views(e.outputs);s+=",\"backbuffer_rtv_mask\":"+std::to_string(e.backbufferMask)+",\"viewport_count\":"+std::to_string(e.viewportCount);
            if(e.startupPresentSeq)s+=",\"startup_present_seq\":"+std::to_string(e.startupPresentSeq);
            if(e.draw.kind!=FC4DrawUnknown){
                const auto& d=e.draw;
                s+=",\"draw\":["+std::to_string(d.kind)+","+std::to_string(d.elements)+","+std::to_string(d.instances)+","+
                    std::to_string(d.start)+","+std::to_string(d.base)+","+std::to_string(d.firstInstance)+"]";
            }
            const auto& r=e.raster;
            if(r.present){
                s+=r.producer?",\"producer_raster_state\":{\"viewport_words\":[":",\"final_blit_state\":{\"viewport_words\":[";
                for(UINT j=0;j<r.viewportCount;++j){if(j)s+=',';s+='[';for(UINT k=0;k<6;++k){if(k)s+=',';s+=std::to_string(r.viewports[j][k]);}s+=']';}
                s+="],\"scissors\":[";
                for(UINT j=0;j<r.scissorCount;++j){if(j)s+=',';const auto& q=r.scissors[j];s+="["+std::to_string(q.left)+","+std::to_string(q.top)+","+std::to_string(q.right)+","+std::to_string(q.bottom)+"]";}
                s+="],\"scissor_enabled\":"+std::string(r.scissorEnabled?"true":"false")+",\"sampler0\":";
                if(r.samplerBound)s+="["+std::to_string(r.filter)+","+std::to_string(r.addressU)+","+std::to_string(r.addressV)+","+std::to_string(r.addressW)+"]";else s+="null";
                s+=",\"topology\":"+std::to_string(r.topology)+",\"geometry_shader_bound\":"+std::string(r.geometryShaderBound?"true":"false")+",\"vertex_sha256\":";
                if(r.vertexSha[0])s+="\""+std::string(r.vertexSha.data())+"\"";else s+="null";
                s+=",\"hull_shader_bound\":"+std::string(r.hullShaderBound?"true":"false");
                s+=",\"domain_shader_bound\":"+std::string(r.domainShaderBound?"true":"false");
                s+=",\"depth_bound\":"+std::string(r.depthBound?"true":"false");
                s+=",\"vertex_viewport_index_output\":";
                s+=r.vertexViewportIndex==ViewportIndexOutput::unknown?"null":
                    (r.vertexViewportIndex==ViewportIndexOutput::present?"true":"false");
                s+=",\"output_policy\":[";
                for(unsigned k=0;k<r.outputPolicy.size();++k){if(k)s+=',';s+=std::to_string(r.outputPolicy[k]);}
                s+="]}";
            }
            s+='}';
        }s+="],\"layouts\":[";
        for(unsigned i=0;i<layoutCount_;++i){const auto& row=layouts_[i];if(i)s+=',';
            s+="{\"sha256\":\""+std::string(row.sha.data())+"\",\"stage\":\""+(row.compute?"compute":"pixel")+"\",\"available\":"+(row.available?"true":"false")+",\"truncated\":"+(row.truncated?"true":"false")+",\"bindings\":[";
            for(unsigned j=0;j<row.count;++j){const auto& b=row.bindings[j];if(j)s+=',';
                s+="{\"name\":\""+std::string(b.name.data())+"\",\"type\":"+std::to_string(b.type)+",\"slot\":"+std::to_string(b.slot)+",\"count\":"+std::to_string(b.count)+",\"dimension\":"+std::to_string(b.dimension)+",\"return_type\":"+std::to_string(b.returnType)+"}";
            }s+="]}";
        }s+="],\"resolve_leads\":[";
        for(unsigned i=0;i<resolveCount_;++i){const auto& r=resolves_[i];if(i)s+=',';
            auto desc=[](const FC4TargetInfo& x){return "["+std::to_string(x.width)+","+std::to_string(x.height)+","+std::to_string(x.samples)+","+std::to_string(x.format)+"]";};
            s+="{\"segment\":"+std::to_string(r.segment)+",\"source_id\":"+std::to_string(r.sourceId)+",\"producer_ordinal\":"+std::to_string(r.producerOrdinal)+",\"ordinal\":"+std::to_string(r.ordinal)+",\"source\":"+desc(r.source)+",\"destination\":"+desc(r.destination)+",\"format\":"+std::to_string(r.format)+",\"destination_backbuffer\":"+(r.backbuffer?"true":"false")+"}";
        }return s+"],\"publication_tail\":{\"inspected\":"+std::to_string(tailTotal_)+",\"limited_segments\":"+std::to_string(tailLimitedSegments_)+"}}";
    }
private:
    std::array<Unknown,maxIds> ids_{};
    std::array<Event,maxEvents> events_{};
    unsigned idCount_{},count_{},segment_{1},dropped_{},segmentEvents_{};bool nonempty_{};
    std::array<Layout,24> layouts_{};unsigned layoutCount_{};
    std::array<ResolveLead,12> resolves_{};unsigned resolveCount_{};
    unsigned tailInspections_{},tailTotal_{},tailLimitedSegments_{},tailProducer_{};bool tailLimitHit_{};
    template<class View> Binding binding(View* v,UINT slot,FC4TargetInfo desc) noexcept {
        if(!v||!desc.width||!desc.height||!desc.samples||!desc.format)return {};
        Resource res;v->GetResource(res.GetAddressOf());Texture tex;
        if(!res||FAILED(res.As(&tex)))return {};
        D3D11_TEXTURE2D_DESC td{};tex->GetDesc(&td);
        if(td.ArraySize!=1||td.MipLevels!=1)return {};
        Microsoft::WRL::ComPtr<IDXGIResource> dxgi;DXGI_USAGE usage=0;
        if(FAILED(res.As(&dxgi))||FAILED(dxgi->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return {};
        Unknown identity;if(FAILED(res.As(&identity)))return {};
        for(UINT i=0;i<idCount_;++i)if(ids_[i].Get()==identity.Get())return {i+1,slot,desc};
        if(idCount_>=maxIds){++dropped_;return {};}
        ids_[idCount_]=std::move(identity);return {++idCount_,slot,desc};
    }
    template<class View> Binding output(View* v,UINT slot,UINT format) noexcept {
        Resource res;v->GetResource(res.GetAddressOf());Texture tex;
        if(!res||FAILED(res.As(&tex)))return {};
        D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
        return binding(v,slot,{d.Width,d.Height,d.SampleDesc.Count,format});
    }
};
}
