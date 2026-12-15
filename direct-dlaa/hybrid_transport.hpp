#pragma once
// Actual BackendInputs transport. SDK-free; never initializes NGX, hooks or
// publishes to a game render target. Owner calls from the isolated immediate
// render context; process lifetime on uncertain retirement.
#include "direct_dlaa_runtime.hpp"
#include "../neural-rendering/nr_d3d11_preflight.hpp"
#include "../private-ngx/latewarp_parameter_contract.hpp"
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <array>
#include <cmath>
#include <new>
#include <cstdint>
#include <cstring>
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
    struct WarpResources {R12* scene{},*ui{},*depth{},*motion{},*output{};};
    using WarpRecorder=HRESULT(*)(void*,ID3D12GraphicsCommandList*,const WarpResources&) noexcept;
    // Separate display-sized surfaces on the same device/queue/session.
    // RGBA8 remains the live contract. FP16 is a private capability probe.
    // Caller releases the vendor feature before clearing or replacing them.
    DXGI_FORMAT warpColorFormat()const noexcept{return warpColorFormat_;}
    HRESULT prepareWarp(ID3D11DeviceContext* c,UINT w,UINT h,DXGI_FORMAT color=DXGI_FORMAT_R8G8B8A8_UNORM) noexcept {
        if(!retired()||!fc4nr::sameObject(c,context_.Get())||w!=ow_||h!=oh_||
           (color!=DXGI_FORMAT_R8G8B8A8_UNORM&&color!=DXGI_FORMAT_R16G16B16A16_FLOAT))return E_INVALIDARG;
        if(warpWidth_==w&&warpHeight_==h)return warpColorFormat_==color?S_OK:E_INVALIDARG;
        if(warpWidth_||warpHeight_)return E_INVALIDARG;
        Ptr<ID3D11Device5> d5;if(FAILED(device11_.As(&d5)))return E_NOINTERFACE;
        std::array<Shared,5> next{};
        for(unsigned i=0;i<5;++i){
            auto hr=share(d5.Get(),next[i],warpFormat(i,color),w,h,i==4);
            if(FAILED(hr))return hr; // no GPU work, leave SR transport intact
        }
        // Dedicated allocator/list and fence pair: the SR transport keeps
        // its own serials. Both paths use the existing same-device queue.
        if(!warpAllocator_){
            Ptr<ID3D12CommandAllocator> allocator;Ptr<ID3D12GraphicsCommandList> list;
            Fence from11,from12;
            HRESULT hr=device12_->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(allocator.GetAddressOf()));
            if(FAILED(hr))return hr;
            if(FAILED(hr=device12_->CreateCommandList(1,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator.Get(),nullptr,IID_PPV_ARGS(list.GetAddressOf())))||
               FAILED(hr=list->Close())||FAILED(hr=makeFence(d5.Get(),from11))||FAILED(hr=makeFence(d5.Get(),from12)))return hr;
            warpAllocator_=allocator;warpList_=list;warpFrom11_=from11;warpFrom12_=from12;
        }
        warpSurfaces_.swap(next);warpWidth_=w;warpHeight_=h;warpColorFormat_=color;return S_OK;
    }
    // Nonblocking retirement check. A successful submission may still be
    // pending; only the exact return fence permits allocator/resource reuse.
    // S_FALSE means busy, not a failed backend or a reusable output.
    HRESULT pollWarp() noexcept {
        if(!opened_||terminal_||GetCurrentThreadId()!=thread_)return E_FAIL;
        if(!warpPending_)return S_OK;
        if(FAILED(device11_->GetDeviceRemovedReason())||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        const auto a=warpFrom11_.eleven->GetCompletedValue(),b=warpFrom12_.twelve->GetCompletedValue();
        if(a==UINT64_MAX||b==UINT64_MAX||a>2*warpSerial_||b>warpSerial_)return fail(E_FAIL);
        if(a!=2*warpSerial_||b!=warpSerial_)return S_FALSE;
        warpPending_=false;
        for(auto& p:warpHeld_)p.Reset();
        return S_OK;
    }
    bool releaseWarp() noexcept {
        if(pollWarp()!=S_OK||!retired())return false;
        for(auto& s:warpSurfaces_)s=Shared{};
        warpWidth_=warpHeight_=0;warpColorFormat_=DXGI_FORMAT_UNKNOWN;return true;
    }
    // Qualification path: reuse the existing bounded synchronous fences.
    // Never claim low-latency suitability or publish directly to swapchain.
    // Four inputs D3D11 -> D3D12; private output returns D3D11 after fence.
    HRESULT runWarp(ID3D11DeviceContext* c,const fc4warp::Inputs<T11>& in,
                    WarpRecorder record,void* owner,bool seedOutput=false) noexcept {
        if(!record||!retired()||!fc4nr::sameObject(c,context_.Get())||!admitWarp(in))return E_INVALIDARG;
        if(serial_>=(UINT64_MAX-2)/2)return fail(E_FAIL);
        HRESULT hr=allocator_->Reset();if(FAILED(hr))return fail(hr);
        hr=list_->Reset(allocator_.Get(),nullptr);if(FAILED(hr))return fail(hr);
        T11* textures[]{in.scene,in.ui,in.depth,in.motion,in.output};
        for(unsigned i=0;i<5;++i)warpHeld_[i]=textures[i];
        // Retain the entire operation even on uncertain recorder failure.
        inFlight_=true;
        for(unsigned i=0;i<5;++i)barrier(warpSurfaces_[i].twelve.Get(),D3D12_RESOURCE_STATE_COMMON,
            i==4?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        const WarpResources resources{warpSurfaces_[0].twelve.Get(),warpSurfaces_[1].twelve.Get(),
            warpSurfaces_[2].twelve.Get(),warpSurfaces_[3].twelve.Get(),warpSurfaces_[4].twelve.Get()};
        hr=record(owner,list_.Get(),resources);
        if(hr!=S_OK){list_->Close();return fail(FAILED(hr)?hr:E_FAIL);}
        for(unsigned i=0;i<5;++i)barrier(warpSurfaces_[i].twelve.Get(),
            i==4?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        hr=list_->Close();if(FAILED(hr))return fail(hr);
        for(unsigned i=0;i<4;++i)context_->CopyResource(warpSurfaces_[i].eleven.Get(),textures[i]);
        // Qualification only: seed the actual D3D12 shared output, not
        // merely the D3D11 return, so previous output cannot pass a test.
        if(seedOutput||warpColorFormat_==DXGI_FORMAT_R16G16B16A16_FLOAT)
            context_->CopyResource(warpSurfaces_[4].eleven.Get(),textures[4]);
        const UINT64 input=2*serial_+1,result=serial_+1,retiredValue=input+1;
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),input)))return fail(hr);
        context_->Flush();
        if(!bounded(from11_.eleven.Get(),input)||FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        if(FAILED(hr=queue_->Wait(from11_.twelve.Get(),input)))return fail(hr);
        ID3D12CommandList* lists[]{list_.Get()};queue_->ExecuteCommandLists(1,lists);
        if(FAILED(hr=queue_->Signal(from12_.twelve.Get(),result)))return fail(hr);
        if(!bounded(from12_.twelve.Get(),result)||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        if(FAILED(hr=context4_->Wait(from12_.eleven.Get(),result)))return fail(hr);
        context_->CopyResource(in.output,warpSurfaces_[4].eleven.Get());
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),retiredValue)))return fail(hr);
        context_->Flush();
        if(!bounded(from11_.eleven.Get(),retiredValue)||FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        ++serial_;inFlight_=false;
        for(auto& p:warpHeld_)p.Reset();
        return S_OK; // transport retirement, not output pixel correctness
    }
    // Queue-only warp submission. No CPU fence waits, no readback and no
    // swapchain publication. A single outstanding slot is intentional:
    // an occupied slot refuses without touching input/output resources.
    // Same immediate context is ordered after the GPU wait and return copy;
    // the caller may enqueue private HUD composition on it, not consume
    // the image on CPU or another context before retirement.
    HRESULT submitWarp(ID3D11DeviceContext* c,const fc4warp::Inputs<T11>& in,
                        WarpRecorder record,void* owner,bool seedOutput=false) noexcept {
        if(!record||!fc4nr::sameObject(c,context_.Get())||!srRetired()||!admitWarp(in)||
           !warpAllocator_||!warpList_)return E_INVALIDARG;
        const auto poll=pollWarp();
        if(poll!=S_OK)return poll==S_FALSE?DXGI_ERROR_WAS_STILL_DRAWING:poll;
        if(warpSerial_>=(UINT64_MAX-2)/2)return fail(E_FAIL);
        HRESULT hr=warpAllocator_->Reset();if(FAILED(hr))return fail(hr);
        hr=warpList_->Reset(warpAllocator_.Get(),nullptr);if(FAILED(hr))return fail(hr);
        T11* textures[]{in.scene,in.ui,in.depth,in.motion,in.output};
        for(unsigned i=0;i<5;++i)warpHeld_[i]=textures[i];
        warpPending_=true; // uncertain failure retains the entire slot
        const auto transition=[&](unsigned i,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to) noexcept {
            D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource=warpSurfaces_[i].twelve.Get();b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore=from;b.Transition.StateAfter=to;warpList_->ResourceBarrier(1,&b);
        };
        for(unsigned i=0;i<5;++i)transition(i,D3D12_RESOURCE_STATE_COMMON,
            i==4?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        const WarpResources resources{warpSurfaces_[0].twelve.Get(),warpSurfaces_[1].twelve.Get(),
            warpSurfaces_[2].twelve.Get(),warpSurfaces_[3].twelve.Get(),warpSurfaces_[4].twelve.Get()};
        hr=record(owner,warpList_.Get(),resources);
        if(hr!=S_OK){warpList_->Close();return fail(FAILED(hr)?hr:E_FAIL);}
        for(unsigned i=0;i<5;++i)transition(i,i==4?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:
            D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        hr=warpList_->Close();if(FAILED(hr))return fail(hr);
        for(unsigned i=0;i<4;++i)context_->CopyResource(warpSurfaces_[i].eleven.Get(),textures[i]);
        // Qualification only: seed the actual D3D12 shared output, not
        // merely the D3D11 return, so previous output cannot pass a test.
        if(seedOutput||warpColorFormat_==DXGI_FORMAT_R16G16B16A16_FLOAT)
            context_->CopyResource(warpSurfaces_[4].eleven.Get(),textures[4]);
        const UINT64 input=2*warpSerial_+1,result=warpSerial_+1,returned=input+1;
        if(FAILED(hr=context4_->Signal(warpFrom11_.eleven.Get(),input)))return fail(hr);
        // Flush only to submit the D3D11 producer signal, not to wait.
        context_->Flush();
        if(FAILED(device11_->GetDeviceRemovedReason())||FAILED(hr=queue_->Wait(warpFrom11_.twelve.Get(),input)))return fail(E_FAIL);
        ID3D12CommandList* lists[]{warpList_.Get()};queue_->ExecuteCommandLists(1,lists);
        if(FAILED(hr=queue_->Signal(warpFrom12_.twelve.Get(),result)))return fail(hr);
        if(FAILED(hr=context4_->Wait(warpFrom12_.eleven.Get(),result)))return fail(hr);
        context_->CopyResource(in.output,warpSurfaces_[4].eleven.Get());
        if(FAILED(hr=context4_->Signal(warpFrom11_.eleven.Get(),returned)))return fail(hr);
        ++warpSerial_;
        // Submit the consumer signal even if no Present follows. No CPU
        // retirement wait here; next owner-thread poll checks both fences.
        context_->Flush();
        if(FAILED(device11_->GetDeviceRemovedReason())||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        return S_OK;
    }
    static HybridTransport* create() noexcept {return new(std::nothrow) HybridTransport;}
    // If work was submitted and retirement is uncertain, quarantine the
    // entire owner including held caller resources until process exit.
    static void destroy(HybridTransport*& p) noexcept {
        if(p&&p->pending_)p->settle();
        if(p&&!p->inFlight_&&!p->warpPending_)delete p;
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
    bool retired() noexcept {return !warpPending_&&srRetired();}
    // Pass 281: a deferred SR/NR frame is retired here, on the owner thread,
    // before anything may reuse its allocator, descriptors or surfaces.
    bool srRetired() noexcept {
        if(pending_&&FAILED(settle()))return false;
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
        if(warpWidth_||warpHeight_)return E_INVALIDARG; // release warp feature first
        Ptr<ID3D11Device5> d5;
        HRESULT hr=device11_.As(&d5);if(FAILED(hr))return fail(hr);
        std::array<Shared,4> replacement{};
        constexpr DXGI_FORMAT formats[]{DXGI_FORMAT_R16G16B16A16_FLOAT,DXGI_FORMAT_R32_FLOAT,DXGI_FORMAT_R16G16_FLOAT,DXGI_FORMAT_R16G16B16A16_FLOAT};
        for(unsigned i=0;i<4;++i)
            if(FAILED(hr=share(d5.Get(),replacement[i],formats[i],i==3?ow:w,i==3?oh:h,i==3)))return fail(hr);
        auditReadback_.Reset();auditCpu_.Reset();auditGpu_.Reset();
        surfaces_.swap(replacement);
        w_=w;h_=h;ow_=ow;oh_=oh;return S_OK;
    }
    // Feature creation can record GPU commands. Retire each creation on
    // a separate private fence before any frame is recorded. No D3D11 work.
    HRESULT setup(Recorder record,void* owner) noexcept {
        if(pending_&&FAILED(settle()))return E_FAIL;
        if(!opened_||terminal_||inFlight_||warpPending_||!record||GetCurrentThreadId()!=thread_||controlTick_==UINT64_MAX-1)return E_INVALIDARG;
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
    // Record both passes before submitting either. The two lists share one
    // allocator, reset once after the preceding frame has retired. Separate
    // ExecuteCommandLists calls and the intermediate UAV -> SRV transition
    // order the producer before the consumer without a CPU fence in between.
    // Audit is qualification-only CPU inspection, never the image transport.
    HRESULT run(ID3D11DeviceContext* context,const BackendInputs& in,Recorder record,void* owner,
                Recorder second=nullptr,bool audit=false) noexcept {
        // SR uses separate command storage/fences; its input copy and
        // signal are ordered after the warp return on the D3D11 context.
        // The existing synchronous SR submission retires that dependency.
        if(!record||!srRetired()||!fc4nr::sameObject(context,context_.Get())||!admit(in))return E_INVALIDARG;
        if(serial_>=(UINT64_MAX-2)/2||controlTick_>=UINT64_MAX-1)return fail(E_FAIL);
        if(audit&&!prepareAudit())return fail(E_FAIL);
        HRESULT hr=allocator_->Reset();
        if(FAILED(hr))return fail(hr);
        if(second&&!secondList_){
            hr=device12_->CreateCommandList(1,D3D12_COMMAND_LIST_TYPE_DIRECT,allocator_.Get(),nullptr,
                                             IID_PPV_ARGS(secondList_.GetAddressOf()));
            if(FAILED(hr)||FAILED(hr=secondList_->Close()))return fail(hr);
        }
        hr=recordPass(list_.Get(),record,owner,audit&&!second);
        if(FAILED(hr))return fail(hr);
        if(second){
            hr=recordPass(secondList_.Get(),second,owner,audit);
            if(FAILED(hr))return fail(hr);
        }
        T11* textures[]{in.color,in.depth,in.motion,in.output};
        for(unsigned i=0;i<4;++i)held_[i]=textures[i];
        inFlight_=true;
        for(unsigned i=0;i<3;++i)context_->CopyResource(surfaces_[i].eleven.Get(),textures[i]);
        const UINT64 input=2*serial_+1,result=serial_+1,retiredValue=input+1;
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),input)))return fail(hr);
        context_->Flush();
        if(FAILED(device11_->GetDeviceRemovedReason()))return fail(E_FAIL);
        // Queue Wait orders all D3D12 work after the producer. The bounded
        // final D3D11 fence transitively retires both GPU dependencies.
        if(FAILED(hr=queue_->Wait(from11_.twelve.Get(),input)))return fail(hr);
        ID3D12CommandList* lists[]{list_.Get()};queue_->ExecuteCommandLists(1,lists);
        if(second) {
            lists[0]=secondList_.Get();
            queue_->ExecuteCommandLists(1,lists);
        }
        if(FAILED(hr=queue_->Signal(from12_.twelve.Get(),result)))return fail(hr);
        // Only CPU readback needs early completion. Normal frames enqueue
        // the return copy immediately, still behind the D3D12 result fence.
        if(FAILED(device12_->GetDeviceRemovedReason()) ||
           (audit && (!bounded(from12_.twelve.Get(),result)||!verifyAudit())))return fail(E_FAIL);
        if(FAILED(hr=context4_->Wait(from12_.eleven.Get(),result)))return fail(hr);
        context_->CopyResource(in.output,surfaces_[3].eleven.Get());
        if(FAILED(hr=context4_->Signal(from11_.eleven.Get(),retiredValue)))return fail(hr);
        // Pass 281: no CPU wait in a normal frame. The waits above order both
        // GPUs; the CPU only waits before reusing this frame's storage (next
        // run, setup, resize). Waiting here stalled the CPU until the GPU had
        // finished the whole frame so far, every frame: 115 -> 50 fps in the
        // 2026-12-15 trial with NR off. Audit frames stay synchronous.
        pending_=true;
        if(deferRetirement_&&!audit)return S_OK;
        return settle();
    }
    // Exactly one SR/NR frame may be pending. Retire it (bounded wait).
    HRESULT settle() noexcept {
        if(!pending_)return S_OK;
        if(terminal_||GetCurrentThreadId()!=thread_)return E_FAIL;
        const UINT64 result=serial_+1,retiredValue=2*serial_+2;
        pending_=false;
        if(from11_.eleven->GetCompletedValue()!=retiredValue)context_->Flush();
        if(!bounded(from11_.eleven.Get(),retiredValue)||from12_.twelve->GetCompletedValue()!=result||
           FAILED(device11_->GetDeviceRemovedReason())||FAILED(device12_->GetDeviceRemovedReason()))return fail(E_FAIL);
        ++serial_;inFlight_=false;
        for(auto& p:held_)p.Reset();
        return S_OK;
    }
    void setDeferredRetirement(bool on) noexcept {deferRetirement_=on;}
    bool deferredPending() const noexcept {return pending_;}
    UINT64 auditedPixels() const noexcept {return auditedPixels_;}

private:
    HybridTransport()=default;
    ~HybridTransport(){if(event_)CloseHandle(event_);}
    HybridTransport(const HybridTransport&)=delete;
    HybridTransport& operator=(const HybridTransport&)=delete;
    HRESULT fail(HRESULT hr) noexcept {terminal_=true;return hr;}
    HRESULT recordPass(ID3D12GraphicsCommandList* pass,Recorder record,void* owner,bool audit) noexcept {
        HRESULT hr=pass->Reset(allocator_.Get(),nullptr);if(FAILED(hr))return hr;
        for(unsigned i=0;i<4;++i)passBarrier(pass,surfaces_[i].twelve.Get(),D3D12_RESOURCE_STATE_COMMON,
            i==3?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        const Resources resources{surfaces_[0].twelve.Get(),surfaces_[1].twelve.Get(),surfaces_[2].twelve.Get(),surfaces_[3].twelve.Get()};
        if(audit) {
            ID3D12DescriptorHeap* heaps[]{auditGpu_.Get()};pass->SetDescriptorHeaps(1,heaps);
            const float poison[]{-65504.f,-65504.f,-65504.f,-65504.f};
            pass->ClearUnorderedAccessViewFloat(auditGpu_->GetGPUDescriptorHandleForHeapStart(),
                auditCpu_->GetCPUDescriptorHandleForHeapStart(),resources.output,poison,0,nullptr);
            D3D12_RESOURCE_BARRIER u{};u.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;u.UAV.pResource=resources.output;pass->ResourceBarrier(1,&u);
        }
        hr=record(owner,pass,resources);
        if(hr!=S_OK){pass->Close();return FAILED(hr)?hr:E_FAIL;}
        if(audit) {
            passBarrier(pass,resources.output,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,D3D12_RESOURCE_STATE_COPY_SOURCE);
            D3D12_TEXTURE_COPY_LOCATION src{},dst{};
            src.pResource=resources.output;src.Type=D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.pResource=auditReadback_.Get();dst.Type=D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;dst.PlacedFootprint=auditLayout_;
            pass->CopyTextureRegion(&dst,0,0,0,&src,nullptr);
            passBarrier(pass,resources.output,D3D12_RESOURCE_STATE_COPY_SOURCE,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        }
        for(unsigned i=0;i<4;++i)passBarrier(pass,surfaces_[i].twelve.Get(),
            i==3?D3D12_RESOURCE_STATE_UNORDERED_ACCESS:D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE,D3D12_RESOURCE_STATE_COMMON);
        return pass->Close();
    }
    bool prepareAudit() noexcept {
        auditedPixels_=0;
        if(auditReadback_)return auditCpu_&&auditGpu_;
        auto* out=surfaces_[3].twelve.Get();
        const auto d=out->GetDesc();
        UINT rows=0;UINT64 rowBytes=0,total=0;
        device12_->GetCopyableFootprints(&d,0,1,0,&auditLayout_,&rows,&rowBytes,&total);
        if(rows!=oh_||rowBytes!=UINT64(ow_)*8||!total||total>SIZE_MAX)return false;
        D3D12_HEAP_PROPERTIES heap{};heap.Type=D3D12_HEAP_TYPE_READBACK;heap.CreationNodeMask=heap.VisibleNodeMask=1;
        D3D12_RESOURCE_DESC b{};b.Dimension=D3D12_RESOURCE_DIMENSION_BUFFER;b.Width=total;b.Height=1;
        b.DepthOrArraySize=1;b.MipLevels=1;b.SampleDesc.Count=1;b.Layout=D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if(FAILED(device12_->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_NONE,&b,D3D12_RESOURCE_STATE_COPY_DEST,
            nullptr,IID_PPV_ARGS(auditReadback_.GetAddressOf()))))return false;
        D3D12_DESCRIPTOR_HEAP_DESC hd{};hd.Type=D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;hd.NumDescriptors=1;hd.NodeMask=1;
        if(FAILED(device12_->CreateDescriptorHeap(&hd,IID_PPV_ARGS(auditCpu_.GetAddressOf()))))return false;
        hd.Flags=D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        if(FAILED(device12_->CreateDescriptorHeap(&hd,IID_PPV_ARGS(auditGpu_.GetAddressOf()))))return false;
        D3D12_UNORDERED_ACCESS_VIEW_DESC uv{};uv.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;uv.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        device12_->CreateUnorderedAccessView(out,nullptr,&uv,auditCpu_->GetCPUDescriptorHandleForHeapStart());
        device12_->CopyDescriptorsSimple(1,auditGpu_->GetCPUDescriptorHandleForHeapStart(),auditCpu_->GetCPUDescriptorHandleForHeapStart(),hd.Type);
        auditBytes_=static_cast<SIZE_T>(total);return true;
    }
    bool verifyAudit() noexcept {
        void* data=nullptr;D3D12_RANGE read{0,auditBytes_};
        if(FAILED(auditReadback_->Map(0,&read,&data))||!data)return false;
        UINT64 bad=0;
        for(UINT y=0;y<oh_;++y) {
            const auto* row=static_cast<const unsigned char*>(data)+auditLayout_.Offset+size_t(y)*auditLayout_.Footprint.RowPitch;
            for(UINT x=0;x<ow_;++x){
                std::uint16_t v[4]{};std::memcpy(v,row+size_t(x)*8,8);
                // RGB coverage and finite values only: alpha is not an NR contract.
                if((v[0]==0xfbff&&v[1]==0xfbff&&v[2]==0xfbff)||
                   (v[0]&0x7c00)==0x7c00||(v[1]&0x7c00)==0x7c00||(v[2]&0x7c00)==0x7c00)++bad;
            }
        }
        D3D12_RANGE none{0,0};auditReadback_->Unmap(0,&none);
        if(bad)return false;
        auditedPixels_=UINT64(ow_)*oh_;return true;
    }
    bool admit(const BackendInputs& in) const noexcept {
        if(!in.physicalDesc||in.width!=w_||in.height!=h_||!std::isfinite(in.jitterX)||!std::isfinite(in.jitterY)||
           !std::isfinite(in.rasterX)||!std::isfinite(in.rasterY)||std::abs(in.rasterX)>.5f||std::abs(in.rasterY)>.5f||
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
    bool admitWarp(const fc4warp::Inputs<T11>& in)const noexcept {
        if(!warpWidth_||!warpHeight_||in.width!=warpWidth_||in.height!=warpHeight_||!in.frame||
           in.depthConvention!=fc4warp::DepthConvention::reverseZ)return false;
        T11* textures[]{in.scene,in.ui,in.depth,in.motion,in.output};
        for(unsigned i=0;i<5;++i){
            if(!textures[i])return false;
            for(unsigned j=0;j<i;++j)if(fc4nr::sameObject(textures[i],textures[j]))return false;
            Ptr<ID3D11Device> owner;textures[i]->GetDevice(owner.GetAddressOf());
            if(!fc4nr::sameObject(owner.Get(),device11_.Get()))return false;
            D3D11_TEXTURE2D_DESC d{};textures[i]->GetDesc(&d);
            if(d.Width!=warpWidth_||d.Height!=warpHeight_||d.Format!=warpFormat(i,warpColorFormat_)||d.MipLevels!=1||
               d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||d.Usage!=D3D11_USAGE_DEFAULT||
               d.CPUAccessFlags||d.MiscFlags||!(d.BindFlags&D3D11_BIND_SHADER_RESOURCE)||
               (i==4&&!(d.BindFlags&D3D11_BIND_UNORDERED_ACCESS)))return false;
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
        passBarrier(list_.Get(),texture,from,to);
    }
    static void passBarrier(ID3D12GraphicsCommandList* pass,R12* texture,D3D12_RESOURCE_STATES from,D3D12_RESOURCE_STATES to) noexcept {
        D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
        b.Transition.pResource=texture;b.Transition.Subresource=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore=from;b.Transition.StateAfter=to;pass->ResourceBarrier(1,&b);
    }
    Ptr<ID3D11Device> device11_;Ptr<ID3D11DeviceContext> context_;Ptr<ID3D11DeviceContext4> context4_;
    Ptr<ID3D12Device> device12_;Ptr<ID3D12CommandQueue> queue_;Ptr<ID3D12CommandAllocator> allocator_;
    Ptr<ID3D12GraphicsCommandList> list_,secondList_;
    std::array<Shared,4> surfaces_{};std::array<Ptr<T11>,4> held_{};
    static constexpr DXGI_FORMAT warpFormat(unsigned i,DXGI_FORMAT color)noexcept {
        return i==2?DXGI_FORMAT_R32_FLOAT:i==3?DXGI_FORMAT_R16G16_FLOAT:color;
    }
    DXGI_FORMAT warpColorFormat_{DXGI_FORMAT_UNKNOWN};
    std::array<Shared,5> warpSurfaces_{};std::array<Ptr<T11>,5> warpHeld_{};
    UINT warpWidth_{},warpHeight_{};
    Ptr<ID3D12CommandAllocator> warpAllocator_;Ptr<ID3D12GraphicsCommandList> warpList_;
    Fence warpFrom11_,warpFrom12_;UINT64 warpSerial_{};bool warpPending_{};
    Fence from11_,from12_;Ptr<ID3D12Fence> controlFence_;UINT64 controlTick_{};HANDLE event_{};
    Ptr<R12> auditReadback_;Ptr<ID3D12DescriptorHeap> auditCpu_,auditGpu_;
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT auditLayout_{};SIZE_T auditBytes_{};UINT64 auditedPixels_{};
    UINT w_{},h_{},ow_{},oh_{};DWORD thread_{};UINT64 serial_{};
    bool opened_{},terminal_{},inFlight_{},pending_{},deferRetirement_{};
};
}
