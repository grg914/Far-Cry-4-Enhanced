// Controlled WARP validation of vendored HenDGS/Luma components, not a game hook.
#include "../third_party/fc5-dlss/upload_snapshot.h"
#include "native_upload_mirror.hpp"
#include "native_active_queries.hpp"
#include "native_geometry_frame.hpp"
#include "private_trial_progress.hpp"
#include "private_raster_trace.hpp"
#include "../third_party/fc5-dlss/gpu_probe.h"
#include <cstdio>
#include <d3dcompiler.h>
#include <memory>
using Microsoft::WRL::ComPtr;
#define CHECK(expr) do { if(!(expr)){std::fprintf(stderr,"Failed at %d: %s\n",__LINE__,#expr);return 1;} } while(0)
int main(){
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    CHECK(SUCCEEDED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx)));
    // Real immediate-context queries; only the tracker is under test.
    // Begin/End hooks use the same ordering in native upload mode.
    {
        fc4native::NativeActiveQueries queries;
        auto makeQuery=[&](D3D11_QUERY type,ComPtr<ID3D11Query>& out){
            D3D11_QUERY_DESC desc{type,0};return SUCCEEDED(device->CreateQuery(&desc,out.GetAddressOf()));
        };
        ComPtr<ID3D11Query> stats,occlusion,event,stamp;
        CHECK(makeQuery(D3D11_QUERY_PIPELINE_STATISTICS,stats)&&makeQuery(D3D11_QUERY_OCCLUSION,occlusion)&&
              makeQuery(D3D11_QUERY_EVENT,event)&&makeQuery(D3D11_QUERY_TIMESTAMP,stamp));
        CHECK(queries.clear());
        queries.begin(stats.Get());ctx->Begin(stats.Get());CHECK(!queries.clear());
        queries.begin(occlusion.Get());ctx->Begin(occlusion.Get());CHECK(!queries.clear());
        ctx->End(event.Get());queries.end(event.Get());CHECK(!queries.clear());
        ctx->End(occlusion.Get());queries.end(occlusion.Get());CHECK(!queries.clear());
        ctx->End(stats.Get());queries.end(stats.Get());CHECK(queries.clear());
        ctx->End(stamp.Get());queries.end(stamp.Get());CHECK(queries.clear());
        // Unknown paired End, duplicate Begin and capacity overflow are
        // synthetic observer faults, not invalid GPU API submissions.
        queries.end(stats.Get());CHECK(!queries.clear()&&queries.lossMask()==fc4native::NativeActiveQueries::unknownEnd);
        queries.begin(occlusion.Get());queries.end(occlusion.Get());CHECK(!queries.clear()&&queries.lossMask()==fc4native::NativeActiveQueries::unknownEnd);
        queries.reset();CHECK(queries.clear());
        queries.begin(stats.Get());queries.begin(stats.Get());queries.end(stats.Get());CHECK(!queries.clear()&&queries.lossMask()==fc4native::NativeActiveQueries::duplicateBegin);
        queries.reset();CHECK(queries.clear());
        std::array<ComPtr<ID3D11Query>,65> many;
        for(auto& q:many){CHECK(makeQuery(D3D11_QUERY_OCCLUSION,q));queries.begin(q.Get());}
        CHECK(!queries.clear()&&queries.lossMask()==fc4native::NativeActiveQueries::capacityExceeded);
        for(auto& q:many)queries.end(q.Get());
        CHECK(!queries.clear()&&queries.lossMask()==(fc4native::NativeActiveQueries::capacityExceeded|fc4native::NativeActiveQueries::unknownEnd));
        queries.reset();CHECK(queries.clear()&&!queries.lossMask());
        // Real deferred playback with a valid paired query. Even this
        // benign list is opaque to the immediate-context observer.
        ComPtr<ID3D11DeviceContext> deferred;
        CHECK(SUCCEEDED(device->CreateDeferredContext(0,deferred.GetAddressOf())));
        deferred->Begin(stats.Get());deferred->End(stats.Get());
        ComPtr<ID3D11CommandList> list;
        CHECK(SUCCEEDED(deferred->FinishCommandList(FALSE,list.GetAddressOf())));
        queries.opaqueExecution();CHECK(!queries.clear());
        ctx->ExecuteCommandList(list.Get(),TRUE);
        CHECK(!queries.clear());
        queries.begin(occlusion.Get());ctx->Begin(occlusion.Get());
        ctx->End(occlusion.Get());queries.end(occlusion.Get());
        CHECK(!queries.clear());
        queries.opaqueExecution();CHECK(!queries.clear()&&queries.lossMask()==fc4native::NativeActiveQueries::opaqueList);
        queries.begin(nullptr);
        CHECK(queries.lossMask()==(fc4native::NativeActiveQueries::opaqueList|fc4native::NativeActiveQueries::invalidBegin));
        queries.reset();CHECK(queries.clear()&&!queries.lossMask());
    }
    fc4native::PrivateTrialProgress progress;
    using Step=fc4native::TrialStep;
    progress.hit(Step::main_draw);progress.hit(Step::main_draw);progress.hit(Step::vertex_rejected);
    CHECK(progress.value(Step::main_draw)==2&&progress.value(Step::vertex_rejected)==1&&progress.value(Step::present)==0);
    CHECK(progress.due(1)&&progress.due(8)&&!progress.due(9)&&progress.due(60));
    CHECK(progress.slot(0)==0&&progress.slot(7)==7&&progress.slot(8)==8&&progress.slot(63)==63&&progress.slot(64)==8);
    // Exercise real D3D11 dynamic upload, including nonzero CB binding offset.
    using Snapshot=FC5::UploadSnapshot<928>;
    constexpr UINT offset=256,bytes=1280;
    D3D11_BUFFER_DESC d{};d.ByteWidth=bytes;d.Usage=D3D11_USAGE_DYNAMIC;
    d.BindFlags=D3D11_BIND_CONSTANT_BUFFER;d.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> cb,staging;CHECK(SUCCEEDED(device->CreateBuffer(&d,nullptr,&cb)));
    d.Usage=D3D11_USAGE_STAGING;d.BindFlags=0;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(SUCCEEDED(device->CreateBuffer(&d,nullptr,&staging)));
    Snapshot s;s.offset=offset;
    D3D11_MAPPED_SUBRESOURCE m{};
    CHECK(SUCCEEDED(ctx->Map(cb.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    auto* raw=static_cast<unsigned char*>(m.pData);
    for(UINT i=0;i<bytes;++i)raw[i]=static_cast<unsigned char>(i*37+5);
    s.Begin(raw,0,bytes,bytes,true,7,1,true);
    CHECK(!s.Fresh(1,7));CHECK(s.End(7,1));
    // Withhold publication until original Unmap returns.
    CHECK(!s.Fresh(1,7));ctx->Unmap(cb.Get(),0);CHECK(s.Publish(7,1));
    CHECK(s.Fresh(1,7)&&!s.Fresh(2,7)&&!s.Fresh(1,8));
    ctx->CopyResource(staging.Get(),cb.Get());
    CHECK(SUCCEEDED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)));
    bool match=std::memcmp(s.rows.data(),static_cast<unsigned char*>(m.pData)+offset,Snapshot::Bytes)==0;
    ctx->Unmap(staging.Get(),0);CHECK(match);
    s.Invalidate();CHECK(!s.Fresh(1,7));
    unsigned char fake[bytes]{};
    s.Begin(fake,0,offset+927,bytes,true,7,2,true);CHECK(!s.End(7,2));
    s.Begin(fake,0,bytes,bytes,true,7,2,false);CHECK(s.End(7,2)&&s.Publish(7,2)&&!s.Fresh(2,7));
    s.Begin(fake,0,bytes,bytes,true,7,2,true);CHECK(!s.End(8,2));
    s.Begin(fake,0,bytes,bytes,true,7,3,true);CHECK(s.End(7,3)&&!s.Fresh(3,7));
    CHECK(!s.Publish(8,3));
    s.Begin(fake,0,bytes,bytes,true,7,4,true);s.Begin(fake,0,bytes,bytes,true,7,4,true);CHECK(!s.End(7,4));
    fc4native::SizedNativeUploadMirror<960> mirror;
    CHECK(!mirror.watch(cb.Get()));
    D3D11_BUFFER_DESC nd{};nd.ByteWidth=960;nd.Usage=D3D11_USAGE_DYNAMIC;
    nd.BindFlags=D3D11_BIND_CONSTANT_BUFFER;nd.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
    ComPtr<ID3D11Buffer> native;CHECK(SUCCEEDED(device->CreateBuffer(&nd,nullptr,&native)));
    CHECK(mirror.watch(native.Get()));std::array<float,240> copy{};UINT64 epoch=0;
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x35,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,true);CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(mirror.read(native.Get(),copy.data(),240,&epoch)&&epoch==1);
    CHECK(mirror.watch(native.Get()));
    CHECK(mirror.read(native.Get(),copy.data(),240,&epoch)&&epoch==1);
    CHECK(reinterpret_cast<unsigned char*>(copy.data())[959]==0x35);
    CHECK(!mirror.read(native.Get(),copy.data(),232,&epoch));mirror.boundary();
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x42,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,false);ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x52,960);mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(native.Get(),0,true);ctx->Unmap(native.Get(),0);mirror.afterUnmap(native.Get(),0,true);
    CHECK(mirror.read(native.Get(),copy.data(),240,&epoch)&&epoch==2);
    mirror.invalidate(cb.Get());CHECK(mirror.read(native.Get(),copy.data(),240,&epoch));
    mirror.invalidate(native.Get());CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    mirror.reset();CHECK(!mirror.read(native.Get(),copy.data(),240,&epoch));
    // Menu/level transitions may introduce new identities after the
    // original four slots. Protect in-flight/current uploads, recycle only
    // expired slots, and require a new complete upload for a new identity.
    std::array<ComPtr<ID3D11Buffer>,5> ring;
    for(auto& item:ring)CHECK(SUCCEEDED(device->CreateBuffer(&nd,nullptr,item.GetAddressOf())));
    for(unsigned i=0;i<4;++i){
        CHECK(mirror.watch(ring[i].Get()));
        CHECK(SUCCEEDED(ctx->Map(ring[i].Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
        std::memset(m.pData,0x60+i,960);
        mirror.map(ring[i].Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
        if(i==3)CHECK(!mirror.watch(ring[4].Get()));
        mirror.beforeUnmap(ring[i].Get(),0,true);
        ctx->Unmap(ring[i].Get(),0);mirror.afterUnmap(ring[i].Get(),0,true);
    }
    CHECK(!mirror.watch(ring[4].Get()));
    mirror.boundary();CHECK(mirror.watch(ring[4].Get()));
    CHECK(!mirror.read(ring[4].Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(ring[4].Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x75,960);mirror.map(ring[4].Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    mirror.beforeUnmap(ring[4].Get(),0,true);ctx->Unmap(ring[4].Get(),0);mirror.afterUnmap(ring[4].Get(),0,true);
    CHECK(mirror.read(ring[4].Get(),copy.data(),240,&epoch)&&epoch==5);
    CHECK(reinterpret_cast<unsigned char*>(copy.data())[959]==0x75);
    // Repeated positive scene identities reuse immutable descriptors but
    // must still publish the latest writer, including opaque overwrites.
    D3D11_TEXTURE2D_DESC cd{};cd.Width=64;cd.Height=64;cd.MipLevels=cd.ArraySize=cd.SampleDesc.Count=1;
    cd.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;cd.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> scene;CHECK(SUCCEEDED(device->CreateTexture2D(&cd,nullptr,scene.GetAddressOf())));
    fc4native::NativeSceneWriterLedger ledger;FC4NativeSceneWriter writer{},latest{};
    writer.interval=1;writer.ordinal=1;writer.pixelSha256[0]='a';
    ledger.record(scene.Get(),64,64,&writer);CHECK(ledger.read(scene.Get(),1,2,latest)&&latest.ordinal==1);
    writer.ordinal=2;ledger.record(scene.Get(),64,64,&writer);CHECK(ledger.read(scene.Get(),1,3,latest)&&latest.ordinal==2);
    writer.ordinal=3;ledger.record(scene.Get(),128,64,&writer);CHECK(ledger.read(scene.Get(),1,4,latest)&&latest.ordinal==2);
    ledger.record(scene.Get(),64,64,nullptr);CHECK(!ledger.read(scene.Get(),1,4,latest));
    ledger.record(scene.Get(),64,64,&writer);CHECK(ledger.read(scene.Get(),1,4,latest)&&latest.ordinal==3);
    ledger.reset();CHECK(!ledger.read(scene.Get(),1,4,latest));
    // Auxiliary depth rejection does not poison an independently joined main
    // depth; an uncovered draw on the actual main depth still blocks sealing.
    D3D11_TEXTURE2D_DESC dd{};dd.Width=64;dd.Height=64;dd.MipLevels=1;dd.ArraySize=1;
    dd.Format=DXGI_FORMAT_D32_FLOAT;dd.SampleDesc.Count=1;dd.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> aux,mainDepth;ComPtr<ID3D11DepthStencilView> auxView,mainView;
    CHECK(SUCCEEDED(device->CreateTexture2D(&dd,nullptr,aux.GetAddressOf())));
    CHECK(SUCCEEDED(device->CreateTexture2D(&dd,nullptr,mainDepth.GetAddressOf())));
    CHECK(SUCCEEDED(device->CreateDepthStencilView(aux.Get(),nullptr,auxView.GetAddressOf())));
    CHECK(SUCCEEDED(device->CreateDepthStencilView(mainDepth.Get(),nullptr,mainView.GetAddressOf())));
    {
        ctx->OMSetRenderTargets(0,nullptr,mainView.Get());
        const auto b=fc4native::observeRasterBindings(ctx.Get(),mainView.Get(),true);
        CHECK(b.state[0]==1&&b.surfaces[0][0]==1&&b.surfaces[0][1]==DXGI_FORMAT_D32_FLOAT&&b.surfaces[0][7]==64&&b.surfaces[0][9]==1);
        CHECK(fc4native::observeRasterBindings(ctx.Get(),auxView.Get(),true).state[0]==0);
        fc4native::PrivateDepthUsage usage;
        usage.observe(auxView.Get(),false);usage.observe(mainView.Get(),true);usage.observe(mainView.Get(),true);
        const auto result=usage.finish();
        CHECK(result.top[0].selected&&result.top[0].count==2&&result.top[1].count==1&&!result.top[1].selected);
        CHECK(result.top[0].words[0]!=result.top[1].words[0]&&usage.finish().top[0].count==0);
        auto raster=std::make_unique<fc4native::PrivateRasterRefusals>();
        const char v[65]="abc",p[65]="def";
        raster->hit(v,p,0,b);raster->hit(v,p,0,b);
        raster->hit(v,p,1,b);CHECK(raster->countAt(0)==2&&raster->countAt(1)==1);
        fc4native::PrivateRasterAggregate<2> boundedCensus;
        boundedCensus.hit(v,p,5,b);boundedCensus.hit(v,p,6,b);boundedCensus.hit(v,p,7,b);
        boundedCensus.hit(v,p,5,b);
        CHECK(boundedCensus.countAt(0)==2&&boundedCensus.countAt(1)==1&&boundedCensus.overflow()==1);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
    }
    FC4NativeCombinedGeometry policy{};
    struct Callbacks {
        static HRESULT WINAPI begin(void*,UINT64,UINT,UINT,float* j) noexcept {j[0]=.25f;j[1]=0;return S_OK;}
        static HRESULT WINAPI seal(void*,UINT64,ID3D11Resource*,UINT64 n,const float*) noexcept {return n?S_OK:E_FAIL;}
    };
    policy.begin=Callbacks::begin;policy.seal=Callbacks::seal;
    // Selection learns canonical main-depth identity before any jitter.
    // Failed publication, ambiguous candidates and missed adjacency clear trust.
    fc4native::NativeMainDepthSelection selection;
    ComPtr<IUnknown> mainId,auxId;CHECK(SUCCEEDED(mainDepth.As(&mainId))&&SUCCEEDED(aux.As(&auxId)));
    auto pair=[&](IUnknown* id,UINT64 ordinal){selection.depth(id,ordinal);selection.motion(id,ordinal+1);};
    CHECK(!selection.ready()&&!selection.matches(mainView.Get()));
    pair(mainId.Get(),1);selection.present(true);CHECK(!selection.ready());
    pair(mainId.Get(),3);selection.present(true);CHECK(selection.ready()&&selection.matches(mainView.Get())&&!selection.matches(auxView.Get()));
    CHECK(!selection.currentMatchesSelection()); // no current pair yet
    pair(mainId.Get(),5);CHECK(selection.currentMatchesSelection());
    pair(auxId.Get(),7);CHECK(!selection.currentMatchesSelection());
    pair(mainId.Get(),8);CHECK(!selection.currentMatchesSelection()); // sticky ambiguity
    selection.present(true);CHECK(!selection.ready()&&!selection.currentMatchesSelection());
    pair(mainId.Get(),9);selection.present(true);CHECK(!selection.ready());
    selection.depth(mainId.Get(),11);selection.motion(mainId.Get(),13);selection.present(true);CHECK(!selection.ready());
    pair(mainId.Get(),14);selection.present(true);pair(mainId.Get(),16);selection.present(true);CHECK(selection.ready());
    pair(auxId.Get(),18);CHECK(!selection.currentMatchesSelection()); // changed depth
    selection.present(false);CHECK(!selection.ready()&&!selection.currentMatchesSelection());
    pair(auxId.Get(),20);selection.present(true);pair(auxId.Get(),22);selection.present(true);CHECK(selection.matches(auxView.Get())&&!selection.matches(mainView.Get()));
    selection.reset();CHECK(!selection.ready());
    // Additional invariant VS outputs do not block a null-PS depth pass;
    // varying dependencies, unknown viewport or unverified PS still do.
    CHECK(fc4native::depthOnlyShaderCandidate(true,true,false,false,false,false));
    CHECK(fc4native::depthOnlyShaderCandidate(true,false,true,false,false,false));
    CHECK(!fc4native::depthOnlyShaderCandidate(true,false,false,false,false,false));
    CHECK(!fc4native::depthOnlyShaderCandidate(false,true,true,false,false,false));
    CHECK(fc4native::depthOnlyShaderCandidate(true,false,true,true,true,true));
    CHECK(!fc4native::depthOnlyShaderCandidate(true,false,false,true,true,true));
    CHECK(!fc4native::depthOnlyShaderCandidate(true,true,true,true,false,true));
    CHECK(!fc4native::depthOnlyShaderCandidate(true,true,true,true,true,false));
    CHECK(fc4native::depthOnlyShaderCandidate(true,false,false,false,false,false,true));
    CHECK(!fc4native::depthOnlyShaderCandidate(true,false,false,true,true,true,true));
    CHECK(!fc4native::depthOnlyShaderCandidate(false,false,false,false,false,false,true));
    fc4native::NativeGeometryWarmup warmup;
    CHECK(!warmup.armed());warmup.present(false,false);CHECK(!warmup.armed());
    for(unsigned i=0;i<fc4native::NativeGeometryWarmup::required;++i){
        warmup.present(true,false);
        CHECK(warmup.armed()==(i+1==fc4native::NativeGeometryWarmup::required));
    }
    warmup.present(true,true);CHECK(warmup.armed());
    warmup.present(true,false);CHECK(!warmup.armed()&&!warmup.streak());
    for(unsigned i=0;i<fc4native::NativeGeometryWarmup::required;++i){
        warmup.present(true,false);
        CHECK(warmup.armed()==(i+1==fc4native::NativeGeometryWarmup::required));
    }
    warmup.present(false,true);CHECK(!warmup.armed()&&!warmup.streak());
    warmup.present(true,false);warmup.reset();CHECK(!warmup.armed()&&!warmup.streak());
    fc4native::NativeGeometryFrame frame;
    CHECK(frame.canAttempt(auxView.Get()));frame.uncovered(auxView.Get());
    CHECK(!frame.canAttempt(auxView.Get())&&!frame.rejected());
    CHECK(frame.canAttempt(mainView.Get())&&frame.begin(policy,1,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);CHECK(!frame.canAttempt(auxView.Get())&&!frame.rejected());
    CHECK(!frame.matchesDepth(nullptr)&&!frame.matchesDepth(aux.Get())&&frame.matchesDepth(mainDepth.Get()));
    // An exact depth-conversion shader can be dispatched on an unrelated
    // surface before the main one. The hook must not call seal for that SRV.
    if(frame.matchesDepth(aux.Get()))CHECK(frame.seal(policy,1,aux.Get()));
    CHECK(!frame.rejected()&&!frame.ready());
    CHECK(frame.seal(policy,1,mainDepth.Get())&&frame.ready());
    CHECK(!frame.matchesDepth(aux.Get())&&frame.matchesDepth(mainDepth.Get()));
    CHECK(!frame.canAttempt(auxView.Get())&&frame.ready());
    CHECK(!frame.canAttempt(mainView.Get())&&frame.rejected()&&!frame.ready());
    // Opaque writes must not revoke coverage on unrelated resources.
    frame.reset();frame.opaqueDepthWrite(mainDepth.Get());CHECK(!frame.rejected());
    CHECK(frame.begin(policy,2,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);
    frame.opaqueDepthWrite(aux.Get());CHECK(!frame.rejected());
    frame.opaqueDepthWrite(mainDepth.Get());CHECK(frame.rejected()&&!frame.seal(policy,2,mainDepth.Get()));
    frame.reset();CHECK(frame.begin(policy,3,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);CHECK(frame.seal(policy,3,mainDepth.Get())&&frame.ready());
    frame.opaqueDepthWrite(nullptr);frame.opaqueDepthWrite(aux.Get());CHECK(frame.ready());
    frame.opaqueDepthWrite(mainDepth.Get());CHECK(frame.rejected()&&!frame.ready());
    frame.reset();CHECK(!frame.rejected()&&!frame.ready());
    // Observer misses before and after a valid draw remain sticky, but
    // must not suppress later preflight or permit a seal. Hard faults
    // still stop observation, and reset restores the functional policy.
    frame.reset(true);
    frame.uncovered(mainView.Get());
    CHECK(frame.coverageMiss()&&!frame.rejected()&&frame.canAttempt(mainView.Get()));
    CHECK(frame.begin(policy,4,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);
    CHECK(!frame.seal(policy,4,mainDepth.Get())&&!frame.rejected()&&!frame.coverageReady());
    CHECK(frame.canAttempt(mainView.Get())&&frame.admit(mainView.Get()));
    frame.submitted(true,true);frame.uncovered(mainView.Get());
    CHECK(frame.coverageMiss()&&!frame.rejected()&&frame.canAttempt(mainView.Get()));
    frame.reject();CHECK(frame.rejected()&&!frame.canAttempt(mainView.Get()));
    frame.reset(true);
    CHECK(!frame.coverageMiss()&&frame.begin(policy,5,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);
    CHECK(frame.seal(policy,5,mainDepth.Get())&&frame.coverageReady());
    frame.uncovered(mainView.Get());CHECK(frame.coverageMiss()&&!frame.coverageReady());
    frame.reset();
    CHECK(frame.begin(policy,6,64,64)&&frame.admit(mainView.Get()));
    frame.submitted(true,true);frame.uncovered(mainView.Get());CHECK(frame.rejected());
    fc4native::MotionUpload128 motionMirror;
    D3D11_BUFFER_DESC md{};md.ByteWidth=128;md.Usage=D3D11_USAGE_DEFAULT;md.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
    ComPtr<ID3D11Buffer> matrix;CHECK(SUCCEEDED(device->CreateBuffer(&md,nullptr,&matrix)));
    CHECK(motionMirror.watch(matrix.Get()));std::array<float,32> matrixWords{},matrixCopy{};
    matrixWords[0]=1.f;matrixWords[15]=2.f;
    ctx->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&epoch==1&&matrixCopy==matrixWords);
    D3D11_BOX partial{0,0,0,16,1,1};motionMirror.update(matrix.Get(),0,&partial,matrixWords.data(),true);
    CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),false);CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),true);motionMirror.boundary();
    CHECK(!motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    CHECK(fc4native::fullNativeUpdate1(0,nullptr,0));
    CHECK(fc4native::fullNativeUpdate1(0,nullptr,D3D11_COPY_DISCARD));
    CHECK(!fc4native::fullNativeUpdate1(0,nullptr,D3D11_COPY_NO_OVERWRITE));
    CHECK(!fc4native::fullNativeUpdate1(0,nullptr,D3D11_COPY_DISCARD|D3D11_COPY_NO_OVERWRITE));
    CHECK(!fc4native::fullNativeUpdate1(0,&partial,D3D11_COPY_DISCARD));
    CHECK(!fc4native::fullNativeUpdate1(1,nullptr,D3D11_COPY_DISCARD));
    ComPtr<ID3D11DeviceContext1> ctx1;
    CHECK(SUCCEEDED(ctx.As(&ctx1)));
    matrixWords[15]=3.f;
    ctx1->UpdateSubresource1(matrix.Get(),0,nullptr,matrixWords.data(),0,0,D3D11_COPY_DISCARD);
    if(fc4native::fullNativeUpdate1(0,nullptr,D3D11_COPY_DISCARD))
        motionMirror.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(motionMirror.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&matrixCopy==matrixWords);
    auto motionReadbackDesc=md;motionReadbackDesc.Usage=D3D11_USAGE_STAGING;
    motionReadbackDesc.BindFlags=0;motionReadbackDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Buffer> motionReadback;
    CHECK(SUCCEEDED(device->CreateBuffer(&motionReadbackDesc,nullptr,motionReadback.GetAddressOf())));
    ctx->CopyResource(motionReadback.Get(),matrix.Get());
    CHECK(SUCCEEDED(ctx->Map(motionReadback.Get(),0,D3D11_MAP_READ,0,&m)));
    const bool discardMatches=m.pData&&std::memcmp(m.pData,matrixCopy.data(),128)==0;
    ctx->Unmap(motionReadback.Get(),0);CHECK(discardMatches);
    // Real first-upload registration: no prior shader/draw watch required.
    fc4native::NativeUploadMirror earlyCamera;fc4native::MotionUpload112 early112;fc4native::MotionUpload128 early128;
    CHECK(!fc4native::watchNativeUploadCandidate(cb.Get(),false,earlyCamera,early112,early128));
    CHECK(!fc4native::watchNativeUploadCandidate(native.Get(),true,earlyCamera,early112,early128));
    CHECK(!fc4native::watchNativeUploadCandidate(matrix.Get(),false,earlyCamera,early112,early128));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    CHECK(fc4native::watchNativeUploadCandidate(native.Get(),false,earlyCamera,early112,early128));
    std::memset(m.pData,0x27,960);earlyCamera.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    earlyCamera.beforeUnmap(native.Get(),0,true);
    CHECK(!earlyCamera.read(native.Get(),copy.data(),240,&epoch));
    ctx->Unmap(native.Get(),0);earlyCamera.afterUnmap(native.Get(),0,true);
    CHECK(earlyCamera.read(native.Get(),copy.data(),240,&epoch)&&epoch==1);
    CHECK(reinterpret_cast<unsigned char*>(copy.data())[959]==0x27);
    // A DYNAMIC descriptor stays DYNAMIC when promoted into the exact pool.
    // Synthetic invalid update observation only: never issue an illegal GPU update.
    CHECK(earlyCamera.watchExact(native.Get()));
    CHECK(earlyCamera.read(native.Get(),copy.data(),240,&epoch)&&epoch==1);
    earlyCamera.update(native.Get(),0,nullptr,copy.data(),true);
    CHECK(!earlyCamera.read(native.Get(),copy.data(),240,&epoch));
    CHECK(fc4native::watchNativeUploadCandidate(matrix.Get(),true,earlyCamera,early112,early128));
    ctx->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    early128.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(early128.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&epoch==1&&matrixCopy==matrixWords);
    // A full DEFAULT camera CB upload is also legal D3D11. It must be
    // captured before the first consuming draw, not via GPU readback.
    auto cameraDefaultDesc=nd;cameraDefaultDesc.Usage=D3D11_USAGE_DEFAULT;cameraDefaultDesc.CPUAccessFlags=0;
    ComPtr<ID3D11Buffer> cameraDefault;
    CHECK(SUCCEEDED(device->CreateBuffer(&cameraDefaultDesc,nullptr,cameraDefault.GetAddressOf())));
    CHECK(!fc4native::watchNativeUploadCandidate(cameraDefault.Get(),false,earlyCamera,early112,early128));
    CHECK(fc4native::watchNativeUploadCandidate(cameraDefault.Get(),true,earlyCamera,early112,early128));
    std::array<float,240> cameraWords{};cameraWords[208]=128.f;cameraWords[209]=72.f;cameraWords[239]=7.f;
    CHECK(!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch));
    ctx->UpdateSubresource(cameraDefault.Get(),0,nullptr,cameraWords.data(),0,0);
    earlyCamera.update(cameraDefault.Get(),0,nullptr,cameraWords.data(),true);
    CHECK(earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch)&&epoch==2&&copy==cameraWords);
    earlyCamera.update(cameraDefault.Get(),0,&partial,cameraWords.data(),true);
    CHECK(!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch));
    earlyCamera.update(cameraDefault.Get(),0,nullptr,cameraWords.data(),false);
    CHECK(!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch));
    cameraWords[239]=9.f;ctx->UpdateSubresource(cameraDefault.Get(),0,nullptr,cameraWords.data(),0,0);
    earlyCamera.update(cameraDefault.Get(),0,nullptr,cameraWords.data(),true);
    CHECK(earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch)&&epoch==3&&copy==cameraWords);
    earlyCamera.invalidate(cameraDefault.Get());
    CHECK(!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch));
    ctx->UpdateSubresource(cameraDefault.Get(),0,nullptr,cameraWords.data(),0,0);
    earlyCamera.update(cameraDefault.Get(),0,nullptr,cameraWords.data(),true);
    CHECK(earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch)&&epoch==4);
    // Route every actual resource by immutable size, not usage or owner.
    // Unknown sizes and nonbuffers must not visit any mirror.
    auto m112Desc=md;m112Desc.ByteWidth=112;
    ComPtr<ID3D11Buffer> m112;CHECK(SUCCEEDED(device->CreateBuffer(&m112Desc,nullptr,m112.GetAddressOf())));
    CHECK(early112.watch(m112.Get()));
    std::array<float,28> words112{},read112{};words112[27]=4.f;
    ctx->UpdateSubresource(m112.Get(),0,nullptr,words112.data(),0,0);
    auto route=[&](ID3D11Resource* r,auto&& fn) noexcept {
        return fc4native::visitNativeUploadMirror(fc4native::nativeUploadSize(r),earlyCamera,early112,early128,fn);
    };
    unsigned visits=0;
    CHECK(!route(nullptr,[&](auto&) noexcept {++visits;}));
    CHECK(!route(scene.Get(),[&](auto&) noexcept {++visits;}));
    CHECK(!route(cb.Get(),[&](auto&) noexcept {++visits;}));
    CHECK(visits==0);
    CHECK(route(m112.Get(),[&](auto& m) noexcept {++visits;m.update(m112.Get(),0,nullptr,words112.data(),true);}));
    CHECK(visits==1&&early112.read(m112.Get(),read112.data(),28,&epoch)&&read112==words112);
    CHECK(route(matrix.Get(),[&](auto& m) noexcept {++visits;m.invalidate(matrix.Get());}));
    CHECK(visits==2&&!early128.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    CHECK(earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch)&&early112.read(m112.Get(),read112.data(),28,&epoch));
    CHECK(route(cameraDefault.Get(),[&](auto& m) noexcept {++visits;m.update(cameraDefault.Get(),0,nullptr,cameraWords.data(),false);}));
    CHECK(visits==3&&!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch));
    // A failed/foreign Map must still invalidate the selected mirror.
    CHECK(route(m112.Get(),[&](auto& m) noexcept {++visits;m.map(m112.Get(),0,D3D11_MAP_WRITE_DISCARD,nullptr,false);}));
    CHECK(visits==4&&!early112.read(m112.Get(),read112.data(),28,&epoch));
    CHECK(SUCCEEDED(ctx->Map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,0x42,960);
    CHECK(route(native.Get(),[&](auto& mirror) noexcept {mirror.map(native.Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);}));
    CHECK(route(native.Get(),[&](auto& mirror) noexcept {mirror.beforeUnmap(native.Get(),0,true);}));
    CHECK(!earlyCamera.read(native.Get(),copy.data(),240,&epoch));
    ctx->Unmap(native.Get(),0);
    CHECK(route(native.Get(),[&](auto& mirror) noexcept {mirror.afterUnmap(native.Get(),0,true);}));
    CHECK(earlyCamera.read(native.Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==0x42);
    earlyCamera.boundary();early128.boundary();early112.boundary();
    CHECK(!earlyCamera.read(cameraDefault.Get(),copy.data(),240,&epoch)&&
       !earlyCamera.read(native.Get(),copy.data(),240,&epoch)&&!early128.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    // Exact consuming motion identity must survive saturation and generic
    // replacement across a boundary; a watch alone never publishes bytes.
    fc4native::MotionUpload128 reserved;
    std::array<ComPtr<ID3D11Buffer>,17> motionGeneric;
    for(size_t i=0;i<motionGeneric.size();++i){
        CHECK(SUCCEEDED(device->CreateBuffer(&md,nullptr,motionGeneric[i].GetAddressOf())));
        if(i==16){CHECK(!reserved.watch(motionGeneric[i].Get()));break;}
        CHECK(reserved.watch(motionGeneric[i].Get()));
        ctx->UpdateSubresource(motionGeneric[i].Get(),0,nullptr,matrixWords.data(),0,0);
        reserved.update(motionGeneric[i].Get(),0,nullptr,matrixWords.data(),true);
    }
    CHECK(reserved.watchExact(matrix.Get()));
    CHECK(!reserved.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    ctx->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    reserved.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(reserved.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&matrixCopy==matrixWords);
    // Promote a current generic snapshot without losing its bytes or serial.
    UINT64 beforePromotion=0;
    CHECK(reserved.read(motionGeneric[0].Get(),matrixCopy.data(),32,&beforePromotion));
    CHECK(reserved.watchExact(motionGeneric[0].Get()));
    CHECK(reserved.read(motionGeneric[0].Get(),matrixCopy.data(),32,&epoch)&&epoch==beforePromotion);
    ctx->UpdateSubresource(motionGeneric[0].Get(),0,nullptr,matrixWords.data(),0,0);
    reserved.update(motionGeneric[0].Get(),0,nullptr,matrixWords.data(),true);
    CHECK(reserved.read(motionGeneric[0].Get(),matrixCopy.data(),32,&epoch)&&epoch>beforePromotion&&matrixCopy==matrixWords);
    CHECK(reserved.watch(motionGeneric[16].Get()));
    reserved.boundary();
    CHECK(!reserved.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    // Churn the entire generic pool with new identities. Exact entries
    // remain watched; the following upload needs no repeat shader watch.
    for(size_t i=0;i<16;++i){
        ComPtr<ID3D11Buffer> fresh;
        CHECK(SUCCEEDED(device->CreateBuffer(&md,nullptr,fresh.GetAddressOf())));
        CHECK(reserved.watch(fresh.Get()));
        ctx->UpdateSubresource(fresh.Get(),0,nullptr,matrixWords.data(),0,0);
        reserved.update(fresh.Get(),0,nullptr,matrixWords.data(),true);
    }
    ctx->UpdateSubresource(matrix.Get(),0,nullptr,matrixWords.data(),0,0);
    reserved.update(matrix.Get(),0,nullptr,matrixWords.data(),true);
    CHECK(reserved.read(matrix.Get(),matrixCopy.data(),32,&epoch)&&matrixCopy==matrixWords);
    reserved.invalidate(matrix.Get());CHECK(!reserved.read(matrix.Get(),matrixCopy.data(),32,&epoch));
    reserved.reset();CHECK(!reserved.read(motionGeneric[0].Get(),matrixCopy.data(),32,&epoch));
    // More than 16 distinct valid camera uploads in the same native interval
    // must not starve the last candidates or evict the first fresh snapshot.
    fc4native::NativeUploadMirror many;
    std::array<ComPtr<ID3D11Buffer>,65> rotating;
    for(size_t i=0;i<rotating.size();++i){
        CHECK(SUCCEEDED(device->CreateBuffer(&nd,nullptr,rotating[i].GetAddressOf())));
        if(i==64){CHECK(!many.watch(rotating[i].Get()));break;}
        CHECK(many.watch(rotating[i].Get()));
        CHECK(SUCCEEDED(ctx->Map(rotating[i].Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
        std::memset(m.pData,static_cast<int>(i+1),960);
        many.map(rotating[i].Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
        many.beforeUnmap(rotating[i].Get(),0,true);ctx->Unmap(rotating[i].Get(),0);
        many.afterUnmap(rotating[i].Get(),0,true);
    }
    CHECK(many.read(rotating[0].Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==1);
    CHECK(many.read(rotating[63].Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==64);
    CHECK(!many.read(rotating[64].Get(),copy.data(),240,&epoch));
    // A verified projection consumer can reserve a slot even when all
    // 64 generic slots hold fresh bytes. It does not synthesize an upload.
    CHECK(fc4native::watchProjectionUpload(many,rotating[64].Get()));
    CHECK(!many.read(rotating[64].Get(),copy.data(),240,&epoch));
    CHECK(SUCCEEDED(ctx->Map(rotating[64].Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,65,960);many.map(rotating[64].Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    many.beforeUnmap(rotating[64].Get(),0,true);ctx->Unmap(rotating[64].Get(),0);many.afterUnmap(rotating[64].Get(),0,true);
    CHECK(many.read(rotating[64].Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==65);
    UINT64 cameraPromotionSerial=0;
    CHECK(many.read(rotating[0].Get(),copy.data(),240,&cameraPromotionSerial));
    CHECK(fc4native::watchProjectionUpload(many,rotating[0].Get()));
    CHECK(many.read(rotating[0].Get(),copy.data(),240,&epoch)&&epoch==cameraPromotionSerial);
    // Fill the remaining exact slots with current snapshots, then verify
    // that a generic consumer still succeeds when promotion is impossible.
    for(unsigned i=1;i<=14;++i)CHECK(fc4native::watchProjectionUpload(many,rotating[i].Get()));
    CHECK(fc4native::watchProjectionUpload(many,rotating[15].Get()));
    CHECK(many.read(rotating[15].Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==16);
    many.boundary();CHECK(!many.read(rotating[0].Get(),copy.data(),240,&epoch)&&many.watch(rotating[64].Get()));
    // A boundary invalidates bytes, not reserved identities.
    CHECK(SUCCEEDED(ctx->Map(rotating[64].Get(),0,D3D11_MAP_WRITE_DISCARD,0,&m)));
    std::memset(m.pData,77,960);many.map(rotating[64].Get(),0,D3D11_MAP_WRITE_DISCARD,&m,true);
    many.beforeUnmap(rotating[64].Get(),0,true);ctx->Unmap(rotating[64].Get(),0);many.afterUnmap(rotating[64].Get(),0,true);
    CHECK(many.read(rotating[64].Get(),copy.data(),240,&epoch)&&reinterpret_cast<unsigned char*>(copy.data())[959]==77);
    // Dunia can bind five viewports; absent viewport-index output means
    // viewport zero is the actual raster domain, not the unused slots.
    ctx->ClearState();ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    D3D11_VIEWPORT full{0,0,64,64,0,1};
    D3D11_VIEWPORT views[]{full,full,{},{},{}};
    ctx->RSSetViewports(5,views);
    CHECK(!fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,true));
    // A38 requires actual raster stages in addition to the viewport
    // contract. Compile a minimal VS with no viewport-index output and PS.
    constexpr char writerVS[]="float4 main(uint id:SV_VertexID):SV_Position{return float4((id&1)?1:-1,(id&2)?1:-1,0,1);}";
    constexpr char writerPS[]="float4 main():SV_Target{return float4(1,1,1,1);}";
    ComPtr<ID3DBlob> writerVC,writerPC;
    ComPtr<ID3D11VertexShader> writerVertex;ComPtr<ID3D11PixelShader> writerPixel;
    CHECK(SUCCEEDED(D3DCompile(writerVS,sizeof(writerVS)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,writerVC.GetAddressOf(),nullptr)));
    CHECK(SUCCEEDED(D3DCompile(writerPS,sizeof(writerPS)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,writerPC.GetAddressOf(),nullptr)));
    CHECK(SUCCEEDED(device->CreateVertexShader(writerVC->GetBufferPointer(),writerVC->GetBufferSize(),nullptr,writerVertex.GetAddressOf())));
    CHECK(SUCCEEDED(device->CreatePixelShader(writerPC->GetBufferPointer(),writerPC->GetBufferSize(),nullptr,writerPixel.GetAddressOf())));
    ctx->VSSetShader(writerVertex.Get(),nullptr,0);
    CHECK(!fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,true));
    ctx->PSSetShader(writerPixel.Get(),nullptr,0);
    CHECK(fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,true));
    CHECK(!fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,false));
    ctx->RSSetViewports(2,views);
    CHECK(fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,false));
    views[0].Width=32;ctx->RSSetViewports(2,views);
    CHECK(!fc4native::sceneWriterRasterState(ctx.Get(),64,64,4,0,true));
    ctx->ClearState();
    FC5::UploadTrust trust;
    for(unsigned i=1;i<=4;++i)trust.Confirm(i,2560,1440);
    CHECK(trust.Ready(4,2560,1440)&&!trust.Ready(124,2560,1440));
    CHECK(!trust.Ready(4,3840,2160));trust.Invalidate();CHECK(!trust.Ready(4,2560,1440));
    for(unsigned i:{1u,2u,1u,2u})trust.Confirm(i,2560,1440);
    CHECK(!trust.Ready(2,2560,1440));trust.Invalidate();
    for(unsigned i=1;i<=4;++i)trust.Confirm(1,2560,1440);
    CHECK(!trust.Ready(1,2560,1440));
    FC5::UploadDeviceGate gate;CHECK(!gate.Safe());
    gate.device_seen=gate.immediate_seen=gate.native_capture=true;CHECK(!gate.Safe());
    gate.write_coverage_verified=true;CHECK(gate.Safe());
    gate.deferred_seen=true;CHECK(!gate.Safe());gate.deferred_seen=false;CHECK(gate.Safe());
    gate.audit_failed=true;CHECK(!gate.Safe());
    // WARP timestamp queries can be unsupported; the upstream probe must fail closed.
    FC5::GPUProbe probe;
    {FC5::GPUProbe::Scope disabled(probe,device.Get(),ctx.Get(),false);CHECK(!disabled.slot);}
    {FC5::GPUProbe::Scope enabled(probe,device.Get(),ctx.Get(),true);
     if(enabled.slot){
        FC5::GPUProbe::Scope nested(probe,device.Get(),ctx.Get(),true);CHECK(!nested.slot);
        enabled.Mark(2);CHECK(enabled.slot->mask==1);probe.Poll(ctx.Get());CHECK(enabled.slot->active);
        enabled.Mark(1);enabled.Mark(2);CHECK(enabled.slot->mask==7);
     }
     else CHECK(probe.failed);}
    probe.Poll(ctx.Get()); // No Flush, no wait, no timing claim on WARP.
    CHECK(probe.samples<=1&&probe.invalid<=1);
    std::puts("PASS: FC5 upload snapshot (928 bytes, real WARP copy), freshness, trust, timing query guard.");
}
