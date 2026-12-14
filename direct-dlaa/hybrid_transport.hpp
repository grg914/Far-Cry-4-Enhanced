#pragma once
// Actual BackendInputs transport. SDK-free; never initializes NGX, hooks or
// publishes to a game render target. Owner calls from the isolated immediate
// render context; process lifetime on uncertain retirement.
#include "direct_dlaa_runtime.hpp"
#include "../neural-rendering/nr_d3d11_preflight.hpp"
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <array>
#include <cmath>
#include <new>
namespace fc4direct {
class HybridTransport final {
    using T11=ID3D11Texture2D;
    using R12=ID3D12Resource;
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    struct Shared { Ptr<T11> eleven;Ptr<R12> twelve; };
    struct Fence { Ptr<ID3D11Fence> eleven;Ptr<ID3D12Fence> twelve; };
public:
    struct Resources {
        R12* color{}; R12* depth{}; R12* motion{}; R12* output{};
    };
    // Record only: no submission, no queue waits, no external resource
    // access. Inputs enter/leave NON_PIXEL_SHADER_RESOURCE, output UAV.
    // S_OK is a recorder's assertion of full output, not proof of inference.
    using Recorder=HRESULT(*)(void*,ID3D12GraphicsCommandList*,const Resources&) noexcept;
    static HybridTransport* create() noexcept {return new(std::nothrow) HybridTransport;}
    // If work was submitted and retirement is uncertain, quarantine the
    // entire owner including held caller resources until process exit.
    static void destroy(HybridTransport*& p) noexcept {
        if(p&&!p->inFlight_)delete p;
        p=nullptr;
    }
    HRESULT open(ID3D11DeviceContext* context,UINT w,UINT h,UINT ow,UINT oh) noexcept {
        if(opened_||terminal_||!context||context->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE||
           !w||!h||ow<w||oh<h||ow>16384||oh>16384)return E_INVALIDARG;
        terminal_=true; // no partial initialization retry
        context->GetDevice(device11_.GetAddressOf());
        if(!device11_)return E_FAIL;
        context_=context;
        Ptr<ID3D11Device5> d5;Ptr<IDXGIDevice> dx;Ptr<IDXGIAdapter> adapter;
        if(FAILED(device11_.As(&d5))||FAILED(context_.As(&context4_))||
           FAILED(device11_.As(&dx))||FAILED(dx->GetAdapter(adapter.GetAddressOf())))return E_NOINTERFACE;
        DXGI_ADAPTER_DESC ad{};
        if(FAILED(adapter->GetDesc(&ad)))return E_FAIL;
        HRESULT hr=D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,IID_PPV_ARGS(device12_.GetAddressOf()));
        if(FAILED(hr))return hr;
        const auto luid=device12_->GetAdapterLuid();
        if(luid.LowPart!=ad.AdapterLuid.LowPart||luid.HighPart!=ad.AdapterLuid.HighPart||
           device12_->GetNodeCount()!=1)return E_FAIL;
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;q.NodeMask=1;
        if(FAILED(hr=device12_->CreateCommandQueue(&q,IID_PPV_ARGS(queue_.GetAddressOf())))||
           FAILED(hr=device12_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(allocator_.GetAddressOf())))||
           FAILED(hr=device12_->CreateCommandList(1,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),nullptr,IID_PPV_ARGS(list_.GetAddressOf())))||
           FAILED(hr=list_->Close()))return hr;
        constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(unsigned i=0;i<4;++i)
            if(FAILED(hr=share(d5.Get(),surfaces_[i],formats[i],i==3?ow:w,i==3?oh:h,i==3)))return hr;
        if(FAILED(hr=makeFence(d5.Get(),from11_))||FAILED(hr=makeFence(d5.Get(),from12_)))return hr;
        if(FAILED(hr=device12_->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(controlFence_.GetAddressOf()))))return hr;
        event_=CreateEventW(nullptr,FALSE,FALSE,nullptr);if(!event_)return E_FAIL;
        w_=w;h_=h;ow_=ow;oh_=oh;thread_=GetCurrentThreadId();
        opened_=true;terminal_=false;return S_OK;
    }
    ID3D12Device* device12() const noexcept {return opened_&&!terminal_?device12_.Get():nullptr;}
    bool terminal() const noexcept {return terminal_;}
    bool retired() const noexcept {
        return opened_&&!terminal_&&!inFlight_&&GetCurrentThreadId()==thread_&&
            controlFence_->GetCompletedValue()==controlTick_&&
            from11_.eleven->GetCompletedValue()==2*serial_&&from12_.twelve->GetCompletedValue()==serial_&&
            SUCCEEDED(device11_->GetDeviceRemovedReason())&&SUCCEEDED(device12_->GetDeviceRemovedReason());
    }
    // Caller has released all vendor features and all descriptors referring
    // to the old resources. Keep device, queue, fences and serials unchanged.
    HRESULT resize(ID3D11DeviceContext* context,UINT w,UINT h,UINT ow,UINT oh) noexcept {
        if(!retired()||!fc4nr::sameObject(context,context_.Get())||!w||!h||ow<w||oh<h||ow>16384||oh>16384)
            return E_INVALIDARG;
        if(w==w_&&h==h_&&ow==ow_&&oh==oh_)return S_OK;
        Ptr<ID3D11Device5> d5;
        HRESULT hr=device11_.As(&d5);if(FAILED(hr))return fail(hr);
        std::array<Shared,4> replacement{};
        constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(unsigned i=0;i<4;++i)
            if(FAILED(hr=share(d5.Get(),replacement[i],formats[i],i==3?ow:w,i==3?oh:h,i==3)))return fail(hr);
        surfaces_.swap(replacement);
        w_=w;h_=h;ow_=ow;oh_=oh;return S_OK;
    }
    // Feature creation can record GPU commands. Retire each creation on
    // a separate private fence before any frame is recorded. No D3D11 work.
    HRESULT setup(Recorder record,void* owner) noexcept {
        if(!opened_||terminal_||inFlight_||!record||GetCurrentThreadId()!=thread_||controlTick_==UINT64_MAX-1)return E_INVALIDARG;
        if(controlFence_->GetCompletedValue()!=controlTick_||from11_.eleven->GetCompletedValue()!=2*serial_||
           from12_.twelve->GetCompletedValue()!=serial_||FAILED(device12_->GetDeviceRemovedReason())||
           FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        HRESULT hr=allocator_->Reset();if(FAILED(hr))return fail(hr);
        hr=list_->Reset(allocator_.Get(),nullptr);if(FAILED(hr))return fail(hr);
        const Resources resources{surfaces_[0].twelve.Get(),surfaces_[1].twelve.Get(),surfaces_[2].twelve.Get(),surfaces_[3].twelve.Get()};
        // Shared resources remain COMMON: setup must not read/write them.
        hr=record(owner,list_.Get(),resources);
        if(hr!=S_OK){list_->Close();return fail(FAILED(hr)?hr:E_FAIL);}
        hr=list_->Close();if(FAILED(hr))return fail(hr);
        inFlight_=true;
        ID3D12CommandList* lists[]{list_.Get()};queue_->ExecuteCommandLists(1,lists);
        const UINT64 target=controlTick_+1;
        if(FAILED(hr=queue_->Signal(controlFence_.Get(),target)))return fail(hr);
        if(!bounded(controlFence_.Get(),target)||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        controlTick_=target;inFlight_=false;return S_OK;
    }
    HRESULT run(ID3D11DeviceContext* context,const BackendInputs& in,Recorder record,void* owner) noexcept {
        if(!opened_||terminal_||inFlight_||GetCurrentThreadId()!=thread_||!record||
           !fc4nr::sameObject(context,context_.Get())||!admit(in))return E_INVALIDARG;
        if(serial_>=(UINT64_MAX-2)/2)return fail(E_FAIL);
        if(FAILED(device11_->GetDeviceRemovedReason())||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        if(from11_.eleven->GetCompletedValue()!=2*serial_||from12_.twelve->GetCompletedValue()!=serial_)return fail(E_FAIL);
        HRESULT hr=allocator_->Reset();if(FAILED(hr))return fail(hr);
        hr=list_->Reset(allocator_.Get(),nullptr);if(FAILED(hr))return fail(hr);
        for(unsigned i=0;i<4;++i)barrier(surfaces_[i].twelve.Get(),D3D12_RESOURCE_STATE_COMMON,
            i==3?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        const Resources resources{surfaces_[0].twelve.Get(),surfaces_[1].twelve.Get(),surfaces_[2].twelve.Get(),surfaces_[3].twelve.Get()};
        hr=record(owner,list_.Get(),resources);
        if(hr!=S_OK){list_->Close();return fail(FAILED(hr)?hr:E_FAIL);}
        for(unsigned i=0;i<4;++i)barrier(surfaces_[i].twelve.Get(),
            i==3?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        hr=list_->Close();if(FAILED(hr))return fail(hr);
        // All validation and recording before touching the live context.
        T11* textures[]{in.color,in.depth,in.motion,in.output};
        for(unsigned i=0;i<4;++i)held_[i]=textures[i];
        inFlight_=true;
        for(unsigned i=0;i<3;++i)context_->CopyResource(surfaces_[i].eleven.Get(),textures[i]);
        const UINT64 input=2*serial_+1,result=serial_+1,retired=input+1;
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),input)))return fail(hr);
        context_->Flush();
        if(FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        // Wait for input on CPU with a bound BEFORE putting a cross-API wait
        // on a queue. An unresolved fence must not strand the game's queue.
        if(!bounded(from11_.eleven.Get(),input))return fail(HRESULT_FROM_WIN32(ERROR_TIMEOUT));
        if(FAILED(hr=queue_->Wait(from11_.twelve.Get(),input)))return fail(hr);
        ID3D12CommandList* lists[]{list_.Get()};queue_->ExecuteCommandLists(1,lists);
        if(FAILED(hr=queue_->Signal(from12_.twelve.Get(),result)))return fail(hr);
        if(!bounded(from12_.twelve.Get(),result)||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        // Output is still private to the existing backend. No game target
        // write or CS/OM binding change. Caller publishes only on S_OK.
        if(FAILED(hr=context4_->Wait(from12_.eleven.Get(),result)))return fail(hr);
        context_->CopyResource(in.output,surfaces_[3].eleven.Get());
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),retired)))return fail(hr);
        context_->Flush();
        if(!bounded(from11_.eleven.Get(),retired)||FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        ++serial_;inFlight_=false;
        for(auto& p:held_)p.Reset();
        return S_OK;
    }
