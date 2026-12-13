// Standalone controlled host. No game, NVIDIA SDK or vendor DLL.
// WARP default; --hardware opts in to the default hardware adapter.
// Measures synthetic transport only, never DLSS-NR inference or game latency.
#define NOMINMAX
#include "nr_d3d11_preflight.hpp"
#include "nr_interop_timeline.hpp"
#include <d3d11_4.h>
#include <d3d12.h>
#include <d3dcompiler.h>
#include <dxgi1_4.h>
#include <windows.h>
#include <algorithm>
#include <vector>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
using namespace fc4nr;
namespace {
UINT width=64, height=64;
using Pixels=std::vector<unsigned short>;
using Clock=std::chrono::steady_clock;
double elapsed(Clock::time_point t) {
    return std::chrono::duration<double,std::milli>(Clock::now()-t).count();
}
struct Samples {
    std::vector<double> submit, complete;
    explicit Samples(UINT count) { submit.reserve(count); complete.reserve(count); }
    void record(double cpu,double wall) { submit.push_back(cpu); complete.push_back(wall); }
    static void report(const char* label,std::vector<double>& values) {
        std::sort(values.begin(),values.end());
        double sum=0; for(double v:values) sum+=v;
        const auto rank=static_cast<size_t>(std::ceil(values.size()*0.95))-1;
        std::printf("%s: n=%zu mean=%.4f p50=%.4f p95=%.4f max=%.4f ms\n",
            label,values.size(),sum/values.size(),values[(values.size()-1)/2],
            values[rank],values.back());
    }
    void print(const char* label) {
        std::printf("%s\n",label); report("  CPU submission",submit);
        report("  submit-to-retire wall",complete);
    }
};
struct Handle {
    HANDLE value{};
    ~Handle() { if (value) CloseHandle(value); }
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
};
int refused(const char* step,HRESULT hr,bool hardware) {
    std::printf("Interop preflight refused at %s hr=0x%08lx\n",step,(unsigned long)hr);
    // WARP support is environment dependent. Hardware refusal is a failure.
    // Only feature/format admission is skipped; submission never is.
    return hardware ? 1 : 77;
}
bool sameLuid(LUID a,LUID b) { return a.LowPart==b.LowPart && a.HighPart==b.HighPart; }
D3D11_TEXTURE2D_DESC desc(bool staging=false) {
    D3D11_TEXTURE2D_DESC d{};
    d.Width=width; d.Height=height; d.MipLevels=1; d.ArraySize=1;
    d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count=1;
    d.Usage=staging ? D3D11_USAGE_STAGING : D3D11_USAGE_DEFAULT;
    d.BindFlags=staging ? 0 : D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
    d.CPUAccessFlags=staging ? D3D11_CPU_ACCESS_READ : 0;
    return d;
}
HRESULT sharedTexture(ID3D12Device* d12, ID3D11Device5* d11,
    ComPtr<ID3D12Resource>& resource, ComPtr<ID3D11Texture2D>& view, bool uav=false) {
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask=1; heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=width; d.Height=height; d.DepthOrArraySize=1; d.MipLevels=1;
    d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count=1;
    d.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
    d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
    if(uav) d.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
    HRESULT hr=d12->CreateCommittedResource(&heap,D3D12_HEAP_FLAG_SHARED,&d,
        D3D12_RESOURCE_STATE_COMMON,nullptr,IID_PPV_ARGS(resource.GetAddressOf()));
    if (FAILED(hr)) return hr;
    Handle h;
    hr=d12->CreateSharedHandle(resource.Get(),nullptr,GENERIC_ALL,nullptr,&h.value);
    if (FAILED(hr)) return hr;
    hr=d11->OpenSharedResource1(h.value,IID_PPV_ARGS(view.GetAddressOf()));
    if (FAILED(hr)) return hr;
    D3D11_TEXTURE2D_DESC actual{}; view->GetDesc(&actual);
    if (actual.Width!=width || actual.Height!=height || actual.Format!=d.Format ||
        actual.MipLevels!=1 || actual.ArraySize!=1 || actual.SampleDesc.Count!=1 ||
        (uav && !(actual.BindFlags & D3D11_BIND_UNORDERED_ACCESS)))
        return E_FAIL;
    return S_OK;
}
HRESULT sharedFence(ID3D12Device* d12,ID3D11Device5* d11,
    ComPtr<ID3D12Fence>& f12,ComPtr<ID3D11Fence>& f11) {
    HRESULT hr=d12->CreateFence(0,D3D12_FENCE_FLAG_SHARED,IID_PPV_ARGS(f12.GetAddressOf()));
    if (FAILED(hr)) return hr;
    Handle h;
    hr=d12->CreateSharedHandle(f12.Get(),nullptr,GENERIC_ALL,nullptr,&h.value);
    if (FAILED(hr)) return hr;
    return d11->OpenSharedFence(h.value,IID_PPV_ARGS(f11.GetAddressOf()));
}
template<class Fence>
bool bounded(Fence* f,UINT64 value,HANDLE event) {
    const auto now=f->GetCompletedValue();
    if(now==UINT64_MAX) return false;
    if(now>=value) return true;
    if(!ResetEvent(event) || FAILED(f->SetEventOnCompletion(value,event))) return false;
    if(WaitForSingleObject(event,5000)!=WAIT_OBJECT_0) return false;
    const auto done=f->GetCompletedValue();
    return done!=UINT64_MAX && done>=value;
}
bool pixels(ID3D11DeviceContext* c,ID3D11Texture2D* staging,const Pixels& p) {
    D3D11_MAPPED_SUBRESOURCE m{};
    // Fence completion precedes Map. DO_NOT_WAIT is extra fail-closed protection.
    if(FAILED(c->Map(staging,0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m))) return false;
    bool good=true;
    for(UINT y=0;y<height;++y)
        if(std::memcmp(static_cast<const unsigned char*>(m.pData)+y*m.RowPitch,
            p.data()+y*width*4,width*8)!=0) good=false;
    c->Unmap(staging,0); return good;
}
[[noreturn]] void failSubmitted(const char* step) {
    std::fprintf(stderr,"Controlled interop submission failed: %s\n",step);
    std::fflush(stderr);
    // This is a disposable test process only. Never reuse potentially
    // in-flight resources or do this in the game.
    ExitProcess(1);
}
}
int main(int argc,char** argv) {
    bool hardware=false, producer=false;
    int arg=1;
    if(arg<argc && std::strcmp(argv[arg],"--hardware")==0) {
        hardware=true; ++arg; width=1920; height=1080;
        if(arg<argc && std::strcmp(argv[arg],"1440p")==0) {
            width=2560; height=1440; ++arg;
        } else if(arg<argc && std::strcmp(argv[arg],"4k")==0) {
            width=3840; height=2160; ++arg;
        }
    }
    if(arg<argc && std::strcmp(argv[arg],"--producer")==0) { producer=true; ++arg; }
    if(arg!=argc) return 2;
    const UINT warmup=hardware?8:4, frames=hardware?120:16;
    ComPtr<ID3D11Device> d11; ComPtr<ID3D11DeviceContext> c;
    HRESULT hr=D3D11CreateDevice(nullptr,hardware?D3D_DRIVER_TYPE_HARDWARE:D3D_DRIVER_TYPE_WARP,
        nullptr,0,nullptr,0,D3D11_SDK_VERSION,d11.GetAddressOf(),nullptr,c.GetAddressOf());
    if(FAILED(hr)) return refused("D3D11 device",hr,hardware);
    ComPtr<ID3D11Device5> d5; ComPtr<ID3D11DeviceContext4> c4;
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter;
    if(FAILED(hr=d11.As(&d5)) || FAILED(hr=c.As(&c4)) ||
       FAILED(hr=d11.As(&dx)) || FAILED(hr=dx->GetAdapter(adapter.GetAddressOf())))
        return refused("D3D11 interfaces/adapter",hr,hardware);
    DXGI_ADAPTER_DESC ad{};
    if(FAILED(hr=adapter->GetDesc(&ad))) return 1;
    ComPtr<ID3D12Device> d12;
    if(FAILED(hr=D3D12CreateDevice(adapter.Get(),D3D_FEATURE_LEVEL_11_0,
        IID_PPV_ARGS(d12.GetAddressOf())))) return refused("D3D12 device",hr,hardware);
    if(!sameLuid(ad.AdapterLuid,d12->GetAdapterLuid())) return 1;
    ComPtr<ID3D12Resource> in12,out12;
    ComPtr<ID3D11Texture2D> in11,out11;
    if(FAILED(hr=sharedTexture(d12.Get(),d5.Get(),in12,in11,producer)) ||
       FAILED(hr=sharedTexture(d12.Get(),d5.Get(),out12,out11)))
        return refused("FP16 shared texture",hr,hardware);
    if(sameObject(in11.Get(),out11.Get()) || in12.Get()==out12.Get()) return 1;
    ComPtr<ID3D12Fence> to12,to11;
    ComPtr<ID3D11Fence> from11,from12;
    if(FAILED(hr=sharedFence(d12.Get(),d5.Get(),to12,from11)) ||
       FAILED(hr=sharedFence(d12.Get(),d5.Get(),to11,from12)))
        return refused("shared fences",hr,hardware);
    D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type=D3D12_COMMAND_LIST_TYPE_DIRECT;
    ComPtr<ID3D12CommandQueue> q; ComPtr<ID3D12CommandAllocator> alloc;
    ComPtr<ID3D12GraphicsCommandList> list;
    if(FAILED(d12->CreateCommandQueue(&qd,IID_PPV_ARGS(q.GetAddressOf()))) ||
       FAILED(d12->CreateCommandAllocator(qd.Type,IID_PPV_ARGS(alloc.GetAddressOf()))) ||
       FAILED(d12->CreateCommandList(0,qd.Type,alloc.Get(),nullptr,IID_PPV_ARGS(list.GetAddressOf()))))
        return 1;
    if(FAILED(list->Close())) return 1;
    ComPtr<ID3D11Texture2D> reference,candidate,staging,referenceStage;
    auto td=desc(); auto sd=desc(true);
    if(FAILED(d11->CreateTexture2D(&td,nullptr,reference.GetAddressOf())) ||
       FAILED(d11->CreateTexture2D(&td,nullptr,candidate.GetAddressOf())) ||
       FAILED(d11->CreateTexture2D(&sd,nullptr,staging.GetAddressOf())) ||
       FAILED(d11->CreateTexture2D(&sd,nullptr,referenceStage.GetAddressOf()))) return 1;
    if(validateOutputPair(d11.Get(),c.Get(),reference.Get(),td,candidate.Get(),td,
        {width,height})!=D3D11Refusal::none) return 1;
    // An identical downstream consumer for both hybrid variants. The
    // optimized path binds the shared texture itself as an SRV; no private
    // return copy. The shader is a controlled pixel-preserving consumer,
    // NOT an NR implementation or a proof of Dunia consumer compatibility.
    ComPtr<ID3D11Texture2D> returnCopy;
    ComPtr<ID3D11ShaderResourceView> referenceView, copiedView, sharedView;
    ComPtr<ID3D11UnorderedAccessView> candidateView;
    if(FAILED(d11->CreateTexture2D(&td,nullptr,returnCopy.GetAddressOf())) ||
       FAILED(d11->CreateShaderResourceView(reference.Get(),nullptr,referenceView.GetAddressOf())) ||
       FAILED(d11->CreateShaderResourceView(returnCopy.Get(),nullptr,copiedView.GetAddressOf())) ||
       FAILED(d11->CreateUnorderedAccessView(candidate.Get(),nullptr,candidateView.GetAddressOf())))
        return 1;
    if(FAILED(hr=d11->CreateShaderResourceView(out11.Get(),nullptr,sharedView.GetAddressOf())))
        return refused("shared FP16 SRV",hr,hardware);
    static constexpr char shader[]=R"hlsl(
Texture2D<float4> source : register(t0);
RWTexture2D<float4> destination : register(u0);
[numthreads(8,8,1)]
void main(uint3 tid : SV_DispatchThreadID) {
    uint w,h;
    destination.GetDimensions(w,h);
    if(tid.x<w && tid.y<h)
        destination[tid.xy]=source.Load(int3(tid.xy,0));
}
)hlsl";
    ComPtr<ID3DBlob> binary,errors;
    hr=D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","cs_5_0",
        D3DCOMPILE_OPTIMIZATION_LEVEL3,0,binary.GetAddressOf(),errors.GetAddressOf());
    if(FAILED(hr)) {
        if(errors) std::fprintf(stderr,"%s\n",static_cast<const char*>(errors->GetBufferPointer()));
        return 1;
    }
    ComPtr<ID3D11ComputeShader> consumer;
    if(FAILED(d11->CreateComputeShader(binary->GetBufferPointer(),binary->GetBufferSize(),
        nullptr,consumer.GetAddressOf()))) return 1;
    auto dispatch=[&](ID3D11ShaderResourceView* source, ID3D11UnorderedAccessView* dest) {
        c->CSSetShader(consumer.Get(),nullptr,0);
        c->CSSetShaderResources(0,1,&source);
        c->CSSetUnorderedAccessViews(0,1,&dest,nullptr);
        c->Dispatch((width+7)/8,(height+7)/8,1);
        // No bound cross-API resource may survive ownership handoff.
        source=nullptr; dest=nullptr;
        c->CSSetShaderResources(0,1,&source);
        c->CSSetUnorderedAccessViews(0,1,&dest,nullptr);
        c->CSSetShader(nullptr,nullptr,0);
    };
    auto consume=[&](ID3D11ShaderResourceView* source) {
        dispatch(source,candidateView.Get());
    };
    // Separate opt-in experiment: identical producer and consumer shaders.
    // The only difference is whether the producer writes a private UAV then
    // copies it, or writes the shareable UAV directly. Both variants use
    // the SAME shared allocation/flags and the direct shared SRV consumer.
    ComPtr<ID3D11Texture2D> privateProducer;
    ComPtr<ID3D11UnorderedAccessView> privateProducerView, sharedProducerView;
    if(producer) {
        if(FAILED(d11->CreateTexture2D(&td,nullptr,privateProducer.GetAddressOf())) ||
           FAILED(d11->CreateUnorderedAccessView(privateProducer.Get(),nullptr,privateProducerView.GetAddressOf())))
            return 1;
        if(FAILED(hr=d11->CreateUnorderedAccessView(in11.Get(),nullptr,sharedProducerView.GetAddressOf())))
            return refused("shared FP16 UAV",hr,hardware);
        if(sameObject(reference.Get(),in11.Get()) || sameObject(privateProducer.Get(),in11.Get()))
            return 1;
    }
    InteropTimeline timeline;
    // Native controlled baseline: same private textures, no cross-API work.
    // Reuse the D3D11 fence only for this isolated baseline (separate from interop).
    ComPtr<ID3D11Fence> nativeFence;
    if(FAILED(d5->CreateFence(0,D3D11_FENCE_FLAG_NONE,IID_PPV_ARGS(nativeFence.GetAddressOf())))) return 1;
    // Reuse one event, staging textures, fences and command allocator. CPU
    // waits here are fixture-only retirement/readback; never a live strategy.
    Handle event; event.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event.value) return 1;
    UINT64 nativeValue=0;
    const auto pixelCount=static_cast<size_t>(width)*height*4;
    Pixels p(pixelCount), poison(pixelCount,0x4400);
    Samples nativeSamples(frames), interopSamples(frames), directSamples(frames);
    auto retireNative=[&]() {
        const auto value=++nativeValue;
        if(FAILED(c4->Signal(nativeFence.Get(),value))) failSubmitted("native signal");
        c->Flush();
        if(!bounded(nativeFence.Get(),value,event.value) ||
           nativeFence->GetCompletedValue()!=value) failSubmitted("native retire");
    };
    auto prepare=[&](UINT i,UINT route) {
        // Distinct content for each route/frame; poison candidate before each
        // measured run so a stale or unwritten output cannot pass readback.
        const unsigned short base=static_cast<unsigned short>(0x3000+3*i+route);
        std::fill(p.begin(),p.end(),base);
        for(UINT y=0;y<height;++y) {
            const auto offset=static_cast<size_t>(y)*width*4;
            p[offset]=static_cast<unsigned short>(0x3400+(y%256));
            p[offset+width*4-1]=static_cast<unsigned short>(0x3800+(y%256));
        }
        c->UpdateSubresource(reference.Get(),0,nullptr,p.data(),width*8,0);
        c->UpdateSubresource(candidate.Get(),0,nullptr,poison.data(),width*8,0);
        c->UpdateSubresource(returnCopy.Get(),0,nullptr,poison.data(),width*8,0);
        if(producer) c->UpdateSubresource(privateProducer.Get(),0,nullptr,poison.data(),width*8,0);
        retireNative();
    };
    auto verify=[&]() {
        // Both validation readbacks are OUTSIDE the timed interval.
        c->CopyResource(staging.Get(),candidate.Get());
        c->CopyResource(referenceStage.Get(),reference.Get());
        retireNative();
        if(!pixels(c.Get(),staging.Get(),p) || !pixels(c.Get(),referenceStage.Get(),p))
            failSubmitted("candidate/reference pixels");
        if(FAILED(d11->GetDeviceRemovedReason()) || FAILED(d12->GetDeviceRemovedReason()))
            failSubmitted("device removal");
    };
    auto runNative=[&](UINT i) {
        prepare(i,0);
        const auto t=Clock::now();
        consume(referenceView.Get());
        const auto value=++nativeValue;
        if(FAILED(c4->Signal(nativeFence.Get(),value))) failSubmitted("native measured signal");
        c->Flush();
        const double submit=elapsed(t);
        if(!bounded(nativeFence.Get(),value,event.value) ||
           nativeFence->GetCompletedValue()!=value) failSubmitted("native measured retire");
        const double complete=elapsed(t);
        if(i>warmup) nativeSamples.record(submit,complete);
        verify();
    };
    auto runInterop=[&](UINT i,bool direct) {
        prepare(i,direct?2:1);
        const auto t=Clock::now();
        FenceValues v;
        if(!timeline.begin(to12->GetCompletedValue(),to11->GetCompletedValue(),v))
            failSubmitted("timeline admission");
        if(FAILED(alloc->Reset()) || FAILED(list->Reset(alloc.Get(),nullptr)))
            failSubmitted("command recording reset");
        // Both simultaneous-access textures start/end COMMON. CopyResource
        // implicitly promotes them for the copy; they decay after execution.
        list->CopyResource(out12.Get(),in12.Get());
        if(FAILED(list->Close())) failSubmitted("command recording close");
        if(producer) {
            if(direct) dispatch(referenceView.Get(),sharedProducerView.Get());
            else {
                dispatch(referenceView.Get(),privateProducerView.Get());
                c->CopyResource(in11.Get(),privateProducer.Get());
            }
        } else c->CopyResource(in11.Get(),reference.Get());
        if(FAILED(c4->Signal(from11.Get(),v.input))) failSubmitted("input signal");
        c->Flush();
        if(FAILED(q->Wait(to12.Get(),v.input))) failSubmitted("D3D12 wait");
        ID3D12CommandList* lists[]={list.Get()};
        q->ExecuteCommandLists(1,lists);
        if(FAILED(q->Signal(to11.Get(),v.result))) failSubmitted("result signal");
        if(FAILED(c4->Wait(from12.Get(),v.result))) failSubmitted("D3D11 wait");
        if(direct || producer) consume(sharedView.Get());
        else {
            c->CopyResource(returnCopy.Get(),out11.Get());
            consume(copiedView.Get());
        }
        if(FAILED(c4->Signal(from11.Get(),v.retired))) failSubmitted("retire signal");
        c->Flush();
        const double submit=elapsed(t);
        if(!bounded(to12.Get(),v.retired,event.value) ||
           !timeline.retire(to12->GetCompletedValue(),to11->GetCompletedValue()))
            failSubmitted("bounded retirement");
        const double complete=elapsed(t);
        if(i>warmup) (direct?directSamples:interopSamples).record(submit,complete);
        verify();
    };
    // Alternate order to reduce systematic warm/cache bias. No claim that
    // the host wall delta is GPU timestamp or game end-to-end latency.
    for(UINT i=1;i<=warmup+frames;++i) {
        if(producer) {
            if(i%2) { runInterop(i,false); runInterop(i,true); }
            else { runInterop(i,true); runInterop(i,false); }
            continue;
        }
        // Rotate all six orderings, rather than always giving one variant
        // the same cache position.
        switch(i%6) {
        case 0: runNative(i); runInterop(i,false); runInterop(i,true); break;
        case 1: runNative(i); runInterop(i,true); runInterop(i,false); break;
        case 2: runInterop(i,false); runNative(i); runInterop(i,true); break;
        case 3: runInterop(i,false); runInterop(i,true); runNative(i); break;
        case 4: runInterop(i,true); runNative(i); runInterop(i,false); break;
        default: runInterop(i,true); runInterop(i,false); runNative(i); break;
        }
    }
    std::printf("Controlled %s adapter vendor=0x%04x device=0x%04x LUID=%08lx:%08lx, %u x %u, %u warmup + %u measured verified frames per route\n",
        hardware?"hardware":"WARP",ad.VendorId,ad.DeviceId,
        (unsigned long)ad.AdapterLuid.HighPart,(unsigned long)ad.AdapterLuid.LowPart,
        width,height,warmup,frames);
    std::puts("Synthetic copy transport only; excludes upload/readback validation; includes recording, submit, flush and fixture CPU fence retirement. NOT GPU-only or game latency.");
    if(producer) {
        interopSamples.print("Producer A: private UAV + input copy + surrogate copy + direct shared consumer");
        directSamples.print("Producer B: shared UAV + surrogate copy + direct shared consumer");
    } else {
        nativeSamples.print("Native D3D11: consumer only (lower bound, not NR)");
        interopSamples.print("D3D11/D3D12: three texture copies + consumer + shared fences");
        directSamples.print("D3D11/D3D12: two texture copies + direct shared consumer + shared fences");
    }
    return 0;
}
