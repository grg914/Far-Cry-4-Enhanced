#include "d3d11_frame.hpp"
#include "native_dlaa_session.hpp"
#include <cassert>
#include <cstring>
#include <vector>
using namespace fc4;
static ComPtr<ID3D11Texture2D> make(ID3D11Device* d,DXGI_FORMAT fmt,UINT flags,UINT stride,UINT64 word,UINT w=128,UINT h=72){
    D3D11_TEXTURE2D_DESC td{};td.Width=w;td.Height=h;td.MipLevels=td.ArraySize=td.SampleDesc.Count=1;td.Format=fmt;td.BindFlags=flags;
    std::vector<unsigned char> data(w*h*stride);
    for(UINT i=0;i<w*h;++i)for(UINT j=0;j<stride;++j)data[i*stride+j]=static_cast<unsigned char>(word>>(8*j));
    D3D11_SUBRESOURCE_DATA init{data.data(),w*stride,0};
    ComPtr<ID3D11Texture2D> t;assert(SUCCEEDED(d->CreateTexture2D(&td,&init,t.GetAddressOf())));return t;
}
static ComPtr<ID3D11ShaderResourceView> srv(ID3D11Device* d,ID3D11Texture2D* t,DXGI_FORMAT fmt){
    D3D11_SHADER_RESOURCE_VIEW_DESC sd{};sd.Format=fmt;sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;sd.Texture2D.MipLevels=1;
    ComPtr<ID3D11ShaderResourceView> v;assert(SUCCEEDED(d->CreateShaderResourceView(t,&sd,v.GetAddressOf())));return v;
}
static void verify(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11Texture2D* t,DXGI_FORMAT fmt,UINT stride,UINT64 word){
    D3D11_TEXTURE2D_DESC td{};t->GetDesc(&td);assert(td.Format==fmt);td.BindFlags=0;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;td.Usage=D3D11_USAGE_STAGING;
    ComPtr<ID3D11Texture2D> read;assert(SUCCEEDED(d->CreateTexture2D(&td,nullptr,read.GetAddressOf())));
    c->CopyResource(read.Get(),t);D3D11_MAPPED_SUBRESOURCE m{};assert(SUCCEEDED(c->Map(read.Get(),0,D3D11_MAP_READ,0,&m)));
    for(UINT y=0;y<td.Height;++y)for(UINT x=0;x<td.Width;++x)for(UINT j=0;j<stride;++j)
        assert(static_cast<const unsigned char*>(m.pData)[y*m.RowPitch+x*stride+j]==static_cast<unsigned char>(word>>(8*j)));
    c->Unmap(read.Get(),0);
}
namespace {
struct MockFrameSession final:FrameSession {
    unsigned evaluated{},invalidated{};
    void (*onInvalidate)(void*) noexcept{};
    void* invalidateUser{};
    bool preparedSettings(sl::DLSSOptimalSettings& s) const noexcept override{
        s={};s.optimalRenderWidth=128;s.optimalRenderHeight=72;return true;
    }
    bool nativeResolutionMode() const noexcept override{return true;}
    bool historyResetRequired() const noexcept override{return true;}
    Reply render(const Frame&,const FrameHooks&) override{++evaluated;return {Outcome::api_failure};}
    void invalidateHistory() noexcept override{
        ++invalidated;
        if(onInvalidate){auto fn=onInvalidate;onInvalidate=nullptr;fn(invalidateUser);}
    }
    bool currentEvaluatedFrame(uint32_t) const noexcept override{return false;}
};
FC4NativeDlaaCallbacks callback{};
FC4NativeDlaaMatrixSink matrixSink{};
FC4NativeDlaaCameraSink cameraSink{};
bool failInstall{},failDetach{};
HRESULT WINAPI install(IDXGISwapChain* chain,const FC4NativeDlaaCallbacks* cb,FC4NativeDlaaMatrixSink m,FC4NativeDlaaCameraSink c) noexcept {
    if(cb){
        if(failInstall||callback.user||!chain||!m||!c)return E_FAIL;
        callback=*cb;matrixSink=m;cameraSink=c;return S_OK;
    }
    if(failDetach)return E_FAIL;
    callback={};matrixSink=nullptr;cameraSink=nullptr;return S_OK;
}
HRESULT WINAPI vertex(ID3D11DeviceContext*,ID3D11VertexShader**) noexcept{return E_FAIL;}
HRESULT WINAPI evidence(void*,ID3D11DeviceContext*,UINT,NativeDlaaEvidence*) noexcept{return E_FAIL;}
void routeTest(ID3D11Device* d,ID3D11DeviceContext* c,ID3D11UnorderedAccessView* depth,ID3D11ShaderResourceView* motion){
    auto window=CreateWindowExW(0,L"STATIC",L"FC4 WARP direct session",WS_OVERLAPPEDWINDOW,0,0,128,72,nullptr,nullptr,GetModuleHandleW(nullptr),nullptr);
    assert(window);
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;ComPtr<IDXGIFactory> factory;
    assert(SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))));
    assert(SUCCEEDED(dx->GetAdapter(adapter.GetAddressOf())));
    assert(SUCCEEDED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf()))));
    DXGI_SWAP_CHAIN_DESC sd{};sd.BufferDesc.Width=128;sd.BufferDesc.Height=72;sd.BufferDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.SampleDesc.Count=1;sd.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;sd.BufferCount=1;
    sd.OutputWindow=window;sd.Windowed=TRUE;sd.SwapEffect=DXGI_SWAP_EFFECT_DISCARD;
    ComPtr<IDXGISwapChain> chain;assert(SUCCEEDED(factory->CreateSwapChain(d,&sd,chain.GetAddressOf())));
    MockFrameSession backend;NativeDlaaSession route;
    auto attach=[&](UINT base,bool quiet){return route.attach(backend,c,chain.Get(),install,vertex,nullptr,evidence,base,quiet);};
    assert(attach(0,false)==E_INVALIDARG);
    failInstall=true;assert(FAILED(attach(0,true))&&!route.attached()&&!callback.user);failInstall=false;
    assert(attach(0,true)==S_OK&&route.attached()&&callback.user);
    assert(callback.capture(callback.user,c,1,depth,motion)==S_OK);
    const auto invalidatedBefore=backend.invalidated;
    assert(FAILED(callback.capture(callback.user,c,1,depth,motion)));
    float words[232]{};
    // A refused same-owner capture now revokes the pending snapshot.
    // Verify both old sinks refuse and recovery requires a new interval.
    assert(backend.invalidated>invalidatedBefore);
    assert(FAILED(matrixSink(callback.user,1,words))&&FAILED(cameraSink(callback.user,1,words)));
    assert(callback.capture(callback.user,c,2,depth,motion)==S_OK);
    assert(matrixSink(callback.user,2,words)==S_OK&&FAILED(matrixSink(callback.user,2,words)));
    assert(cameraSink(callback.user,2,words)==S_OK);
    callback.cancel(callback.user);
    assert(FAILED(matrixSink(callback.user,2,words))&&backend.evaluated==0);
    D3D11_QUERY_DESC qd{D3D11_QUERY_EVENT,0};ComPtr<ID3D11Query> q;
    assert(SUCCEEDED(d->CreateQuery(&qd,q.GetAddressOf())));c->End(q.Get());c->Flush();BOOL done=FALSE;
    for(unsigned i=0;i<2000&&!done;++i){
        assert(SUCCEEDED(c->GetData(q.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH)));if(!done)Sleep(1);
    }
    assert(done&&route.detach(false)==E_INVALIDARG);
    failDetach=true;assert(FAILED(route.detach(true))&&route.attached()&&callback.user);failDetach=false;
    assert(route.detach(true)==S_OK&&!callback.user&&!route.attached());
    assert(attach(0,true)==E_INVALIDARG&&attach(1,true)==E_INVALIDARG&&attach(2,true)==S_OK);
    // Reenter from the backend while the capture callback owns its
    // transaction. Cancel is deferred, nested capture/sinks/detach fail,
    // and a later interval cannot see an abandoned snapshot.
    struct Reentry {NativeDlaaSession* route;ID3D11DeviceContext* ctx;HRESULT detach{},capture{},matrix{};};
    Reentry reentry{&route,c};
    backend.invalidateUser=&reentry;
    backend.onInvalidate=[](void* user) noexcept {
        auto& r=*static_cast<Reentry*>(user);
        callback.cancel(callback.user);
        r.detach=r.route->detach(true);
        r.capture=callback.capture(callback.user,r.ctx,2,nullptr,nullptr);
        float words[16]{};
        r.matrix=matrixSink(callback.user,1,words);
    };
    assert(callback.capture(callback.user,c,1,depth,motion)==E_ABORT);
    assert(reentry.detach==E_INVALIDARG&&FAILED(reentry.capture)&&FAILED(reentry.matrix));
    assert(route.attached()&&callback.user&&FAILED(matrixSink(callback.user,1,words)));
    assert(FAILED(callback.capture(callback.user,c,1,depth,motion)));
    assert(callback.capture(callback.user,c,2,depth,motion)==S_OK);
    callback.cancel(callback.user);
    assert(FAILED(matrixSink(callback.user,2,words))&&backend.evaluated==0);
    c->End(q.Get());c->Flush();done=FALSE;
    for(unsigned i=0;i<2000&&!done;++i){
        assert(SUCCEEDED(c->GetData(q.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH)));if(!done)Sleep(1);
    }
    assert(done&&route.detach(true)==S_OK);chain.Reset();DestroyWindow(window);
}
}
int main(){
    static_assert(nativeDlaaSceneWriterAllowed(true,true,false));
    static_assert(!nativeDlaaSceneWriterAllowed(true,false,false));
    static_assert(!nativeDlaaSceneWriterAllowed(false,true,false));
    static_assert(nativeDlaaSceneWriterAllowed(false,false,true));
    static_assert(nativeDlaaEvaluationAllowed(true,false));
    static_assert(!nativeDlaaEvaluationAllowed(false,false));
    static_assert(nativeDlaaEvaluationAllowed(false,true));
    static_assert(nativeDlaaIsolatedResult(false)==S_FALSE);
    static_assert(nativeDlaaIsolatedResult(true)==FC4_NATIVE_EVALUATED);
    ComPtr<ID3D11Device> d;ComPtr<ID3D11DeviceContext> c;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,d.GetAddressOf(),nullptr,c.GetAddressOf())));
    constexpr UINT64 rgba=0x4000450038003400ull;constexpr UINT motion=0x3800b400,depth=0x3dcccccd;
    auto col=make(d.Get(),DXGI_FORMAT_R16G16B16A16_TYPELESS,D3D11_BIND_SHADER_RESOURCE,8,rgba);
    auto mov=make(d.Get(),DXGI_FORMAT_R16G16_TYPELESS,D3D11_BIND_SHADER_RESOURCE,4,motion);
    auto dep=make(d.Get(),DXGI_FORMAT_R32_TYPELESS,D3D11_BIND_UNORDERED_ACCESS,4,depth);
    auto cv=srv(d.Get(),col.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT);
    auto mv=srv(d.Get(),mov.Get(),DXGI_FORMAT_R16G16_FLOAT);
    D3D11_UNORDERED_ACCESS_VIEW_DESC ud{};ud.Format=DXGI_FORMAT_R32_FLOAT;ud.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11UnorderedAccessView> dv;assert(SUCCEEDED(d->CreateUnorderedAccessView(dep.Get(),&ud,dv.GetAddressOf())));
    D3DFrameExecutor exec;assert(SUCCEEDED(exec.initialize(c.Get(),d.Get())));
    D3DFrameViews views{cv.Get(),dv.Get(),mv.Get()};D3DInputSnapshot first;
    auto* p=cv.Get();c->PSSetShaderResources(0,1,&p);
    auto* u=dv.Get();c->CSSetUnorderedAccessViews(0,1,&u,nullptr);c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    assert(FAILED(exec.snapshotInputs(views,130,72,first))&&first.empty());
    auto invalid=views;auto integer=srv(d.Get(),mov.Get(),DXGI_FORMAT_R16G16_UINT);invalid.motion=integer.Get();
    assert(FAILED(exec.snapshotInputs(invalid,128,72,first))&&first.empty());
    assert(SUCCEEDED(exec.snapshotInputs(views,128,72,first)));
    ComPtr<ID3D11ShaderResourceView> restored;c->PSGetShaderResources(0,1,restored.GetAddressOf());
    ComPtr<ID3D11UnorderedAccessView> restoredU;c->CSGetUnorderedAccessViews(0,1,restoredU.GetAddressOf());
    D3D11_PRIMITIVE_TOPOLOGY top{};c->IAGetPrimitiveTopology(&top);
    assert(restored.Get()==p&&restoredU.Get()==u&&top==D3D11_PRIMITIVE_TOPOLOGY_POINTLIST);
    assert(first.color.Get()!=col.Get()&&first.depth.Get()!=dep.Get()&&first.motion.Get()!=mov.Get());
    c->ClearState();verify(d.Get(),c.Get(),first.color.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,8,rgba);
    verify(d.Get(),c.Get(),first.motion.Get(),DXGI_FORMAT_R16G16_FLOAT,4,motion);
    verify(d.Get(),c.Get(),first.depth.Get(),DXGI_FORMAT_R32_FLOAT,4,depth);
    assert(FAILED(exec.snapshotInputs(views,128,72,first)));
    D3DInputSnapshot next;assert(SUCCEEDED(exec.snapshotInputs(views,128,72,next)));
    assert(next.color.Get()==first.color.Get()&&next.motion.Get()==first.motion.Get()&&next.depth.Get()==first.depth.Get());
    assert(exec.inputStorageBytes()==UINT64(128)*72*16);
    // The existing snapshot is an internal destination, even through
    // a new typed SRV. Never copy it back into the same private texture.
    auto internalColor=srv(d.Get(),first.color.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT);
    auto alias=views;alias.color=internalColor.Get();D3DInputSnapshot aliasResult;
    assert(FAILED(exec.snapshotInputs(alias,128,72,aliasResult))&&aliasResult.empty());
    assert(exec.inputStorageBytes()==UINT64(128)*72*16);
    assert(exec.releaseInputStorage(false)==E_INVALIDARG);
    assert(exec.inputStorageBytes()==UINT64(128)*72*16);
    // Previous verify() used blocking test-only readback. The second
    // snapshot submission must also be complete before releasing storage.
    D3D11_QUERY_DESC eventDesc{D3D11_QUERY_EVENT,0};
    ComPtr<ID3D11Query> complete;
    assert(SUCCEEDED(d->CreateQuery(&eventDesc,complete.GetAddressOf())));
    c->End(complete.Get());c->Flush();BOOL done=FALSE;
    for(unsigned i=0;i<2000&&!done;++i){
        assert(SUCCEEDED(c->GetData(complete.Get(),&done,sizeof(done),D3D11_ASYNC_GETDATA_DONOTFLUSH)));
        if(!done)Sleep(1);
    }
    assert(done);
    assert(exec.releaseInputStorage(true)==S_OK&&exec.inputStorageBytes()==0);
    // Caller-owned references stay valid; a subsequent snapshot creates a
    // fresh private allocation, even at the same extent.
    D3DInputSnapshot rebuilt;assert(SUCCEEDED(exec.snapshotInputs(views,128,72,rebuilt)));
    assert(rebuilt.color.Get()!=first.color.Get()&&rebuilt.depth.Get()!=first.depth.Get()&&rebuilt.motion.Get()!=first.motion.Get());
    assert(exec.inputStorageBytes()==UINT64(128)*72*16);
    verify(d.Get(),c.Get(),rebuilt.color.Get(),DXGI_FORMAT_R16G16B16A16_FLOAT,8,rgba);
    // Predication must not silently skip the snapshot copy.
    D3D11_QUERY_DESC q{D3D11_QUERY_OCCLUSION_PREDICATE,0};ComPtr<ID3D11Predicate> pred;
    assert(SUCCEEDED(d->CreatePredicate(&q,pred.GetAddressOf())));c->SetPredication(pred.Get(),TRUE);
    D3DInputSnapshot rejected;assert(FAILED(exec.snapshotInputs(views,128,72,rejected))&&rejected.empty());c->ClearState();
    routeTest(d.Get(),c.Get(),dv.Get(),mv.Get());
}
