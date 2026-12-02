#include "native_hooks.hpp"
#include "gate.hpp"
#include "temporal_registry.hpp"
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
struct Entry { ComPtr<ID3D11PixelShader> shader; const fc4::TemporalSlots* slots{}; };
std::array<Entry,128> entries{}; std::mutex mutex;
std::atomic<UINT> created{0}; std::atomic<bool> active{false};
DWORD owner{}; FC4Sink sink{}; fc4native::Gate gate; Entry bound;
bool initialized{};
const fc4::TemporalSlots* identify(const void* bytes,SIZE_T size) noexcept {
    if (!bytes || size<32 || size>16*1024*1024) return nullptr;
    BCRYPT_ALG_HANDLE alg{}; std::array<UCHAR,32> hash{};
    if (BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0) return nullptr;
    const auto result=BCryptHash(alg,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(bytes)),static_cast<ULONG>(size),hash.data(),static_cast<ULONG>(hash.size()));
    BCryptCloseAlgorithmProvider(alg,0); if (result<0) return nullptr;
    constexpr char digits[]="0123456789abcdef"; std::array<char,64> hex{};
    for (size_t i=0;i<hash.size();++i) {hex[i*2]=digits[hash[i]>>4];hex[i*2+1]=digits[hash[i]&15];}
    return fc4::findTemporalShader(std::string_view(hex.data(),hex.size()));
}
HRESULT STDMETHODCALLTYPE hookCreatePixelShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11PixelShader** out) noexcept {
    const auto hr=origCreate(d,bytes,size,l,out);
    if (active.load() && d==device.Get() && SUCCEEDED(hr) && out && *out) {
        ++created;
        if (auto slots=identify(bytes,size)) {
            std::lock_guard<std::mutex> lock(mutex);
            for(auto& e:entries) if(e.shader.Get()==*out) return hr;
            for(auto& e:entries) if(!e.shader) {e.shader=*out;e.slots=slots;break;}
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
    gate.bind(bound.slots!=nullptr);
}
void observe(ID3D11DeviceContext* c) noexcept {
    if(!onOwner(c) || !gate.take() || !bound.slots || !sink) return;
    ComPtr<ID3D11PixelShader> ps; c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(ps.Get()!=bound.shader.Get()) return;
    FC4Observation o{}; const auto& s=*bound.slots;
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
