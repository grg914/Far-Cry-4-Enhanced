// Standalone controlled host. No game, NVIDIA SDK or vendor DLL.
// WARP default; --hardware opts in to the default hardware adapter.
// Measures synthetic transport only, never DLSS-NR inference or game latency.
#define NOMINMAX
#include "nr_d3d11_preflight.hpp"
#include "nr_interop_timeline.hpp"
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <windows.h>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
using namespace fc4nr;
namespace {
constexpr UINT width=64, height=64, frames=16;
using Pixels=std::array<unsigned short,width*height*4>;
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
    ComPtr<ID3D12Resource>& resource, ComPtr<ID3D11Texture2D>& view) {
    D3D12_HEAP_PROPERTIES heap{}; heap.Type=D3D12_HEAP_TYPE_DEFAULT;
    heap.CreationNodeMask=1; heap.VisibleNodeMask=1;
    D3D12_RESOURCE_DESC d{};
    d.Dimension=D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    d.Width=width; d.Height=height; d.DepthOrArraySize=1; d.MipLevels=1;
    d.Format=DXGI_FORMAT_R16G16B16A16_FLOAT; d.SampleDesc.Count=1;
    d.Layout=D3D12_TEXTURE_LAYOUT_UNKNOWN;
    d.Flags=D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET|D3D12_RESOURCE_FLAG_ALLOW_SIMULTANEOUS_ACCESS;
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
        actual.MipLevels!=1 || actual.ArraySize!=1 || actual.SampleDesc.Count!=1)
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
bool bounded(ID3D12Fence* f,UINT64 value) {
    const auto now=f->GetCompletedValue();
    if(now==UINT64_MAX) return false;
    if(now>=value) return true;
    Handle event; event.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
    if(!event.value || FAILED(f->SetEventOnCompletion(value,event.value))) return false;
    if(WaitForSingleObject(event.value,5000)!=WAIT_OBJECT_0) return false;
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
    const bool hardware=argc==2 && std::strcmp(argv[1],"--hardware")==0;
    if(argc!=1 && !hardware) return 2;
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
    if(FAILED(hr=sharedTexture(d12.Get(),d5.Get(),in12,in11)) ||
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
    InteropTimeline timeline;
    // Native controlled baseline: same private textures, no cross-API work.
    // Reuse the D3D11 fence only for this isolated baseline (separate from interop).
    ComPtr<ID3D11Fence> nativeFence;
    if(FAILED(d5->CreateFence(0,D3D11_FENCE_FLAG_NONE,IID_PPV_ARGS(nativeFence.GetAddressOf())))) return 1;
    double nativeMs=0,interopMs=0;
    for(UINT i=1;i<=frames;++i) {
        Pixels p{};
        for(size_t k=0;k<p.size();++k) p[k]=static_cast<unsigned short>(0x3000+((k+i*31)%0x800));
        auto t=std::chrono::steady_clock::now();
        c->UpdateSubresource(reference.Get(),0,nullptr,p.data(),width*8,0);
        c->CopyResource(candidate.Get(),reference.Get());
        c->CopyResource(staging.Get(),candidate.Get());
        c->CopyResource(referenceStage.Get(),reference.Get());
        if(FAILED(c4->Signal(nativeFence.Get(),i))) failSubmitted("native signal");
        c->Flush();
        Handle event; event.value=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event.value || FAILED(nativeFence->SetEventOnCompletion(i,event.value)) ||
            WaitForSingleObject(event.value,5000)!=WAIT_OBJECT_0 ||
            nativeFence->GetCompletedValue()!=i) failSubmitted("native retire");
        nativeMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        if(!pixels(c.Get(),staging.Get(),p) || !pixels(c.Get(),referenceStage.Get(),p)) failSubmitted("native pixels");
        FenceValues v;
        if(!timeline.begin(to12->GetCompletedValue(),to11->GetCompletedValue(),v)) return 1;
        if(FAILED(alloc->Reset()) || FAILED(list->Reset(alloc.Get(),nullptr))) return 1;
        // Both simultaneous-access textures start/end COMMON. CopyResource
        // implicitly promotes them for the copy; they decay after execution.
        list->CopyResource(out12.Get(),in12.Get());
        if(FAILED(list->Close())) return 1;
        t=std::chrono::steady_clock::now();
        c->UpdateSubresource(reference.Get(),0,nullptr,p.data(),width*8,0);
        c->CopyResource(in11.Get(),reference.Get());
        if(FAILED(c4->Signal(from11.Get(),v.input))) failSubmitted("input signal");
        c->Flush(); // controlled first implementation; measure before tuning
        if(FAILED(q->Wait(to12.Get(),v.input))) failSubmitted("D3D12 wait");
        ID3D12CommandList* lists[]={list.Get()};
        q->ExecuteCommandLists(1,lists);
        if(FAILED(q->Signal(to11.Get(),v.result))) failSubmitted("result signal");
        if(FAILED(c4->Wait(from12.Get(),v.result))) failSubmitted("D3D11 wait");
        c->CopyResource(candidate.Get(),out11.Get());
        c->CopyResource(staging.Get(),candidate.Get());
        c->CopyResource(referenceStage.Get(),reference.Get());
        if(FAILED(c4->Signal(from11.Get(),v.retired))) failSubmitted("retire signal");
        c->Flush();
        if(!bounded(to12.Get(),v.retired) ||
           !timeline.retire(to12->GetCompletedValue(),to11->GetCompletedValue()))
            failSubmitted("bounded retirement");
        interopMs+=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        if(!pixels(c.Get(),staging.Get(),p) || !pixels(c.Get(),referenceStage.Get(),p))
            failSubmitted("round trip/reference pixels");
        if(FAILED(d11->GetDeviceRemovedReason()) || FAILED(d12->GetDeviceRemovedReason()))
            failSubmitted("device removal");
    }
    std::printf("Controlled %s %u x %u, %u verified frames: native %.3f ms, interop %.3f ms (host wall, includes fixture readback/sync; NOT game latency)\n",
        hardware?"hardware":"WARP",width,height,frames,nativeMs/frames,interopMs/frames);
    return 0;
}
