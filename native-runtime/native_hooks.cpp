#include "native_hooks.hpp"
#include "gate.hpp"
#include "temporal_registry.hpp"
#include "reflection.hpp"
#include <cstring>
#include <MinHook.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
using Microsoft::WRL::ComPtr;
namespace {
using Create = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11PixelShader**);
using Bind = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11PixelShader*,ID3D11ClassInstance* const*,UINT);
using Draw = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT);
using Indexed = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,INT);
Create origCreate{}; Bind origBind{}; Draw origDraw{}; Indexed origIndexed{};
std::array<void*,4> targets{}; unsigned installed{};
ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context;
struct Entry { ComPtr<ID3D11PixelShader> shader; fc4::TemporalSlots slots{}; UINT kind{}; std::array<char,65> digest{}; };
std::array<Entry,128> entries{}; std::mutex mutex;
std::atomic<UINT> created{0}; std::atomic<bool> active{false};
DWORD owner{}; FC4Sink sink{}; fc4native::Gate gate; Entry bound;
bool initialized{};
bool identify(const void* bytes,SIZE_T size,Entry& entry) noexcept {
    if (!bytes || size<32 || size>16*1024*1024) return false;
    BCRYPT_ALG_HANDLE alg{}; std::array<UCHAR,32> hash{};
    if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return false;
    const auto result=BCryptHash(alg,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(bytes)),static_cast<ULONG>(size),hash.data(),static_cast<ULONG>(hash.size()));
    BCryptCloseAlgorithmProvider(alg,0); if (result<0) return false;
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<hash.size();++i){entry.digest[i*2]=digits[hash[i]>>4];entry.digest[i*2+1]=digits[hash[i]&15];}
    if(auto slots=fc4::findTemporalShader(std::string_view(entry.digest.data(),64))){
        entry.slots=*slots;entry.kind=FC4MatchSignature;return true;
    }
    if(reflectTemporalCandidate(bytes,size,entry.slots)){entry.kind=FC4MatchReflection;return true;}
    return false;
}
HRESULT STDMETHODCALLTYPE hookCreatePixelShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11PixelShader** out) noexcept {
    const auto hr=origCreate(d,bytes,size,l,out);
    if (active.load() && d==device.Get() && SUCCEEDED(hr) && out && *out) {
        ++created;
        Entry candidate;
        if (identify(bytes,size,candidate)) {
            std::lock_guard<std::mutex> lock(mutex);
            for(auto& e:entries) if(e.shader.Get()==*out) return hr;
            for(auto& e:entries) if(!e.shader) {candidate.shader=*out;e=candidate;break;}
        }
    }
    return hr;
}
bool onOwner(ID3D11DeviceContext* c) noexcept {return active.load() && c==context.Get() && GetCurrentThreadId()==owner;}
void STDMETHODCALLTYPE hookPSSetShader(ID3D11DeviceContext* c,ID3D11PixelShader* s,ID3D11ClassInstance* const* instances,UINT count) noexcept {
    origBind(c,s,instances,count);
    if (!onOwner(c) || !gate.remaining()) return;
    bound={};
    if(s) {std::lock_guard<std::mutex> lock(mutex);for(const auto& e:entries) if(e.shader.Get()==s){bound=e;break;}}
    gate.bind(bound.kind!=FC4MatchUnknown);
}
template<class View> FC4TargetInfo targetInfo(View* view,UINT format) noexcept {
    FC4TargetInfo out{};if(!view)return out;
    ComPtr<ID3D11Resource> res;view->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> tex;if(!res||FAILED(res.As(&tex)))return out;
    D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
    out={d.Width,d.Height,d.SampleDesc.Count,format};return out;
}
void observe(ID3D11DeviceContext* c) noexcept {
    if(!onOwner(c) || !gate.take() || bound.kind==FC4MatchUnknown || !sink) return;
    ComPtr<ID3D11PixelShader> ps; c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(ps.Get()!=bound.shader.Get()) return;
    FC4Observation o{}; const auto& s=bound.slots;
    o.matchKind=bound.kind;std::memcpy(o.shaderSha256,bound.digest.data(),bound.digest.size());
    const int indices[]{s.motion,s.motionHistory,s.color,s.colorHistory,s.accumulation};
    for(unsigned i=0;i<5;++i) {
        if(indices[i]<0) continue;
        ComPtr<ID3D11ShaderResourceView> view; c->PSGetShaderResources(static_cast<UINT>(indices[i]),1,view.GetAddressOf());
        if(!view) continue;
        ComPtr<ID3D11Resource> res; view->GetResource(res.GetAddressOf());
        ComPtr<ID3D11Texture2D> tex; if(!res || FAILED(res.As(&tex))) continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC v{}; view->GetDesc(&v);
        if(v.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D || v.Texture2D.MostDetailedMip!=0) continue;
        D3D11_TEXTURE2D_DESC d{}; tex->GetDesc(&d);
        o.width[i]=d.Width; o.height[i]=d.Height; o.samples[i]=d.SampleDesc.Count; o.format[i]=static_cast<UINT>(v.Format);
    }
    if(s.constants>=0){ComPtr<ID3D11Buffer> cb;c->PSGetConstantBuffers(static_cast<UINT>(s.constants),1,cb.GetAddressOf());if(cb){D3D11_BUFFER_DESC d{};cb->GetDesc(&d);o.constantBytes=d.ByteWidth;}}
    ComPtr<ID3D11RenderTargetView> rtv;ComPtr<ID3D11DepthStencilView> dsv;
    c->OMGetRenderTargets(1,rtv.GetAddressOf(),dsv.GetAddressOf());
    if(rtv){D3D11_RENDER_TARGET_VIEW_DESC d{};rtv->GetDesc(&d);
        if((d.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&d.Texture2D.MipSlice==0)||d.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS)o.output=targetInfo(rtv.Get(),static_cast<UINT>(d.Format));}
    if(dsv){D3D11_DEPTH_STENCIL_VIEW_DESC d{};dsv->GetDesc(&d);
        if((d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2D&&d.Texture2D.MipSlice==0)||d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2DMS)o.depth=targetInfo(dsv.Get(),static_cast<UINT>(d.Format));}
    sink(&o);
}
void STDMETHODCALLTYPE hookDraw(ID3D11DeviceContext* c,UINT n,UINT start) noexcept {observe(c);origDraw(c,n,start);}
void STDMETHODCALLTYPE hookDrawIndexed(ID3D11DeviceContext* c,UINT n,UINT start,INT base) noexcept {observe(c);origIndexed(c,n,start,base);}
// Lifecycle calls require exclusive ownership and no concurrent D3D work.
bool cleanup() noexcept {
    active=false;
    for(unsigned i=0;i<installed;++i){auto s=MH_DisableHook(targets[i]);if(s!=MH_OK&&s!=MH_ERROR_DISABLED&&s!=MH_ERROR_NOT_CREATED)return false;}
    while(installed){auto s=MH_RemoveHook(targets[installed-1]);if(s!=MH_OK&&s!=MH_ERROR_NOT_CREATED)return false;--installed;}
    if(initialized && MH_Uninitialize()!=MH_OK)return false;
    initialized=false;bound={};for(auto& e:entries)e={};device.Reset();context.Reset();sink=nullptr;owner=0;return true;
}
}
extern "C" BOOL WINAPI FC4Start(ID3D11Device* d,ID3D11DeviceContext* c,FC4Sink out) noexcept {
    if(initialized||!d||!c||!out||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return FALSE;
    ComPtr<ID3D11Device> actual;c->GetDevice(actual.GetAddressOf());if(actual.Get()!=d)return FALSE;
    // Reject a shared MinHook instance; do not manipulate another mod's hooks.
    if(MH_Initialize()!=MH_OK)return FALSE;
    initialized=true;device=d;context=c;owner=GetCurrentThreadId();sink=out;gate={};created=0;
    auto dv=*reinterpret_cast<void***>(d);auto cv=*reinterpret_cast<void***>(c);
    // ID3D11Device / ID3D11DeviceContext COM ABI, including IUnknown slots.
    targets={dv[15],cv[9],cv[13],cv[12]};
    const void* hooks[]{reinterpret_cast<void*>(&hookCreatePixelShader),reinterpret_cast<void*>(&hookPSSetShader),reinterpret_cast<void*>(&hookDraw),reinterpret_cast<void*>(&hookDrawIndexed)};
    void** originals[]{reinterpret_cast<void**>(&origCreate),reinterpret_cast<void**>(&origBind),reinterpret_cast<void**>(&origDraw),reinterpret_cast<void**>(&origIndexed)};
    for(unsigned i=0;i<targets.size();++i){if(MH_CreateHook(targets[i],const_cast<void*>(hooks[i]),originals[i])!=MH_OK){cleanup();return FALSE;}++installed;}
    for(auto target:targets)if(MH_QueueEnableHook(target)!=MH_OK){cleanup();return FALSE;}
    if(MH_ApplyQueued()!=MH_OK){cleanup();return FALSE;}
    active=true;return TRUE;
}
extern "C" BOOL WINAPI FC4Stop() noexcept {if(!initialized)return TRUE;if(GetCurrentThreadId()!=owner)return FALSE;return cleanup()?TRUE:FALSE;}
extern "C" UINT WINAPI FC4CreatedShaders() noexcept {return created.load();}