private:
    HybridTransport()=default;
    ~HybridTransport(){if(event_)CloseHandle(event_);}
    HybridTransport(const HybridTransport&)=delete;
    HybridTransport& operator=(const HybridTransport&)=delete;
    HRESULT fail(HRESULT hr) noexcept {terminal_=true;return hr;}
    bool admit(const BackendInputs& in) const noexcept {
        if(!in.physicalDesc||in.width!=w_||in.height!=h_||!std::isfinite(in.jitterX)||!std::isfinite(in.jitterY)||
           !std::isfinite(in.mvScaleX)||!std::isfinite(in.mvScaleY)||in.mvScaleX<=0||in.mvScaleY<=0||
           !std::isfinite(in.frameTimeMs)||in.frameTimeMs<0)return false;
        T11* textures[]{in.color,in.depth,in.motion,in.output};
        constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(unsigned i=0;i<4;++i) {
            if(!textures[i])return false;
            Ptr<ID3D11Device> owner; textures[i]->GetDevice(owner.GetAddressOf());
            if(!fc4nr::sameObject(owner.Get(),device11_.Get()))return false;
            for(unsigned j=0;j<i;++j)if(fc4nr::sameObject(textures[i],textures[j]))return false;
            D3D11_TEXTURE2D_DESC d{};in.physicalDesc(textures[i],&d);
            constexpr UINT flags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
            if(d.Width!=(i==3?ow_:w_)||d.Height!=(i==3?oh_:h_)||d.Format!=formats[i]||
               d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality!=0||
               d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags||d.BindFlags!=flags)return false;
        }
        return true;
    }
    HRESULT share(ID3D11Device5* d5,Shared& s,DXGI_FORMAT f,UINT w,UINT h,bool output) noexcept {
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_DEFAULT;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC d{};d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;d.Width=w;d.Height=h;
        d.DepthOrArraySize=1;d.MipLevels=1;d.Format=f;d.SampleDesc.Count=1;
        d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
        if(output)d.Flags|=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        HRESULT hr=device12_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_SHARED,&d,D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(s.twelve.GetAddressOf()));
        if(FAILED(hr))return hr;
        HANDLE handle=nullptr;hr=device12_->CreateSharedHandle(s.twelve.Get(),nullptr,GENERIC_ALL,nullptr,&handle);
        if(FAILED(hr)||!handle){if(handle)CloseHandle(handle);return FAILED(hr)?hr:E_FAIL;}
        hr=d5->OpenSharedResource1(handle,IID_PPV_ARGS(s.eleven.GetAddressOf()));CloseHandle(handle);
        if(FAILED(hr)||!s.eleven)return FAILED(hr)?hr:E_FAIL;
        D3D11_TEXTURE2D_DESC a{};s.eleven->GetDesc(&a); // private, not a virtualized engine allocation
        if(a.Width!=w||a.Height!=h||a.Format!=f||a.MipLevels!=1||a.ArraySize!=1||
           a.SampleDesc.Count!=1||a.SampleDesc.Quality!=0||a.Usage!=D3D11_USAGE_DEFAULT||
           !(a.BindFlags&D3D11_BIND_SHADER_RESOURCE))return E_FAIL;
        return S_OK;
    }
    HRESULT makeFence(ID3D11Device5* d5,Fence& f) noexcept {
        auto hr=device12_->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(f.twelve.GetAddressOf()));
        if(FAILED(hr))return hr;
        HANDLE handle=nullptr;hr=device12_->CreateSharedHandle(f.twelve.Get(),nullptr,GENERIC_ALL,nullptr,&handle);
        if(FAILED(hr)||!handle){if(handle)CloseHandle(handle);return FAILED(hr)?hr:E_FAIL;}
        hr=d5->OpenSharedFence(handle,IID_PPV_ARGS(f.eleven.GetAddressOf()));CloseHandle(handle);
        return hr;
    }
    template<class F> bool bounded(F* f,UINT64 v) noexcept {
        const auto current=f->GetCompletedValue();
        if(current==UINT64_MAX||current>v)return false;
        if(current==v)return true;
        return ResetEvent(event_)&&SUCCEEDED(f->SetEventOnCompletion(v,event_))&&
            WaitForSingleObject(event_,500)==WAIT_OBJECT_0&&f->GetCompletedValue()==v;
    }
    void barrier(R12* texture,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to) noexcept {
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource=texture;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore=from;b.Transition.StateAfter=to;list_->ResourceBarrier(1,&b);
    }
    Ptr<ID3D11Device> device11_;Ptr<ID3D11DeviceContext> context_;Ptr<ID3D11DeviceContext4> context4_;
    Ptr<ID3D12Device> device12_;Ptr<ID3D12CommandQueue> queue_;Ptr<ID3D12CommandAllocator> allocator_;
    Ptr<ID3D12GraphicsCommandList> list_;
    std::array<Shared,4> surfaces_{};std::array<Ptr<T11>,4> held_{};
    Fence from11_,from12_;Ptr<ID3D12Fence> controlFence_;UINT64 controlTick_{};HANDLE event_{};
    UINT w_{},h_{},ow_{},oh_{};DWORD thread_{};UINT64 serial_{};
    bool opened_{},terminal_{},inFlight_{};
};
}
