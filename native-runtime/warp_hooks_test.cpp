#include "native_hooks.hpp"
#include "native_draw_submission.hpp"
#include "native_geometry_frame.hpp"
#include "native_active_queries.hpp"
#include "private_permissive_policy.hpp"
#include "scoped_viewport_jitter.hpp"
#include "single_viewport.hpp"
#include "pass_trace.hpp"
#include "private_trial_progress.hpp"
#include "private_raster_trace.hpp"
#include <d3dcompiler.h>
#include <memory>
#include <thread>
#include <atomic>
#include <vector>
#include <cstdio>
#include <wrl/client.h>
using Microsoft::WRL::ComPtr;
static unsigned observations;
void WINAPI report(const FC4Observation*) noexcept {++observations;}
static HRESULT WINAPI exerciseGeometry(void* u,const FC4NativeGeometryDraw*,FC4NativeGeometrySubmit submit,void* p) noexcept {
    const auto mode=*static_cast<unsigned*>(u);
    if(mode!=0&&mode!=4)submit(p);
    if(mode==3)submit(p);
    return mode==1||mode==3||mode==4?S_OK:S_FALSE;
}
static unsigned beginCalls{},sealCalls{};
static HRESULT WINAPI beginGeometry(void*,UINT64,UINT,UINT,float* j) noexcept {++beginCalls;j[0]=.25f;j[1]=-.375f;return S_OK;}
static HRESULT WINAPI sealGeometry(void* u,UINT64 interval,ID3D11Resource*,UINT64 draws,const float* j) noexcept {
    ++sealCalls;
    return *static_cast<unsigned*>(u)==1&&interval==7&&draws==2&&j[0]==.25f&&j[1]==-.375f?S_OK:S_FALSE;
}
static HRESULT WINAPI beginNativeOnly(void*,UINT64,UINT,UINT,float* j) noexcept {j[0]=j[1]=0.f;return S_OK;}
static HRESULT WINAPI sealNativeOnly(void*,UINT64,ID3D11Resource*,UINT64 count,const float* j) noexcept {
    return count==1&&j[0]==0.f&&j[1]==0.f?S_OK:S_FALSE;
}
static int run(){
    unsigned count=0,mode=0;
    auto original=[&]() noexcept {++count;};
    FC4NativeGeometryCallbacks cb{&mode,exerciseGeometry};
    FC4NativeGeometryDraw info{};
    for(mode=0;mode<5;++mode){
        fc4native::NativeDrawSubmission<decltype(original)> submit{original};
        bool consistent=false;
        const bool issued=submit.apply(cb,info,consistent);
        if(issued!=(mode!=0&&mode!=4)||consistent!=(mode==0||mode==1))return 19;
        if(!issued)original();
    }
    if(count!=5)return 20;
    // A refused trampoline must not run the original with substituted
    // state. The native caller retains exactly one post-callback fallback.
    struct BoundaryFixture {
        bool safe{true};unsigned calls{},mode{};
        static bool allow(void* p) noexcept {return static_cast<BoundaryFixture*>(p)->safe;}
        static HRESULT WINAPI apply(void* p,const FC4NativeGeometryDraw*,FC4NativeGeometrySubmit submit,void* user) noexcept {
            auto& f=*static_cast<BoundaryFixture*>(p);++f.calls;
            if(f.mode==1)f.safe=false;
            submit(user);
            if(f.mode==2)f.safe=false;
            if(f.mode==3)submit(user);
            return S_OK;
        }
    };
    for(unsigned n=0;n<5;++n){
        BoundaryFixture f;f.mode=n;f.safe=n!=4;
        unsigned draws=0;auto draw=[&]() noexcept {++draws;};
        FC4NativeGeometryCallbacks guardCb{&f,BoundaryFixture::apply};
        fc4native::NativeDrawSubmission<decltype(draw)> guarded{draw};
        guarded.admit=BoundaryFixture::allow;guarded.admissionUser=&f;
        bool consistent=false;const bool issued=guarded.apply(guardCb,info,consistent);
        if(issued!=(n==0||n==2||n==3)||consistent!=(n!=3)||
           guarded.boundaryRefused!=(n==1||n==2||n==4)||f.calls!=(n==4?0u:1u))return 1130;
        if(!issued)draw();
        if(draws!=1)return 1131;
    }
    fc4native::NativeGeometryFrame frame;
    FC4NativeCombinedGeometry combined{cb,beginGeometry,sealGeometry};
    if(!frame.begin(combined,7,128,72)||frame.jitter()[0]!=.25f||frame.ready())return 22;
    if(frame.seal(combined,7,nullptr)||!frame.rejected())return 23;
    frame.reset();if(frame.rejected()||frame.ready())return 24;
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,ctx.GetAddressOf())))return 1;
    D3D11_TEXTURE2D_DESC depthDesc{};depthDesc.Width=128;depthDesc.Height=72;
    depthDesc.MipLevels=depthDesc.ArraySize=depthDesc.SampleDesc.Count=1;
    depthDesc.Format=DXGI_FORMAT_D32_FLOAT;depthDesc.BindFlags=D3D11_BIND_DEPTH_STENCIL;
    ComPtr<ID3D11Texture2D> depth,other;ComPtr<ID3D11DepthStencilView> view,otherView;
    if(FAILED(device->CreateTexture2D(&depthDesc,nullptr,depth.GetAddressOf()))||
       FAILED(device->CreateTexture2D(&depthDesc,nullptr,other.GetAddressOf()))||
       FAILED(device->CreateDepthStencilView(depth.Get(),nullptr,view.GetAddressOf()))||
       FAILED(device->CreateDepthStencilView(other.Get(),nullptr,otherView.GetAddressOf())))return 25;
    {
        fc4native::PrivateCoverageStall stall;
        if(stall.observe(0,0))return 1600;
        UINT64 draws=0;
        for(unsigned i=0;i<fc4native::PrivateCoverageStall::requiredPresents-1;++i)
            if(stall.observe(++draws,0))return 1601;
        if(!stall.observe(++draws,0)||stall.stagnantPresents()!=fc4native::PrivateCoverageStall::requiredPresents)return 1602;
        if(stall.observe(++draws,0))return 1603;
        stall.reset();
        for(unsigned i=0;i<30;++i)if(stall.observe(++draws,0))return 1604;
        if(stall.observe(++draws,1)||stall.stagnantPresents()!=0)return 1605;
        for(unsigned i=0;i<fc4native::PrivateCoverageStall::requiredPresents-1;++i)
            if(stall.observe(++draws,1))return 1606;
        if(!stall.observe(++draws,1))return 1607;
    }
    {
        using R=fc4native::StructuralRaster;using P=fc4native::StructuralPixel;
        static_assert(fc4native::structuralRasterCode(R::opaque,P::motion)==0);
        static_assert(fc4native::structuralRasterCode(R::vsUnknown,P::other)==13);
        static_assert(fc4native::structuralRasterCode(R::gsCandidate,P::material)==35);
        static_assert(fc4native::structuralRasterCode(R::dsCandidate,P::motion)==60);
        using D=fc4native::RasterDisposition;
        fc4native::PrivateRasterAggregate<8> ledger;
        char vs[65]{},ps[65]{};fc4native::PrivateRasterBindings bindings{};
        {fc4native::PrivateRasterDraw<8> draw(ledger);draw.set(D::preflightAccepted);}
        if(ledger.total())return 1630;
        {fc4native::PrivateRasterDraw<8> draw(ledger);draw.capture(vs,ps,bindings,false);draw.set(D::preflightAccepted);}
        {fc4native::PrivateRasterDraw<8> draw(ledger);draw.capture(vs,ps,bindings,false);draw.set(D::preflightAccepted);}
        {fc4native::PrivateRasterDraw<8> draw(ledger);draw.capture(vs,ps,bindings,false);draw.set(D::otherDepth);}
        {fc4native::PrivateRasterDraw<8> draw(ledger);draw.capture(vs,ps,bindings,true);}
        if(ledger.total()!=4||ledger.countAt(0)!=2||ledger.stageAt(0)!=6||ledger.countAt(1)!=1||ledger.stageAt(1)!=11||
           ledger.countAt(2)!=1||ledger.stageAt(2)!=7||ledger.overflow())return 1631;
    }
    {
        fc4native::PrivatePreflightRefusals refusals;
        for(unsigned i=0;i<513;++i){
            char vs[65]{},ps[65]{};
            std::snprintf(vs,sizeof(vs),"%064x",i);
            std::snprintf(ps,sizeof(ps),"%064x",i+1024);
            refusals.hit(vs,ps,0,false,false,0,0,S_FALSE,
                static_cast<unsigned>(fc4native::PreflightRefusalStage::frameIdentity),3);
        }
        if(refusals.total()!=513||refusals.overflow()!=1||refusals.countAt(0)!=1||refusals.countAt(511)!=1)return 1608;
    }
    {
        ComPtr<IUnknown> depthId,otherId;
        if(FAILED(depth.As(&depthId))||FAILED(other.As(&otherId)))return 1609;
        fc4native::NativeMainDepthSelection selection;
        selection.depth(depthId.Get(),1);
        if(selection.currentPairObserved()||!selection.motion(depthId.Get(),2)||!selection.currentPairObserved())return 1610;
        selection.present(true);
        if(selection.ready()||selection.currentPairObserved())return 1611;
        selection.depth(depthId.Get(),3);
        if(!selection.motion(depthId.Get(),4))return 1612;
        selection.present(true);
        if(!selection.ready()||!selection.matches(view.Get()))return 1613;
        selection.depth(otherId.Get(),5);
        if(!selection.motion(otherId.Get(),6)||selection.ready()||selection.matches(view.Get()))return 1614;
        selection.present(true);
        if(selection.ready())return 1615;
        selection.depth(otherId.Get(),7);
        if(!selection.motion(otherId.Get(),8))return 1616;
        selection.present(true);
        if(!selection.ready()||!selection.matches(otherView.Get()))return 1617;
        selection.reset();
        selection.depth(depthId.Get(),9);selection.motion(depthId.Get(),10);selection.present(true);
        selection.depth(depthId.Get(),11);selection.motion(depthId.Get(),12);selection.present(true);
        if(!selection.ready())return 1618;
        selection.depth(depthId.Get(),13);selection.motion(depthId.Get(),14);
        selection.depth(otherId.Get(),15);
        if(!selection.motion(otherId.Get(),16)||selection.ready()||selection.matches(view.Get())||!selection.currentPairObserved())return 1619;
        selection.present(true);
        if(selection.ready())return 1620;
        selection.depth(otherId.Get(),17);selection.motion(otherId.Get(),18);selection.present(true);
        if(selection.ready())return 1621;
        selection.depth(otherId.Get(),19);selection.motion(otherId.Get(),20);selection.present(true);
        if(!selection.ready()||!selection.matches(otherView.Get()))return 1622;
    }
    mode=1;
    // Hook-side frame identity is checked independently of host policy.
    const auto priorBegins=beginCalls;
    if(!frame.begin(combined,7,128,72)||!frame.begin(combined,7,128,72)||
       beginCalls!=priorBegins+1)return 301;
    if(frame.begin(combined,8,128,72)||!frame.rejected()||beginCalls!=priorBegins+1)return 302;
    frame.reset();
    if(!frame.begin(combined,7,128,72)||frame.begin(combined,7,129,72)||!frame.rejected())return 303;
    frame.reset();
    if(!frame.begin(combined,7,128,72)||frame.begin(combined,7,128,73)||!frame.rejected())return 304;
    frame.reset();
    if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 305;
    frame.submitted(true,true);frame.submitted(true,true);
    const auto priorSeals=sealCalls;
    if(frame.sealCandidate(combined,8,static_cast<IUnknown*>(nullptr))||frame.rejected()||sealCalls!=priorSeals)return 306;
    if(frame.seal(combined,8,depth.Get())||!frame.rejected()||sealCalls!=priorSeals)return 307;
    frame.reset();
    if(!frame.begin(combined,8,256,144)||!frame.begin(combined,8,256,144)||frame.rejected())return 308;
    frame.reset();
    if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 26;
    frame.submitted(true,true);frame.submitted(true,true);
    if(frame.seal(combined,7,other.Get())||frame.ready())return 27;
    frame.reset();
    if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 28;
    frame.submitted(true,true);frame.submitted(true,true);
    if(frame.canProjectionLate(view.Get()))return 253;
    if(!frame.seal(combined,7,depth.Get())||!frame.ready())return 29;
    if(!frame.canProjectionLate(view.Get())||frame.canProjectionLate(otherView.Get())||frame.canViewportLate(view.Get()))return 254;
    frame.closeViewport();
    if(frame.canProjectionLate(view.Get())||!frame.ready())return 255;
    if(frame.admit(view.Get())||frame.ready())return 30;
    frame.reset();
    frame.uncovered(view.Get()); // unrecognized draw precedes first approved draw
    if(frame.rejected()||!frame.begin(combined,7,128,72)||frame.admit(view.Get())||!frame.rejected())return 31;
    frame.reset();frame.uncovered(otherView.Get());frame.uncovered(otherView.Get());
    if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 32;
    frame.submitted(true,true);frame.submitted(true,true);
    if(!frame.seal(combined,7,depth.Get())||!frame.ready())return 33;
    frame.uncovered(view.Get()); // late unrecognized draw invalidates the seal
    if(frame.ready()||!frame.rejected())return 34;
    frame.reset(false,true);
    frame.uncovered(view.Get()); // diagnostic miss, not strict coverage
    if(frame.rejected()||!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 1640;
    frame.submitted(true,true);frame.submitted(true,true);
    if(!frame.seal(combined,7,depth.Get())||!frame.diagnosticReady()||frame.coverageReady()||!frame.coverageMiss())return 1641;
    frame.uncovered(view.Get());if(!frame.diagnosticReady()||frame.coverageReady())return 1642;
    frame.uncovered(otherView.Get());if(!frame.diagnosticReady()||frame.rejected())return 1643;
    fc4native::NativeGeometryFrame::PreparedRaster auxiliary;
    if(frame.prepareRaster(otherView.Get(),true,auxiliary)||!frame.rejected())return 1646;
    frame.reset(false,true);
    if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 1644;
    frame.submitted(true,true);frame.submitted(true,true);frame.opaqueDepthWrite(depth.Get());
    if(frame.seal(combined,7,depth.Get())||!frame.rejected())return 1645;
    frame.reset();
    // Tickets retain the exact depth identity before callback, but never
    // establish a coverage witness until a successful submission/validation.
    {
        using Ticket=fc4native::NativeGeometryFrame::PreparedRaster;
        Ticket refused;
        frame.uncovered(view.Get());
        if(!frame.begin(combined,7,128,72)||frame.prepareRaster(view.Get(),false,refused)||!frame.rejected())return 1000;
        frame.reset();
        if(!frame.begin(combined,7,128,72))return 1001;
        {
            Ticket abandoned;
            if(!frame.prepareRaster(otherView.Get(),false,abandoned)||frame.ready())return 1002;
            // Callback declined; no commit or depth witness.
        }
        Ticket first,second;
        if(!frame.prepareRaster(view.Get(),false,first)||!frame.commitRaster(first)||
           !frame.prepareRaster(view.Get(),false,second)||!frame.commitRaster(second)||
           !frame.seal(combined,7,depth.Get()))return 1003;
        Ticket lateTicket;
        if(!frame.prepareRaster(view.Get(),true,lateTicket)||!frame.commitRaster(lateTicket)||!frame.ready())return 1004;
        if(frame.commitRaster(lateTicket)||!frame.rejected())return 1005;
        frame.reset();
        Ticket stale;
        if(!frame.begin(combined,7,128,72)||!frame.prepareRaster(view.Get(),false,stale))return 1006;
        frame.reject();
        if(frame.commitRaster(stale)||frame.ready())return 1007;
        frame.reset();
        Ticket old;
        if(!frame.begin(combined,7,128,72)||!frame.prepareRaster(view.Get(),false,old))return 1008;
        frame.reset();
        if(!frame.begin(combined,8,128,72)||frame.commitRaster(old)||!frame.rejected())return 1009;
        frame.reset();
    }
    auto viewportCombined=combined;viewportCombined.viewportTrial=TRUE;
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get())||frame.canViewportLate(view.Get()))return 97;
    frame.submitted(true,true);frame.submitted(true,true);
    if(!frame.seal(viewportCombined,7,depth.Get())||!frame.canViewportLate(view.Get())||frame.canViewportLate(otherView.Get())||frame.canProjectionLate(view.Get()))return 98;
    frame.closeViewport();if(!frame.ready()||frame.canViewportLate(view.Get())||!frame.viewportClosed())return 99;
    frame.reset();if(frame.viewportClosed())return 100;
    // A real active query on selected raster must poison the whole
    // interval, not just the draw during which Begin/End overlaps.
    {
        D3D11_QUERY_DESC desc{D3D11_QUERY_OCCLUSION,0};
        ComPtr<ID3D11Query> query;
        if(FAILED(device->CreateQuery(&desc,query.GetAddressOf())))return 990;
        fc4native::NativeActiveQueries queries;
        // Model an observed, fully paired query inside original Present:
        // both endpoint states are clear but the old witness is invalid.
        const auto before=queries.beginEpoch();
        if(!queries.clearSince(before))return 1100;
        queries.begin(query.Get(),100);ctx->Begin(query.Get());
        if(queries.clearSince(before)||queries.clear()||!queries.knownActive())return 1101;
        const auto detail=queries.describeActive(147);
        if(detail.count!=1||detail.typeMask!=(1u<<D3D11_QUERY_OCCLUSION)||detail.maxAge!=47)return 1111;
        if(!fc4native::prototypePendingQueryWait(true,queries.knownActive(),true,false)||
           fc4native::prototypePendingQueryWait(false,true,true,false)||
           fc4native::prototypePendingQueryWait(true,true,false,false)||
           fc4native::prototypePendingQueryWait(true,true,true,true))return 1110;
        ctx->End(query.Get());queries.end(query.Get());
        if(!queries.clear()||queries.clearSince(before)||queries.lossMask()||queries.knownActive())return 1102;
        if(queries.describeActive(148).count||queries.describeActive(148).typeMask)return 1112;
        const auto next=queries.beginEpoch();
        if(next==before||!queries.clearSince(next))return 1103;
        fc4native::NativeGeometryWarmup witness;
        for(unsigned i=0;i<witness.required;++i)witness.present(true,false);
        if(!witness.armed())return 1104;
        witness.noteExperimentalSubmission(true);
        witness.presentExperimental(fc4native::nativeGeometryPublicationVerified(
            true,true,false,true,queries.clearSince(before)),false,true,false);
        if(!witness.experimentalFailed()||witness.armed())return 1105;
        // An end-only EVENT does not create an active query interval.
        D3D11_QUERY_DESC eventDesc{D3D11_QUERY_EVENT,0};
        ComPtr<ID3D11Query> event;
        if(FAILED(device->CreateQuery(&eventDesc,event.GetAddressOf())))return 1106;
        ctx->End(event.Get());queries.end(event.Get());
        if(!queries.clearSince(next)||queries.lossMask())return 1107;
        queries.opaqueExecution();
        if(queries.clearSince(next)||queries.knownActive()||
           fc4native::prototypePendingQueryWait(true,queries.knownActive(),true,false))return 1108;
        queries.reset();
        if(queries.beginEpoch()!=0||!queries.clearSince(0))return 1109;
        // Private HDR work must acquire a nonblocking exclusion lock. It
        // refuses lock contention and active queries without poisoning the
        // observer; after a paired End a fresh guarded draw is admissible.
        fc4native::NativeActiveQueries::SubmissionLock held,contended;
        if(!queries.lockIfClear(held)||!held.owns_lock())return 1113;
        if(queries.lockIfClear(contended)||contended.owns_lock()||!queries.clear())return 1114;
        held.unlock();
        queries.begin(query.Get(),149);
        if(queries.lockIfClear(held)||held.owns_lock())return 1115;
        queries.end(query.Get());
        if(!queries.lockIfClear(held))return 1116;
        held.unlock();
        for(const auto* route:{&combined,&viewportCombined}){
            // Before any accepted draw, no callback/coverage is admitted.
            frame.reset();
            queries.begin(query.Get());ctx->Begin(query.Get());
            if(frame.requireRasterBoundary(queries.clear())||!frame.rejected())return 991;
            ctx->End(query.Get());queries.end(query.Get());
            if(!queries.clear()||frame.requireRasterBoundary(queries.clear())||
               frame.begin(*route,7,128,72)||frame.canAttempt(view.Get()))return 992;
            // A failure after earlier submissions cannot undo those draws,
            // but must invalidate an already sealed temporal interval.
            frame.reset();
            if(!frame.requireRasterBoundary(queries.clear())||!frame.begin(*route,7,128,72)||!frame.admit(view.Get()))return 993;
            frame.submitted(true,true);frame.submitted(true,true);
            if(!frame.seal(*route,7,depth.Get())||!frame.coverageReady())return 994;
            queries.begin(query.Get());ctx->Begin(query.Get());
            if(frame.requireRasterBoundary(queries.clear())||frame.coverageReady())return 995;
            ctx->End(query.Get());queries.end(query.Get());
            if(frame.requireRasterBoundary(queries.clear())||frame.canViewportLate(view.Get())||
               frame.canProjectionLate(view.Get())||frame.ready())return 996;
            fc4native::NativeGeometryWarmup warm;
            for(unsigned i=0;i<warm.required;++i)warm.present(true,false);
            warm.present(frame.coverageReady(),true);
            if(warm.armed()||warm.streak())return 997;
            frame.reset();if(!frame.requireRasterBoundary(queries.clear()))return 998;
        }
    }
    fc4native::NativeGeometryWarmup automatic;
    automatic.presentViewport(true,false,false);if(automatic.armed())return 102;
    automatic.presentViewport(false,true,false);if(automatic.armed())return 103;
    for(unsigned i=0;i<fc4native::NativeGeometryWarmup::required;++i){
        automatic.presentViewport(true,true,false);
        if(automatic.armed()!=(i+1==fc4native::NativeGeometryWarmup::required))return 104;
    }
    automatic.presentViewport(true,false,true);if(!automatic.armed())return 105;
    automatic.presentViewport(true,false,false);if(automatic.armed())return 106;
    // A native preflight classification miss no longer prevents isolated
    // input evaluation. It must NEVER authorize jitter at the next Present.
    frame.reset();frame.viewportClassificationMiss(view.Get(),true);
    if(!frame.coverageMiss()||frame.rejected()||!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 126;
    frame.submitted(true,true);frame.submitted(true,true);
    frame.viewportClassificationMiss(view.Get(),true);
    if(!frame.seal(viewportCombined,7,depth.Get())||!frame.ready()||frame.coverageReady())return 127;
    // A sealed snapshot may not qualify as a covered publication.
    if(!frame.coverageMiss())return 251;
    if(fc4native::nativeFunctionalCaptureAllowed(true,frame.coverageReady())||
       !fc4native::nativeFunctionalCaptureAllowed(false,frame.coverageReady())||
       !fc4native::nativeFunctionalCaptureAllowed(true,true))return 252;
    automatic.reset();automatic.presentViewport(frame.coverageReady(),true,false);
    if(automatic.armed())return 128;
    frame.viewportClassificationMiss(view.Get(),true);if(!frame.rejected()||frame.ready())return 129;
    frame.reset();
    if(frame.coverageMiss()||!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 130;
    frame.viewportClassificationMiss(view.Get(),false);
    if(!frame.rejected()||frame.ready()||frame.seal(viewportCombined,7,depth.Get()))return 131;
    frame.reset();frame.viewportClassificationMiss(view.Get(),true);
    if(frame.begin(combined,7,128,72)||!frame.rejected())return 132;
    frame.reset();
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 140;
    frame.submitted(true,true);frame.viewportPreflightRefused(view.Get(),S_FALSE,true);
    frame.submitted(true,true);
    if(!frame.coverageMiss()||!frame.seal(viewportCombined,7,depth.Get())||frame.coverageReady())return 141;
    automatic.reset();automatic.presentViewport(frame.coverageReady(),true,false);
    if(automatic.armed())return 142;
    frame.viewportPreflightRefused(view.Get(),S_FALSE,true);
    if(!frame.rejected())return 143;
    frame.reset();
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 144;
    frame.viewportPreflightRefused(view.Get(),E_INVALIDARG,true);
    if(!frame.rejected()||frame.coverageMiss())return 145;
    frame.reset();
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 150;
    frame.submitted(true,true);frame.submitted(true,true);
    ComPtr<IUnknown> depthCandidate,otherCandidate;
    if(FAILED(depth.As(&depthCandidate))||FAILED(other.As(&otherCandidate)))return 151;
    if(frame.sealCandidate(viewportCombined,7,nullptr)||frame.sealCandidate(viewportCombined,7,otherCandidate.Get())||
       frame.ready()||frame.rejected())return 152;
    if(!frame.sealCandidate(viewportCombined,7,depthCandidate.Get())||!frame.coverageReady())return 153;
    if(frame.sealCandidate(viewportCombined,7,depthCandidate.Get())||!frame.rejected())return 154;
    // Layout-only failures may retain a native input identity, never
    // authorize an armed submission, change identity or admit hard errors.
    ComPtr<IUnknown> nativeMotionWitness;
    if(fc4native::retainViewportMotionCandidate(nativeMotionWitness,depthCandidate.Get(),S_FALSE,false,false)||
       fc4native::retainViewportMotionCandidate(nativeMotionWitness,depthCandidate.Get(),E_INVALIDARG,true,false)||
       fc4native::retainViewportMotionCandidate(nativeMotionWitness,depthCandidate.Get(),S_FALSE,true,true)||
       nativeMotionWitness)return 155;
    if(!fc4native::retainViewportMotionCandidate(nativeMotionWitness,depthCandidate.Get(),S_FALSE,true,false)||
       nativeMotionWitness.Get()!=depthCandidate.Get())return 156;
    if(fc4native::retainViewportMotionCandidate(nativeMotionWitness,otherCandidate.Get(),S_OK,true,false)||
       fc4native::retainViewportMotionCandidate(nativeMotionWitness,otherCandidate.Get(),S_FALSE,true,false)||
       nativeMotionWitness.Get()!=depthCandidate.Get())return 157;
    if(!fc4native::retainViewportMotionCandidate(nativeMotionWitness,depthCandidate.Get(),S_OK,false,false))return 158;
    nativeMotionWitness.Reset();
    if(fc4native::retainViewportMotionCandidate(nativeMotionWitness,nullptr,S_OK,true,false)||nativeMotionWitness)return 159;
    // A classified late color-only layout refusal in native preflight
    // keeps the sealed native inputs, but never qualifies for arming.
    frame.reset();
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 163;
    frame.submitted(true,true);frame.submitted(true,true);
    if(!frame.seal(viewportCombined,7,depth.Get()))return 164;
    if(!fc4native::nativeFunctionalCaptureAllowed(true,frame.coverageReady()))return 253;
    frame.viewportLatePreflightRefused(view.Get(),S_FALSE,true);
    if(!frame.ready()||frame.coverageReady()||!frame.coverageMiss())return 165;
    if(fc4native::nativeFunctionalCaptureAllowed(true,frame.coverageReady())||
       !fc4native::nativeFunctionalCaptureAllowed(false,frame.coverageReady()))return 254;
    automatic.reset();automatic.presentViewport(frame.coverageReady(),true,false);
    if(automatic.armed())return 166;
    frame.viewportLatePreflightRefused(view.Get(),E_INVALIDARG,true);
    if(!frame.rejected()||frame.ready())return 167;
    frame.reset();
    if(!frame.begin(viewportCombined,7,128,72)||!frame.admit(view.Get()))return 168;
    frame.submitted(true,true);frame.submitted(true,true);
    if(!frame.seal(viewportCombined,7,depth.Get()))return 169;
    frame.viewportLatePreflightRefused(view.Get(),S_FALSE,false);
    if(!frame.rejected()||frame.ready())return 170;
    // Already-isolated native inputs may be evaluated after a later
    // unshifted raster miss, but the frame is never coverage-ready.
    // All false cases must leave the state untouched for the caller's
    // existing hard-refusal path.
    {
        fc4native::NativeGeometryFrame isolated;
        if(isolated.viewportCapturedRasterMiss(view.Get(),true,true))return 225;
        if(!isolated.begin(viewportCombined,7,128,72)||!isolated.admit(view.Get()))return 226;
        isolated.submitted(true,true);isolated.submitted(true,true);
        if(!isolated.seal(viewportCombined,7,depth.Get()))return 227;
        if(isolated.viewportCapturedRasterMiss(view.Get(),true,false)||
           isolated.viewportCapturedRasterMiss(view.Get(),false,true)||
           isolated.viewportCapturedRasterMiss(otherView.Get(),true,true)||
           isolated.coverageMiss()||!isolated.coverageReady())return 228;
        if(!isolated.viewportCapturedRasterMiss(view.Get(),true,true)||
           !isolated.ready()||isolated.coverageReady())return 229;
        fc4native::NativeGeometryWarmup nextFrame;
        nextFrame.presentViewport(isolated.coverageReady(),true,false);
        if(nextFrame.armed())return 230;
        isolated.closeViewport();
        if(isolated.viewportCapturedRasterMiss(view.Get(),true,true))return 231;
        isolated.opaqueDepthWrite(depth.Get());
        if(isolated.ready()||!isolated.rejected())return 232;
    }
    frame.reset();
    viewportCombined.unjitteredEvaluationOnly=TRUE;
    if(frame.begin(viewportCombined,7,128,72)||!frame.rejected())return 101;
    {
        auto nativeOnly=combined;nativeOnly.unjitteredEvaluationOnly=TRUE;
        nativeOnly.begin=beginNativeOnly;nativeOnly.seal=sealNativeOnly;
        fc4native::NativeGeometryFrame nativeFrame;
        if(!nativeFrame.begin(nativeOnly,7,128,72)||!nativeFrame.observeNative(view.Get())||
           !nativeFrame.seal(nativeOnly,7,depth.Get())||!nativeFrame.ready()||nativeFrame.coverageReady())return 600;
        fc4native::NativeGeometryWarmup warmup;warmup.presentViewport(nativeFrame.coverageReady(),true,false);
        if(warmup.armed())return 601;
    }
    frame.reset();if(!frame.begin(combined,7,128,72)||!frame.admit(view.Get()))return 35;
    frame.uncovered(view.Get());
    if(!frame.rejected()||frame.seal(combined,7,depth.Get()))return 36;
    // Same-size FP16 resources must not be confused with each other.
    D3D11_TEXTURE2D_DESC colorDesc=depthDesc;
    colorDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;colorDesc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    ComPtr<ID3D11Texture2D> scene,alternate;
    if(FAILED(device->CreateTexture2D(&colorDesc,nullptr,scene.GetAddressOf()))||
       FAILED(device->CreateTexture2D(&colorDesc,nullptr,alternate.GetAddressOf())))return 37;
    fc4native::NativeSceneWriterLedger writers;
    FC4NativeSceneWriter lead{};lead.interval=7;lead.ordinal=12;lead.vertices=4;lead.instances=1;lead.pixelSha256[0]='a';
    FC4NativeSceneWriter found{};
    writers.record(scene.Get(),128,72,&lead);
    if(writers.read(alternate.Get(),7,13,found)||writers.read(scene.Get(),7,12,found)||
       writers.read(scene.Get(),8,13,found)||!writers.read(scene.Get(),7,13,found)||found.ordinal!=12)return 38;
    writers.record(alternate.Get(),128,72,nullptr);
    if(!writers.read(scene.Get(),7,13,found))return 39;
    writers.record(scene.Get(),128,72,nullptr);
    if(writers.read(scene.Get(),7,13,found))return 40;
    lead.ordinal=14;writers.record(scene.Get(),128,72,&lead);
    if(!writers.read(scene.Get(),7,15,found)||found.ordinal!=14)return 41;
    writers.reset();if(writers.read(scene.Get(),7,15,found))return 42;
    // Capacity pressure must discard only the evicted witness, never
    // recover stale or opaque evidence, or poison unrelated retained rows.
    {
        std::array<ComPtr<ID3D11Texture2D>,17> pressure;
        for(auto& t:pressure)if(FAILED(device->CreateTexture2D(&colorDesc,nullptr,t.GetAddressOf())))return 230;
        auto fresh=lead;
        for(UINT i=0;i<pressure.size();++i){
            fresh.ordinal=20+i;
            writers.record(pressure[i].Get(),128,72,&fresh);
        }
        if(writers.read(pressure[0].Get(),7,40,found)||
           !writers.read(pressure[1].Get(),7,40,found)||found.ordinal!=21||
           !writers.read(pressure[16].Get(),7,40,found)||found.ordinal!=36)return 231;
        writers.record(pressure[0].Get(),128,72,nullptr);
        if(writers.read(pressure[0].Get(),7,40,found)||writers.read(pressure[1].Get(),7,40,found)||
           !writers.read(pressure[16].Get(),7,40,found))return 232;
        fresh.ordinal=41;writers.record(pressure[0].Get(),128,72,&fresh);
        if(!writers.read(pressure[0].Get(),7,42,found)||found.ordinal!=41||
           writers.read(pressure[0].Get(),8,42,found))return 233;
        writers.reset();
        if(writers.read(pressure[0].Get(),7,42,found))return 234;
    }
    // Join the actual PS t0 view, not a descriptor-compatible substitute.
    ComPtr<ID3D11ShaderResourceView> sceneSrv,alternateSrv;
    if(FAILED(device->CreateShaderResourceView(scene.Get(),nullptr,sceneSrv.GetAddressOf()))||
       FAILED(device->CreateShaderResourceView(alternate.Get(),nullptr,alternateSrv.GetAddressOf())))return 63;
    writers.record(scene.Get(),128,72,&lead);
    auto* boundScene=sceneSrv.Get();ctx->PSSetShaderResources(0,1,&boundScene);
    if(!writers.readSceneInput(ctx.Get(),128,72,7,15,found)||found.ordinal!=14||
       writers.readSceneInput(ctx.Get(),127,72,7,15,found)||
       writers.readSceneInput(ctx.Get(),128,72,8,15,found))return 64;
    boundScene=alternateSrv.Get();ctx->PSSetShaderResources(0,1,&boundScene);
    if(writers.readSceneInput(ctx.Get(),128,72,7,15,found))return 65;
    auto typed=colorDesc;typed.Format=DXGI_FORMAT_R16G16B16A16_TYPELESS;
    ComPtr<ID3D11Texture2D> typedTexture;ComPtr<ID3D11ShaderResourceView> unormView;
    D3D11_SHADER_RESOURCE_VIEW_DESC unorm{};unorm.Format=DXGI_FORMAT_R16G16B16A16_UNORM;
    unorm.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D;unorm.Texture2D.MipLevels=1;
    if(FAILED(device->CreateTexture2D(&typed,nullptr,typedTexture.GetAddressOf()))||
       FAILED(device->CreateShaderResourceView(typedTexture.Get(),&unorm,unormView.GetAddressOf())))return 66;
    writers.record(typedTexture.Get(),128,72,&lead);
    boundScene=unormView.Get();ctx->PSSetShaderResources(0,1,&boundScene);
    if(writers.readSceneInput(ctx.Get(),128,72,7,15,found))return 67;
    boundScene=sceneSrv.Get();ctx->PSSetShaderResources(0,1,&boundScene);
    writers.record(scene.Get(),128,72,nullptr);
    if(writers.readSceneInput(ctx.Get(),128,72,7,15,found))return 68;
    ctx->ClearState();writers.reset();
    // An exact complete FP16 copy transports the original producer, not
    // a newly invented raster pass. The destination is invalidated first.
    {
        const D3D11_BOX full{0,0,0,128,72,1};
        auto partial=full;partial.right=127;
        auto shifted=full;shifted.left=1;
        auto badSlice=full;badSlice.back=2;
        if(!fc4native::fullSceneCopyRegion(128,72,0,0,0,0,0,nullptr)||
           !fc4native::fullSceneCopyRegion(128,72,0,0,0,0,0,&full)||
           fc4native::fullSceneCopyRegion(128,72,0,0,0,0,0,&partial)||
           fc4native::fullSceneCopyRegion(128,72,0,0,0,0,0,&shifted)||
           fc4native::fullSceneCopyRegion(128,72,0,0,0,0,0,&badSlice)||
           fc4native::fullSceneCopyRegion(128,72,1,0,0,0,0,nullptr)||
           fc4native::fullSceneCopyRegion(128,72,0,1,0,0,0,nullptr)||
           fc4native::fullSceneCopyRegion(128,72,0,0,0,0,1,nullptr))return 250;
        auto origin=lead;origin.fullscreenStateCandidate=TRUE;
        std::memcpy(origin.pixelSha256,fc4native::archivedFp16Writer.data(),64);
        writers.record(scene.Get(),128,72,&origin);
        writers.record(alternate.Get(),128,72,nullptr);
        ctx->CopyResource(alternate.Get(),scene.Get());
        if(!writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),128,72,7,15)||
           !writers.read(alternate.Get(),7,15,found)||found.ordinal!=origin.ordinal||
           !fc4native::structuralSceneWriterCandidate(found))return 243;
        auto* copied=alternateSrv.Get();ctx->PSSetShaderResources(0,1,&copied);
        if(!writers.readSceneInput(ctx.Get(),128,72,7,15,found)||found.ordinal!=origin.ordinal)return 244;
        ctx->ClearState();
        writers.record(scene.Get(),128,72,nullptr);
        if(writers.read(scene.Get(),7,15,found)||!writers.read(alternate.Get(),7,15,found))return 245;
        writers.record(scene.Get(),128,72,&origin);
        writers.record(alternate.Get(),128,72,nullptr);
        if(writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),128,72,8,15)||
           writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),128,72,7,14)||
           writers.recoverFullCopy(ctx.Get(),scene.Get(),scene.Get(),128,72,7,15)||
           writers.recoverFullCopy(ctx.Get(),typedTexture.Get(),scene.Get(),128,72,7,15)||
           writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),127,72,7,15)||
           writers.read(alternate.Get(),7,15,found))return 246;
        D3D11_QUERY_DESC q{};q.Query=D3D11_QUERY_OCCLUSION_PREDICATE;
        ComPtr<ID3D11Predicate> predicate;
        if(FAILED(device->CreatePredicate(&q,predicate.GetAddressOf())))return 247;
        ctx->Begin(predicate.Get());ctx->End(predicate.Get());
        ctx->SetPredication(predicate.Get(),TRUE);
        if(writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),128,72,7,15))return 248;
        ctx->SetPredication(nullptr,FALSE);
        writers.record(scene.Get(),128,72,nullptr);
        if(writers.recoverFullCopy(ctx.Get(),alternate.Get(),scene.Get(),128,72,7,15))return 249;
        writers.reset();
    }
    // Real OM UAV bindings invalidate only the affected texture identity.
    // No dispatch/draw or readback is needed to exercise the ledger policy.
    auto uavDesc=colorDesc;uavDesc.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;
    ComPtr<ID3D11Texture2D> uavTexture;ComPtr<ID3D11UnorderedAccessView> outputUav;
    if(FAILED(device->CreateTexture2D(&uavDesc,nullptr,uavTexture.GetAddressOf()))||
       FAILED(device->CreateUnorderedAccessView(uavTexture.Get(),nullptr,outputUav.GetAddressOf())))return 57;
    ctx->ClearState();
    writers.record(scene.Get(),128,72,&lead);
    writers.record(uavTexture.Get(),128,72,&lead);
    if(writers.recordOutputUavs(ctx.Get(),device->GetFeatureLevel(),128,72)||
       !writers.read(uavTexture.Get(),7,15,found))return 58;
    ID3D11UnorderedAccessView* boundUav=outputUav.Get();
    ctx->OMSetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,0,1,&boundUav,nullptr);
    if(!writers.recordOutputUavs(ctx.Get(),device->GetFeatureLevel(),128,72)||
       writers.read(uavTexture.Get(),7,15,found)||!writers.read(scene.Get(),7,15,found))return 59;
    ctx->ClearState();
    if(writers.recordOutputUavs(ctx.Get(),device->GetFeatureLevel(),128,72)||
       writers.read(uavTexture.Get(),7,15,found))return 60;
    writers.reset();
    // Default D3D11CreateDevice negotiates at most FL11_0. Explicitly
    // exercise extended OM UAV retrieval on a separate WARP 11_1 context.
    // A high-slot binding must be observed and invalidate its writer.
    // Do not silently skip this contract on the supported Windows CI.
    {
        constexpr D3D_FEATURE_LEVEL requested=D3D_FEATURE_LEVEL_11_1;
        ComPtr<ID3D11Device> extendedDevice;ComPtr<ID3D11DeviceContext> extendedContext;
        D3D_FEATURE_LEVEL actual{};
        if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,&requested,1,D3D11_SDK_VERSION,
            extendedDevice.GetAddressOf(),&actual,extendedContext.GetAddressOf()))||actual!=requested)return 214;
        ComPtr<ID3D11Texture2D> extendedTexture;ComPtr<ID3D11UnorderedAccessView> extendedUav;
        if(FAILED(extendedDevice->CreateTexture2D(&uavDesc,nullptr,extendedTexture.GetAddressOf()))||
           FAILED(extendedDevice->CreateUnorderedAccessView(extendedTexture.Get(),nullptr,extendedUav.GetAddressOf())))return 215;
        fc4native::NativeSceneWriterLedger extendedWriters;
        extendedWriters.record(extendedTexture.Get(),128,72,&lead);
        if(!extendedWriters.read(extendedTexture.Get(),7,15,found))return 216;
        auto* high=extendedUav.Get();
        extendedContext->OMSetRenderTargetsAndUnorderedAccessViews(0,nullptr,nullptr,63,1,&high,nullptr);
        unsigned visits=0;bool exact=false;
        auto observeUav=[&](ID3D11Resource* r) noexcept {
            ++visits;ComPtr<IUnknown> got,expected;
            exact=SUCCEEDED(r->QueryInterface(IID_PPV_ARGS(got.GetAddressOf())))&&
                SUCCEEDED(extendedTexture.As(&expected))&&got.Get()==expected.Get();
        };
        if(!extendedWriters.recordOutputUavs(extendedContext.Get(),actual,128,72,observeUav)||
           extendedWriters.read(extendedTexture.Get(),7,15,found)||visits!=1||!exact)return 217;
        extendedContext->ClearState();
        if(extendedWriters.recordOutputUavs(extendedContext.Get(),actual,128,72,observeUav)||visits!=1)return 218;
    }
    // Shared private projection interval contract: failure is not a
    // submission, and no late or mismatched draw may replace the phase.
    {
        fc4native::ProjectionDrawPhase phase;
        FC4NativeGeometryDraw draw{};draw.interval=7;draw.ordinal=1;draw.width=128;draw.height=72;
        draw.fixedJitter=TRUE;draw.jitter[0]=.25f;draw.jitter[1]=-.375f;draw.preflightOnly=TRUE;
        if(phase.matches(draw)||!phase.begin(7,128,72,.25f,-.375f)||!phase.matches(draw)||
           phase.canSeal(7,draw.jitter))return 283;
        phase.submitted(draw,S_FALSE);if(phase.known)return 284;
        draw.interval=8;if(phase.matches(draw))return 285;
        draw.interval=7;draw.width=129;if(phase.matches(draw))return 286;
        draw.width=128;draw.jitter[0]=0;if(phase.matches(draw))return 287;
        draw.jitter[0]=.25f;draw.preflightOnly=2;if(phase.matches(draw))return 288;
        draw.preflightOnly=TRUE;phase.submitted(draw,S_OK);
        if(!phase.canSeal(7,draw.jitter)||phase.canSeal(8,draw.jitter)||!phase.preflight)return 289;
        if(phase.matches(draw)||phase.lastOrdinal!=1)return 309;
        if(phase.begin(7,128,72,.25f,-.375f)||phase.begin(6,128,72,.25f,-.375f)||
           phase.begin(8,0,72,.25f,-.375f)||!phase.canSeal(7,draw.jitter)||!phase.preflight)return 310;
        draw.ordinal=2;draw.preflightOnly=FALSE;if(phase.matches(draw))return 290;
        draw.preflightOnly=TRUE;phase.submitted(draw,S_FALSE);
        if(!phase.matches(draw)||phase.lastOrdinal!=1)return 311;
        phase.submitted(draw,S_OK);if(phase.matches(draw)||phase.lastOrdinal!=2)return 312;
        draw.ordinal=1;if(phase.matches(draw))return 313;
        draw.preflightOnly=FALSE;
        if(!phase.begin(8,128,72,.25f,-.375f)||phase.known||phase.lastOrdinal||phase.canSeal(8,draw.jitter))return 291;
        // Preflight can seal for warmup but must never compose.
        fc4native::ProjectionDrawPhase preflight;
        auto probe=draw;probe.interval=7;probe.preflightOnly=TRUE;
        if(!preflight.begin(7,128,72,.25f,-.375f))return 314;
        preflight.submitted(probe,S_OK);
        if(!preflight.seal(7,probe.jitter,1)||preflight.canCompose(7))return 315;
        draw.interval=8;phase.submitted(draw,S_OK);
        if(!phase.canSeal(8,draw.jitter)||phase.preflight||phase.canCompose(8))return 292;
        if(phase.seal(8,draw.jitter,0)||phase.seal(8,draw.jitter,2)||
           phase.seal(7,draw.jitter,1)||phase.sealed||phase.draws!=1)return 316;
        draw.ordinal=2;phase.submitted(draw,E_FAIL);
        if(phase.draws!=1||!phase.seal(8,draw.jitter,1)||!phase.canCompose(8)||
           phase.canCompose(7)||phase.canSeal(8,draw.jitter)||phase.seal(8,draw.jitter,1))return 317;
        // Existing late color-only policy remains separate; later accepted
        // draws advance the ordinal but cannot enlarge the sealed count.
        phase.submitted(draw,S_OK);
        if(phase.draws!=1||phase.lastOrdinal!=2||!phase.canCompose(8))return 318;
        if(!phase.begin(9,128,72,.25f,-.375f)||phase.draws||phase.sealed||phase.canCompose(9))return 319;
        phase.reset();if(phase.matches(draw)||phase.canSeal(8,draw.jitter))return 293;
    }
    // Exercise real MRT4 binding with synthetic digest inputs only.
    FC4NativeGeometryDraw candidate{};
    candidate.context=ctx.Get();candidate.width=128;candidate.height=72;
    candidate.interval=7;candidate.ordinal=16;candidate.elements=3;candidate.instances=1;candidate.vertexClass=1;
    std::memcpy(candidate.vertexSha256,fc4native::archivedPositionShader.data(),64);
    for(auto sha:fc4native::objectShaders){
        std::memcpy(candidate.pixelSha256,sha.data(),64);
        if(!fc4native::archivedMotionPair(candidate))return 43;
    }
    using MR=fc4native::MotionPairRefusal;
    if(fc4native::archivedMotionPairRefusal(candidate)!=MR::none)return 327;
    candidate.vertexClass=2;if(fc4native::archivedMotionPair(candidate)||
        fc4native::archivedMotionPairRefusal(candidate)!=MR::vertexClass)return 44;
    candidate.vertexClass=5;
    if(fc4native::archivedMotionPairRefusal(candidate)!=MR::stage)return 328;
    candidate.vertexClass=1;candidate.vertexSha256[0]='z';
    if(fc4native::archivedMotionPairRefusal(candidate)!=MR::vertexDigest)return 329;
    std::memcpy(candidate.vertexSha256,fc4native::archivedPositionShader.data(),64);
    candidate.vertexClass=3;candidate.vertexSha256[0]='b';
    if(!fc4native::archivedMotionPair(candidate))return 61;
    candidate.vertexSha256[0]=0;if(fc4native::archivedMotionPair(candidate)||
        fc4native::archivedMotionPairRefusal(candidate)!=MR::identity)return 62;
    std::memcpy(candidate.vertexSha256,fc4native::archivedPositionShader.data(),64);
    candidate.vertexClass=1;candidate.pixelSha256[0]='z';
    if(fc4native::archivedMotionPair(candidate)||
        fc4native::archivedMotionPairRefusal(candidate)!=MR::pixelDigest)return 45;
    std::memcpy(candidate.pixelSha256,fc4native::objectShaders[0].data(),64);
    if(fc4native::archivedMotionTarget(candidate))return 46;
    auto motionDesc=colorDesc;motionDesc.Format=DXGI_FORMAT_R16G16_FLOAT;
    ComPtr<ID3D11Texture2D> motion;ComPtr<ID3D11RenderTargetView> motionView;
    if(FAILED(device->CreateTexture2D(&motionDesc,nullptr,motion.GetAddressOf()))||
       FAILED(device->CreateRenderTargetView(motion.Get(),nullptr,motionView.GetAddressOf())))return 47;
    ID3D11RenderTargetView* mrt[5]{nullptr,nullptr,nullptr,nullptr,motionView.Get()};
    ctx->OMSetRenderTargets(5,mrt,nullptr);
    ComPtr<IUnknown> expectedMotion;if(FAILED(motion.As(&expectedMotion)))return 48;
    if(fc4native::archivedMotionTarget(candidate).Get()!=expectedMotion.Get())return 49;
    D3D11_BLEND_DESC blendDesc{};blendDesc.IndependentBlendEnable=TRUE;
    for(auto& b:blendDesc.RenderTarget){
        b.SrcBlend=D3D11_BLEND_ONE;b.DestBlend=D3D11_BLEND_ZERO;b.BlendOp=D3D11_BLEND_OP_ADD;
        b.SrcBlendAlpha=D3D11_BLEND_ONE;b.DestBlendAlpha=D3D11_BLEND_ZERO;b.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        b.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
    }
    blendDesc.RenderTarget[4].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED;
    ComPtr<ID3D11BlendState> blend;
    if(FAILED(device->CreateBlendState(&blendDesc,blend.GetAddressOf())))return 50;
    ctx->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    if(fc4native::archivedMotionTarget(candidate))return 51;
    ctx->ClearState();
    FC4NativeSceneWriter fp16{};
    fp16.interval=7;fp16.ordinal=15;fp16.vertices=4;fp16.instances=1;
    std::memcpy(fp16.pixelSha256,fc4native::archivedFp16Writer.data(),64);
    if(fc4native::archivedSceneWriterCandidate(fp16))return 52;
    D3D11_VIEWPORT vp{0,0,128,72,0,1};ctx->RSSetViewports(1,&vp);
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 1010;
    constexpr char writerVS[]="float4 main(uint id:SV_VertexID):SV_Position{return float4((id&1)?1:-1,(id&2)?1:-1,0,1);}";
    constexpr char writerPS[]="float4 main():SV_Target{return float4(1,1,1,1);}";
    ComPtr<ID3DBlob> writerVC,writerPC;
    ComPtr<ID3D11VertexShader> writerVertex;ComPtr<ID3D11PixelShader> writerPixel;
    if(FAILED(D3DCompile(writerVS,sizeof(writerVS)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,writerVC.GetAddressOf(),nullptr))||
       FAILED(D3DCompile(writerPS,sizeof(writerPS)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,writerPC.GetAddressOf(),nullptr))||
       FAILED(device->CreateVertexShader(writerVC->GetBufferPointer(),writerVC->GetBufferSize(),nullptr,writerVertex.GetAddressOf()))||
       FAILED(device->CreatePixelShader(writerPC->GetBufferPointer(),writerPC->GetBufferSize(),nullptr,writerPixel.GetAddressOf())))return 1011;
    ctx->VSSetShader(writerVertex.Get(),nullptr,0);
    if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 1012;
    ctx->PSSetShader(writerPixel.Get(),nullptr,0);
    ctx->VSSetShader(nullptr,nullptr,0);
    if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 1013;
    ctx->VSSetShader(writerVertex.Get(),nullptr,0);
    D3D11_BUFFER_DESC streamDesc{};streamDesc.ByteWidth=256;streamDesc.Usage=D3D11_USAGE_DEFAULT;streamDesc.BindFlags=D3D11_BIND_STREAM_OUTPUT;
    ComPtr<ID3D11Buffer> streamBuffer;
    if(FAILED(device->CreateBuffer(&streamDesc,nullptr,streamBuffer.GetAddressOf())))return 1014;
    auto* streamTarget=streamBuffer.Get();UINT streamOffset=0;
    ctx->SOSetTargets(1,&streamTarget,&streamOffset);
    if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 1015;
    ctx->SOSetTargets(0,nullptr,nullptr);
    if(!fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0)||
       fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,1)||
       fc4native::sceneWriterRasterState(ctx.Get(),128,71,4,0))return 53;
    {
        D3D11_RASTERIZER_DESC scissorDesc{};scissorDesc.FillMode=D3D11_FILL_SOLID;
        scissorDesc.CullMode=D3D11_CULL_NONE;scissorDesc.DepthClipEnable=TRUE;scissorDesc.ScissorEnable=TRUE;
        ComPtr<ID3D11RasterizerState> scissorState;
        if(FAILED(device->CreateRasterizerState(&scissorDesc,scissorState.GetAddressOf())))return 53;
        ctx->RSSetState(scissorState.Get());
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 53;
        D3D11_RECT rects[]{ {0,0,128,72},{0,0,127,72} };
        ctx->RSSetScissorRects(1,rects);
        if(!fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 53;
        D3D11_VIEWPORT both[]{vp,vp};ctx->RSSetViewports(2,both);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0)||
           !fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true))return 53;
        ctx->RSSetScissorRects(2,rects);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 53;
        rects[1]=rects[0];ctx->RSSetScissorRects(2,rects);
        if(!fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 53;
        rects[0].right=127;ctx->RSSetScissorRects(2,rects);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true))return 53;
        ctx->RSSetState(nullptr);ctx->RSSetViewports(1,&vp);
        ctx->RSSetScissorRects(0,nullptr);
    }
    {
        // A full native color composition may blend; strict overwrite
        // mode must still refuse the very same live blend state.
        D3D11_BLEND_DESC bd{};
        auto& rt=bd.RenderTarget[0];rt.BlendEnable=TRUE;
        rt.SrcBlend=D3D11_BLEND_ONE;rt.DestBlend=D3D11_BLEND_ONE;rt.BlendOp=D3D11_BLEND_OP_ADD;
        rt.SrcBlendAlpha=D3D11_BLEND_ONE;rt.DestBlendAlpha=D3D11_BLEND_ONE;rt.BlendOpAlpha=D3D11_BLEND_OP_ADD;
        rt.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        ComPtr<ID3D11BlendState> additive,partial;
        if(FAILED(device->CreateBlendState(&bd,additive.GetAddressOf())))return 1660;
        ctx->OMSetBlendState(additive.Get(),nullptr,0xffffffffu);
        const char* reason=nullptr;
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,false,&reason)||
           std::strcmp(reason,"blend_or_mask")||
           !fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true,&reason))return 1661;
        bd.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED;
        if(FAILED(device->CreateBlendState(&bd,partial.GetAddressOf())))return 1662;
        ctx->OMSetBlendState(partial.Get(),nullptr,0xffffffffu);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true))return 1663;
        ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
        auto range=vp;range.MinDepth=.25f;range.MaxDepth=.75f;
        ctx->RSSetViewports(1,&range);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true)||
           !fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true))return 1664;
        range.Width=127;ctx->RSSetViewports(1,&range);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true))return 1665;
        ctx->RSSetViewports(1,&vp);
        D3D11_RASTERIZER_DESC rd{};rd.FillMode=D3D11_FILL_SOLID;rd.CullMode=D3D11_CULL_NONE;rd.ScissorEnable=TRUE;
        ComPtr<ID3D11RasterizerState> scissor;
        if(FAILED(device->CreateRasterizerState(&rd,scissor.GetAddressOf())))return 1666;
        ctx->RSSetState(scissor.Get());
        D3D11_RECT rect{-1,-1,129,73};ctx->RSSetScissorRects(1,&rect);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true)||
           !fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true))return 1667;
        rect.right=127;ctx->RSSetScissorRects(1,&rect);
        if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0,true,true))return 1668;
        ctx->RSSetState(nullptr);ctx->RSSetScissorRects(0,nullptr);
    }
    fp16.fullscreenStateCandidate=TRUE;
    if(!fc4native::archivedSceneWriterCandidate(fp16))return 54;
    for(unsigned mask=0;mask<16;++mask){
        const bool allowed=fc4native::prototypeStructuralSceneWriterAllowed(mask&1,mask&2,mask&4,mask&8);
        if(allowed!=(mask==11))return 55;
    }
    auto alternateWriter=fp16;
    alternateWriter.pixelSha256[0]='a';
    if(!fc4native::structuralSceneWriterCandidate(alternateWriter)||fc4native::archivedSceneWriterCandidate(alternateWriter))return 55;
    alternateWriter.pixelSha256[63]=0;
    if(fc4native::structuralSceneWriterCandidate(alternateWriter))return 55;
    alternateWriter=fp16;alternateWriter.fullscreenStateCandidate=FALSE;
    if(fc4native::structuralSceneWriterCandidate(alternateWriter))return 55;
    fp16.depthBound=TRUE;if(fc4native::archivedSceneWriterCandidate(fp16)||fc4native::structuralSceneWriterCandidate(fp16))return 55;
    ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    if(fc4native::sceneWriterRasterState(ctx.Get(),128,72,4,0))return 56;
    ctx->ClearState();
    // Exact non-camera role is necessary but never sufficient: inspect
    // actual WARP OM state. Unknown/ambiguous VS, depth/stencil writes,
    // additional RTVs, motion-format RT0 and UAVs remain uncovered.
    auto nonCam=fc4native::archivedNonCameraVertices[0];
    for(auto sha:fc4native::archivedNonCameraVertices)
        if(!fc4native::archivedNonCameraVertex(sha))return 69;
    if(fc4native::archivedNonCameraVertex("69482f881b4babf16dd0fb5a1b938e2ccdd186438db67f9d0b11961ffc157459")||
       fc4native::archivedNonCameraVertex("31398f781a2ca6b5ec0c7b3ae765c08e783578e189bdc57a2dcf0746255521ff")||
       fc4native::archivedNonCameraVertex("")||fc4native::archivedNonCameraVertex(nonCam.substr(0,63)))return 70;
    auto stencilDesc=depthDesc;stencilDesc.Format=DXGI_FORMAT_D32_FLOAT_S8X24_UINT;
    ComPtr<ID3D11Texture2D> stencilTex;ComPtr<ID3D11DepthStencilView> stencilView;
    ComPtr<ID3D11RenderTargetView> colorView;
    if(FAILED(device->CreateTexture2D(&stencilDesc,nullptr,stencilTex.GetAddressOf()))||
       FAILED(device->CreateDepthStencilView(stencilTex.Get(),nullptr,stencilView.GetAddressOf()))||
       FAILED(device->CreateRenderTargetView(scene.Get(),nullptr,colorView.GetAddressOf())))return 71;
    auto* colorTarget=colorView.Get();
    ctx->OMSetRenderTargets(1,&colorTarget,stencilView.Get());
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 72;
    D3D11_DEPTH_STENCIL_DESC noWrite{};
    noWrite.DepthEnable=TRUE;noWrite.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    noWrite.DepthFunc=D3D11_COMPARISON_ALWAYS;
    noWrite.StencilReadMask=noWrite.StencilWriteMask=0xff;
    noWrite.FrontFace={D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_COMPARISON_ALWAYS};
    noWrite.BackFace=noWrite.FrontFace;
    ComPtr<ID3D11DepthStencilState> readState,writeState,stencilState;
    if(FAILED(device->CreateDepthStencilState(&noWrite,readState.GetAddressOf())))return 73;
    ctx->OMSetDepthStencilState(readState.Get(),0);
    if(!fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam)||
       fc4native::nonCameraColorPass(ctx.Get(),otherView.Get(),nonCam)||
       fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),fc4native::archivedPositionShader))return 74;
    noWrite.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
    if(FAILED(device->CreateDepthStencilState(&noWrite,writeState.GetAddressOf())))return 75;
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 76;
    // Null PS, actual depth writes, bound color with nonzero mask:
    // the RTV cannot be written, so no artificial mask requirement.
    ctx->PSSetShader(nullptr,nullptr,0);
    if(!fc4native::depthOnlyRasterState(ctx.Get(),stencilView.Get()))return 320;
    auto depthWithStencil=noWrite;depthWithStencil.StencilEnable=TRUE;
    depthWithStencil.DepthFunc=D3D11_COMPARISON_GREATER_EQUAL;
    ComPtr<ID3D11DepthStencilState> depthKeep,depthMutate,depthNever;
    if(FAILED(device->CreateDepthStencilState(&depthWithStencil,depthKeep.GetAddressOf())))return 321;
    ctx->OMSetDepthStencilState(depthKeep.Get(),0);
    if(!fc4native::depthOnlyRasterState(ctx.Get(),stencilView.Get()))return 322;
    depthWithStencil.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
    if(FAILED(device->CreateDepthStencilState(&depthWithStencil,depthMutate.GetAddressOf())))return 323;
    ctx->OMSetDepthStencilState(depthMutate.Get(),0);
    if(fc4native::depthOnlyRasterState(ctx.Get(),stencilView.Get()))return 324;
    depthWithStencil.FrontFace.StencilPassOp=D3D11_STENCIL_OP_KEEP;
    depthWithStencil.FrontFace.StencilFunc=depthWithStencil.BackFace.StencilFunc=D3D11_COMPARISON_NEVER;
    if(FAILED(device->CreateDepthStencilState(&depthWithStencil,depthNever.GetAddressOf())))return 325;
    ctx->OMSetDepthStencilState(depthNever.Get(),0);
    if(fc4native::depthOnlyRasterState(ctx.Get(),stencilView.Get()))return 326;
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    noWrite.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;
    noWrite.StencilEnable=TRUE;
    ComPtr<ID3D11DepthStencilState> keepState,backWriteState;
    if(FAILED(device->CreateDepthStencilState(&noWrite,keepState.GetAddressOf())))return 82;
    ctx->OMSetDepthStencilState(keepState.Get(),0);
    if(!fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 83;
    noWrite.BackFace.StencilDepthFailOp=D3D11_STENCIL_OP_INCR;
    if(FAILED(device->CreateDepthStencilState(&noWrite,backWriteState.GetAddressOf())))return 84;
    ctx->OMSetDepthStencilState(backWriteState.Get(),0);
    // Depth ALWAYS makes the configured back-face depth-fail op unreachable.
    if(!fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 85;
    auto reachableBack=noWrite;reachableBack.DepthFunc=D3D11_COMPARISON_GREATER_EQUAL;
    ComPtr<ID3D11DepthStencilState> reachableBackState;
    if(FAILED(device->CreateDepthStencilState(&reachableBack,reachableBackState.GetAddressOf())))return 179;
    ctx->OMSetDepthStencilState(reachableBackState.Get(),0);
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 180;
    auto reachability=noWrite;
    reachability.FrontFace.StencilFailOp=D3D11_STENCIL_OP_REPLACE;
    if(fc4native::stencilMayWrite(reachability,0))return 181;
    reachability.FrontFace.StencilFunc=D3D11_COMPARISON_NEVER;
    if(!fc4native::stencilMayWrite(reachability,0))return 182;
    if(fc4native::stencilMayWrite(reachability,D3D11_DSV_READ_ONLY_STENCIL))return 183;
    reachability.FrontFace.StencilFailOp=D3D11_STENCIL_OP_KEEP;
    reachability.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
    if(fc4native::stencilMayWrite(reachability,0))return 184;
    reachability.FrontFace.StencilFunc=D3D11_COMPARISON_EQUAL;
    if(!fc4native::stencilMayWrite(reachability,0))return 185;
    reachability.DepthFunc=D3D11_COMPARISON_NEVER;
    if(!fc4native::stencilMayWrite(reachability,0))return 186;
    reachability.BackFace.StencilDepthFailOp=D3D11_STENCIL_OP_KEEP;
    if(fc4native::stencilMayWrite(reachability,0))return 187;
    noWrite.BackFace.StencilDepthFailOp=D3D11_STENCIL_OP_KEEP;
    noWrite.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
    if(FAILED(device->CreateDepthStencilState(&noWrite,stencilState.GetAddressOf())))return 77;
    ctx->OMSetDepthStencilState(stencilState.Get(),0);
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 78;
    // A sealed main-depth alias is not allowed to write even with null
    // PS. Before seal, after composition and read-only/auxiliary views
    // must not be rejected by this additional late-write guard.
    {
        fc4native::NativeGeometryFrame sealed;
        auto prepare=[&]() noexcept {
            sealed.reset();
            if(!sealed.begin(combined,7,128,72)||!sealed.admit(stencilView.Get()))return false;
            sealed.submitted(true,true);sealed.submitted(true,true);
            return true;
        };
        ctx->OMSetDepthStencilState(writeState.Get(),0);
        if(!prepare()||sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||
           !sealed.seal(combined,7,stencilTex.Get()))return 262;
        ctx->OMSetDepthStencilState(readState.Get(),0);
        if(sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||!sealed.ready()||
           fc4native::rasterDepthStencilWriteMask(ctx.Get(),stencilView.Get()))return 263;
        ctx->OMSetDepthStencilState(writeState.Get(),0);
        if(sealed.observeSealedDepthWrite(ctx.Get(),otherView.Get())||!sealed.ready())return 264;
        D3D11_DEPTH_STENCIL_VIEW_DESC readOnlyDesc{};stencilView->GetDesc(&readOnlyDesc);
        readOnlyDesc.Flags=D3D11_DSV_READ_ONLY_DEPTH|D3D11_DSV_READ_ONLY_STENCIL;
        ComPtr<ID3D11DepthStencilView> readOnlyView;
        if(FAILED(device->CreateDepthStencilView(stencilTex.Get(),&readOnlyDesc,readOnlyView.GetAddressOf()))||
           sealed.observeSealedDepthWrite(ctx.Get(),readOnlyView.Get())||!sealed.ready())return 265;
        using First=fc4native::GeometryFirstRefusal;
        if(!(fc4native::rasterDepthStencilWriteMask(ctx.Get(),stencilView.Get())&1u)||
           !sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||!sealed.rejected()||
           sealed.firstRefusal()!=First::sealedDepthWrite)return 266;
        sealed.reject();sealed.requireRasterBoundary(false);
        if(sealed.firstRefusal()!=First::sealedDepthWrite)return 266;
        if(!prepare()||sealed.firstRefusal()!=First::none||!sealed.seal(combined,7,stencilTex.Get()))return 267;
        ctx->OMSetDepthStencilState(backWriteState.Get(),0);
        if(sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||!sealed.ready())return 268;
        ctx->OMSetDepthStencilState(reachableBackState.Get(),0);
        if(fc4native::rasterDepthStencilWriteMask(ctx.Get(),stencilView.Get())!=2u||
           !sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||!sealed.rejected())return 269;
        if(!prepare()||!sealed.seal(combined,7,stencilTex.Get()))return 270;
        sealed.closeViewport();ctx->OMSetDepthStencilState(nullptr,0);
        if(sealed.observeSealedDepthWrite(ctx.Get(),stencilView.Get())||!sealed.ready())return 271;
        // Opaque writes remain hard refusals even after the raster window;
        // an unrelated allocation cannot change the sticky first reason.
        ComPtr<ID3D11Resource> otherResource;otherView->GetResource(otherResource.GetAddressOf());
        if(!otherResource)return 271;
        sealed.opaqueDepthWrite(otherResource.Get());
        if(sealed.firstRefusal()!=First::none)return 271;
        sealed.opaqueDepthWrite(stencilTex.Get());
        if(!sealed.rejected()||sealed.firstRefusal()!=First::opaqueDepthWrite)return 271;
        // Strict closed raster never gets this narrowly typed exception.
        if(!prepare()||!sealed.seal(combined,7,stencilTex.Get()))return 1669;
        sealed.closeViewport();
        if(sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH,true))return 1670;
        sealed.reset(false,true);
        if(!sealed.begin(combined,7,128,72)||!sealed.admit(stencilView.Get()))return 1671;
        sealed.submitted(true,true);sealed.submitted(true,true);
        if(!sealed.seal(combined,7,stencilTex.Get())||
           sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH,true))return 1672;
        sealed.closeViewport();
        if(!sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH,true)||
           !sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH|D3D11_CLEAR_STENCIL,true)||
           sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH,false)||
           sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_STENCIL,true)||
           sealed.prototypeRetiredDepthClear(readOnlyView.Get(),D3D11_CLEAR_DEPTH,true)||
           sealed.prototypeRetiredDepthClear(otherView.Get(),D3D11_CLEAR_DEPTH,true)||
           sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH|4u,true))return 1673;
        auto bgraDesc=stencilDesc;bgraDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;bgraDesc.BindFlags=D3D11_BIND_RENDER_TARGET;
        ComPtr<ID3D11Texture2D> bgra;ComPtr<ID3D11RenderTargetView> bgraView;
        if(FAILED(device->CreateTexture2D(&bgraDesc,nullptr,bgra.GetAddressOf()))||
           FAILED(device->CreateRenderTargetView(bgra.Get(),nullptr,bgraView.GetAddressOf())))return 1675;
        D3D11_DEPTH_STENCIL_DESC stencilOnly=noWrite;stencilOnly.DepthEnable=FALSE;
        stencilOnly.StencilEnable=TRUE;stencilOnly.FrontFace.StencilPassOp=D3D11_STENCIL_OP_REPLACE;
        stencilOnly.BackFace=stencilOnly.FrontFace;
        ComPtr<ID3D11DepthStencilState> stencilOnlyState;
        if(FAILED(device->CreateDepthStencilState(&stencilOnly,stencilOnlyState.GetAddressOf())))return 1676;
        D3D11_BLEND_DESC masked{};masked.RenderTarget[0].SrcBlend=D3D11_BLEND_ONE;
        masked.RenderTarget[0].DestBlend=D3D11_BLEND_ZERO;masked.RenderTarget[0].BlendOp=D3D11_BLEND_OP_ADD;
        masked.RenderTarget[0].SrcBlendAlpha=D3D11_BLEND_ONE;masked.RenderTarget[0].DestBlendAlpha=D3D11_BLEND_ZERO;
        masked.RenderTarget[0].BlendOpAlpha=D3D11_BLEND_OP_ADD;
        ComPtr<ID3D11BlendState> zeroColor;
        if(FAILED(device->CreateBlendState(&masked,zeroColor.GetAddressOf())))return 1677;
        auto* bgraTarget=bgraView.Get();ctx->OMSetRenderTargets(1,&bgraTarget,stencilView.Get());
        ctx->OMSetDepthStencilState(stencilOnlyState.Get(),0);ctx->OMSetBlendState(zeroColor.Get(),nullptr,0xffffffffu);
        if(sealed.prototypeRetiredStencilPass(ctx.Get(),stencilView.Get())||
           !sealed.notePrototypeRetiredDepth(stencilView.Get(),D3D11_CLEAR_DEPTH,true)||
           !sealed.prototypeRetiredStencilPass(ctx.Get(),stencilView.Get())||
           sealed.prototypeRetiredStencilPass(ctx.Get(),otherView.Get()))return 1678;
        ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
        if(sealed.prototypeRetiredStencilPass(ctx.Get(),stencilView.Get()))return 1679;
        ctx->OMSetBlendState(zeroColor.Get(),nullptr,0xffffffffu);ctx->OMSetDepthStencilState(writeState.Get(),0);
        if(sealed.prototypeRetiredStencilPass(ctx.Get(),stencilView.Get()))return 1680;
        ctx->OMSetDepthStencilState(stencilOnlyState.Get(),0);
        if(fc4native::prototypePresentDrawRefusals(ctx.Get())!=2u)return 1681;
        ctx->OMSetDepthStencilState(readState.Get(),0);
        if(fc4native::prototypePresentDrawRefusals(ctx.Get()))return 1682;
        ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
        if(fc4native::prototypePresentDrawRefusals(ctx.Get())!=1u)return 1683;
        constexpr std::string_view tailVS="9b308968c6040bf34c446d1462010b8d76c8af39305b762519aa26e314cc7ee0";
        constexpr std::string_view tailPS="11fbd79683230e08de1d91c5fde7f0b85a403179b6f4dd071fc4575f759c5b86";
        auto fp16Desc=bgraDesc;fp16Desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        ComPtr<ID3D11Texture2D> fp16;ComPtr<ID3D11RenderTargetView> fp16View;
        if(FAILED(device->CreateTexture2D(&fp16Desc,nullptr,fp16.GetAddressOf()))||
           FAILED(device->CreateRenderTargetView(fp16.Get(),nullptr,fp16View.GetAddressOf())))return 1687;
        auto* fp16Target=fp16View.Get();ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
        auto tail=[&](std::string_view v,std::string_view p,UINT w,UINT h) noexcept {
            return fc4native::prototypePresentOffscreenTail(ctx.Get(),fc4native::prototypePresentDrawRefusals(ctx.Get()),w,h,v,p);
        };
        if(!tail(tailVS,tailPS,fp16Desc.Width,fp16Desc.Height)||
           tail("unknown",tailPS,fp16Desc.Width,fp16Desc.Height)||
           tail(tailVS,"unknown",fp16Desc.Width,fp16Desc.Height)||
           tail(tailVS,tailPS,fp16Desc.Width+1,fp16Desc.Height))return 1688;
        // Extra mips are not a different mip-0 output path. Actual WARP
        // texture with GENERATE_MIPS, plus rejected shared and nonzero view.
        auto mipDesc=fp16Desc;mipDesc.MipLevels=2;
        mipDesc.BindFlags|=D3D11_BIND_SHADER_RESOURCE;mipDesc.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<ID3D11Texture2D> mipTexture;
        ComPtr<ID3D11RenderTargetView> mip0,mip1;
        D3D11_RENDER_TARGET_VIEW_DESC md{};md.Format=mipDesc.Format;md.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
        if(FAILED(device->CreateTexture2D(&mipDesc,nullptr,mipTexture.GetAddressOf()))||
           FAILED(device->CreateRenderTargetView(mipTexture.Get(),&md,mip0.GetAddressOf())))return 1691;
        md.Texture2D.MipSlice=1;
        if(FAILED(device->CreateRenderTargetView(mipTexture.Get(),&md,mip1.GetAddressOf())))return 1692;
        auto* mipTarget=mip0.Get();ctx->OMSetRenderTargets(1,&mipTarget,nullptr);
        fc4native::PrototypePresentOffscreenDetails details;
        auto classify=[&]() noexcept {return fc4native::prototypePresentOffscreenTail(ctx.Get(),
            fc4native::prototypePresentDrawRefusals(ctx.Get()),mipDesc.Width,mipDesc.Height,tailVS,tailPS,&details);};
        if(!classify()||details.reason||details.texture.MipLevels!=2)return 1693;
        mipTarget=mip1.Get();ctx->OMSetRenderTargets(1,&mipTarget,nullptr);
        if(classify()||details.reason!=4||details.view.Texture2D.MipSlice!=1)return 1694;
        auto shared=mipDesc;shared.MiscFlags|=D3D11_RESOURCE_MISC_SHARED;
        if(fc4native::prototypePresentOffscreenAllocation(shared,mipDesc.Width,mipDesc.Height))return 1695;
        shared=mipDesc;shared.BindFlags=D3D11_BIND_RENDER_TARGET;
        if(fc4native::prototypePresentOffscreenAllocation(shared,mipDesc.Width,mipDesc.Height))return 1696;
        // Candidate bridge: distinguish the real source from an identical
        // descriptor, destination alias, unbound/incorrect input slot.
        // The slot is synthetic, not an assertion about the original PS.
        auto sourceDesc=bgraDesc;sourceDesc.BindFlags|=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture2D> bridgeSource,impostor;
        ComPtr<ID3D11ShaderResourceView> bridgeSrv,impostorSrv;
        if(FAILED(device->CreateTexture2D(&sourceDesc,nullptr,bridgeSource.GetAddressOf()))||
           FAILED(device->CreateTexture2D(&sourceDesc,nullptr,impostor.GetAddressOf()))||
           FAILED(device->CreateShaderResourceView(bridgeSource.Get(),nullptr,bridgeSrv.GetAddressOf()))||
           FAILED(device->CreateShaderResourceView(impostor.Get(),nullptr,impostorSrv.GetAddressOf())))return 1697;
        ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
        constexpr UINT inputSlot=3;
        auto* input=bridgeSrv.Get();ctx->PSSetShaderResources(inputSlot,1,&input);
        auto bridge=[&](ID3D11Resource* dst,UINT slot) noexcept {
            return fc4native::prototypePresentBridgeBinding(ctx.Get(),bridgeSource.Get(),dst,slot,sourceDesc.Width,sourceDesc.Height);
        };
        if(!bridge(fp16.Get(),inputSlot)||bridge(bridgeSource.Get(),inputSlot)||
           bridge(nullptr,inputSlot)||bridge(fp16.Get(),inputSlot+1)||
           bridge(fp16.Get(),D3D11_COMMONSHADER_INPUT_RESOURCE_SLOT_COUNT)||
           fc4native::prototypePresentBridgeBinding(ctx.Get(),impostor.Get(),fp16.Get(),inputSlot,sourceDesc.Width,sourceDesc.Height))return 1698;
        input=impostorSrv.Get();ctx->PSSetShaderResources(inputSlot,1,&input);
        if(bridge(fp16.Get(),inputSlot))return 1699;
        input=nullptr;ctx->PSSetShaderResources(inputSlot,1,&input);
        if(bridge(fp16.Get(),inputSlot))return 1700;
        // WARP uses actual textures and SRVs for the authenticated t0/t1
        // contract. The observed DXGI flag is supplied only to the
        // structural helper; the live wrapper obtains it from GetUsage.
        using Bridge=fc4native::PrototypeDxgiTail;
        D3D11_TEXTURE3D_DESC lutDesc{};lutDesc.Width=lutDesc.Height=lutDesc.Depth=32;
        lutDesc.MipLevels=1;lutDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;lutDesc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        ComPtr<ID3D11Texture3D> lut;ComPtr<ID3D11ShaderResourceView> lutSrv;
        D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
        sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
        sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
        ComPtr<ID3D11SamplerState> linear;
        if(FAILED(device->CreateTexture3D(&lutDesc,nullptr,lut.GetAddressOf()))||
           FAILED(device->CreateShaderResourceView(lut.Get(),nullptr,lutSrv.GetAddressOf()))||
           FAILED(device->CreateSamplerState(&sd,linear.GetAddressOf())))return 1701;
        ctx->ClearState();ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
        D3D11_VIEWPORT bridgeVp{0,0,float(sourceDesc.Width),float(sourceDesc.Height),0,1};
        ctx->RSSetViewports(1,&bridgeVp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        ID3D11ShaderResourceView* bridgeInputs[]{bridgeSrv.Get(),lutSrv.Get()};
        ctx->PSSetShaderResources(0,2,bridgeInputs);auto* sampler=linear.Get();ctx->PSSetSamplers(1,1,&sampler);
        auto classifyDxgi=[&](UINT count=4,UINT start=0,DXGI_USAGE flags=DXGI_USAGE_SHADER_INPUT|DXGI_USAGE_RENDER_TARGET_OUTPUT|DXGI_USAGE_BACK_BUFFER) noexcept {
            return fc4native::prototypePresentDxgiBindings(ctx.Get(),bridgeSource.Get(),fp16.Get(),
                sourceDesc.Width,sourceDesc.Height,count,start,flags);
        };
        if(classifyDxgi()!=Bridge::joined||classifyDxgi(3)!=Bridge::rejected||
           classifyDxgi(4,1)!=Bridge::rejected||classifyDxgi(4,0,DXGI_USAGE_RENDER_TARGET_OUTPUT)!=Bridge::rejected||
           fc4native::prototypePresentDxgiTail(ctx.Get(),bridgeSource.Get(),1,sourceDesc.Width,sourceDesc.Height,4,0,tailVS,tailPS)!=Bridge::rejected)return 1702;
        bridgeInputs[0]=impostorSrv.Get();ctx->PSSetShaderResources(0,2,bridgeInputs);
        if(classifyDxgi()!=Bridge::unjoined)return 1703;
        bridgeInputs[0]=nullptr;ctx->PSSetShaderResources(0,2,bridgeInputs);
        if(classifyDxgi()!=Bridge::rejected)return 1704;
        bridgeInputs[0]=bridgeSrv.Get();bridgeInputs[1]=nullptr;ctx->PSSetShaderResources(0,2,bridgeInputs);
        if(classifyDxgi()!=Bridge::rejected)return 1705;
        bridgeInputs[1]=lutSrv.Get();ctx->PSSetShaderResources(0,2,bridgeInputs);
        ctx->OMSetRenderTargets(1,&fp16Target,stencilView.Get());
        if(classifyDxgi()!=Bridge::rejected)return 1706;
        ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if(classifyDxgi()!=Bridge::rejected)return 1707;
        ctx->ClearState();
        ctx->OMSetDepthStencilState(readState.Get(),0);
        ctx->OMSetRenderTargets(1,&fp16Target,stencilView.Get());
        if(tail(tailVS,tailPS,fp16Desc.Width,fp16Desc.Height))return 1689;
        ctx->OMSetRenderTargets(1,&bgraTarget,nullptr);
        if(tail(tailVS,tailPS,fp16Desc.Width,fp16Desc.Height))return 1690;
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        if(fc4native::prototypePresentDrawRefusals(ctx.Get())||
           tail(tailVS,tailPS,fp16Desc.Width,fp16Desc.Height))return 1684;
        auto stagingDesc=bgraDesc;stagingDesc.Usage=D3D11_USAGE_STAGING;stagingDesc.BindFlags=0;
        stagingDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        ComPtr<ID3D11Texture2D> stagingRead,stagingWrite;
        if(FAILED(device->CreateTexture2D(&stagingDesc,nullptr,stagingRead.GetAddressOf())))return 1685;
        stagingDesc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        if(FAILED(device->CreateTexture2D(&stagingDesc,nullptr,stagingWrite.GetAddressOf()))||
           !fc4native::prototypePresentReadback(stagingRead.Get())||
           fc4native::prototypePresentReadback(stagingWrite.Get())||
           fc4native::prototypePresentReadback(bgra.Get()))return 1686;
        sealed.opaqueDepthWrite(stencilTex.Get()); // all nonclassified writes still hard-refuse
        if(sealed.prototypeRetiredDepthClear(stencilView.Get(),D3D11_CLEAR_DEPTH,true)||!sealed.rejected())return 1674;
        sealed.reset();
        if(sealed.firstRefusal()!=First::none||sealed.requireRasterBoundary(false)||
           sealed.firstRefusal()!=First::rasterBoundary)return 271;
        sealed.reject();
        if(sealed.firstRefusal()!=First::rasterBoundary)return 271;
    }
    ctx->OMSetDepthStencilState(readState.Get(),0);
    ID3D11RenderTargetView* pair[]{colorView.Get(),motionView.Get()};
    ctx->OMSetRenderTargets(2,pair,stencilView.Get());
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 79;
    ctx->OMSetRenderTargets(1,pair+1,stencilView.Get());
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 80;
    ctx->OMSetRenderTargetsAndUnorderedAccessViews(1,&colorTarget,stencilView.Get(),1,1,&boundUav,nullptr);
    if(fc4native::nonCameraColorPass(ctx.Get(),stencilView.Get(),nonCam))return 81;
    using Role=fc4native::ViewportPassRole;
    auto pass=[&](){return fc4native::viewportPassState(ctx.Get(),stencilView.Get(),128,72);};
    auto projectionNonwriter=[&](){return fc4native::projectionNativeNonwriter(ctx.Get(),stencilView.Get(),128,72);};
    if(pass().role!=Role::ambiguous||pass().noRasterWrites()||projectionNonwriter())return 86;
    ctx->ClearState();
    // Use an actual pixel shader for the positive color/motion candidates;
    // ClearState leaves PS null and cannot witness an RTV producer.
    constexpr char viewportShader[]="struct O{float4 color:SV_Target0;float2 motion:SV_Target4;}; O main(){O o;o.color=float4(1,0,0,1);o.motion=float2(0.1,0.2);return o;}";
    ComPtr<ID3DBlob> viewportCode;ComPtr<ID3D11PixelShader> viewportPS;
    if(FAILED(D3DCompile(viewportShader,sizeof(viewportShader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,viewportCode.GetAddressOf(),nullptr))||
       FAILED(device->CreatePixelShader(viewportCode->GetBufferPointer(),viewportCode->GetBufferSize(),nullptr,viewportPS.GetAddressOf())))return 110;
    ctx->PSSetShader(viewportPS.Get(),nullptr,0);
    ctx->OMSetRenderTargets(1,&colorTarget,stencilView.Get());
    if(pass().role!=Role::scene||!pass().depthWrites||pass().colorCount!=1)return 87;
    ctx->OMSetDepthStencilState(readState.Get(),0);
    if(pass().role!=Role::nativeOverlay||pass().depthWrites||pass().stencilWrites||pass().noRasterWrites()||projectionNonwriter())return 88;
    ctx->OMSetDepthStencilState(backWriteState.Get(),0);
    if(pass().role!=Role::nativeOverlay||pass().stencilWrites)return 188;
    ctx->OMSetDepthStencilState(reachableBackState.Get(),0);
    if(pass().role!=Role::scene||!pass().stencilWrites||pass().lateColorOnly())return 189;
    D3D11_DEPTH_STENCIL_DESC tested{};tested.DepthEnable=TRUE;tested.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;tested.DepthFunc=D3D11_COMPARISON_GREATER_EQUAL;
    ComPtr<ID3D11DepthStencilState> testedState;
    if(FAILED(device->CreateDepthStencilState(&tested,testedState.GetAddressOf())))return 89;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    if(!pass().lateColorOnly()||fc4native::viewportPassState(ctx.Get(),otherView.Get(),128,72).role!=Role::ambiguous||
       fc4native::viewportPassState(ctx.Get(),stencilView.Get(),127,72).role!=Role::ambiguous)return 90;
    // Projection late policy needs an already approved pair, a real
    // depth-tested color-only output and no write to temporal inputs.
    constexpr char lateVsSource[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(float(i),0,0,1);}";
    ComPtr<ID3DBlob> lateVsCode;ComPtr<ID3D11VertexShader> lateVs;
    if(FAILED(D3DCompile(lateVsSource,sizeof(lateVsSource)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,lateVsCode.GetAddressOf(),nullptr))||
       FAILED(device->CreateVertexShader(lateVsCode->GetBufferPointer(),lateVsCode->GetBufferSize(),nullptr,lateVs.GetAddressOf())))return 256;
    FC4NativeGeometryDraw lateInfo{};
    lateInfo.context=ctx.Get();lateInfo.vertex=lateVs.Get();lateInfo.pixel=viewportPS.Get();lateInfo.depth=stencilView.Get();
    lateInfo.width=128;lateInfo.height=72;lateInfo.interval=7;lateInfo.ordinal=23;lateInfo.elements=3;lateInfo.instances=1;lateInfo.vertexClass=1;
    std::memcpy(lateInfo.vertexSha256,fc4native::archivedPositionShader.data(),64);
    std::memcpy(lateInfo.pixelSha256,fc4native::objectShaders[0].data(),64);
    ctx->VSSetShader(lateVs.Get(),nullptr,0);
    if(!fc4native::projectionLateColorCandidate(lateInfo))return 257;
    if(fc4native::projectionLateColorAllowed(lateInfo,false,false)||
       !fc4native::projectionLateColorAllowed(lateInfo,true,false)||
       !fc4native::projectionLateColorAllowed(lateInfo,false,true)||
       !fc4native::projectionLateColorAllowed(lateInfo,true,true))return 1654;
    lateInfo.vertexClass=2;if(fc4native::projectionLateColorCandidate(lateInfo))return 258;
    lateInfo.vertexClass=1;
    lateInfo.depth=otherView.Get();if(fc4native::projectionLateColorCandidate(lateInfo))return 259;
    lateInfo.depth=stencilView.Get();
    ctx->OMSetDepthStencilState(nullptr,0);
    if(fc4native::projectionLateColorCandidate(lateInfo))return 260;
    if(fc4native::projectionLateColorAllowed(lateInfo,false,true)||
       fc4native::projectionLateColorAllowed(lateInfo,true,true))return 1655;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    ID3D11RenderTargetView* lateMotionTargets[5]{colorTarget,nullptr,nullptr,nullptr,motionView.Get()};
    ctx->OMSetRenderTargets(5,lateMotionTargets,stencilView.Get());
    if(fc4native::projectionLateColorCandidate(lateInfo))return 261;
    if(fc4native::projectionLateColorAllowed(lateInfo,false,true)||
       fc4native::projectionLateColorAllowed(lateInfo,true,true))return 1656;
    // A real typed motion writer wins; a partial motion write is never
    // treated as color-only. A completely masked slot is different.
    auto bothWrites=fc4native::projectionMotionAdmission(lateInfo,true);
    if(bothWrites.target.Get()!=expectedMotion.Get()||bothWrites.readOnlyColor)return 330;
    ctx->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    auto partial=fc4native::projectionMotionAdmission(lateInfo,true);
    if(partial.target||partial.readOnlyColor)return 331;
    auto noMotionMask=blendDesc;noMotionMask.RenderTarget[4].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> noMotionBlend;
    if(FAILED(device->CreateBlendState(&noMotionMask,noMotionBlend.GetAddressOf())))return 332;
    ctx->OMSetBlendState(noMotionBlend.Get(),nullptr,0xffffffffu);
    auto colorAdmission=fc4native::projectionMotionAdmission(lateInfo,true);
    if(colorAdmission.target||!colorAdmission.readOnlyColor)return 333;
    auto strictAdmission=fc4native::projectionMotionAdmission(lateInfo,false);
    if(strictAdmission.target||strictAdmission.readOnlyColor)return 334;
    ctx->OMSetDepthStencilState(nullptr,0);
    auto depthWrite=fc4native::projectionMotionAdmission(lateInfo,true);
    if(depthWrite.target||depthWrite.readOnlyColor)return 335;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    ctx->PSSetShader(nullptr,nullptr,0);
    if(fc4native::projectionMotionAdmission(lateInfo,true).readOnlyColor)return 336;
    ctx->PSSetShader(viewportPS.Get(),nullptr,0);
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    ctx->OMSetRenderTargets(1,&colorTarget,stencilView.Get());
    auto unbound=fc4native::projectionMotionAdmission(lateInfo,true);
    if(unbound.target||!unbound.readOnlyColor)return 337;
    lateInfo.vertexClass=2;
    if(fc4native::projectionMotionAdmission(lateInfo,true).readOnlyColor)return 338;
    lateInfo.vertexClass=1;
    ctx->VSSetShader(nullptr,nullptr,0);
    // A native-size RTV mip has the same raster domain even when its
    // parent allocation has more levels or a larger base extent.
    auto mipDesc=colorDesc;mipDesc.Width=256;mipDesc.Height=144;mipDesc.MipLevels=2;
    ComPtr<ID3D11Texture2D> mipColor;
    if(FAILED(device->CreateTexture2D(&mipDesc,nullptr,mipColor.GetAddressOf())))return 171;
    D3D11_RENDER_TARGET_VIEW_DESC mipViewDesc{};
    mipViewDesc.Format=mipDesc.Format;mipViewDesc.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    mipViewDesc.Texture2D.MipSlice=1;
    ComPtr<ID3D11RenderTargetView> mipColorView;
    if(FAILED(device->CreateRenderTargetView(mipColor.Get(),&mipViewDesc,mipColorView.GetAddressOf())))return 172;
    auto* mipTarget=mipColorView.Get();
    ctx->OMSetRenderTargets(1,&mipTarget,stencilView.Get());
    if(!pass().lateColorOnly()||pass().motion||pass().colorCount!=1)return 173;
    if(!fc4native::viewportColorExtent(mipDesc,1,128,72)||
       fc4native::viewportColorExtent(mipDesc,0,128,72)||
       fc4native::viewportColorExtent(mipDesc,2,128,72)||
       fc4native::viewportColorExtent(mipDesc,32,128,72))return 174;
    auto oddMip=mipDesc;oddMip.Width=1;oddMip.Height=145;
    if(!fc4native::viewportColorExtent(oddMip,1,1,72))return 175;
    auto nativeMip=mipDesc;nativeMip.Width=128;nativeMip.Height=72;
    if(!fc4native::viewportColorExtent(nativeMip,0,128,72))return 176;
    nativeMip.ArraySize=2;
    if(fc4native::viewportColorExtent(nativeMip,0,128,72))return 177;
    nativeMip.ArraySize=1;nativeMip.SampleDesc.Count=2;
    if(fc4native::viewportColorExtent(nativeMip,0,128,72))return 178;
    ID3D11RenderTargetView* gbuffer[5]{colorTarget,nullptr,nullptr,nullptr,motionView.Get()};
    ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    auto classified=pass();
    if(classified.role!=Role::scene||classified.motion.Get()!=expectedMotion.Get()||classified.lateColorOnly())return 91;
    ctx->OMSetBlendState(blend.Get(),nullptr,0xffffffffu);
    if(pass().role!=Role::ambiguous)return 92;
    // An unconditional raster rejection cannot write color or depth.
    // Even the currently incompatible motion blend is irrelevant, but
    // reachable stencil writes must still fail closed.
    auto neverDepth=noWrite;neverDepth.StencilEnable=FALSE;
    neverDepth.DepthFunc=D3D11_COMPARISON_NEVER;neverDepth.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ALL;
    ComPtr<ID3D11DepthStencilState> neverDepthState;
    if(FAILED(device->CreateDepthStencilState(&neverDepth,neverDepthState.GetAddressOf())))return 195;
    ctx->OMSetDepthStencilState(neverDepthState.Get(),0);
    classified=pass();
    if(classified.role!=Role::nativeOverlay||classified.depthWrites||classified.stencilWrites||classified.colorCount||classified.motion)return 196;
    auto neverStencil=neverDepth;neverStencil.DepthFunc=D3D11_COMPARISON_ALWAYS;neverStencil.StencilEnable=TRUE;
    neverStencil.FrontFace={D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_STENCIL_OP_KEEP,D3D11_COMPARISON_NEVER};
    neverStencil.BackFace=neverStencil.FrontFace;
    ComPtr<ID3D11DepthStencilState> neverStencilState;
    if(FAILED(device->CreateDepthStencilState(&neverStencil,neverStencilState.GetAddressOf())))return 197;
    ctx->OMSetDepthStencilState(neverStencilState.Get(),0);
    if(pass().role!=Role::nativeOverlay||pass().motion||pass().depthWrites)return 198;
    neverStencil.BackFace.StencilFailOp=D3D11_STENCIL_OP_REPLACE;
    ComPtr<ID3D11DepthStencilState> neverStencilWriter;
    if(FAILED(device->CreateDepthStencilState(&neverStencil,neverStencilWriter.GetAddressOf())))return 199;
    ctx->OMSetDepthStencilState(neverStencilWriter.Get(),0);
    if(pass().role!=Role::ambiguous)return 200;
    neverDepth.StencilEnable=TRUE;neverDepth.FrontFace=neverDepth.BackFace=neverStencil.FrontFace;
    neverDepth.FrontFace.StencilFunc=neverDepth.BackFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
    neverDepth.FrontFace.StencilDepthFailOp=D3D11_STENCIL_OP_REPLACE;
    ComPtr<ID3D11DepthStencilState> neverDepthWriter;
    if(FAILED(device->CreateDepthStencilState(&neverDepth,neverDepthWriter.GetAddressOf())))return 201;
    ctx->OMSetDepthStencilState(neverDepthWriter.Get(),0);
    if(pass().role!=Role::ambiguous)return 202;
    // One NEVER face is insufficient, even with KEEP operations.
    neverStencil.BackFace=neverStencil.FrontFace;neverStencil.BackFace.StencilFunc=D3D11_COMPARISON_ALWAYS;
    ComPtr<ID3D11DepthStencilState> mixedStencilState;
    if(FAILED(device->CreateDepthStencilState(&neverStencil,mixedStencilState.GetAddressOf())))return 203;
    ctx->OMSetDepthStencilState(mixedStencilState.Get(),0);
    if(pass().role!=Role::ambiguous)return 204;
    // Writer liveness uses the same comparison predicate but only for
    // RTV outputs. Preserve the preceding FP16 writer if no sample passes.
    fc4native::RasterColorWriteSnapshot rejectedOutputs;
    writers.reset();writers.record(scene.Get(),128,72,&lead);
    ctx->OMSetDepthStencilState(neverDepthState.Get(),0);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(rejectedOutputs.boundWriters(0x11u)||rejectedOutputs.writes(0)||rejectedOutputs.writes(4))return 205;
    if(rejectedOutputs.writes(0))writers.record(scene.Get(),128,72,nullptr);
    if(!writers.read(scene.Get(),7,15,found))return 206;
    // No bound depth component means NEVER cannot suppress color.
    ctx->OMSetRenderTargets(5,gbuffer,nullptr);
    rejectedOutputs.capture(ctx.Get(),nullptr,nullptr);
    if(!rejectedOutputs.writes(0)||!rejectedOutputs.writes(4))return 207;
    // A depth-only format does not provide a stencil comparison.
    ctx->OMSetRenderTargets(5,gbuffer,view.Get());
    ctx->OMSetDepthStencilState(neverStencilState.Get(),0);
    rejectedOutputs.capture(ctx.Get(),nullptr,view.Get());
    if(!rejectedOutputs.writes(0)||!rejectedOutputs.writes(4))return 208;
    ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(rejectedOutputs.boundWriters(0x11u))return 209;
    // Stencil fail writes still invalidate geometry, not the color ledger.
    ctx->OMSetDepthStencilState(neverStencilWriter.Get(),0);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(rejectedOutputs.writes(0)||pass().role!=Role::ambiguous||pass().noRasterWrites()||projectionNonwriter())return 210;
    ctx->OMSetDepthStencilState(mixedStencilState.Get(),0);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(!rejectedOutputs.writes(0))return 211;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(!rejectedOutputs.writes(0))return 212;
    if(rejectedOutputs.writes(0))writers.record(scene.Get(),128,72,nullptr);
    if(writers.read(scene.Get(),7,15,found))return 213;
    // A single-sample target with only bit one enabled is not a color
    // writer. Preserve the prior ledger and a read-only native draw.
    writers.reset();writers.record(scene.Get(),128,72,&lead);
    ctx->OMSetBlendState(nullptr,nullptr,2u);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(!rejectedOutputs.writes(0)||rejectedOutputs.writes(0,true)||
       rejectedOutputs.boundWriters(0x11u,true)||pass().role!=Role::nativeOverlay||!pass().noRasterWrites()||!projectionNonwriter())return 225;
    if(rejectedOutputs.writes(0,true))writers.record(scene.Get(),128,72,nullptr);
    if(!writers.read(scene.Get(),7,15,found))return 226;
    // Do not use color masking alone to certify a potentially writable
    // depth/stencil draw. Keep the hard rejection for these states.
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    if(pass().role!=Role::ambiguous||pass().noRasterWrites()||projectionNonwriter())return 227;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    ctx->OMSetBlendState(nullptr,nullptr,0u);
    rejectedOutputs.capture(ctx.Get(),nullptr,stencilView.Get());
    if(rejectedOutputs.writes(0)||pass().role!=Role::nativeOverlay||!pass().noRasterWrites()||!projectionNonwriter())return 228;
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    if(pass().motion.Get()!=expectedMotion.Get()||pass().noRasterWrites()||projectionNonwriter())return 229;
    writers.reset();
    // Both old and shared routes must use the same actual blend policy.
    auto sharedBlendDesc=blendDesc;sharedBlendDesc.IndependentBlendEnable=FALSE;
    sharedBlendDesc.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED|D3D11_COLOR_WRITE_ENABLE_GREEN;
    ComPtr<ID3D11BlendState> sharedBlend;
    if(FAILED(device->CreateBlendState(&sharedBlendDesc,sharedBlend.GetAddressOf())))return 114;
    ctx->OMSetBlendState(sharedBlend.Get(),nullptr,0xffffffffu);
    if(pass().motion.Get()!=expectedMotion.Get()||!fc4native::motionRgOverwriteState(ctx.Get(),4))return 115;
    ctx->OMSetBlendState(sharedBlend.Get(),nullptr,0u);
    if(pass().role!=Role::nativeOverlay||fc4native::motionRgOverwriteState(ctx.Get(),4))return 116;
    sharedBlendDesc.RenderTarget[0].RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_RED;
    ComPtr<ID3D11BlendState> sharedPartial;
    if(FAILED(device->CreateBlendState(&sharedBlendDesc,sharedPartial.GetAddressOf())))return 117;
    ctx->OMSetBlendState(sharedPartial.Get(),nullptr,0xffffffffu);
    if(pass().role!=Role::ambiguous||fc4native::motionRgOverwriteState(ctx.Get(),4))return 118;
    // Real output signatures: bound, enabled MRT4 is not written if
    // the exact PS has no declared o4. Unknown identities retain refusal.
    if(fc4native::reflectPixelColorSlots(viewportCode->GetBufferPointer(),viewportCode->GetBufferSize())!=0x11u||
       fc4native::reflectPixelColorSlots(nullptr,0)!=fc4native::unknownPixelColorSlots)return 133;
    constexpr char colorOnlyShader[]="float4 main():SV_Target0{return float4(1,0,0,1);}";
    ComPtr<ID3DBlob> colorOnlyCode;ComPtr<ID3D11PixelShader> colorOnlyPS;
    if(FAILED(D3DCompile(colorOnlyShader,sizeof(colorOnlyShader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,colorOnlyCode.GetAddressOf(),nullptr))||
       FAILED(device->CreatePixelShader(colorOnlyCode->GetBufferPointer(),colorOnlyCode->GetBufferSize(),nullptr,colorOnlyPS.GetAddressOf())))return 134;
    const auto colorOnlyMask=fc4native::reflectPixelColorSlots(colorOnlyCode->GetBufferPointer(),colorOnlyCode->GetBufferSize());
    {
        const auto* bytes=colorOnlyCode->GetBufferPointer();const auto size=colorOnlyCode->GetBufferSize();
        fc4native::ShaderReflectionScope scope(bytes,size);
        if(scope.get(bytes,size,31)||scope.get(nullptr,size,16*1024*1024))return 710;
        auto* reflected=scope.get(bytes,size,16*1024*1024);
        if(!reflected||scope.get(bytes,size,16*1024*1024)!=reflected||
           scope.get(bytes,size-1,16*1024*1024)||scope.get(bytes,size,size-1))return 711;
        if(fc4native::reflectPixelColorSlots(bytes,size,&scope)!=colorOnlyMask||
           fc4native::reflectCoverageOnlyPixel(bytes,size,&scope)!=fc4native::reflectCoverageOnlyPixel(bytes,size))return 712;
        bool cameraA=false,cameraB=false,xyA=false,xyB=false;
        fc4native::MaterialReflectionRefusal a{},b{};
        const bool ordinary=fc4native::reflectProjectionMaterialPixel(bytes,size,&cameraA,&xyA,&a);
        const bool shared=fc4native::reflectProjectionMaterialPixel(bytes,size,&cameraB,&xyB,&b,{},&scope);
        if(ordinary!=shared||cameraA!=cameraB||xyA!=xyB||a!=b)return 713;
        if(fc4native::reflectPixelColorSlots(viewportCode->GetBufferPointer(),viewportCode->GetBufferSize(),&scope)!=
           fc4native::unknownPixelColorSlots)return 714;
    }
    if(colorOnlyMask!=1u)return 135;
    static ID3D11PixelShader* exactColorOnly=nullptr;
    exactColorOnly=colorOnlyPS.Get();
    const auto lookup=[](ID3D11PixelShader* shader) noexcept -> unsigned {
        return shader==exactColorOnly?1u:fc4native::unknownPixelColorSlots;
    };
    ctx->PSSetShader(colorOnlyPS.Get(),nullptr,0);
    auto noMotion=fc4native::viewportPassState(ctx.Get(),stencilView.Get(),128,72,lookup);
    if(!noMotion.lateColorOnly()||noMotion.motion||noMotion.colorCount!=1||pass().role!=Role::ambiguous)return 136;
    fc4native::RasterColorWriteSnapshot signatureOutputs;
    signatureOutputs.capture(ctx.Get(),lookup);
    if(!signatureOutputs.writes(0)||signatureOutputs.writes(4))return 137;
    if(signatureOutputs.boundWriters(0x11u)!=1||signatureOutputs.boundWriters(0x10u)!=0||
       signatureOutputs.boundWriters(0u)!=0)return 160;
    ctx->PSSetShader(viewportPS.Get(),nullptr,0);
    if(fc4native::viewportPassState(ctx.Get(),stencilView.Get(),128,72,lookup).role!=Role::ambiguous)return 138;
    signatureOutputs.capture(ctx.Get(),lookup);
    if(!signatureOutputs.writes(4))return 139;
    if(signatureOutputs.boundWriters(0x11u)!=2||signatureOutputs.boundWriters(1u)!=1)return 161;
    // Unknown signatures cannot qualify the new multi-output RT0 lead.
    if(signatureOutputs.sceneSlotZeroCandidate(2)||!signatureOutputs.sceneSlotZeroCandidate(1))return 240;
    static ID3D11PixelShader* exactMulti=nullptr;exactMulti=viewportPS.Get();
    signatureOutputs.capture(ctx.Get(),[](ID3D11PixelShader* p) noexcept -> unsigned {
        return p==exactMulti?0x11u:fc4native::unknownPixelColorSlots;
    });
    if(!signatureOutputs.sceneSlotZeroCandidate(signatureOutputs.boundWriters(0x11u,true))||
       signatureOutputs.sceneSlotZeroCandidate(0))return 241;
    signatureOutputs.colorSlots=0x10u;
    if(signatureOutputs.sceneSlotZeroCandidate(1)||signatureOutputs.sceneSlotZeroCandidate(2))return 242;
    if(signatureOutputs.singleSceneSlotZeroCandidate(1))return 1653;
    exactMulti=nullptr;
    exactColorOnly=nullptr;
    auto maskDesc=blendDesc;maskDesc.RenderTarget[4].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> maskedMrt;
    if(FAILED(device->CreateBlendState(&maskDesc,maskedMrt.GetAddressOf())))return 107;
    ctx->OMSetBlendState(maskedMrt.Get(),nullptr,0xffffffffu);
    if(!pass().lateColorOnly()||pass().motion||pass().colorCount!=1)return 108;
    fc4native::RasterColorWriteSnapshot outputs;
    outputs.capture(ctx.Get());
    if(!outputs.writes(0)||outputs.writes(4)||outputs.writes(8))return 119;
    if(outputs.boundWriters(0x11u)!=1)return 162;
    if(!outputs.singleSceneSlotZeroCandidate(outputs.boundWriters(0x11u,true)))return 1650;
    // The same write mask rule protects the prior FP16 writer, without
    // treating partially written or otherwise unknown outputs as harmless.
    auto colorMaskDesc=maskDesc;colorMaskDesc.RenderTarget[0].RenderTargetWriteMask=0;
    ComPtr<ID3D11BlendState> maskedColor;
    if(FAILED(device->CreateBlendState(&colorMaskDesc,maskedColor.GetAddressOf())))return 120;
    ctx->OMSetBlendState(maskedColor.Get(),nullptr,0xffffffffu);
    outputs.capture(ctx.Get());if(outputs.writes(0)||outputs.writes(4))return 121;
    if(outputs.singleSceneSlotZeroCandidate(outputs.boundWriters(0x11u,true)))return 1651;
    writers.reset();writers.record(scene.Get(),128,72,&lead);
    if(outputs.writes(0))writers.record(scene.Get(),128,72,nullptr);
    if(!writers.read(scene.Get(),7,15,found))return 122;
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    outputs.capture(ctx.Get());if(!outputs.writes(0)||!outputs.writes(4))return 123;
    if(outputs.singleSceneSlotZeroCandidate(outputs.boundWriters(0x11u,true)))return 1652;
    if(outputs.writes(0))writers.record(scene.Get(),128,72,nullptr);
    if(writers.read(scene.Get(),7,15,found))return 124;
    writers.reset();
    // Bound MRT0/4 without a pixel shader are not producers. A writable
    // depth prepass is still a scene candidate; read-only/no-output stays native.
    ctx->PSSetShader(nullptr,nullptr,0);
    outputs.capture(ctx.Get());
    if(outputs.writes(0)||outputs.writes(4))return 125;
    classified=pass();
    if(classified.role!=Role::nativeOverlay||classified.colorCount||classified.motion||classified.lateColorOnly())return 111;
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    classified=pass();
    if(classified.role!=Role::scene||!classified.depthWrites||classified.colorCount||classified.motion)return 112;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    ctx->PSSetShader(viewportPS.Get(),nullptr,0);
    if(pass().motion.Get()!=expectedMotion.Get())return 113;
    // A distinct FP16 color allocation at slot four cannot alias the
    // RG16 motion resource. Admit raster coverage, not a motion witness.
    ComPtr<ID3D11RenderTargetView> ordinaryMrt4;
    if(FAILED(device->CreateRenderTargetView(alternate.Get(),nullptr,ordinaryMrt4.GetAddressOf())))return 93;
    gbuffer[4]=ordinaryMrt4.Get();ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    classified=pass();
    if(classified.role!=Role::scene||classified.motion||classified.colorCount!=2||classified.lateColorOnly()||!classified.lateNativeColorOnly()||!classified.nativeInputReadOnly)return 94;
    // Test the mutable half separately from material bytecode reflection.
    auto materialMrt=[&](unsigned mask,bool beforeSeal=false){return fc4native::projectionMaterialColorCandidate(ctx.Get(),stencilView.Get(),128,72,viewportPS.Get(),mask,nullptr,beforeSeal);};
    if(!materialMrt(0x11u)||materialMrt(0u)||!materialMrt(0x10u)||materialMrt(0x111u))return 243;
    // Original depth-writing material is eligible only in the pre-seal
    // phase. Preserve late read-only, no stencil and no motion contracts.
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    if(!materialMrt(0x11u,true)||materialMrt(0x11u))return 1632;
    ctx->OMSetDepthStencilState(stencilState.Get(),0);
    if(materialMrt(0x11u,true))return 1633;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    gbuffer[4]=motionView.Get();ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    if(materialMrt(0x11u)||materialMrt(0x10u)||!materialMrt(1u)||materialMrt(0x11u,true))return 244;
    gbuffer[4]=ordinaryMrt4.Get();ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    // Ambiguous MRT without a depth test can still prove read-only
    // temporal inputs, but must never become an admitted scene draw.
    ctx->OMSetDepthStencilState(readState.Get(),0);
    if(materialMrt(0x11u)||materialMrt(0x11u,true))return 245;
    classified=pass();
    if(classified.role!=Role::ambiguous||!classified.nativeInputReadOnly||
       classified.colorCount!=2||classified.motion||classified.lateColorOnly()||
       classified.lateNativeColorOnly())return 219;
    // Even the retained witness must never arm jitter from this interval.
    {
        // Fresh fixture: the earlier negative test deliberately mutated
        // viewportCombined. The seal stub requires exactly two witnesses.
        auto nativeViewport=combined;nativeViewport.viewportTrial=TRUE;
        fc4native::NativeGeometryFrame nativeFrame;
        fc4native::NativeGeometryWarmup nativeWarmup;
        if(!nativeFrame.begin(nativeViewport,7,128,72)||!nativeFrame.admit(stencilView.Get()))return 222;
        nativeFrame.submitted(true,true);nativeFrame.submitted(true,true);
        if(!nativeFrame.seal(nativeViewport,7,stencilTex.Get()))return 223;
        nativeFrame.viewportLatePreflightRefused(stencilView.Get(),S_FALSE,classified.nativeInputReadOnly);
        nativeWarmup.presentViewport(nativeFrame.coverageReady(),true,false);
        if(!nativeFrame.ready()||!nativeFrame.coverageMiss()||nativeWarmup.armed())return 224;
    }
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    if(pass().nativeInputReadOnly)return 220;
    ctx->OMSetDepthStencilState(stencilState.Get(),0);
    if(pass().nativeInputReadOnly)return 221;
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    // The same typeless family, even with a different view encoding,
    // is NOT an ordinary MRT4: it could be the motion allocation.
    auto familyDesc=motionDesc;familyDesc.Format=DXGI_FORMAT_R16G16_TYPELESS;
    ComPtr<ID3D11Texture2D> familyTexture;
    if(FAILED(device->CreateTexture2D(&familyDesc,nullptr,familyTexture.GetAddressOf())))return 190;
    D3D11_RENDER_TARGET_VIEW_DESC familyViewDesc{};familyViewDesc.Format=DXGI_FORMAT_R16G16_UNORM;
    familyViewDesc.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
    ComPtr<ID3D11RenderTargetView> familyView;
    if(FAILED(device->CreateRenderTargetView(familyTexture.Get(),&familyViewDesc,familyView.GetAddressOf())))return 191;
    gbuffer[4]=familyView.Get();ctx->OMSetRenderTargets(5,gbuffer,stencilView.Get());
    if(pass().role!=Role::ambiguous||pass().nativeInputReadOnly)return 192;
    // A nonwriting incompatible RG16 view cannot veto ordinary color.
    ctx->OMSetBlendState(maskedMrt.Get(),nullptr,0xffffffffu);
    if(!pass().lateColorOnly()||pass().motion||pass().otherMotionFamily)return 192;
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);
    // At an alternate slot RG16 is not the audited motion route and
    // must not qualify as a harmless late single-color pass.
    auto* alternateMotion=motionView.Get();
    ctx->OMSetRenderTargets(1,&alternateMotion,stencilView.Get());
    classified=pass();
    if(classified.role!=Role::scene||classified.motion||!classified.otherMotionFamily||classified.lateColorOnly()||classified.lateNativeColorOnly())return 193;
    ctx->OMSetDepthStencilState(readState.Get(),0);
    if(pass().role!=Role::ambiguous||pass().nativeInputReadOnly)return 194;
    ctx->OMSetRenderTargets(0,nullptr,stencilView.Get());
    ctx->OMSetDepthStencilState(testedState.Get(),0);
    if(pass().role!=Role::nativeOverlay||pass().depthWrites||pass().stencilWrites||pass().colorCount||!pass().noRasterWrites()||!projectionNonwriter())return 109;
    ctx->OMSetDepthStencilState(writeState.Get(),0);
    if(pass().role!=Role::scene||!pass().depthWrites||pass().colorCount)return 95;
    ctx->OMSetDepthStencilState(stencilState.Get(),0);
    if(pass().role!=Role::ambiguous)return 96;
    ctx->ClearState();
    ctx->OMSetRenderTargets(0,nullptr,stencilView.Get());
    D3D11_VIEWPORT layout[2]{{0,0,127,72,0,1},{0,0,64,64,0,1}};
    ctx->RSSetViewports(2,layout);
    unsigned viewportSubmissions=0;
    const auto viewportSubmit=[](void* p) noexcept {++*static_cast<unsigned*>(p);};
    auto checkLayout=[&](bool preflight,bool separate,UINT w=128){
        return fc4native::scopedViewportJitter(ctx.Get(),stencilView.Get(),w,72,.25f,-.375f,true,
            viewportSubmit,&viewportSubmissions,preflight,nullptr,separate);
    };
    if(checkLayout(true,true)!=S_FALSE||checkLayout(true,false)!=E_INVALIDARG||
       checkLayout(false,true)!=E_INVALIDARG||checkLayout(true,true,127)!=E_INVALIDARG||viewportSubmissions)return 146;
    layout[0].Width=128;ctx->RSSetViewports(2,layout);
    if(checkLayout(true,true)!=S_FALSE||viewportSubmissions)return 147;
    UINT actualCount=2;D3D11_VIEWPORT actual[2]{};ctx->RSGetViewports(&actualCount,actual);
    if(actualCount!=2||std::memcmp(actual,layout,sizeof(layout)))return 148;
    ctx->RSSetViewports(1,layout);
    if(checkLayout(true,true)!=S_OK||viewportSubmissions)return 149;
    {
        constexpr char vsText[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(float(i),0,0,1);}";
        ComPtr<ID3DBlob> vsBlob;ComPtr<ID3D11VertexShader> routeVs;
        if(FAILED(D3DCompile(vsText,sizeof(vsText)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vsBlob.GetAddressOf(),nullptr))||
           FAILED(device->CreateVertexShader(vsBlob->GetBufferPointer(),vsBlob->GetBufferSize(),nullptr,routeVs.GetAddressOf())))return 356;
        auto withProof=[&](bool preflight){
            return fc4native::scopedViewportJitter(ctx.Get(),stencilView.Get(),128,72,.25f,-.375f,true,
                viewportSubmit,&viewportSubmissions,preflight,routeVs.Get(),true);
        };
        // Stale VS proof is a hard failure even without mixed extents.
        if(withProof(true)!=E_INVALIDARG||withProof(false)!=E_INVALIDARG||viewportSubmissions)return 357;
        layout[1]=layout[0];ctx->RSSetViewports(2,layout);
        if(withProof(true)!=E_INVALIDARG||withProof(false)!=E_INVALIDARG||viewportSubmissions)return 358;
        ctx->VSSetShader(routeVs.Get(),nullptr,0);
        if(withProof(true)!=S_OK||viewportSubmissions)return 359;
        struct ViewportWitness {ID3D11DeviceContext* context;D3D11_VIEWPORT expected[2];unsigned calls{};bool matched{};};
        ViewportWitness witness{ctx.Get(),{layout[0],layout[1]}};
        witness.expected[0].TopLeftX=.25f;witness.expected[0].TopLeftY=-.375f;
        const auto inspect=[](void* user) noexcept {
            auto& w=*static_cast<ViewportWitness*>(user);++w.calls;
            UINT count=2;D3D11_VIEWPORT current[2]{};w.context->RSGetViewports(&count,current);
            w.matched=count==2&&!std::memcmp(current,w.expected,sizeof(current));
        };
        if(fc4native::scopedViewportJitter(ctx.Get(),stencilView.Get(),128,72,.25f,-.375f,true,
            inspect,&witness,false,routeVs.Get(),true)!=S_OK||witness.calls!=1||!witness.matched)return 360;
        actualCount=2;ctx->RSGetViewports(&actualCount,actual);
        if(actualCount!=2||std::memcmp(actual,layout,sizeof(layout)))return 361;
    }
    ctx->ClearState();
    // A bounded single read must not confuse zero/multiple viewports with one.
    {
        D3D11_VIEWPORT expected{0,0,128,72,0,1},actual{1,2,3,4,0,1};
        if(fc4native::singleViewport(nullptr,actual)||fc4native::singleViewport(ctx.Get(),actual)||actual.Width!=3)return 960;
        ctx->RSSetViewports(1,&expected);
        if(!fc4native::singleViewport(ctx.Get(),actual)||std::memcmp(&expected,&actual,sizeof(expected)))return 961;
        D3D11_VIEWPORT multiple[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
        for(auto& v:multiple)v=expected;
        ctx->RSSetViewports(2,multiple);
        if(fc4native::singleViewport(ctx.Get(),actual)||actual.Width!=128)return 962;
        ctx->RSSetViewports(static_cast<UINT>(std::size(multiple)),multiple);
        if(fc4native::singleViewport(ctx.Get(),actual)||actual.Width!=128)return 963;
        ctx->ClearState();
    }
    if(!FC4Start(device.Get(),ctx.Get(),report))return 2;
    if(FC4SetNativeGeometryRoute(nullptr,&cb)!=E_INVALIDARG)return 21;
    ComPtr<ID3DBlob> code;ComPtr<ID3D11PixelShader> ps;
    constexpr char shader[]="float4 main():SV_Target{return float4(1,0,0,1);}";
    int result=0;
    if(FAILED(D3DCompile(shader,sizeof(shader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,code.GetAddressOf(),nullptr)))result=3;
    else if(FAILED(device->CreatePixelShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,ps.GetAddressOf())))result=4;
    else {ctx->PSSetShader(ps.Get(),nullptr,0);ctx->Draw(0,0);ctx->DrawIndexed(0,0,0);if(FC4CreatedShaders()!=1||observations!=0)result=5;}
    if(!result){
        FC4ActivePixelStats stats{};
        if(!FC4ReadActivePixelStats(&stats)||stats.draws)return 7;
        ctx->Draw(3,0);ctx->DrawIndexed(3,0,0);
        ctx->PSSetShader(nullptr,nullptr,0);ctx->Draw(3,0);
        if(!FC4ReadActivePixelStats(&stats)||stats.draws!=3||stats.nullShader!=1||stats.unknown){
            std::fprintf(stderr,"hook stats draws=%u null=%u unknown=%u expected=3,1,0\n",stats.draws,stats.nullShader,stats.unknown);return 8;
        }
        unsigned rows=0;
        for(UINT i=0;i<4096;++i){FC4ActivePixelRow row{};if(FC4ReadActivePixelRow(i,&row)){
            ++rows;if(row.draws!=2||!row.firstOrdinal||row.fullscreenOrdinal)return 9;
        }}
        if(rows!=1||observations!=0)return 10;
        FC4ActivePixelRow denseFirst{},unused{};
        if(!FC4ReadActivePixelRow(0,&denseFirst)||denseFirst.draws!=2||
           FC4ReadActivePixelRow(1,&unused)||FC4ReadActivePixelRow(4096,&unused))return 14;
        // Device creation is permitted on another thread; only the owner
        // touches the immediate context or active-pixel usage payload.
        constexpr char otherShader[]="float4 main():SV_Target{return float4(0,1,0,1);}";
        ComPtr<ID3DBlob> otherCode;
        if(FAILED(D3DCompile(otherShader,sizeof(otherShader)-1,nullptr,nullptr,nullptr,"main","ps_5_0",0,0,otherCode.GetAddressOf(),nullptr)))return 970;
        std::atomic<bool> ready{false},go{false},workerOk{true};
        std::thread worker([&]{
            ready.store(true);
            while(!go.load())std::this_thread::yield();
            for(unsigned i=0;i<128;++i){
                ComPtr<ID3D11PixelShader> other;
                if(FAILED(device->CreatePixelShader(otherCode->GetBufferPointer(),otherCode->GetBufferSize(),nullptr,other.GetAddressOf()))||!other){workerOk=false;break;}
                FC4ActivePixelRow refused{};
                if(FC4ReadActivePixelRow(0,&refused)){workerOk=false;break;}
            }
        });
        while(!ready.load())std::this_thread::yield();
        ctx->PSSetShader(ps.Get(),nullptr,0);go.store(true);
        for(unsigned i=0;i<128;++i)ctx->Draw(3,0);
        worker.join();
        if(!workerOk.load()||!FC4ReadActivePixelStats(&stats)||stats.draws!=131||stats.nullShader!=1||stats.unknown||
           !FC4ReadActivePixelRow(0,&denseFirst)||denseFirst.draws!=130)return 971;
        ctx->PSSetShader(nullptr,nullptr,0);
        if(!FC4SetObservationEnabled(FALSE))return 11;
        ctx->Draw(3,0);if(!FC4ReadActivePixelStats(&stats)||stats.draws!=131)return 12;
    }
    if(!result){
        // Synthetic shader only, label with the audited digest in this
        // private registry fixture; production always hashes actual DXBC.
        constexpr char vertex[]="float4 main(uint i:SV_VertexID):SV_Position{return float4(float(i&1)*2-1,float(i>>1)*2-1,0,1);}";
        ComPtr<ID3DBlob> vsCode;ComPtr<ID3D11VertexShader> vs,proof;
        if(FAILED(D3DCompile(vertex,sizeof(vertex)-1,nullptr,nullptr,nullptr,"main","vs_5_0",0,0,vsCode.GetAddressOf(),nullptr))||
           FAILED(device->CreateVertexShader(vsCode->GetBufferPointer(),vsCode->GetBufferSize(),nullptr,vs.GetAddressOf())))return 13;
        auto registry=std::make_unique<fc4native::VertexIdentityRegistry>();
        std::array<char,65> digest{};
        std::memcpy(digest.data(),fc4native::nativeComposeVertex.data(),64);
        registry->add(vs.Get(),digest,vsCode->GetBufferPointer(),vsCode->GetBufferSize());
        ctx->VSSetShader(vs.Get(),nullptr,0);
        D3D11_VIEWPORT vp[5]{{0,0,128,72,0,1},{0,0,128,72,0,1},{},{},{}};
        ctx->RSSetViewports(5,vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        if(registry->composeVertex(ctx.Get(),128,72,proof.GetAddressOf())!=S_OK||proof.Get()!=vs.Get())return 14;
        proof.Reset();vp[0].Width=127;ctx->RSSetViewports(5,vp);
        if(registry->composeVertex(ctx.Get(),128,72,proof.GetAddressOf())!=E_INVALIDARG||proof)return 15;
        vp[0].Width=128;ctx->RSSetViewports(5,vp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        if(registry->composeVertex(ctx.Get(),128,72,proof.GetAddressOf())!=E_INVALIDARG||proof)return 16;
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
        if(FC4ReadNativeDlaaComposeVertex(ctx.Get(),proof.GetAddressOf())!=E_INVALIDARG||proof)return 17;
        registry->reset();
        if(registry->composeVertex(ctx.Get(),128,72,proof.GetAddressOf())!=E_INVALIDARG||proof)return 18;
    }
    ctx->ClearState();if(!FC4Stop())return 6;return result;
}
// Separate process from the interception fixture: WARP may specialize
// its context dispatch after actual rendering. Keep FC4Start's original
// hook-test preconditions and all legacy counter assertions unchanged.
static int runDxgiPixels(){
    ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> ctx;
    if(FAILED(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_WARP,nullptr,0,nullptr,0,D3D11_SDK_VERSION,device.GetAddressOf(),nullptr,ctx.GetAddressOf())))return 1;
    D3D11_TEXTURE2D_DESC sourceDesc{};sourceDesc.Width=128;sourceDesc.Height=72;
    sourceDesc.MipLevels=sourceDesc.ArraySize=sourceDesc.SampleDesc.Count=1;
    sourceDesc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;sourceDesc.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
    auto fp16Desc=sourceDesc;fp16Desc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;fp16Desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> bridgeSource,fp16;
    ComPtr<ID3D11ShaderResourceView> bridgeSrv;ComPtr<ID3D11RenderTargetView> fp16View;
    if(FAILED(device->CreateTexture2D(&sourceDesc,nullptr,bridgeSource.GetAddressOf()))||
       FAILED(device->CreateTexture2D(&fp16Desc,nullptr,fp16.GetAddressOf()))||
       FAILED(device->CreateShaderResourceView(bridgeSource.Get(),nullptr,bridgeSrv.GetAddressOf()))||
       FAILED(device->CreateRenderTargetView(fp16.Get(),nullptr,fp16View.GetAddressOf())))return 1697;
    auto* fp16Target=fp16View.Get();
    using Bridge=fc4native::PrototypeDxgiTail;
    D3D11_TEXTURE3D_DESC lutDesc{};lutDesc.Width=lutDesc.Height=lutDesc.Depth=32;
    lutDesc.MipLevels=1;lutDesc.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;lutDesc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    // Synthetic constant RGB LUT with exactly representable FP16 values.
    // No original Windows shader or LUT contents are used.
    std::vector<unsigned short> lutData(32*32*32*4);
    for(size_t i=0;i<lutData.size();i+=4){
        lutData[i]=0x3800;lutData[i+1]=0x3400;lutData[i+2]=0x3c00;lutData[i+3]=0x3c00;
    }
    D3D11_SUBRESOURCE_DATA lutInit{lutData.data(),32*8,32*32*8};
    ComPtr<ID3D11Texture3D> lut;ComPtr<ID3D11ShaderResourceView> lutSrv;
    D3D11_SAMPLER_DESC sd{};sd.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU=sd.AddressV=sd.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;sd.MaxLOD=D3D11_FLOAT32_MAX;
    sd.ComparisonFunc=D3D11_COMPARISON_NEVER;
    ComPtr<ID3D11SamplerState> linear;
    if(FAILED(device->CreateTexture3D(&lutDesc,&lutInit,lut.GetAddressOf()))||
       FAILED(device->CreateShaderResourceView(lut.Get(),nullptr,lutSrv.GetAddressOf()))||
       FAILED(device->CreateSamplerState(&sd,linear.GetAddressOf())))return 1701;
    ctx->ClearState();ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
    D3D11_VIEWPORT bridgeVp{0,0,float(sourceDesc.Width),float(sourceDesc.Height),0,1};
    ctx->RSSetViewports(1,&bridgeVp);ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP);
    ID3D11ShaderResourceView* bridgeInputs[]{bridgeSrv.Get(),lutSrv.Get()};
    ctx->PSSetShaderResources(0,2,bridgeInputs);auto* sampler=linear.Get();ctx->PSSetSamplers(1,1,&sampler);
    // End-to-end WARP surrogate: actual GPU pipeline draw, readback and
    // 600 consecutive confirmed logical joins. This is not DXGI/NGX
    // runtime proof: the synthetic shaders and usage flag are explicit.
    constexpr char bridgeVertex[]="float4 main(uint i:SV_VertexID):SV_Position{return float4((i&1u)?1.0:-1.0,(i&2u)?-1.0:1.0,0.0,1.0);}";
    constexpr char bridgePixel[]="Texture2D<float4> InputColor:register(t0);Texture3D<float4> ColorLut:register(t1);SamplerState LinearFilter:register(s1);float4 main(float4 p:SV_Position):SV_Target{float4 c=InputColor.Load(int3(int2(p.xy),0));return float4(ColorLut.SampleLevel(LinearFilter,c.rgb*(31.0/32.0)+(0.5/32.0),0.0).rgb,c.a);}";
    ComPtr<ID3DBlob> bridgeVCode,bridgePCode;
    ComPtr<ID3D11VertexShader> bridgeVS;ComPtr<ID3D11PixelShader> bridgePS;
    auto compileBridge=[&](const char* shader,size_t length,const char* profile,ID3DBlob** code){
        ComPtr<ID3DBlob> errors;
        const HRESULT hr=D3DCompile(shader,length,nullptr,nullptr,nullptr,"main",profile,0,0,code,errors.GetAddressOf());
        if(FAILED(hr))std::fprintf(stderr,"bridge compile %s hr=%08lx %s\n",profile,static_cast<unsigned long>(hr),
            errors?static_cast<const char*>(errors->GetBufferPointer()):"");
        return SUCCEEDED(hr);
    };
    if(!compileBridge(bridgeVertex,sizeof(bridgeVertex)-1,"vs_5_0",bridgeVCode.GetAddressOf())||
       !compileBridge(bridgePixel,sizeof(bridgePixel)-1,"ps_5_0",bridgePCode.GetAddressOf())||
       FAILED(device->CreateVertexShader(bridgeVCode->GetBufferPointer(),bridgeVCode->GetBufferSize(),nullptr,bridgeVS.GetAddressOf()))||
       FAILED(device->CreatePixelShader(bridgePCode->GetBufferPointer(),bridgePCode->GetBufferSize(),nullptr,bridgePS.GetAddressOf())))return 1708;
    // Explicit fixture state, independent of WARP defaults and previous
    // tests. This still passes the identical live classification guards.
    D3D11_RASTERIZER_DESC rs{};rs.FillMode=D3D11_FILL_SOLID;rs.CullMode=D3D11_CULL_NONE;rs.DepthClipEnable=TRUE;
    D3D11_DEPTH_STENCIL_DESC ds{};ds.DepthEnable=FALSE;ds.DepthWriteMask=D3D11_DEPTH_WRITE_MASK_ZERO;ds.DepthFunc=D3D11_COMPARISON_ALWAYS;
    ComPtr<ID3D11RasterizerState> bridgeRaster;ComPtr<ID3D11DepthStencilState> bridgeDepth;
    if(FAILED(device->CreateRasterizerState(&rs,bridgeRaster.GetAddressOf()))||
       FAILED(device->CreateDepthStencilState(&ds,bridgeDepth.GetAddressOf())))return 1717;
    ctx->RSSetState(bridgeRaster.Get());ctx->OMSetDepthStencilState(bridgeDepth.Get(),0);
    ctx->OMSetBlendState(nullptr,nullptr,0xffffffffu);ctx->IASetInputLayout(nullptr);
    auto dstReadDesc=fp16Desc;dstReadDesc.Usage=D3D11_USAGE_STAGING;dstReadDesc.BindFlags=0;dstReadDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    auto srcReadDesc=sourceDesc;srcReadDesc.Usage=D3D11_USAGE_STAGING;srcReadDesc.BindFlags=0;srcReadDesc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> dstRead,srcRead;
    if(FAILED(device->CreateTexture2D(&dstReadDesc,nullptr,dstRead.GetAddressOf()))||
       FAILED(device->CreateTexture2D(&srcReadDesc,nullptr,srcRead.GetAddressOf())))return 1709;
    ctx->VSSetShader(bridgeVS.Get(),nullptr,0);ctx->PSSetShader(bridgePS.Get(),nullptr,0);
    fc4native::NativeGeometryWarmup consecutive;consecutive.presentPrototype(true,false,false);
    unsigned joinedFrames=0;
    using fc4native::prototypeDxgiDrawShape;
    if(!prototypeDxgiDrawShape(FC4DrawDirect,4,0,1,0)||
       !prototypeDxgiDrawShape(FC4DrawInstanced,4,0,1,0)||
       prototypeDxgiDrawShape(FC4DrawInstanced,4,0,0,0)||
       prototypeDxgiDrawShape(FC4DrawInstanced,4,0,2,0)||
       prototypeDxgiDrawShape(FC4DrawInstanced,4,0,1,1)||
       prototypeDxgiDrawShape(FC4DrawInstanced,4,1,1,0)||
       prototypeDxgiDrawShape(FC4DrawInstanced,3,0,1,0)||
       prototypeDxgiDrawShape(FC4DrawIndexed,4,0,1,0)||
       prototypeDxgiDrawShape(FC4DrawIndexedInstanced,4,0,1,0)||
       prototypeDxgiDrawShape(FC4DrawUnknown,4,0,1,0))return 1720;
    // Exercise exact active viewport, dormant extra viewport, legal
    // degenerate depth range, and integer-aligned containing viewport.
    // PS uses absolute screen coordinates, so all four cover the same pixels.
    auto covering=bridgeVp;covering.TopLeftX=-8;covering.TopLeftY=-4;
    covering.Width+=16;covering.Height+=8;
    auto reduced=bridgeVp;reduced.Width-=1;
    auto shifted=bridgeVp;shifted.TopLeftX=1;
    auto fractional=bridgeVp;fractional.TopLeftX=-.25f;fractional.Width+=1;
    auto badDepth=bridgeVp;badDepth.MinDepth=.9f;badDepth.MaxDepth=.1f;
    using fc4native::prototypeDxgiViewport;
    if(!prototypeDxgiViewport(bridgeVp,1,128,72)||!prototypeDxgiViewport(covering,2,128,72)||
       prototypeDxgiViewport(reduced,1,128,72)||prototypeDxgiViewport(shifted,1,128,72)||
       prototypeDxgiViewport(fractional,1,128,72)||prototypeDxgiViewport(badDepth,1,128,72)||
       prototypeDxgiViewport(bridgeVp,0,128,72)||prototypeDxgiViewport(bridgeVp,17,128,72))return 1722;
    std::vector<unsigned char> sourceBytes(size_t(sourceDesc.Width)*sourceDesc.Height*4);
    for(unsigned frame=0;frame<600;++frame){
        D3D11_VIEWPORT activeViews[]{(frame&8u)?covering:bridgeVp,{0,0,1,1,0,1}};
        if(frame&4u)activeViews[0].MinDepth=activeViews[0].MaxDepth=.5f;
        ctx->RSSetViewports((frame&16u)?2u:1u,activeViews);
        // Upload exact BGRA bytes, not a floating-point Clear conversion.
        // Alternate alpha to prove the source belongs to this frame.
        const unsigned char alpha=frame&1u?255:0;
        for(size_t i=0;i<sourceBytes.size();i+=4){
            sourceBytes[i]=255;sourceBytes[i+1]=128;sourceBytes[i+2]=64;sourceBytes[i+3]=alpha;
        }
        const float zero[]{0,0,0,0};
        ID3D11ShaderResourceView* empty[2]{};
        ctx->PSSetShaderResources(0,2,empty);
        ctx->UpdateSubresource(bridgeSource.Get(),0,nullptr,sourceBytes.data(),sourceDesc.Width*4,0);
        ctx->ClearRenderTargetView(fp16View.Get(),zero);
        ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
        ctx->PSSetShaderResources(0,2,bridgeInputs);
        consecutive.noteExperimentalSubmission(true);consecutive.notePrototypeComposeAttempt();
        unsigned reason=0;
        if(fc4native::prototypePresentDxgiBindings(ctx.Get(),bridgeSource.Get(),fp16.Get(),
            sourceDesc.Width,sourceDesc.Height,4,0,DXGI_USAGE_SHADER_INPUT|DXGI_USAGE_RENDER_TARGET_OUTPUT|DXGI_USAGE_BACK_BUFFER,&reason)!=Bridge::joined){
            std::fprintf(stderr,"bridge frame=%u classification reason=%u\n",frame,reason);return 1710;
        }
        fc4native::PrototypePresentTailWitness witness;
        witness.observe(fc4native::PrototypePresentTailWitness::nativeDxgi,fc4native::PrototypePresentTailWitness::opDraw);
        // 300 direct and 300 single-instance draws; both modes see both
        // source alpha values, with the same per-frame pixel assertions.
        const auto kind=(frame&2u)?FC4DrawInstanced:FC4DrawDirect;
        if(!prototypeDxgiDrawShape(kind,4,0,1,0))return 1721;
        if(kind==FC4DrawInstanced)ctx->DrawInstanced(4,1,0,0);
        else ctx->Draw(4,0);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        ctx->CopyResource(dstRead.Get(),fp16.Get());
        D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(ctx->Map(dstRead.Get(),0,D3D11_MAP_READ,0,&map)))return 1711;
        const unsigned short expected[]{0x3800,0x3400,0x3c00,static_cast<unsigned short>(frame&1u?0x3c00:0)};
        const auto* first=static_cast<const unsigned short*>(map.pData);
        const auto* last=reinterpret_cast<const unsigned short*>(static_cast<const unsigned char*>(map.pData)+(dstReadDesc.Height-1)*map.RowPitch)+(dstReadDesc.Width-1)*4;
        const bool pixelsOk=std::memcmp(first,expected,sizeof(expected))==0&&std::memcmp(last,expected,sizeof(expected))==0;
        if(!pixelsOk)std::fprintf(stderr,"bridge frame=%u FP16 first=%04x,%04x,%04x,%04x last=%04x,%04x,%04x,%04x expected=%04x,%04x,%04x,%04x\n",
            frame,unsigned(first[0]),unsigned(first[1]),unsigned(first[2]),unsigned(first[3]),
            unsigned(last[0]),unsigned(last[1]),unsigned(last[2]),unsigned(last[3]),
            unsigned(expected[0]),unsigned(expected[1]),unsigned(expected[2]),unsigned(expected[3]));
        ctx->Unmap(dstRead.Get(),0);if(!pixelsOk)return 1712;
        // Full source pixels are not rewritten by the downstream pass.
        if(frame==0||frame==599){
            ctx->PSSetShaderResources(0,2,empty);ctx->CopyResource(srcRead.Get(),bridgeSource.Get());
            if(FAILED(ctx->Map(srcRead.Get(),0,D3D11_MAP_READ,0,&map)))return 1713;
            const auto* bytes=static_cast<const unsigned char*>(map.pData);
            const bool sourceOk=bytes[0]==255&&bytes[1]==128&&bytes[2]==64&&bytes[3]==(frame&1u?255:0);
            if(!sourceOk)std::fprintf(stderr,"bridge frame=%u source BGRA=%u,%u,%u,%u\n",frame,unsigned(bytes[0]),unsigned(bytes[1]),unsigned(bytes[2]),unsigned(bytes[3]));
            ctx->Unmap(srcRead.Get(),0);if(!sourceOk)return 1714;
        }
        consecutive.presentPrototype(true,witness.safe(),true);
        if(!consecutive.armed()||consecutive.experimentalFailed())return 1715;
        ++joinedFrames;
    }
    if(joinedFrames!=600)return 1716;
    // The live classifier must still reject incomplete active viewport
    // even when a second full viewport exists; only index zero is used.
    D3D11_VIEWPORT partialViews[]{reduced,bridgeVp};
    ctx->OMSetRenderTargets(1,&fp16Target,nullptr);
    ctx->PSSetShaderResources(0,2,bridgeInputs);
    ctx->RSSetViewports(2,partialViews);
    unsigned rejectedReason=0;
    if(fc4native::prototypePresentDxgiBindings(ctx.Get(),bridgeSource.Get(),fp16.Get(),
        sourceDesc.Width,sourceDesc.Height,4,0,DXGI_USAGE_SHADER_INPUT|DXGI_USAGE_RENDER_TARGET_OUTPUT|DXGI_USAGE_BACK_BUFFER,
        &rejectedReason)!=Bridge::rejected||rejectedReason!=9)return 1723;
    std::puts("WARP synthetic DXGI consumer: 600 consecutive pixel-verified draws");
    ctx->ClearState();
    return 0;
}
int main(int argc,char** argv){
    if(argc!=1&&(argc!=2||std::strcmp(argv[1],"dxgi-pixels")!=0))return 2;
    const bool pixels=argc==2;
    const int result=pixels?runDxgiPixels():run();
    if(result)std::fprintf(stderr,"%s failure code=%d\n",pixels?"native_warp_dxgi_pixels":"native_warp_hooks",result);
    return result;
}
