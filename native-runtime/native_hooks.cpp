#include "native_hooks.hpp"
#include "gate.hpp"
#include "txaa_usage.hpp"
#include "txaa_call_trace.hpp"
#include "candidate_usage.hpp"
#include "dense_shader_index.hpp"
#include "paged_shader_rows.hpp"
#include "startup_trace.hpp"
#include "private_trial_progress.hpp"
#include "callback_timing.hpp"
#include "private_raster_trace.hpp"
#include "private_permissive_policy.hpp"
#include "startup_identity.hpp"
#include "temporal_registry.hpp"
#include "reflection.hpp"
#include "sampled_view.hpp"
#include "single_viewport.hpp"
#include "hdr_dxgi.hpp"
#include "constant_capture.hpp"
#include "camera_capture.hpp"
#include "geometry_stage_links.hpp"
#include "native_upload_mirror.hpp"
#include "native_active_queries.hpp"
#include "native_query_guard.hpp"
#include "native_draw_submission.hpp"
#include "native_geometry_frame.hpp"
#include "fps_overlay.hpp"
#include "spatial_preview.hpp"
#include "pass_trace.hpp"
#include "frame_surface_probe.hpp"
#include "native_publication_gate.hpp"
#include "deferred_native_activation.hpp"
#include "private_terminal_passthrough.hpp"
#include "../src/render_geometry.hpp"
#include <cstring>
#include <MinHook.h>
#include <d3d11_1.h>
#include <dxgi1_4.h>
#include <bcrypt.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
#include <string>
#include <vector>
#include <cstdio>
#include <intrin.h>
#include <climits>
#include <cmath>
#include <chrono>
using Microsoft::WRL::ComPtr;
namespace {
fc4native::StartupTrace trace;
fc4native::StartupIdentityTrace startupIdentity;
void note(unsigned id,const char* label,HRESULT hr=S_OK) noexcept {trace.event(L".hooks.log",id,label,hr);}
using Create = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11PixelShader**);
using Bind = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11PixelShader*,ID3D11ClassInstance* const*,UINT);
using Draw = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT);
using Indexed = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,INT);
using Instanced = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,UINT,UINT);
using IndexedInstanced = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,UINT,INT,UINT);
Create origCreate{}; Bind origBind{}; Draw origDraw{}; Indexed origIndexed{};
Instanced origInstanced{};IndexedInstanced origIndexedInstanced{};
using AutoDraw=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*);
using IndirectDraw=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Buffer*,UINT);
AutoDraw origDrawAuto{};IndirectDraw origIndexedIndirect{},origIndirect{};
using CreateCompute = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11ComputeShader**);
using Dispatch = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,UINT,UINT,UINT);
CreateCompute origCompute{};Dispatch origDispatch{};
using CreateVertex = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11VertexShader**);
CreateVertex origVertex{};
using CreateGeometry = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11GeometryShader**);
CreateGeometry origGeometry{};
using CreateDomain = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11DomainShader**);
CreateDomain origDomain{};
using CreateHull = HRESULT (STDMETHODCALLTYPE*)(ID3D11Device*,const void*,SIZE_T,ID3D11ClassLinkage*,ID3D11HullShader**);
CreateHull origHull{};
using Resolve = void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,UINT,ID3D11Resource*,UINT,DXGI_FORMAT);
Resolve origResolve{};
using MapFn=HRESULT (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,UINT,D3D11_MAP,UINT,D3D11_MAPPED_SUBRESOURCE*);
using UnmapFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,UINT);
MapFn origMap{};UnmapFn origUnmap{};
using CopyRegionFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,UINT,UINT,UINT,UINT,ID3D11Resource*,UINT,const D3D11_BOX*);
using CopyResourceFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,ID3D11Resource*);
using UpdateFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Resource*,UINT,const D3D11_BOX*,const void*,UINT,UINT);
using ExecuteFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11CommandList*,BOOL);
CopyRegionFn origCopyRegion{};CopyResourceFn origCopyResource{};UpdateFn origUpdate{};ExecuteFn origExecute{};
using CopyRegion1Fn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11Resource*,UINT,UINT,UINT,UINT,ID3D11Resource*,UINT,const D3D11_BOX*,UINT);
using Update1Fn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11Resource*,UINT,const D3D11_BOX*,const void*,UINT,UINT,UINT);
using DiscardResourceFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11Resource*);
CopyRegion1Fn origCopyRegion1{};Update1Fn origUpdate1{};DiscardResourceFn origDiscardResource{};
using ClearRtvFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11RenderTargetView*,const FLOAT*);
using ClearDsvFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11DepthStencilView*,UINT,FLOAT,UINT8);
using ClearUavUintFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11UnorderedAccessView*,const UINT*);
using ClearUavFloatFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11UnorderedAccessView*,const FLOAT*);
using DispatchIndirectFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Buffer*,UINT);
using DiscardViewFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11View*);
using ClearViewFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11View*,const FLOAT*,const D3D11_RECT*,UINT);
using DiscardView1Fn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext1*,ID3D11View*,const D3D11_RECT*,UINT);
ClearRtvFn origClearRtv{};ClearUavUintFn origClearUavUint{};ClearUavFloatFn origClearUavFloat{};
DispatchIndirectFn origDispatchIndirect{};DiscardViewFn origDiscardView{};ClearViewFn origClearView{};DiscardView1Fn origDiscardView1{};
ClearDsvFn origClearDsv{};
using QueryBoundaryFn=void (STDMETHODCALLTYPE*)(ID3D11DeviceContext*,ID3D11Asynchronous*);
QueryBoundaryFn origBegin{},origEnd{};
fc4native::NativeActiveQueries nativeQueries;
constexpr unsigned nativeWriterHookCount=21;
constexpr unsigned nativeGeometryHookCount=3;
bool uploadCompareEnabled{},nativeUploadEnabled{},hdrQueryGuardEnabled{},queryObserverEnabled{};
fc4native::NativeUploadMirror nativeUploadMirror;
fc4native::MotionUpload112 motionUpload112;
fc4native::MotionUpload128 motionUpload128;
thread_local unsigned uploadNesting=0;
struct UploadScope {bool outer{uploadNesting++==0};~UploadScope(){--uploadNesting;}};
constexpr unsigned baseHookCount=9;
// Some driver implementations may forward one draw method to another.
// Observe the outer submission only, including across hook entry points.
thread_local bool insideDraw=false;
struct DrawScope {
    bool outer{!insideDraw};
    DrawScope() noexcept {insideDraw=true;}
    ~DrawScope(){if(outer)insideDraw=false;}
};
using CreateChain = HRESULT (STDMETHODCALLTYPE*)(IDXGIFactory*,IUnknown*,DXGI_SWAP_CHAIN_DESC*,IDXGISwapChain**);
CreateChain origChain{};
using Present = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT);
Present origPresent{};
using ResizeBuffers = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain*,UINT,UINT,UINT,DXGI_FORMAT,UINT);
ResizeBuffers origResizeBuffers{};
using ResizeBuffers1 = HRESULT (STDMETHODCALLTYPE*)(IDXGISwapChain3*,UINT,UINT,UINT,DXGI_FORMAT,UINT,const UINT*,IUnknown* const*);
ResizeBuffers1 origResizeBuffers1{};
FC4PresentSink presentSink{};
std::atomic<bool> presentWatching{false};bool presentAttempted{};
// Serialize chain publication and hook installation; no per-frame locking.
std::mutex adoptionMutex;
std::atomic<IDXGISwapChain*> publishedChain{nullptr};
bool multithreadedDevice{};
std::atomic<bool> discoverRender{false};
std::atomic<bool> discoverPublication{false};
std::atomic<DWORD> renderOwner{0};
std::atomic<bool> contextConflict{false};
std::atomic<UINT> generation{0};
thread_local UINT contextGeneration=0;
ComPtr<IDXGISwapChain> renderChain;
ComPtr<IDXGISwapChain> pendingChain;
UINT pendingPresents{},chainChanges{};
std::atomic<IDXGISwapChain*> selectedChain{nullptr};
DWORD owner{};
bool prePresentationTransferred{};
bool captureThread() noexcept {
    return GetCurrentThreadId()==(discoverRender.load()?renderOwner.load():owner);
}
IDXGISwapChain* captureChain() noexcept {
    return discoverRender.load()?selectedChain.load():publishedChain.load();
}
std::array<void*,baseHookCount+28+nativeGeometryHookCount> targets{}; unsigned installed{};
ComPtr<IDXGIFactory> watchedFactory;
ComPtr<IDXGISwapChain> watchedChain;
ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context;
struct Entry { ComPtr<ID3D11PixelShader> shader; fc4::TemporalSlots slots{}; int sampledDepthSlot{-1}; UINT kind{}; std::array<char,65> digest{}; };
std::array<Entry,128> entries{}; std::mutex mutex;
fc4native::CameraCapture cameraCapture;
fc4native::GeometryCameraRegistry geometryCameraRegistry;
fc4native::DomainCameraRegistry domainCameraRegistry;
fc4native::GeometryStageLinks geometryStageLinks;
fc4native::FrameSurfaceProbe surfaceProbe;
fc4native::FpsOverlay fpsOverlay;
fc4native::PresentIntervals presentIntervals;
fc4native::SpatialPreview spatialPreview;
bool spatialEnabled{},spatialArmed{};
UINT64 spatialDrawsBeforeCapture{};
// UI threads publish a preference only; all overlay/D3D state is render-owned.
std::atomic<UINT> fpsRequested{FC4FpsOff};
// Protected by adoptionMutex. Never reset on stop; no wrap/reuse.
UINT64 fpsRevision=0;
constexpr UINT64 maxFpsRevision=~UINT64{0};
HRESULT setFpsLocked(UINT mode) noexcept {
    if(mode==fpsRequested.load())return S_OK;
    if(fpsRevision==maxFpsRevision)return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    ++fpsRevision;fpsRequested.store(mode);return S_OK;
}
UINT fpsApplied=FC4FpsOff;
constexpr UINT64 fpsStatus(UINT mode,HRESULT result) noexcept {
    return (static_cast<UINT64>(mode)<<32)|static_cast<UINT>(result);
}
std::atomic<UINT64> fpsLast{fpsStatus(FC4FpsOff,E_PENDING)};
thread_local bool overlayInternal=false;
// Stack-local witness, installed only across the owner's original Present.
// Nested calls on this thread can invalidate but never renew it.
thread_local fc4native::NativeTemporalCallWitness* presentMutationWitness=nullptr;
using PresentTail=fc4native::PrototypePresentTailWitness;
thread_local PresentTail* presentTailWitness=nullptr;
thread_local fc4native::ScopedPresentBackbuffer* presentComposedHold=nullptr; // stack owner across original Present
void notePresentMutation(ID3D11DeviceContext* c,unsigned kind=PresentTail::other,unsigned operation=PresentTail::opUnknown) noexcept {
    if(presentMutationWitness&&!overlayInternal&&c==context.Get()){
        presentMutationWitness->observe(false);
        if(presentTailWitness)presentTailWitness->observe(kind,operation);
    }
}
// Separate bounded registry: TXAA diagnostic shaders do not consume temporal
// candidate slots. Retain identities to avoid pointer reuse false matches.
struct TxaaEntry {ComPtr<ID3D11PixelShader> shader;int mode{-1};};
std::array<TxaaEntry,128> txaaEntries{};
std::array<UINT,12> txaaCreated{};
UINT txaaDropped{};
fc4native::TxaaUsage txaaUsage;
ID3D11PixelShader* txaaBound{};
fc4native::TxaaCallTrace txaaCallTrace;
ID3D11PixelShader* txaaTraceBound{};
int txaaTraceMode=-1;
int txaaModeFor(ID3D11PixelShader* shader) noexcept {
    if(!shader)return -1;
    std::lock_guard<std::mutex> lock(mutex);
    for(const auto& e:txaaEntries)if(e.shader.Get()==shader)return e.mode;
    return -1;
}
void selectTxaa(ID3D11PixelShader* shader) noexcept {
    txaaBound=nullptr;
    if(!txaaUsage.canBind())return;
    const int mode=txaaModeFor(shader);
    txaaUsage.bind(mode);
    if(mode>=0)txaaBound=shader;
}
// Independent exact-digest registry for audited motion/depth/SMAA candidates.
// Bounded open addressing; no raw addresses in reports and no resource retention.
struct CandidateEntry {ComPtr<ID3D11PixelShader> shader;int index{-1};};
std::array<CandidateEntry,256> candidateEntries{};
std::array<UINT,fc4native::candidateDigests.size()> candidateCreated{};
UINT candidateDropped{};
fc4native::CandidateUsage candidateUsage;
ID3D11PixelShader* candidateBound{};
std::size_t candidateBucket(ID3D11PixelShader* p) noexcept {
    return (reinterpret_cast<std::uintptr_t>(p)>>4)&(candidateEntries.size()-1);
}
// Caller holds mutex.
bool registerCandidate(ID3D11PixelShader* shader,int index) noexcept {
    const auto start=candidateBucket(shader);
    for(std::size_t i=0;i<candidateEntries.size();++i){
        auto& e=candidateEntries[(start+i)&(candidateEntries.size()-1)];
        if(e.shader.Get()==shader)return e.index==index;
        if(!e.shader){e.shader=shader;e.index=index;return true;}
    }
    return false;
}
int candidateIndexFor(ID3D11PixelShader* shader) noexcept {
    if(!shader)return -1;
    std::lock_guard<std::mutex> lock(mutex);
    const auto start=candidateBucket(shader);
    for(std::size_t i=0;i<candidateEntries.size();++i){
        const auto& e=candidateEntries[(start+i)&(candidateEntries.size()-1)];
        if(!e.shader)return -1;
        if(e.shader.Get()==shader)return e.index;
    }
    return -1;
}
void selectCandidate(ID3D11PixelShader* shader) noexcept {
    candidateBound=nullptr;candidateUsage.cancel();
    if(!candidateUsage.canBind())return;
    const int index=candidateIndexFor(shader);
    candidateUsage.bind(index);
    if(index>=0)candidateBound=shader;
}
// Compute discovery is independent of the pixel registry. Keep only bounded
// shader identities and metadata, never texture references or bytecode.
struct ComputeEntry {
    ComPtr<ID3D11ComputeShader> shader;
    std::array<char,65> digest{};
    UINT bytes{},dispatches{};
    int depthSlot{-1},uavSlot{-1};
    FC4TargetInfo depth{},output{};
    UINT groups[3]{},threads[3]{};
    FC4TargetInfo boundSrvs[16]{},boundUavs[8]{};
};
std::array<ComputeEntry,1024> computeEntries{};
fc4native::DenseShaderIndex<computeEntries.size()> computeIndex;
// Caller holds mutex (or confirmed hook quiescence at reset).
std::uintptr_t computeKeyAt(std::size_t i) noexcept {
    return reinterpret_cast<std::uintptr_t>(computeEntries[i].shader.Get());
}
std::size_t computeRow(ID3D11ComputeShader* shader) noexcept {
    return computeIndex.find(reinterpret_cast<std::uintptr_t>(shader),computeKeyAt);
}
UINT computeCount{},computeDropped{},computeCreated{},computeHashFailed{};
UINT computeSubmissions{},computeUnknown{};
constexpr UINT computeBudget=100000;
// Render-owner-only, bounded window of compute candidates. Retain canonical
// identity only for single-subresource textures until the next Present/pause.
struct Producer {
    ComPtr<IUnknown> output,depth;
    std::array<char,65> digest{};
    UINT64 ordinal{};
    FC4TargetInfo depthInfo{},motionInfo{},outputInfo{};
};
std::array<Producer,16> producers{};
UINT producerCursor{};
std::array<Producer,16> pixelProducers{};
UINT pixelProducerCursor{};
struct PixelPrepass {
    ComPtr<ID3D11PixelShader> shader;
    std::array<char,65> digest{};
    int depth{-1},motion{-1};
};
std::array<PixelPrepass,16> pixelPrepasses{};
PixelPrepass prepassBound;
bool prepassPending{};
void selectPrepass(ID3D11PixelShader* shader) noexcept {
    prepassBound={};prepassPending=false;
    if(!shader)return;
    std::lock_guard<std::mutex> lock(mutex);
    for(const auto& e:pixelPrepasses)if(e.shader.Get()==shader){
        prepassBound=e;prepassPending=true;break;
    }
}
UINT64 commandOrdinal{};
struct PendingOutput {ComPtr<IUnknown> identity;UINT64 ordinal{};FC4TargetInfo target{};UINT remaining{};};
PendingOutput pendingOutput;
std::array<FC4ConsumerLink,32> consumerLinks{};
UINT consumerCount{};
// Exact shader identity for a later unknown consumer, independently of the
// temporal registry. Bounded retained shader identities prevent pointer reuse.
struct PixelIdentity {
    ComPtr<ID3D11PixelShader> shader;std::array<char,65> digest{};
    FC4ActivePixelRow usage{};
    bool coverageOnly{},projectionMaterial{},materialCameraB0{},materialCompensatedXY{};
    UINT nativeChromaBytes{};
    fc4native::MaterialReflectionRefusal materialRefusal=fc4native::MaterialReflectionRefusal::unavailable;
    unsigned colorSlots=fc4native::unknownPixelColorSlots;
};
constexpr UINT activePixelBudget=100000;
UINT activePixelDraws{},activePixelUnknown{},activePixelNull{};
constexpr std::size_t pixelIdentityCapacity=4096;
fc4native::PagedShaderRows<PixelIdentity,pixelIdentityCapacity> pixelIdentities;
std::uintptr_t pixelKey(const PixelIdentity& e) noexcept {return reinterpret_cast<std::uintptr_t>(e.shader.Get());}
void registerPixelIdentity(ID3D11PixelShader* shader,const std::array<char,65>& digest,bool coverageOnly,unsigned colorSlots,bool projectionMaterial,bool materialCameraB0,bool materialCompensatedXY,fc4native::MaterialReflectionRefusal materialRefusal,UINT nativeChromaBytes) noexcept {
    // Caller holds mutex. Allocation is confined to successful shader creation.
    pixelIdentities.add(reinterpret_cast<std::uintptr_t>(shader),pixelKey,[&](PixelIdentity& e) noexcept {
        e.shader=shader;e.digest=digest;e.coverageOnly=coverageOnly;e.colorSlots=colorSlots;
        e.projectionMaterial=projectionMaterial;e.materialCameraB0=materialCameraB0;
        e.materialCompensatedXY=materialCompensatedXY;e.materialRefusal=materialRefusal;e.nativeChromaBytes=nativeChromaBytes;
        std::memcpy(e.usage.sha256,digest.data(),65);
    });
}
std::array<char,65> pixelDigest(ID3D11PixelShader* shader,bool* coverageOnly=nullptr,bool* projectionMaterial=nullptr,bool* materialCameraB0=nullptr,bool* materialCompensatedXY=nullptr,fc4native::MaterialReflectionRefusal* materialRefusal=nullptr,UINT* nativeChromaBytes=nullptr,unsigned* colorSlots=nullptr) noexcept {
    if(coverageOnly)*coverageOnly=false;
    if(projectionMaterial)*projectionMaterial=false;
    if(materialCameraB0)*materialCameraB0=false;
    if(materialCompensatedXY)*materialCompensatedXY=false;
    if(materialRefusal)*materialRefusal=fc4native::MaterialReflectionRefusal::unavailable;
    if(nativeChromaBytes)*nativeChromaBytes=0;
    if(colorSlots)*colorSlots=fc4native::unknownPixelColorSlots;
    if(!shader)return {};
    std::lock_guard<std::mutex> lock(mutex);
    const auto* e=pixelIdentities.find(reinterpret_cast<std::uintptr_t>(shader),pixelKey);
    if(!e)return {};
    if(coverageOnly)*coverageOnly=e->coverageOnly;
    if(projectionMaterial)*projectionMaterial=e->projectionMaterial;
    if(materialCameraB0)*materialCameraB0=e->materialCameraB0;
    if(materialCompensatedXY)*materialCompensatedXY=e->materialCompensatedXY;
    if(materialRefusal)*materialRefusal=e->materialRefusal;
    if(nativeChromaBytes)*nativeChromaBytes=e->nativeChromaBytes;
    // All immutable reflection metadata is copied under the same lock.
    // No borrowed registry entry or mutable binding survives this lookup.
    if(colorSlots)*colorSlots=e->colorSlots;
    return e->digest;
}
unsigned pixelColorSlots(ID3D11PixelShader* shader) noexcept {
    if(!shader)return fc4native::unknownPixelColorSlots;
    std::lock_guard<std::mutex> lock(mutex);
    const auto* e=pixelIdentities.find(reinterpret_cast<std::uintptr_t>(shader),pixelKey);
    return e?e->colorSlots:fc4native::unknownPixelColorSlots;
}
fc4native::FrameSurfaceProbe liveDlaaRoute;
fc4native::NativePublicationGate livePublication;
fc4native::SpatialPreview privateSrPublisher;
bool privateSrAwaiting{},privateSrBlitSubmitted{};
fc4native::LatePublicationSelection latePublication;
fc4native::NativePublicationActivationOnce publicationActivation;
fc4native::DeferredNativeActivation deferredActivation;
fc4native::PrivateTerminalPassthrough privateTerminalPassthrough;
fc4native::StartupTrace privateTerminalTrace;
// Compile away the new hook fast path in ordinary/non-prototype builds.
bool privateTerminalBypass() noexcept {
    return fc4native::privatePrototypeLiveBuilt()&&privateTerminalPassthrough.bypass();
}
fc4native::DeferredActivationCensus deferredCensus;
fc4native::StartupTrace deferredCensusTrace;
std::atomic<bool> deferredShaderWatch{false},deferredForeignBoundary{false};
std::atomic<unsigned> deferredShaderCreates{0},deferredShaderInFlight{0};
unsigned deferredPriorCreates{};
bool deferredPending{}; // selected render owner only
struct DeferredShaderCreation {
    const bool tracked=deferredShaderWatch.load(std::memory_order_relaxed);
    DeferredShaderCreation() noexcept {if(tracked){deferredShaderInFlight.fetch_add(1);deferredShaderCreates.fetch_add(1);}}
    ~DeferredShaderCreation(){if(tracked)deferredShaderInFlight.fetch_sub(1);}
};
FC4NativePublicationActivation publicationActivationSink{};
fc4native::NativePublicationResizeGuard privateResizeGuard;
fc4native::StartupTrace privateTrialTrace,privateResizeTrace,privateFaultTrace;
// Sticky loss can occur after the last sampled progress record. Record it
// at the observed boundary, even before the private geometry attaches.
void noteObservedQueryLoss() noexcept {
    const auto mask=nativeQueries.lossMask();
    if(mask)privateFaultTrace.event(L".ngx-fault.log",0,"native_query_proof_lost",static_cast<HRESULT>(mask));
}
fc4native::NativeResizeFallbackWitness privateResizeWitness;
// Owner-only intervention entrypoints; diagnostic observation, not a GPU fence.
void notePrivateResizeTemporalAttempt() noexcept {
    if(!privateResizeGuard.suspended())return;
    privateResizeTrace.event(L".ngx-resize.log",2,"native_resize_temporal_attempt_after_suspend",S_FALSE);
    if(captureThread())privateResizeWitness.temporalAttempt();
}
fc4native::StartupTrace privateMaterialTrace;
fc4native::PrivatePreflightRefusals privatePreflightRefusals;
fc4native::PrivateRasterRefusals privateRasterRefusals;
fc4native::PrivateRasterCensus privateRasterCensus;
fc4native::PrivateRasterCensus privateStructuralCensus;
fc4native::PrivateDepthUsage privateDepthUsage;
fc4native::PrivateDepthUsage::Report stallDepthUsage{};
fc4native::PrivateCoverageStall privateCoverageStall;
fc4native::PrivateDepthUsage::Report coverageStallFirstDepth{};
fc4native::StartupTrace privateStallTrace,privatePresentCallerTrace;
std::atomic<bool> legacyThreadCallerSeen{},legacyChainCallerSeen{};
void noteLegacyPresentCaller(const void* pc,unsigned id)noexcept{
    MEMORY_BASIC_INFORMATION memory{};wchar_t path[1024]{};
    char name[96]="unknown";
    if(pc&&VirtualQuery(pc,&memory,sizeof(memory))==sizeof(memory)&&memory.Type==MEM_IMAGE&&memory.AllocationBase){
        const auto n=GetModuleFileNameW(static_cast<HMODULE>(memory.AllocationBase),path,1024);
        if(n&&n<1024){
            const wchar_t* basename=path;for(DWORD i=0;i<n;++i)if(path[i]==L'\\'||path[i]==L'/')basename=path+i+1;
            size_t i=0;for(;basename[i]&&i<sizeof(name)-1;++i){
                const auto ch=basename[i];
                name[i]=((ch>=L'a'&&ch<=L'z')||(ch>=L'A'&&ch<=L'Z')||(ch>=L'0'&&ch<=L'9')||ch==L'.'||ch==L'_'||ch==L'-')?static_cast<char>(ch):'_';
            }
            name[i]=0;
        }
    }
    char label[128]{};std::snprintf(label,sizeof(label),"legacy_%s_caller_%s",id?"chain":"thread",name);
    privatePresentCallerTrace.event(L".ngx-present-callers.log",id,label,S_FALSE);
}
std::atomic<UINT64> trialOwnerMismatch{},trialChainMismatch{},trialLegacyThreadMismatch{},trialLegacyChainMismatch{};
UINT64 previousMainDraw{},noMainDrawPresents{}; // selected owner only
bool sceneDrawPreviouslySeen{};
fc4native::PrivateTrialProgress trialProgress;
using TS=fc4native::TrialStep;
void trialHit(TS step) noexcept {if(publicationActivationSink)trialProgress.hit(step);}
bool privateTrialComposed{},privateTrialEvaluated{}; // selected render owner only
bool privateCoverageOnly{},privateJitterOnly{},privatePermissiveDiagnostic{}; // immutable for the selected combined route
fc4native::StartupTrace privateDiagnosticTrace,privateDiagnosticWarmupTrace,privatePrototypeRetryTrace,privateLateDepthTrace,privatePostComposeTrace,privateRouteTrace;
bool privateRasterSurvey() noexcept {return privateCoverageOnly||privatePermissiveDiagnostic;}
// Private qualification only; QPC around one callback in 128 per phase.
// Submission measurements include the synchronous original Draw when issued.
fc4native::CallbackTiming callbackTiming[2]{};
fc4native::StartupTrace callbackTimingTrace;
LONGLONG callbackTimingFrequency{};
struct CallbackTimer {
    fc4native::CallbackTiming* stats{};
    LARGE_INTEGER start{};
    bool selected{},valid{};
    explicit CallbackTimer(bool submit) noexcept {
        if(!callbackTimingFrequency)return;
        stats=&callbackTiming[submit?1:0];selected=stats->begin();
        if(selected)valid=QueryPerformanceCounter(&start)!=FALSE;
    }
    void finish(bool accepted) noexcept {
        if(!selected)return;
        LARGE_INTEGER end{};
        const bool ok=valid&&QueryPerformanceCounter(&end)&&start.QuadPart>=0&&end.QuadPart>=start.QuadPart;
        stats->finish(ok,ok?static_cast<UINT64>(end.QuadPart-start.QuadPart):0,accepted);
    }
};
void snapshotCallbackTiming(UINT64 presents) noexcept {
    // First 8 milestones, 2 lines each. No disk access in the timed scope.
    if(!callbackTimingFrequency||!presents||presents%600||presents>4800)return;
    for(unsigned i=0;i<2;++i){
        const auto& s=callbackTiming[i];
        char label[208]{};
        const int n=std::snprintf(label,sizeof(label),
            "callback phase=%s present=%llu hz=%llu calls=%llu samples=%llu rejected=%llu invalid=%llu ticks=%llu peak=%llu",
            i?"submit":"preflight",static_cast<unsigned long long>(presents),
            static_cast<unsigned long long>(callbackTimingFrequency),static_cast<unsigned long long>(s.calls),
            static_cast<unsigned long long>(s.samples),static_cast<unsigned long long>(s.rejected),
            static_cast<unsigned long long>(s.invalid),static_cast<unsigned long long>(s.ticks),
            static_cast<unsigned long long>(s.peak));
        if(n>0&&n<int(sizeof(label)))callbackTimingTrace.event(L".ngx-callback-time.log",
            static_cast<unsigned>((presents/600-1)*2+i),label);
    }
}
fc4native::NativeJitterOnlyGate privateJitterGate;
UINT64 priorJitterOk{},priorJitterRejected{}; // selected owner, per logical Present
bool privateNoEvaluation() noexcept;
bool sharedRasterDiscovery{}; // fixed at private activation registration
std::atomic<bool> liveDlaaActive{false};
IDXGISwapChain* liveDlaaChain{}; // borrowed; selected chain retains ownership
std::atomic<bool> geometryActive{false};
FC4NativeGeometryCallbacks geometryCallbacks{};
IDXGISwapChain* geometryChain{};
UINT geometryWidth{},geometryHeight{},geometryOutputWidth{},geometryOutputHeight{};
UINT64 geometryInterval{1};
bool geometryReady{},geometryFault{}; // render owner only
bool combinedGeometry{};
FC4NativeCombinedGeometry combinedCallbacks{};
fc4native::NativeGeometryFrame geometryFrame;
fc4native::NativeMainDepthSelection mainDepthSelection;
fc4native::NativeGeometryWarmup geometryWarmup;
bool privateNoEvaluation() noexcept {return privateCoverageOnly||privateJitterOnly||geometryWarmup.experimentalFailed();}
fc4native::NativeSceneWriterLedger sceneWriters;
fc4native::ComposeFrameClock composeClock;
fc4native::PassTrace passTrace,discoveryTrace,lateTrace;
fc4native::VertexIdentityRegistry blitVertices;
bool lateAnchor{};UINT lateInspections{};
UINT discoveryPixelInspections{};
bool discoveryTraceEnabled{},publicationTraceOnly{};
bool publicationBoundaryValid=true; // capture owner only
UINT publicationInterruptedBoundaries{}; // bounded by saturation, owner only
void clearProducers() noexcept {
    publicationBoundaryValid=true;
    passTrace.boundary();discoveryTrace.boundary();lateTrace.boundary();lateAnchor=false;spatialPreview.boundary();surfaceProbe.boundary();
    for(auto& p:producers)p={};
    producerCursor=0;for(auto& p:pixelProducers)p={};pixelProducerCursor=0;pendingOutput={};
}
// Retained identities must never include a swapchain buffer. A transient
// consumer destination can still be inspected, including the real backbuffer.
template<class View> ComPtr<IUnknown> wholeTextureIdentity(View* view,bool retain=true) noexcept {
    ComPtr<IUnknown> identity;
    if(!view)return identity;
    ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if(!resource||FAILED(resource.As(&texture)))return identity;
    D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
    if(d.MipLevels!=1||d.ArraySize!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality!=0)return identity;
    if(retain){
        ComPtr<IDXGIResource> dxgi;DXGI_USAGE usage=0;
        if(FAILED(resource.As(&dxgi))||FAILED(dxgi->GetUsage(&usage))||(usage&DXGI_USAGE_BACK_BUFFER))return identity;
    }
    resource.As(&identity);return identity;
}
void rememberProducer(Producer p) noexcept {
    if(!p.output||!p.depth||p.output.Get()==p.depth.Get())return;
    for(auto& prior:producers)if(prior.output.Get()==p.output.Get()){prior=std::move(p);return;}
    producers[producerCursor++%producers.size()]=std::move(p);
}
struct InventoryRow {std::array<char,65> sha{};UINT kind{},bytes{};};
std::array<InventoryRow,4096> inventory{};
UINT inventoryCount{},inventoryDropped{};
enum Counter {signatureCreated,reflectionCreated,registryFull,hashed,bindsImmediate,bindsOther,bindsSelected,bindsMatched,drawsImmediate,drawsOther,drawsSelected,drawsCandidate,shaderChanged,observations,drawInstancedSelected,drawIndexedInstancedSelected,counterCount};
std::array<std::atomic<UINT>,counterCount> counters{};
void incrementCounter(Counter i) noexcept {counters[i].fetch_add(1,std::memory_order_relaxed);}
std::atomic<UINT> created{0}; std::atomic<bool> active{false};
FC4Sink sink{}; fc4native::Gate gate; Entry bound; bool observationEnabled=true;
bool initialized{};
// Immutable during an attached, quiescent host lifetime. No diagnostic hooks
// or shader registration are installed in this presentation-only session.
bool presentationOnly{};
// One provider for the quiescent hook lifetime; BCryptHash creates its own hash state.
BCRYPT_ALG_HANDLE shaProvider{};
UINT64 selectedDrawOrdinal{}; // render owner only, includes unobserved direct draws
fc4native::ConstantCapture constantCapture,prepassConstants;
UINT64 prepassConstantOrdinal{};UINT prepassConstantBytes{};
constexpr char motionMatrixDigest[]="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7";
bool shaDigest(const void* bytes,SIZE_T size,std::array<char,65>& digest) noexcept {
    if (!shaProvider || !bytes || size<32 || size>16*1024*1024) return false;
    std::array<UCHAR,32> hash{};
    const auto result=BCryptHash(shaProvider,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<void*>(bytes)),static_cast<ULONG>(size),hash.data(),static_cast<ULONG>(hash.size()));
    if (result<0) return false;
    constexpr char digits[]="0123456789abcdef";
    for(size_t i=0;i<hash.size();++i){digest[i*2]=digits[hash[i]>>4];digest[i*2+1]=digits[hash[i]&15];}
    return true;
}
bool identify(const void* bytes,SIZE_T size,Entry& entry,fc4native::ShaderReflectionScope& reflection) noexcept {
    if(!shaDigest(bytes,size,entry.digest))return false;
    if(auto slots=fc4::findTemporalShader(std::string_view(entry.digest.data(),64))){
        entry.slots=*slots;entry.kind=FC4MatchSignature;return true;
    }
    if(auto slots=fc4::findPartialTemporalShader(std::string_view(entry.digest.data(),64))){
        entry.slots=*slots;entry.kind=FC4MatchSignature;return true;
    }
    if(reflectTemporalCandidate(bytes,size,entry.slots,&reflection)){entry.kind=FC4MatchReflection;return true;}
    return false;
}
HRESULT STDMETHODCALLTYPE hookCreateVertexShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11VertexShader** out) noexcept {
    if(privateTerminalBypass())return origVertex(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origVertex(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    if(!overlayInternal&&active.load()&&d==device.Get()&&SUCCEEDED(hr)&&out&&*out){
        fc4native::CameraLayout layout{};
        fc4native::ShaderReflectionScope reflection(bytes,size);
        const bool camera=fc4native::reflectCameraProjection(bytes,size,layout,&reflection);
        // Normal selected startup also needs the exact compose VS, even
        // when diagnostic observation is disabled. Retain no other new VS.
        std::array<char,65> digest{};
        if(shaDigest(bytes,size,digest)){
            if(camera)cameraCapture.registerShader(*out,layout,digest);
            if(nativeUploadEnabled&&!l){
                geometryStageLinks.addVertex(*out,bytes,size,fc4native::archivedTreeUpstream(std::string_view(digest.data(),64)),&reflection);
                if(camera){
                    constexpr auto patched=(std::uint64_t(15)<<44)|(std::uint64_t(1)<<53);
                    const auto& dependencies=layout.positionDependencies;
                    geometryStageLinks.addProjectionVertex(*out,bytes,size,
                        dependencies.available&&!(dependencies.otherOutputRows&patched),&reflection);
                }
            }
            if(discoveryTraceEnabled||publicationTraceOnly||nativeUploadEnabled||std::string_view(digest.data(),64)==fc4native::nativeComposeVertex)
                blitVertices.add(*out,digest,bytes,size,&reflection);
        }
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateGeometryShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11GeometryShader** out) noexcept {
    if(privateTerminalBypass())return origGeometry(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origGeometry(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    // Do not register CreateGeometryShaderWithStreamOutput or dynamic
    // class linkage. The native result and HRESULT are never altered.
    if(!overlayInternal&&active.load()&&nativeUploadEnabled&&d==device.Get()&&!l&&SUCCEEDED(hr)&&out&&*out){
        std::array<char,65> digest{};
        fc4native::ShaderReflectionScope reflection(bytes,size);
        geometryStageLinks.addViewportGeometry(*out,bytes,size,&reflection);
        if(shaDigest(bytes,size,digest)&&geometryCameraRegistry.registerShader(*out,bytes,size,digest,&reflection))
            geometryStageLinks.addGeometry(*out,bytes,size,&reflection);
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateHullShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11HullShader** out) noexcept {
    if(privateTerminalBypass())return origHull(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origHull(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    if(!overlayInternal&&active.load()&&nativeUploadEnabled&&d==device.Get()&&!l&&SUCCEEDED(hr)&&out&&*out){
        std::array<char,65> digest{};
        const bool treeHull=shaDigest(bytes,size,digest)&&fc4native::archivedTreeHull(std::string_view(digest.data(),64));
        geometryStageLinks.addHull(*out,bytes,size,treeHull);
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateDomainShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11DomainShader** out) noexcept {
    if(privateTerminalBypass())return origDomain(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origDomain(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    if(!overlayInternal&&active.load()&&nativeUploadEnabled&&d==device.Get()&&!l&&SUCCEEDED(hr)&&out&&*out){
        fc4native::ShaderReflectionScope reflection(bytes,size);
        geometryStageLinks.addViewportDomain(*out,bytes,size,&reflection);
        // Metadata only: intermediate DS with bounded upstream dependencies, not a raster camera.
        geometryStageLinks.addUpstreamDomain(*out,bytes,size,&reflection);
        std::array<char,65> digest{};
        if(shaDigest(bytes,size,digest)&&domainCameraRegistry.registerShader(*out,bytes,size,digest,&reflection))
            // Registration proved full DS output dependencies against the
            // actual projection patch; only now retain clip-distance linkage.
            geometryStageLinks.addDomain(*out,bytes,size,true,&reflection);
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE hookCreatePixelShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11PixelShader** out) noexcept {
    if(privateTerminalBypass())return origCreate(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origCreate(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    if (!overlayInternal && active.load() && d==device.Get() && SUCCEEDED(hr) && out && *out) {
        ++created;
        Entry candidate;
        fc4native::ShaderReflectionScope reflection(bytes,size);
        const bool matched=identify(bytes,size,candidate,reflection);
        if(matched){
            candidate.sampledDepthSlot=reflectDepthCandidate(bytes,size,&reflection);
            const auto& x=candidate.slots;
            for(int slot:{x.motion,x.motionHistory,x.color,x.colorHistory,x.accumulation})
                if(slot>=0&&slot==candidate.sampledDepthSlot)candidate.sampledDepthSlot=-2;
        }
        int preDepth=-1,preMotion=-1;
        constexpr char auditedPrepass[]="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7";
        // Explicit host can exercise reflection with synthetic shaders. Real
        // discovery accepts only the exact audited single-sample digest.
        const bool prepass=!matched&&candidate.digest[0]&&
            (!discoverRender.load()||std::string_view(candidate.digest.data(),64)==auditedPrepass)&&
            reflectPixelPrepass(bytes,size,preDepth,preMotion,&reflection);
        if(nativeUploadEnabled&&!l&&candidate.digest[0])geometryStageLinks.addPixel(*out,bytes,size,&reflection);
        const unsigned colorSlots=nativeUploadEnabled&&!l&&candidate.digest[0]?
            fc4native::reflectPixelColorSlots(bytes,size,&reflection):fc4native::unknownPixelColorSlots;
        bool materialCameraB0=false,materialCompensatedXY=false;
        auto materialRefusal=fc4native::MaterialReflectionRefusal::unavailable;
        const bool projectionMaterial=nativeUploadEnabled&&!l&&candidate.digest[0]&&fc4native::reflectProjectionMaterialPixel(bytes,size,&materialCameraB0,&materialCompensatedXY,&materialRefusal,std::string_view(candidate.digest.data(),64),&reflection);
        const UINT nativeChromaBytes=nativeUploadEnabled&&!l&&candidate.digest[0]&&!projectionMaterial&&
            materialRefusal==fc4native::MaterialReflectionRefusal::screenProof?
            fc4native::reflectPlainNativeChroma(bytes,size,&reflection):0u;
        const bool coverageOnly=nativeUploadEnabled&&!l&&candidate.digest[0]&&fc4native::reflectCoverageOnlyPixel(bytes,size,&reflection);
        std::lock_guard<std::mutex> lock(mutex);
        if(prepass)for(auto& e:pixelPrepasses){
            if(e.shader.Get()==*out)break;
            if(!e.shader){e.shader=*out;e.digest=candidate.digest;e.depth=preDepth;e.motion=preMotion;break;}
        }
        if(candidate.digest[0]){
            passTrace.reflect(bytes,size,candidate.digest,false,&reflection);
            registerPixelIdentity(*out,candidate.digest,coverageOnly,colorSlots,projectionMaterial||nativeChromaBytes!=0,materialCameraB0,materialCompensatedXY,
                nativeChromaBytes?fc4native::MaterialReflectionRefusal::none:materialRefusal,nativeChromaBytes);
            incrementCounter(hashed);
            if(inventoryCount<inventory.size())inventory[inventoryCount++]={candidate.digest,candidate.kind,static_cast<UINT>(size)};
            else ++inventoryDropped;
        }
        const int candidateIndex=fc4native::candidateIndexFromDigest(candidate.digest.data());
        if(candidateIndex>=0){
            ++candidateCreated[candidateIndex];
            if(!registerCandidate(*out,candidateIndex))++candidateDropped;
        }
        const int txaa=fc4native::txaaModeFromDigest(candidate.digest.data());
        if(txaa>=0){
            ++txaaCreated[txaa];
            bool registered=false;
            for(const auto& e:txaaEntries)if(e.shader.Get()==*out){registered=true;break;}
            if(!registered){
                for(auto& e:txaaEntries)if(!e.shader){e.shader=*out;e.mode=txaa;registered=true;break;}
                if(!registered)++txaaDropped;
            }
        }
        if(matched){
            incrementCounter(candidate.kind==FC4MatchSignature?signatureCreated:reflectionCreated);
            for(auto& e:entries) if(e.shader.Get()==*out)return hr;
            for(auto& e:entries) if(!e.shader){candidate.shader=*out;e=candidate;return hr;}
            incrementCounter(registryFull);
        }
    }
    return hr;
}
HRESULT STDMETHODCALLTYPE hookCreateComputeShader(ID3D11Device* d,const void* bytes,SIZE_T size,ID3D11ClassLinkage* l,ID3D11ComputeShader** out) noexcept {
    if(privateTerminalBypass())return origCompute(d,bytes,size,l,out);
    const DeferredShaderCreation deferredCreation;
    const auto hr=origCompute(d,bytes,size,l,out);
    if(privateTerminalBypass())return hr;
    if(!active.load()||d!=device.Get()||FAILED(hr)||!out||!*out)return hr;
    ComputeEntry row{};
    fc4native::ShaderReflectionScope reflection(bytes,size);
    const bool hashed=shaDigest(bytes,size,row.digest);
    if(hashed){row.bytes=static_cast<UINT>(size);reflectComputeCandidate(bytes,size,row.depthSlot,row.uavSlot,row.threads,&reflection);}
    std::lock_guard<std::mutex> lock(mutex);
    ++computeCreated;
    if(!hashed){++computeHashFailed;return hr;}
    passTrace.reflect(bytes,size,row.digest,true,&reflection);
    if(computeRow(*out)!=computeEntries.size())return hr;
    if(computeCount>=computeEntries.size()){++computeDropped;return hr;}
    row.shader=*out;computeEntries[computeCount]=std::move(row);
    if(!computeIndex.insert(computeKeyAt(computeCount),computeCount,computeKeyAt)){
        computeEntries[computeCount]={};++computeDropped;return hr;
    }
    ++computeCount;
    return hr;
}
bool onOwner(ID3D11DeviceContext* c) noexcept {
    if(!active.load()||c!=context.Get())return false;
    if(discoverRender.load()){
        contextGeneration=generation.load();
        const DWORD selected=renderOwner.load();
        if(!selected)return false;
        if(GetCurrentThreadId()==selected)return !contextConflict.load()&&!privateResizeGuard.suspended();
        if(!contextConflict.exchange(true))note(13,"context_used_by_second_thread",E_FAIL);
        return false;
    }
    if(GetCurrentThreadId()==owner)return !contextConflict.load();
    if(liveDlaaActive.load()||geometryActive.load())contextConflict.store(true);
    static std::atomic<bool> noted{false};
    if(!noted.exchange(true,std::memory_order_relaxed))note(9,"context_thread_mismatch",E_FAIL);
    return false;
}
BOOL adoptChain(IDXGISwapChain*) noexcept;
void STDMETHODCALLTYPE hookPSSetShader(ID3D11DeviceContext* c,ID3D11PixelShader* s,ID3D11ClassInstance* const* instances,UINT count) noexcept {
    if(privateTerminalBypass())return origBind(c,s,instances,count);
    notePresentMutation(c,PresentTail::shaderBinding,PresentTail::opShader);
    origBind(c,s,instances,count);
    if(privateTerminalBypass())return;
    if(overlayInternal)return;
    if(active.load())incrementCounter(c==context.Get()?bindsImmediate:bindsOther);
    if(!onOwner(c))return;
    incrementCounter(bindsSelected);
    txaaTraceBound=nullptr;txaaTraceMode=-1;
    if(txaaCallTrace.nextBind()){
        txaaTraceMode=txaaModeFor(s);
        if(txaaTraceMode>=0){txaaTraceBound=s;txaaCallTrace.matchedBind();}
    }
    if(!observationEnabled)return;
    selectTxaa(s);selectCandidate(s);selectPrepass(s);
    if(!gate.remaining())return;
    bound={};
    if(s) {std::lock_guard<std::mutex> lock(mutex);for(const auto& e:entries) if(e.shader.Get()==s){bound=e;break;}}
    if(bound.kind!=FC4MatchUnknown)incrementCounter(bindsMatched);
    gate.bind(bound.kind!=FC4MatchUnknown);
}
template<class View> FC4TargetInfo targetInfo(View* view,UINT format) noexcept {
    FC4TargetInfo out{};if(!view)return out;
    ComPtr<ID3D11Resource> res;view->GetResource(res.GetAddressOf());
    ComPtr<ID3D11Texture2D> tex;if(!res||FAILED(res.As(&tex)))return out;
    D3D11_TEXTURE2D_DESC d{};tex->GetDesc(&d);
    out={d.Width,d.Height,d.SampleDesc.Count,format};return out;
}
FC4TargetInfo sampledInfo(ID3D11DeviceContext* c,int slot) noexcept {
    if(slot<0)return {};
    ComPtr<ID3D11ShaderResourceView> view;
    c->PSGetShaderResources(static_cast<UINT>(slot),1,view.GetAddressOf());
    return fc4native::describeSampledView(view.Get());
}
// Independent of the temporal registry and its gate. Sample the actual
// bound PS on nonempty direct draws only; no assumptions from reflection names.
void observeActivePixel(ID3D11DeviceContext* c,UINT count,UINT instances) noexcept {
    if(activePixelDraws>=activePixelBudget)return;
    ++activePixelDraws;
    ComPtr<ID3D11PixelShader> shader;c->PSGetShader(shader.GetAddressOf(),nullptr,nullptr);
    if(!shader){++activePixelNull;return;}
    PixelIdentity* entry=nullptr;
    {
        std::lock_guard<std::mutex> lock(mutex);
        entry=pixelIdentities.findMutable(reinterpret_cast<std::uintptr_t>(shader.Get()),pixelKey);
    }
    if(!entry){++activePixelUnknown;return;}
    // Paged rows never relocate or erase until exclusive, quiescent cleanup.
    // Creation threads only append new rows and read existing immutable keys.
    // Usage is written/read on the selected capture owner (including exports).
    // No registry lock across D3D getters or geometry diagnostic GPU copies.
    auto* row=&entry->usage;
    if(!row->draws++)row->firstOrdinal=commandOrdinal;
    if(surfaceProbe.wantsGeometry())surfaceProbe.observeGeometry(c,std::string_view(row->sha256,64),commandOrdinal);
    if(row->fullscreenOrdinal||count>6||instances!=1)return;
    // A small draw and full viewport are merely a possible postprocess pass.
    D3D11_VIEWPORT vp{};if(!fc4native::singleViewport(c,vp))return;
    if(vp.TopLeftX!=0||vp.TopLeftY!=0||vp.MinDepth!=0||vp.MaxDepth!=1)return;
    ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,8> targets;
    UINT used=0;for(unsigned i=0;i<8;++i){targets[i].Attach(raw[i]);if(targets[i])++used;}
    if(used!=1||!targets[0])return;
    D3D11_RENDER_TARGET_VIEW_DESC vd{};targets[0]->GetDesc(&vd);
    if(!((vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&!vd.Texture2D.MipSlice)||
         vd.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS))return;
    const auto output=targetInfo(targets[0].Get(),vd.Format);
    if(!output.width||!output.height||vp.Width!=output.width||vp.Height!=output.height)return;
    FC4TargetInfo inputs[8]{};bool found=false;
    ID3D11ShaderResourceView* rawInputs[8]{};
    c->PSGetShaderResources(0,8,rawInputs);
    for(unsigned i=0;i<8;++i){
        ComPtr<ID3D11ShaderResourceView> view;view.Attach(rawInputs[i]);
        inputs[i]=fc4native::describeSampledView(view.Get());found=found||inputs[i].width!=0;
    }
    if(!found)return;
    row->fullscreenOrdinal=commandOrdinal;row->output=output;row->depthBound=depth?TRUE:FALSE;
    std::memcpy(row->inputs,inputs,sizeof(inputs));
}
bool sceneWriterActive() noexcept {
    return geometryActive.load()&&combinedGeometry&&geometryReady&&!geometryFault&&!privateResizeGuard.suspended()&&
        captureChain()==geometryChain&&!contextConflict.load()&&!overlayInternal;
}
void recordSceneResource(ID3D11Resource* r,const FC4NativeSceneWriter* writer=nullptr) noexcept {
    sceneWriters.record(r,geometryWidth,geometryHeight,writer);
}
// Opaque API writes and unclassified UAV outputs, not ordinary tracked
// raster attachments. Temporal and color provenance are separate ledgers.
// Attribute the first existing opaque-depth refusal after a submitted
// compose. No new resource inspection or exemption from invalidation.
void notePostComposeOpaqueDepth(fc4native::GeometryFirstRefusal prior,const char* operation) noexcept {
    using First=fc4native::GeometryFirstRefusal;
    if(!privatePermissiveDiagnostic||!fc4native::privatePrototypeLiveBuilt()||!privateTrialComposed||
       prior!=First::none||geometryFrame.firstRefusal()!=First::opaqueDepthWrite)return;
    char label[160]{};
    std::snprintf(label,sizeof(label),"diagnostic_postcompose_depth interval=%llu ordinal=%llu operation=%s",
        static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),operation);
    privatePostComposeTrace.event(L".ngx-postcompose.log",0,label,S_FALSE);
}
void invalidateOpaqueTemporalWrite(ID3D11Resource* r,const char* operation) noexcept {
    if(!r)return;
    D3D11_RESOURCE_DIMENSION kind{};r->GetType(&kind);
    if(kind==D3D11_RESOURCE_DIMENSION_TEXTURE2D){
        const auto prior=geometryFrame.firstRefusal();
        geometryFrame.opaqueDepthWrite(r);
        notePostComposeOpaqueDepth(prior,operation);
        if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&!privateTrialComposed&&
           prior==fc4native::GeometryFirstRefusal::none&&geometryFrame.firstRefusal()==fc4native::GeometryFirstRefusal::opaqueDepthWrite){
            char label[160]{};
            std::snprintf(label,sizeof(label),"diagnostic_unpublished_depth interval=%llu ordinal=%llu operation=%s",
                static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),operation);
            privateRouteTrace.event(L".ngx-route.log",20,label,S_FALSE);
        }
        liveDlaaRoute.opaqueLiveWrite(r);
    }
}
void recordOpaqueResourceWrite(ID3D11Resource* r,const char* operation) noexcept {
    if(!r)return;
    invalidateOpaqueTemporalWrite(r,operation);
    recordSceneResource(r);
}
using RasterDisposition=fc4native::RasterDisposition;
using RasterDraw=fc4native::PrivateRasterDraw<>;
void recordSceneDraw(ID3D11DeviceContext* c,UINT count,UINT instances,FC4DrawKind kind,UINT start,RasterDraw& census,bool opaque=false) noexcept {
    const bool writerActive=sceneWriterActive();
    // Passive census remains available when geometryReady is lost.
    const bool censusActive=geometryActive.load()&&active.load()&&captureThread()&&privateRasterSurvey()&&combinedGeometry&&
        c==context.Get()&&captureChain()==geometryChain&&!overlayInternal;
    if(!writerActive&&!censusActive)return;
    ID3D11RenderTargetView* raw[8]{};ComPtr<ID3D11DepthStencilView> depth;
    c->OMGetRenderTargets(8,raw,depth.GetAddressOf());
    if(censusActive){
        const bool selected=mainDepthSelection.matches(depth.Get());
        if(depth&&privateCoverageOnly)privateDepthUsage.observe(depth.Get(),selected);
        ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
        c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        const auto vertex=blitVertices.lookup(vs.Get());
        bool coverage=false,material=false;
        const auto pixel=pixelDigest(ps.Get(),&coverage,&material);
        const auto bindings=fc4native::observeRasterBindingsFromViews(c,depth.Get(),raw,selected);
        // Independent structural survey: no selected-depth, geometryReady,
        // seal, writer-ledger, upload-watch or callback prerequisites.
        // Only read current stage identities and creation-time metadata.
        using R=fc4native::StructuralRaster;using P=fc4native::StructuralPixel;
        R raster=R::opaque;
        if(!opaque){
            ComPtr<ID3D11GeometryShader> gs;ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
            c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
            c->HSGetShader(hs.GetAddressOf(),nullptr,nullptr);
            c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
            fc4native::CameraLayout layout{};std::array<char,65> digest{};
            if(bool(hs)!=bool(ds))raster=R::incompleteTessellation;
            else if(gs)raster=geometryCameraRegistry.lookup(gs.Get(),layout,digest)?R::gsCandidate:R::gsUnknown;
            else if(ds)raster=domainCameraRegistry.lookup(ds.Get(),layout,digest)?R::dsCandidate:R::dsUnknown;
            else{
                char sha[65]{};
                raster=cameraCapture.geometryCandidateForShader(vs.Get(),sha)?R::vsCandidate:R::vsUnknown;
            }
        }
        const P pixelClass=!ps?P::absent:!pixel[0]?P::unknown:coverage?P::coverage:
            fc4native::archivedMotionPixel(std::string_view(pixel.data(),64))?P::motion:material?P::material:P::other;
        privateStructuralCensus.hit(vertex.sha.data(),pixel.data(),fc4native::structuralRasterCode(raster,pixelClass),bindings);
        // Snapshot original bindings. The hook scope commits exactly one
        // terminal disposition after the decision, never a second successful row.
        census.capture(vertex.sha.data(),pixel.data(),bindings,opaque);
    }
    if(!writerActive){for(auto* v:raw)if(v)v->Release();return;}
    FC4NativeSceneWriter writer{};
    writer.interval=geometryInterval;writer.ordinal=commandOrdinal;writer.vertices=count;writer.instances=instances;writer.depthBound=depth?TRUE:FALSE;
    const bool retainedLateDepth=!opaque&&count&&instances&&privatePermissiveDiagnostic&&
        fc4native::privatePrototypeLiveBuilt()&&geometryWarmup.armed()&&
        !nativeQueries.lossMask()&&liveDlaaRoute.liveInterval()==geometryInterval&&
        mainDepthSelection.matches(depth.Get())&&geometryFrame.notePrototypeLateDepth(c,depth.Get())&&
        liveDlaaRoute.notePrototypeLateDepth(c,depth.Get(),commandOrdinal);
    if(retainedLateDepth){
        char label[128]{};
        std::snprintf(label,sizeof(label),"diagnostic_late_depth_refresh_required interval=%llu ordinal=%llu mask=%u",
            static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),
            fc4native::rasterDepthStencilWriteMask(c,depth.Get()));
        privateLateDepthTrace.event(L".ngx-late-depth.log",0,label,S_FALSE);
    }
    if(!retainedLateDepth&&geometryFrame.observeSealedDepthWrite(c,depth.Get())){
        if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&liveDlaaRoute.liveStage()==3){
            ComPtr<ID3D11VertexShader> vs;ComPtr<ID3D11PixelShader> ps;
            c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
            const auto vertex=blitVertices.lookup(vs.Get());const auto pixel=pixelDigest(ps.Get());
            char label[224]{};
            std::snprintf(label,sizeof(label),"diagnostic_sealed_write mask=%u ordinal=%llu vs=%.64s ps=%.64s",
                fc4native::rasterDepthStencilWriteMask(c,depth.Get()),static_cast<unsigned long long>(commandOrdinal),
                vertex.sha.data(),pixel.data());
            privateTrialTrace.event(L".ngx-trial.log",10,label,S_FALSE);
        }
        ComPtr<ID3D11Resource> resource;depth->GetResource(resource.GetAddressOf());
        liveDlaaRoute.opaqueLiveWrite(resource.Get());
    }
    // OM UAVs can overwrite temporal inputs even when no DSV or ordinary
    // RTV is bound. Visit them in the existing ledger scan before the draw.
    const bool outputUav=sceneWriters.recordOutputUavs(c,device->GetFeatureLevel(),geometryWidth,geometryHeight,
        [](ID3D11Resource* resource) noexcept {invalidateOpaqueTemporalWrite(resource,"om_uav");});
    bool hashed=false,viewportZeroVerified=false,prototypeNativeColor=false;
    UINT bound=0,boundMask=0;
    for(UINT i=0;i<8;++i)if(raw[i]){++bound;boundMask|=1u<<i;}
    // Reuse proven color-write liveness for the private diagnostic only.
    // Match the prototype host's structural writer policy at recording time.
    // Ordinary projection diagnostics retain their archived digest and single
    // live output; prototype and viewport reuse reflected RT0 liveness.
    // UAV and depth observation above remain independent of color masks.
    const bool shared=combinedCallbacks.viewportTrial&&publicationActivationSink;
    const bool diagnostic=privatePermissiveDiagnostic&&publicationActivationSink;
    const bool prototypeWriter=diagnostic&&fc4native::privatePrototypeLiveBuilt();
    const bool structuralWriter=shared||prototypeWriter;
    const bool trackColorWrites=shared||diagnostic;
    fc4native::RasterColorWriteSnapshot outputs;
    const bool temporalWrites=liveDlaaRoute.watchesLiveRasterWrites();
    if((trackColorWrites||temporalWrites)&&bound)outputs.capture(c,pixelColorSlots,depth.Get());
    // Only native Draw(4,0) can qualify for the adjacent copy exemption.
    // Hash the actual PS once, only during the short pending route.
    std::array<char,65> copyDigest{};
    if(temporalWrites&&bound&&!opaque&&kind==FC4DrawDirect&&count==4&&instances==1&&!start)
        copyDigest=pixelDigest(outputs.pixel.Get());
    // The ledger tracks only 1x textures, so a masked bit zero cannot
    // replace a previous tracked writer. UAVs were handled independently.
    const UINT writers=trackColorWrites?outputs.boundWriters(boundMask,true):bound;
    UINT slot=0;
    for(auto* view:raw){
        const auto index=slot++;
        ComPtr<ID3D11RenderTargetView> rt;rt.Attach(view);if(!rt)continue;
        if(trackColorWrites&&!outputs.writes(index,true))continue;
        ComPtr<ID3D11Resource> resource;rt->GetResource(resource.GetAddressOf());
        if(temporalWrites&&outputs.writes(index,true))
            liveDlaaRoute.observeLiveRasterWrite(resource.Get(),index,commandOrdinal,std::string_view(copyDigest.data(),64));
        D3D11_RENDER_TARGET_VIEW_DESC desc{};rt->GetDesc(&desc);
        if(desc.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT){recordSceneResource(resource.Get());continue;}
        const bool direct=!opaque&&kind==FC4DrawDirect&&instances==1&&desc.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&!desc.Texture2D.MipSlice;
        if(direct&&!hashed){
            ComPtr<ID3D11PixelShader> ps;
            if(trackColorWrites||temporalWrites)ps=outputs.pixel;else c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
            const auto sha=pixelDigest(ps.Get());std::memcpy(writer.pixelSha256,sha.data(),65);hashed=true;
            if((structuralWriter&&sha[0]&&(count==3||count==4))||std::string_view(sha.data(),64)==fc4native::archivedFp16Writer){
                ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
                const auto vertex=blitVertices.lookup(vs.Get());
                viewportZeroVerified=vs&&vertex.viewportIndex==fc4native::ViewportIndexOutput::absent;
                // Actual owner trial joined this exact PS to compose t0;
                // the independently retained census identifies this VS.
                prototypeNativeColor=prototypeWriter&&vs&&
                    std::string_view(sha.data(),64)==fc4native::archivedFp16Writer&&
                    std::string_view(vertex.sha.data(),64)=="f70075b127d7976d4f79d18075f53c316064699e7fe072e9ce29aff8b04a0a69"&&
                    outputs.colorSlots!=fc4native::unknownPixelColorSlots&&outputs.writes(0,true);
            }
        }
        // Structural routes track the actual same-frame typed fullscreen
        // writer. The existing multi-output predicate requires reflected o0
        // liveness; all other raster and provenance guards are unchanged.
        const bool relevant=!publicationActivationSink||(structuralWriter&&writer.pixelSha256[0]&&(count==3||count==4))||
            std::string_view(writer.pixelSha256,64)==fc4native::archivedFp16Writer;
        const bool slotZeroCandidate=structuralWriter?outputs.sceneSlotZeroCandidate(writers):
            diagnostic?outputs.singleSceneSlotZeroCandidate(writers):writers==1;
        const char* writerRefusal="binding";
        writer.fullscreenStateCandidate=relevant&&direct&&!depth&&!outputUav&&index==0&&slotZeroCandidate&&
            fc4native::sceneWriterRasterState(c,geometryWidth,geometryHeight,count,start,viewportZeroVerified,
                prototypeNativeColor,&writerRefusal)?TRUE:FALSE;
        if(prototypeWriter&&liveDlaaRoute.liveStage()==3&&
           std::string_view(writer.pixelSha256,64)==fc4native::archivedFp16Writer&&index==0){
            char label[160]{};
            std::snprintf(label,sizeof(label),"diagnostic_scene_writer interval=%llu ordinal=%llu native_color=%u state=%s",
                static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),
                unsigned(prototypeNativeColor),writerRefusal);
            privateDiagnosticTrace.event(L".ngx-permissive.log",writer.fullscreenStateCandidate?10:11,label,
                writer.fullscreenStateCandidate?S_OK:S_FALSE);
        }
        recordSceneResource(resource.Get(),direct?&writer:nullptr);
    }
}
void recordSceneCompute(ID3D11DeviceContext* c) noexcept {
    if(!sceneWriterActive())return;
    // An unclassified compute output may overwrite a pending native
    // depth/motion input as well as scene color. Reuse the opaque write
    // invalidation before dispatch; stage 3 private snapshots stay valid.
    // The known depth conversion is learned only afterwards.
    fc4native::visitComputeUavResources(c,device->GetFeatureLevel(),
        [](ID3D11Resource* resource) noexcept {recordOpaqueResourceWrite(resource,"cs_uav");});
}
// One observed private acquisition/composition call. No retained COM
// identity or promise of isolation of SDK-internal queries.
struct PrivateTemporalCall {
    bool enabled{};
    UINT64 epoch{},interval{};
    IDXGISwapChain* chain{};
    fc4native::NativeTemporalCallWitness witness;
    explicit PrivateTemporalCall(bool check) noexcept:enabled(check),
        epoch(check?nativeQueries.beginEpoch():0),interval(check?geometryInterval:0),
        chain(check?liveDlaaChain:nullptr){}
    bool valid() noexcept {
        return !enabled||witness.observe(!presentMutationWitness&&active.load()&&captureThread()&&liveDlaaActive.load()&&
            !contextConflict.load()&&!privateResizeGuard.suspended()&&chain&&
            chain==liveDlaaChain&&chain==captureChain()&&interval==geometryInterval&&nativeQueries.clearSince(epoch));
    }
    void reject() noexcept {
        if(!enabled)return;
        if(combinedGeometry)geometryFrame.reject();
        liveDlaaRoute.invalidateLiveInterval();
        privateSrPublisher.boundary();privateSrAwaiting=privateSrBlitSubmitted=false;
        privateTrialEvaluated=false;composeClock.reset();
    }
};
void STDMETHODCALLTYPE hookDispatch(ID3D11DeviceContext* c,UINT x,UINT y,UINT z) noexcept {
    if(privateTerminalBypass())return origDispatch(c,x,y,z);
    notePresentMutation(c,PresentTail::other,PresentTail::opDispatch);
    if(overlayInternal){origDispatch(c,x,y,z);return;}
    // Match the actually bound shader at a nonempty selected-context dispatch.
    // Budget is independent of pixel observations. No readback or extra dispatch.
    const bool selected=onOwner(c);
    if(selected)++commandOrdinal;
    if(selected&&x&&y&&z)recordSceneCompute(c);
    // Selection must observe all matching depth candidates in the interval,
    // even after the first live capture consumed the acquisition budget.
    // Otherwise a second distinct depth/motion pair cannot invalidate trust.
    const bool wantsDepth=!presentMutationWitness&&selected&&liveDlaaActive.load()&&livePublication.ready()&&captureChain()==liveDlaaChain&&x&&y&&z&&liveDlaaRoute.wantsDepth();
    const bool learnDepth=!presentMutationWitness&&selected&&liveDlaaActive.load()&&livePublication.ready()&&captureChain()==liveDlaaChain&&x&&y&&z&&combinedGeometry&&publicationActivationSink;
    if(wantsDepth||learnDepth){
        PrivateTemporalCall temporal(wantsDepth&&publicationActivationSink&&nativeUploadEnabled&&!privateNoEvaluation());
        ComPtr<ID3D11ComputeShader> shader;c->CSGetShader(shader.GetAddressOf(),nullptr,nullptr);
        std::array<char,65> digest{};
        {std::lock_guard<std::mutex> lock(mutex);
            const auto i=computeRow(shader.Get());
            if(i!=computeEntries.size())digest=computeEntries[i].digest;
        }
        const std::string_view key(digest.data(),64);
        // Validate the complete typed conversion candidate before consuming
        // the geometry seal. A matching CS t0 resource alone is insufficient:
        // wrong groups, predication or an invalid UAV must not seal this frame.
        ComPtr<IUnknown> candidate;
        if(key==fc4native::FrameSurfaceProbe::depthShader&&(learnDepth||(wantsDepth&&combinedGeometry)))
            candidate=liveDlaaRoute.nativeDepthCandidate(c,x,y,z);
        if(learnDepth&&key==fc4native::FrameSurfaceProbe::depthShader){
            trialHit(TS::depth_shader);if(candidate)trialHit(TS::depth_candidate);
            mainDepthSelection.depth(candidate.Get(),commandOrdinal);
        }
        bool allow=wantsDepth;
        if(allow&&combinedGeometry&&key==fc4native::FrameSurfaceProbe::depthShader&&
           publicationActivationSink&&privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&
           liveDlaaRoute.liveInterval()!=geometryInterval){
            // Never create a private capture indexed to a different
            // interval than its native raster seal and host jitter witness.
            privateTrialTrace.event(L".ngx-trial.log",29,"diagnostic_live_interval_mismatch",E_INVALIDARG);
            geometryFrame.reject();liveDlaaRoute.invalidateLiveInterval();allow=false;
        }
        if(allow&&combinedGeometry&&key==fc4native::FrameSurfaceProbe::depthShader){
            const bool shared=combinedCallbacks.viewportTrial||combinedCallbacks.unjitteredEvaluationOnly;
            // Private projection preflight observes only native CPU
            // camera bytes; require that same depth witness before arming.
            // No preflight GPU capture or evaluation is introduced.
            const bool requireCamera=shared||publicationActivationSink;
            allow=geometryReady&&!geometryFault&&candidate&&
                (!requireCamera||liveDlaaRoute.matchesLiveCameraDepthIdentity(candidate.Get(),commandOrdinal))&&
                geometryFrame.sealCandidate(combinedCallbacks,geometryInterval,candidate.Get());
            if(publicationActivationSink){
                if(privatePermissiveDiagnostic){if(allow)trialHit(TS::diagnostic_seal);else trialHit(TS::seal_rejected);}
                else trialHit(allow?TS::seal_ok:TS::seal_rejected);
            }
            if(allow&&publicationActivationSink){
                if(combinedCallbacks.unjitteredEvaluationOnly)privateTrialTrace.event(L".ngx-trial.log",5,"native_unjittered_input_sealed");
                else if(combinedCallbacks.viewportTrial&&!geometryWarmup.armed())privateTrialTrace.event(L".ngx-trial.log",26,"native_viewport_preflight_input_sealed");
                else if(geometryWarmup.armed()){
                    if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",2,"diagnostic_partial_raster_sealed");
                    else privateTrialTrace.event(L".ngx-trial.log",5,"native_geometry_sealed");
                }
                else allow=false; // preflight seals only; never capture/evaluate
                // The first isolated evaluation on CI491 already succeeded.
                // Do not stage GPU inputs on uncovered functional viewport
                // intervals. Continue native depth/motion identity discovery.
                if(privateNoEvaluation()||!fc4native::nativeFunctionalCaptureAllowed(
                    combinedCallbacks.viewportTrial==TRUE,geometryFrame.coverageReady()))allow=false;
            }
        }
        if(allow&&!privateNoEvaluation()){
            if(!temporal.valid())temporal.reject();
            else if(!nativeUploadEnabled||nativeQueries.clear()){
                notePrivateResizeTemporalAttempt();
                liveDlaaRoute.depth(c,key,commandOrdinal,x,y,z);
                if(!temporal.valid())temporal.reject();
                else if(combinedGeometry&&publicationActivationSink&&key==fc4native::FrameSurfaceProbe::depthShader&&
                   liveDlaaRoute.liveStage()==1){
                    trialHit(TS::depth_route);
                    privateTrialTrace.event(L".ngx-trial.log",6,"native_depth_route_matched");
                }
            }
        }
    }
    if(selected&&observationEnabled&&x&&y&&z&&surfaceProbe.wantsWrites())
        surfaceProbe.observeWrites(c,commandOrdinal,true);
    if(selected&&observationEnabled&&x&&y&&z&&computeSubmissions<computeBudget){
        ++computeSubmissions;
        ComPtr<ID3D11ComputeShader> shader;c->CSGetShader(shader.GetAddressOf(),nullptr,nullptr);
        unsigned index=static_cast<unsigned>(computeEntries.size());int depthSlot=-1,uavSlot=-1;bool sample=false;
        std::array<char,65> dispatchDigest{};
        {
            std::lock_guard<std::mutex> lock(mutex);
            const auto i=computeRow(shader.Get());
            if(i!=computeEntries.size()){
                index=static_cast<unsigned>(i);auto& row=computeEntries[i];sample=++row.dispatches==1;
                depthSlot=row.depthSlot;uavSlot=row.uavSlot;dispatchDigest=row.digest;
            }
            if(index==computeEntries.size())++computeUnknown;
        }
        if(surfaceProbe.wantsDepth())surfaceProbe.depth(c,std::string_view(dispatchDigest.data(),64),commandOrdinal,x,y,z);
        if(!publicationTraceOnly&&passTrace.enabled())passTrace.capture(c,dispatchDigest,commandOrdinal,true);
        if(discoveryTraceEnabled&&discoveryTrace.discoveryEnabled()&&x>=8&&y>=8&&z==1)
            discoveryTrace.capture(c,dispatchDigest,commandOrdinal,true,true);
        if(sample||(depthSlot>=0&&uavSlot>=0)){
            FC4TargetInfo depth{},output{};Producer producer{};
            if(depthSlot>=0){
                ComPtr<ID3D11ShaderResourceView> srv;c->CSGetShaderResources(static_cast<UINT>(depthSlot),1,srv.GetAddressOf());
                if(srv){D3D11_SHADER_RESOURCE_VIEW_DESC d{};srv->GetDesc(&d);
                    if(d.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&d.Texture2D.MostDetailedMip==0){depth=targetInfo(srv.Get(),d.Format);producer.depth=wholeTextureIdentity(srv.Get());}}
            }
            if(uavSlot>=0){
                ComPtr<ID3D11UnorderedAccessView> uav;c->CSGetUnorderedAccessViews(static_cast<UINT>(uavSlot),1,uav.GetAddressOf());
                if(uav){D3D11_UNORDERED_ACCESS_VIEW_DESC d{};uav->GetDesc(&d);
                    if(d.ViewDimension==D3D11_UAV_DIMENSION_TEXTURE2D&&d.Texture2D.MipSlice==0){output=targetInfo(uav.Get(),d.Format);producer.output=wholeTextureIdentity(uav.Get());}}
            }
            // First nonempty dispatch per shader identity only. Actual bindings
            // may be unused/stale; no semantic or producer claim follows.
            FC4TargetInfo srvs[16]{},uavs[8]{};
            if(sample){
                ID3D11ShaderResourceView* rawSrvs[16]{};c->CSGetShaderResources(0,16,rawSrvs);
                for(unsigned i=0;i<16;++i){ComPtr<ID3D11ShaderResourceView> v;v.Attach(rawSrvs[i]);srvs[i]=fc4native::describeSampledView(v.Get());}
                ID3D11UnorderedAccessView* rawUavs[8]{};c->CSGetUnorderedAccessViews(0,8,rawUavs);
                for(unsigned i=0;i<8;++i){ComPtr<ID3D11UnorderedAccessView> v;v.Attach(rawUavs[i]);if(!v)continue;
                    D3D11_UNORDERED_ACCESS_VIEW_DESC d{};v->GetDesc(&d);
                    if(d.ViewDimension==D3D11_UAV_DIMENSION_TEXTURE2D&&!d.Texture2D.MipSlice)uavs[i]=targetInfo(v.Get(),d.Format);
                }
            }
            std::lock_guard<std::mutex> lock(mutex);
            auto& row=computeEntries[index];
            if(sample){row.depth=depth;row.output=output;row.groups[0]=x;row.groups[1]=y;row.groups[2]=z;
                std::memcpy(row.boundSrvs,srvs,sizeof(srvs));std::memcpy(row.boundUavs,uavs,sizeof(uavs));}
            producer.digest=row.digest;producer.ordinal=commandOrdinal;
            producer.depthInfo=depth;producer.outputInfo=output;
            rememberProducer(std::move(producer));
        }
    }
    origDispatch(c,x,y,z);
}
void observeConsumer(ID3D11DeviceContext* c) noexcept {
    if(!pendingOutput.identity||!pendingOutput.remaining||consumerCount>=consumerLinks.size())return;
    --pendingOutput.remaining;
    auto expire=[&]() noexcept {if(!pendingOutput.remaining)pendingOutput={};};
    // Inspect only the first 16 PS SRVs for at most 64 subsequent nonempty draws.
    // A unique identity match is a possible consumer, not a last-writer proof.
    ID3D11ShaderResourceView* raw[16]{};
    c->PSGetShaderResources(0,16,raw);
    std::array<ComPtr<ID3D11ShaderResourceView>,16> views;
    int slot=-1;UINT format=0;
    for(unsigned i=0;i<views.size();++i){
        views[i].Attach(raw[i]);
        if(!views[i])continue;
        D3D11_SHADER_RESOURCE_VIEW_DESC d{};views[i]->GetDesc(&d);
        if(d.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||d.Texture2D.MostDetailedMip!=0)continue;
        if(wholeTextureIdentity(views[i].Get()).Get()!=pendingOutput.identity.Get())continue;
        if(slot!=-1){slot=-2;continue;}
        slot=static_cast<int>(i);format=d.Format;
    }
    if(slot<0){expire();return;}
    ID3D11RenderTargetView* rawTargets[8]{};c->OMGetRenderTargets(8,rawTargets,nullptr);
    std::array<ComPtr<ID3D11RenderTargetView>,8> targets;
    UINT count=0;for(unsigned i=0;i<targets.size();++i){targets[i].Attach(rawTargets[i]);if(targets[i])++count;}
    if(count!=1||!targets[0]){expire();return;}
    D3D11_RENDER_TARGET_VIEW_DESC td{};targets[0]->GetDesc(&td);
    if(td.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||td.Texture2D.MipSlice!=0){expire();return;}
    auto identity=wholeTextureIdentity(targets[0].Get(),false);
    if(!identity||identity.Get()==pendingOutput.identity.Get()){expire();return;}
    const auto target=targetInfo(targets[0].Get(),td.Format);
    D3D11_VIEWPORT vp{};
    if(!fc4native::singleViewport(c,vp)||vp.TopLeftX!=0||vp.TopLeftY!=0||vp.Width!=target.width||vp.Height!=target.height||vp.MinDepth!=0||vp.MaxDepth!=1){expire();return;}
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto digest=pixelDigest(ps.Get());
    if(!digest[0]){expire();return;}
    auto& link=consumerLinks[consumerCount++];
    link={};link.producerOrdinal=pendingOutput.ordinal;link.consumerOrdinal=commandOrdinal;
    link.inputSlot=static_cast<UINT>(slot);link.source=pendingOutput.target;link.source.format=format;link.target=target;
    std::memcpy(link.consumerSha256,digest.data(),65);
    pendingOutput={};
}
ComPtr<IUnknown> pixelSrvIdentity(ID3D11DeviceContext* c,int slot) noexcept {
    if(slot<0)return {};
    ComPtr<ID3D11ShaderResourceView> view;c->PSGetShaderResources(static_cast<UINT>(slot),1,view.GetAddressOf());
    if(!view)return {};
    D3D11_SHADER_RESOURCE_VIEW_DESC d{};view->GetDesc(&d);
    if(d.ViewDimension!=D3D11_SRV_DIMENSION_TEXTURE2D||d.Texture2D.MostDetailedMip!=0)return {};
    return wholeTextureIdentity(view.Get());
}
void observePixelPrepass(ID3D11DeviceContext* c) noexcept {
    if(!prepassPending)return;
    prepassPending=false;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(ps.Get()!=prepassBound.shader.Get())return;
    // Even if the shader was registered before discovery, require exact
    // original identity when sampling the real game.
    if(discoverRender.load()&&std::string_view(prepassBound.digest.data(),64)!="886924cd7ab3bd22689b241ee0fc7b8548ff268a9a720a9bd8255059815579b7")return;
    // Separate opt-in sample: RDEF proves this exact shader uses matrix
    // words at b0+0. No interpretation of the unused jitter words.
    if(!surfaceProbe.nativeSplitEnabled()&&prepassConstants.state()==fc4native::CaptureState::armed&&
       std::string_view(prepassBound.digest.data(),64)==motionMatrixDigest){
        ComPtr<ID3D11Buffer> cb;c->PSGetConstantBuffers(0,1,cb.GetAddressOf());
        if(cb){
            D3D11_BUFFER_DESC bd{};cb->GetDesc(&bd);UINT first=0,count=bd.ByteWidth/16;
            ComPtr<ID3D11DeviceContext1> c1;
            if(SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))){
                ComPtr<ID3D11Buffer> ranged;c1->PSGetConstantBuffers1(0,1,ranged.GetAddressOf(),&first,&count);
                if(ranged.Get()!=cb.Get())count=0;
            }
            if(prepassConstants.submit(cb.Get(),motionMatrixDigest,first,count)){
                prepassConstantOrdinal=commandOrdinal;prepassConstantBytes=bd.ByteWidth;
            }
        }
    }
    Producer p{};p.depth=pixelSrvIdentity(c,prepassBound.depth);
    if(std::string_view(prepassBound.digest.data(),64)==motionMatrixDigest)cameraCapture.linkDepth(p.depth.Get(),commandOrdinal);
    auto motion=pixelSrvIdentity(c,prepassBound.motion);
    if(!p.depth||!motion||p.depth.Get()==motion.Get())return;
    ID3D11RenderTargetView* raw[8]{};c->OMGetRenderTargets(8,raw,nullptr);
    std::array<ComPtr<ID3D11RenderTargetView>,8> views;
    UINT n=0;for(unsigned i=0;i<8;++i){views[i].Attach(raw[i]);if(views[i])++n;}
    if(n!=1||!views[0])return;
    D3D11_RENDER_TARGET_VIEW_DESC d{};views[0]->GetDesc(&d);
    if(d.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||d.Texture2D.MipSlice!=0)return;
    p.output=wholeTextureIdentity(views[0].Get());
    if(!p.output||p.output.Get()==p.depth.Get()||p.output.Get()==motion.Get())return;
    const auto info=targetInfo(views[0].Get(),d.Format);
    D3D11_VIEWPORT vp{};
    if(!fc4native::singleViewport(c,vp)||vp.TopLeftX!=0||vp.TopLeftY!=0||vp.Width!=info.width||vp.Height!=info.height||vp.MinDepth!=0||vp.MaxDepth!=1)return;
    p.depthInfo=sampledInfo(c,prepassBound.depth);p.motionInfo=sampledInfo(c,prepassBound.motion);p.outputInfo=info;
    p.digest=prepassBound.digest;p.ordinal=commandOrdinal;
    for(auto& prior:pixelProducers)if(prior.output.Get()==p.output.Get()){prior=std::move(p);return;}
    pixelProducers[pixelProducerCursor++%pixelProducers.size()]=std::move(p);
}
void observe(ID3D11DeviceContext* c,UINT count,UINT instances,FC4DrawKind kind,UINT start,RasterDraw& census,INT base=0,UINT firstInstance=0) noexcept {
    unsigned tailKind=PresentTail::other;
    if(presentTailWitness&&!overlayInternal&&c==context.Get()){
        // DrawScope prevents retirement while this borrowed pointer is in use.
        auto* presentComposedSource=presentComposedHold?presentComposedHold->get():nullptr;
        const auto refused=fc4native::prototypePresentDrawRefusals(c);
        if(!refused)tailKind=PresentTail::nonImage;
        else {
            ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
            ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
            const auto vertex=blitVertices.lookup(vs.Get());const auto pixel=pixelDigest(ps.Get());
            using Bridge=fc4native::PrototypeDxgiTail;
            unsigned bridgeReason=18; // caller guard
            const bool drawShape=fc4native::prototypeDxgiDrawShape(kind,count,start,instances,firstInstance);
            const unsigned callerMask=(!vs?1u:0u)|(!ps?2u:0u)|(!drawShape?4u:0u)|
                (!nativeQueries.clear()?8u:0u)|(nativeQueries.lossMask()?16u:0u)|
                (contextConflict.load()?32u:0u)|(privateResizeGuard.suspended()?64u:0u);
            const auto bridge=callerMask==0?
                fc4native::prototypePresentDxgiTail(c,presentComposedSource,refused,geometryOutputWidth,geometryOutputHeight,count,start,
                    std::string_view(vertex.sha.data(),64),std::string_view(pixel.data(),64),&bridgeReason):Bridge::rejected;
            if(bridge==Bridge::joined){
                tailKind=PresentTail::nativeDxgi;
                privatePostComposeTrace.event(L".ngx-postcompose.log",7,"diagnostic_present_dxgi_joined",S_OK);
            }else if(bridge==Bridge::unjoined){
                tailKind=PresentTail::nativeDxgiUnjoined;
                privatePostComposeTrace.event(L".ngx-postcompose.log",9,"diagnostic_present_dxgi_unjoined",S_FALSE);
            }else if(!(presentTailWitness->unsafeOperations()&PresentTail::opDraw)){
                char label[208]{};
                std::snprintf(label,sizeof(label),"diagnostic_present_draw_refused outputs=%u vs=%.64s ps=%.64s",
                    refused,vertex.sha.data(),pixel.data());
                privatePostComposeTrace.event(L".ngx-postcompose.log",6,label,S_FALSE);
                char bridgeLabel[192]{};
                std::snprintf(bridgeLabel,sizeof(bridgeLabel),"diagnostic_present_dxgi_refused reason=%u count=%u start=%u kind=%u instances=%u first_instance=%u caller_mask=%u",
                    bridgeReason,count,start,unsigned(kind),instances,firstInstance,callerMask);
                privatePostComposeTrace.event(L".ngx-postcompose.log",10,bridgeLabel,S_FALSE);
                // Collect all later scalar guards together, even if an
                // earlier viewport predicate fails. No D3D mutation.
                constexpr UINT cap=D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE;
                D3D11_VIEWPORT vp[cap]{};UINT nv=cap;c->RSGetViewports(&nv,vp);
                D3D11_RECT sc[cap]{};UINT ns=cap;c->RSGetScissorRects(&ns,sc);
                char detail[192]{};
                std::snprintf(detail,sizeof(detail),"diagnostic_dxgi_viewports n=%u first=%g,%g,%g,%g,%g,%g scissor_n=%u first_rect=%ld,%ld,%ld,%ld",
                    nv,double(vp[0].TopLeftX),double(vp[0].TopLeftY),double(vp[0].Width),double(vp[0].Height),
                    double(vp[0].MinDepth),double(vp[0].MaxDepth),ns,sc[0].left,sc[0].top,sc[0].right,sc[0].bottom);
                privatePostComposeTrace.event(L".ngx-postcompose.log",11,detail,S_FALSE);
                ComPtr<ID3D11RasterizerState> rs;c->RSGetState(rs.GetAddressOf());
                D3D11_RASTERIZER_DESC rd{};if(rs)rs->GetDesc(&rd);
                ComPtr<ID3D11BlendState> bs;UINT sampleMask{};c->OMGetBlendState(bs.GetAddressOf(),nullptr,&sampleMask);
                D3D11_BLEND_DESC bd{};if(bs)bs->GetDesc(&bd);
                ComPtr<ID3D11BlendState1> bs1;D3D11_BLEND_DESC1 bd1{};
                if(bs&&SUCCEEDED(bs.As(&bs1))&&bs1)bs1->GetDesc1(&bd1);
                std::snprintf(detail,sizeof(detail),"diagnostic_dxgi_state rs=%u fill=%u cull=%u ccw=%u scissor=%u blend=%u a2c=%u blend0=%u write=%u logic=%u samples=%08x",
                    unsigned(bool(rs)),UINT(rd.FillMode),UINT(rd.CullMode),UINT(rd.FrontCounterClockwise),UINT(rd.ScissorEnable),
                    unsigned(bool(bs)),UINT(bd.AlphaToCoverageEnable),UINT(bd.RenderTarget[0].BlendEnable),
                    UINT(bd.RenderTarget[0].RenderTargetWriteMask),UINT(bd1.RenderTarget[0].LogicOpEnable),sampleMask);
                privatePostComposeTrace.event(L".ngx-postcompose.log",12,detail,S_FALSE);
                ComPtr<ID3D11ShaderResourceView> source,lut;c->PSGetShaderResources(0,1,source.GetAddressOf());
                c->PSGetShaderResources(1,1,lut.GetAddressOf());
                ComPtr<ID3D11SamplerState> lutSampler;c->PSGetSamplers(1,1,lutSampler.GetAddressOf());
                D3D11_SHADER_RESOURCE_VIEW_DESC sv{},lv{};if(source)source->GetDesc(&sv);if(lut)lut->GetDesc(&lv);
                ComPtr<ID3D11Resource> sr;if(source)source->GetResource(sr.GetAddressOf());
                ComPtr<ID3D11Texture2D> st;D3D11_TEXTURE2D_DESC sd{};if(sr&&SUCCEEDED(sr.As(&st))&&st)st->GetDesc(&sd);
                ComPtr<IUnknown> sid,cid;
                const bool sourceMatches=sr&&presentComposedSource&&SUCCEEDED(sr.As(&sid))&&sid&&
                    SUCCEEDED(presentComposedSource->QueryInterface(IID_PPV_ARGS(cid.GetAddressOf())))&&cid&&sid.Get()==cid.Get();
                std::snprintf(detail,sizeof(detail),"diagnostic_dxgi_inputs source=%u view=%u,%u,%u,%u tex=%u,%u,%u,%u,%u,%u same=%u lut=%u,%u sampler=%u",
                    unsigned(bool(source)),UINT(sv.Format),UINT(sv.ViewDimension),sv.Texture2D.MostDetailedMip,sv.Texture2D.MipLevels,
                    UINT(sd.Format),sd.Width,sd.Height,sd.MipLevels,sd.ArraySize,sd.SampleDesc.Count,unsigned(sourceMatches),
                    UINT(lv.Format),UINT(lv.ViewDimension),unsigned(bool(lutSampler)));
                privatePostComposeTrace.event(L".ngx-postcompose.log",13,detail,S_FALSE);
                // Historical descriptor detail retained for comparison.
                // First unsafe direct draw only; report the old predicate
                // and the descriptor read by that exact classification.
                fc4native::PrototypePresentOffscreenDetails tailDetails;
                (void)fc4native::prototypePresentOffscreenTail(c,refused,geometryOutputWidth,geometryOutputHeight,
                    std::string_view(vertex.sha.data(),64),std::string_view(pixel.data(),64),&tailDetails);
                const auto& d=tailDetails.texture;const auto& v=tailDetails.view;
                char state[200]{};
                std::snprintf(state,sizeof(state),"diagnostic_present_offscreen_refused reason=%u view=%u,%u,%u tex=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u dxgi=%u hr=%08lx",
                    tailDetails.reason,UINT(v.Format),UINT(v.ViewDimension),v.Texture2D.MipSlice,
                    UINT(d.Format),d.Width,d.Height,d.MipLevels,d.ArraySize,d.SampleDesc.Count,d.SampleDesc.Quality,
                    UINT(d.Usage),d.BindFlags,d.CPUAccessFlags,d.MiscFlags,
                    UINT(tailDetails.dxgiUsage),static_cast<unsigned long>(tailDetails.usageResult));
                privatePostComposeTrace.event(L".ngx-postcompose.log",8,state,S_FALSE);
            }
        }
    }
    notePresentMutation(c,tailKind,PresentTail::opDraw);
    if(overlayInternal)return;
    if(active.load())incrementCounter(c==context.Get()?drawsImmediate:drawsOther);
    if(!onOwner(c))return;
    incrementCounter(drawsSelected);++selectedDrawOrdinal;++commandOrdinal;
    if(kind==FC4DrawInstanced)incrementCounter(drawInstancedSelected);
    if(kind==FC4DrawIndexedInstanced)incrementCounter(drawIndexedInstancedSelected);
    if(txaaTraceBound&&count&&instances){
        ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        const bool matches=ps.Get()==txaaTraceBound;
        txaaCallTrace.checkedDraw(static_cast<unsigned>(txaaTraceMode),matches);
        if(matches)txaaCallTrace.record(static_cast<unsigned>(txaaTraceMode),commandOrdinal,c,chainChanges);
        txaaTraceBound=nullptr;txaaTraceMode=-1;
    }
    const bool nonempty=count!=0&&instances!=0;
    if(nonempty)recordSceneDraw(c,count,instances,kind,start,census);
    char uploadCandidate[65]{};
    if(nonempty&&nativeUploadEnabled&&captureChain()&&!contextConflict.load()&&cameraCapture.geometryCandidate(c,uploadCandidate)){
        ComPtr<ID3D11Buffer> vb,pb;c->VSGetConstantBuffers(0,1,vb.GetAddressOf());c->PSGetConstantBuffers(0,1,pb.GetAddressOf());
        if(vb&&(vb.Get()==pb.Get()||(combinedGeometry&&publicationActivationSink))){
            if(combinedGeometry&&publicationActivationSink)fc4native::watchProjectionUpload(nativeUploadMirror,vb.Get());
            else nativeUploadMirror.watch(vb.Get());
        }
        if(vb&&pb&&vb.Get()!=pb.Get()&&combinedGeometry&&publicationActivationSink){
            ComPtr<ID3D11PixelShader> p;c->PSGetShader(p.GetAddressOf(),nullptr,nullptr);
            bool material=false,camera=false;const auto digest=pixelDigest(p.Get(),nullptr,&material,&camera);
            if((material&&camera)||fc4native::archivedMotionPixel(std::string_view(digest.data(),64)))
                fc4native::watchProjectionUpload(nativeUploadMirror,pb.Get());
        }
    }
    if(nonempty&&!combinedGeometry&&liveDlaaActive.load()&&livePublication.ready()&&captureChain()==liveDlaaChain&&liveDlaaRoute.wantsLiveCamera())
        liveDlaaRoute.observeLiveCamera(c,cameraCapture.matchesLiveCamera(c),commandOrdinal);
    if(!observationEnabled)return;
    const fc4native::TraceDraw draw{kind,count,instances,start,base,firstInstance};
    if(nonempty&&surfaceProbe.wantsWrites())surfaceProbe.observeWrites(c,commandOrdinal,false);
    if(nonempty){observeActivePixel(c,count,instances);cameraCapture.observe(c,commandOrdinal);observeConsumer(c);observePixelPrepass(c);
        if(count<=6&&instances==1){
            const bool exact=passTrace.enabled();
            const bool late=discoveryTraceEnabled&&lateTrace.discoveryEnabled()&&lateInspections<4096;
            bool general=false;
            if(discoveryTraceEnabled&&discoveryTrace.discoveryEnabled()&&discoveryPixelInspections<4096){
                ++discoveryPixelInspections;
                UINT n=1;D3D11_VIEWPORT vp{};c->RSGetViewports(&n,&vp);
                // A viewport-sized triangle/quad is a candidate only, not proof of a postprocess.
                if(n==1&&vp.TopLeftX==0&&vp.TopLeftY==0&&vp.Width>=64&&vp.Height>=64){
                    ComPtr<ID3D11RenderTargetView> rt;c->OMGetRenderTargets(1,rt.GetAddressOf(),nullptr);
                    if(rt){D3D11_RENDER_TARGET_VIEW_DESC d{};rt->GetDesc(&d);const auto info=targetInfo(rt.Get(),d.Format);
                        general=vp.Width==info.width&&vp.Height==info.height;}
                }
            }
            if(exact||general||late||surfaceProbe.wantsPixel()){ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);const auto sha=pixelDigest(ps.Get());
                if(surfaceProbe.wantsPixel())surfaceProbe.pixel(c,std::string_view(sha.data(),64),commandOrdinal);
                if(exact){
                    // The exact publication route should not depend on late
                    // discovery's anchor or remaining per-segment budget.
                    const std::string_view key(sha.data(),64);
                    const bool publication=key==fc4native::SpatialPreview::producer||key==fc4native::SpatialPreview::blit||fc4native::PassTrace::msaaPublicationCandidate(key);
                    // CI283 captured the matrix immediately before a 4K
                    // motion-format copy, but omitted the exact matrix draw
                    // from this trace. Include only the already submitted
                    // one-shot matrix ordinal, not all motion draws.
                    const bool matrixDraw=key==motionMatrixDigest&&(prepassConstantOrdinal==commandOrdinal||surfaceProbe.nativeMatrixAt(commandOrdinal));
                    if(!publicationTraceOnly||publication||matrixDraw)
                        passTrace.capture(c,sha,commandOrdinal,false,false,publication?captureChain():nullptr,
                                          publication&&(discoveryTraceEnabled||publicationTraceOnly)?&blitVertices:nullptr,draw);
                    else if(surfaceProbe.nativeSplitEnabled()&&passTrace.preComposeLead(key))
                        passTrace.capture(c,sha,commandOrdinal,false,true,nullptr,nullptr,draw);
                }
                if(general)discoveryTrace.capture(c,sha,commandOrdinal,false,true);
                if(late){
                    const std::string_view key(sha.data(),64);
                    if(key=="02c2635b7292536a48de2a758abe99a35ef460581d82700ebe00f587343e29be"||
                       key=="e93204fe42471468c0f79dab72bf261e73881077fc5675d873de7d881e53572d"||
                       key=="cdc0d2c33b047b4fb5768caf5a6d54d4465162c71e89756858c46cbf00817fc6")lateAnchor=true;
                    if(lateAnchor){++lateInspections;lateTrace.capture(c,sha,commandOrdinal,false,true,captureChain(),&blitVertices,draw);}
                }
            }
        }
    }
    if(nonempty&&publicationTraceOnly&&passTrace.publicationTail(c,captureChain(),commandOrdinal)){
        ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        const auto sha=pixelDigest(ps.Get());
        if(sha[0])passTrace.capture(c,sha,commandOrdinal,false,true,captureChain(),&blitVertices,draw);
    }
    // At most one PSGetShader per matching binding episode, and only on
    // nonzero direct draw. This is a submitted command, not GPU proof.
    if(nonempty&&(txaaUsage.pending()||candidateUsage.pending())){
        ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        if(txaaUsage.pending())txaaUsage.draw(ps.Get()==txaaBound);
        if(candidateUsage.pending())candidateUsage.draw(ps.Get()==candidateBound);
        txaaBound=nullptr;candidateBound=nullptr;
    }
    if(bound.kind==FC4MatchUnknown||!sink)return;
    const bool diverse=discoverRender.load();
    const bool exact=bound.kind==FC4MatchSignature;
    if(diverse){
        // Ignore empty draws in discovery. Reject overrepresented reflection
        // candidates before PSGetShader; do not spend a slot on a stale PS.
        if(!nonempty||!gate.allowsDiverse(bound.digest.data(),exact)){if(nonempty)gate.bind(false);return;}
    }else if(!gate.take())return;
    incrementCounter(drawsCandidate);
    ComPtr<ID3D11PixelShader> ps; c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(ps.Get()!=bound.shader.Get()){incrementCounter(shaderChanged);gate.bind(false);return;}
    if(diverse&&!gate.takeDiverse(bound.digest.data(),exact))return;
    FC4Observation o{}; const auto& s=bound.slots;
    o.drawKind=kind;o.elementCount=count;o.instanceCount=instances;
    o.drawOrdinal=selectedDrawOrdinal;o.commandOrdinal=commandOrdinal;o.constantCaptureTracked=TRUE;
    o.matchKind=bound.kind;std::memcpy(o.shaderSha256,bound.digest.data(),bound.digest.size());
    const int indices[]{s.motion,s.motionHistory,s.color,s.colorHistory,s.accumulation};
    for(unsigned i=0;i<5;++i) {
        const auto t=sampledInfo(c,indices[i]);
        o.width[i]=t.width;o.height[i]=t.height;o.samples[i]=t.samples;o.format[i]=t.format;
    }
    if(nonempty&&cameraCapture.hasTargets()&&(!diverse||exact)&&o.samples[2]==1){
        auto sceneIdentity=pixelSrvIdentity(c,s.color);
        cameraCapture.linkScene(sceneIdentity.Get(),commandOrdinal);
    }
    if(s.constants>=0){ComPtr<ID3D11Buffer> cb;c->PSGetConstantBuffers(static_cast<UINT>(s.constants),1,cb.GetAddressOf());if(cb){D3D11_BUFFER_DESC d{};cb->GetDesc(&d);o.constantBytes=d.ByteWidth;
        // Save the single capture for an exact pass with actually bound
        // single-sample motion and companion resource. This may be a mask,
        // not HDR scene color. Never infer shader semantics from the slot.
        if(bound.kind==FC4MatchSignature&&o.samples[0]==1&&o.samples[2]==1&&
           o.width[0]&&o.height[0]&&o.width[2]&&o.height[2]&&
           constantCapture.state()==fc4native::CaptureState::armed){
            UINT first=0,count=7;ComPtr<ID3D11DeviceContext1> c1;
            if(SUCCEEDED(c->QueryInterface(IID_PPV_ARGS(c1.GetAddressOf())))){
                ComPtr<ID3D11Buffer> ranged;c1->PSGetConstantBuffers1(static_cast<UINT>(s.constants),1,ranged.GetAddressOf(),&first,&count);
                if(ranged.Get()!=cb.Get())count=0;
            }
            o.constantCaptureSubmitted=constantCapture.submit(cb.Get(),bound.digest.data(),first,count)?TRUE:FALSE;
        }
    }}
    o.passGeometryKnown=TRUE;
    o.sampledDepthSlot=bound.sampledDepthSlot;
    o.sampledDepth=sampledInfo(c,bound.sampledDepthSlot);
    // Match the motion SRV to a prior compute UAV, not just its dimensions.
    // This does not track intervening writes, indirect commands or GPU completion.
    if(s.motion>=0){
        ComPtr<ID3D11ShaderResourceView> motion;c->PSGetShaderResources(static_cast<UINT>(s.motion),1,motion.GetAddressOf());
        if(motion){
            D3D11_SHADER_RESOURCE_VIEW_DESC md{};motion->GetDesc(&md);
            if(md.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&md.Texture2D.MostDetailedMip==0){
                auto identity=wholeTextureIdentity(motion.Get());
                if(identity)for(const auto& prior:producers)if(prior.output.Get()==identity.Get()&&prior.ordinal<commandOrdinal){
                    o.computeProducerOrdinal=prior.ordinal;std::memcpy(o.computeProducerSha256,prior.digest.data(),65);
                    o.computeProducerDepth=prior.depthInfo;o.computeProducerOutput=prior.outputInfo;
                    if(bound.sampledDepthSlot>=0){
                        ComPtr<ID3D11ShaderResourceView> depth;c->PSGetShaderResources(static_cast<UINT>(bound.sampledDepthSlot),1,depth.GetAddressOf());
                        if(depth){D3D11_SHADER_RESOURCE_VIEW_DESC dd{};depth->GetDesc(&dd);
                            if(dd.ViewDimension==D3D11_SRV_DIMENSION_TEXTURE2D&&dd.Texture2D.MostDetailedMip==0)
                                o.computeDepthIdentityMatch=prior.depth&&wholeTextureIdentity(depth.Get()).Get()==prior.depth.Get();}
                    }
                    break;
                }
            }
        }
    }
    // Separate pixel prepass lead. Match either the later motion SRV or named
    // depth SRV, without treating a shader's name as its output semantics.
    auto laterMotion=pixelSrvIdentity(c,s.motion),laterDepth=pixelSrvIdentity(c,bound.sampledDepthSlot);
    const Producer* pixel=nullptr;UINT role=0;
    for(const auto& prior:pixelProducers){
        if(!prior.output||prior.ordinal>=commandOrdinal)continue;
        const bool m=laterMotion&&prior.output.Get()==laterMotion.Get();
        const bool d=laterDepth&&prior.output.Get()==laterDepth.Get();
        if(m==d)continue;
        if(!pixel||prior.ordinal>pixel->ordinal){pixel=&prior;role=m?1:2;}
    }
    if(pixel){
        o.pixelProducerOrdinal=pixel->ordinal;o.pixelProducerRole=role;
        o.pixelProducerDepth=pixel->depthInfo;o.pixelProducerMotion=pixel->motionInfo;o.pixelProducerOutput=pixel->outputInfo;
        std::memcpy(o.pixelProducerSha256,pixel->digest.data(),65);
    }
    // Sample only accepted diagnostic draws; no extra GPU work or retained views.
    D3D11_VIEWPORT vp[D3D11_VIEWPORT_AND_SCISSORRECT_OBJECT_COUNT_PER_PIPELINE]{};
    UINT n=static_cast<UINT>(std::size(vp));c->RSGetViewports(&n,vp);
    o.viewportCount=n;
    if(n==1){
        const float values[]{vp[0].TopLeftX,vp[0].TopLeftY,vp[0].Width,vp[0].Height,vp[0].MinDepth,vp[0].MaxDepth};
        bool finite=true;for(float v:values)finite=finite&&std::isfinite(v);
        if(finite){o.viewportValid=TRUE;std::memcpy(o.viewport,values,sizeof(values));}
    }
    ID3D11RenderTargetView* rawRtv[D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT]{};
    ComPtr<ID3D11DepthStencilView> dsv;
    c->OMGetRenderTargets(static_cast<UINT>(std::size(rawRtv)),rawRtv,dsv.GetAddressOf());
    std::array<ComPtr<ID3D11RenderTargetView>,D3D11_SIMULTANEOUS_RENDER_TARGET_COUNT> rtvs;
    for(unsigned i=0;i<rtvs.size();++i){rtvs[i].Attach(rawRtv[i]);if(rtvs[i])++o.renderTargetCount;}
    auto& rtv=rtvs[0];
    D3D11_RENDER_TARGET_VIEW_DESC outputView{};
    if(rtv){rtv->GetDesc(&outputView);
        if((outputView.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&outputView.Texture2D.MipSlice==0)||outputView.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS)o.output=targetInfo(rtv.Get(),static_cast<UINT>(outputView.Format));}
    if(dsv){D3D11_DEPTH_STENCIL_VIEW_DESC d{};dsv->GetDesc(&d);
        if((d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2D&&d.Texture2D.MipSlice==0)||d.ViewDimension==D3D11_DSV_DIMENSION_TEXTURE2DMS)o.depth=targetInfo(dsv.Get(),static_cast<UINT>(d.Format));}
    // A pending producer is replaced only by another eligible accepted draw.
    if(nonempty&&o.renderTargetCount==1&&rtv&&o.output.samples==1&&o.viewportValid&&
       o.viewport[0]==0&&o.viewport[1]==0&&o.viewport[2]==o.output.width&&o.viewport[3]==o.output.height&&
       o.viewport[4]==0&&o.viewport[5]==1){
        if(outputView.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2D&&outputView.Texture2D.MipSlice==0){
            auto identity=wholeTextureIdentity(rtv.Get());
            if(identity){pendingOutput.identity=std::move(identity);pendingOutput.ordinal=commandOrdinal;
                pendingOutput.target=o.output;pendingOutput.remaining=64;}
        }
    }
    incrementCounter(observations);sink(&o);
}
bool spatialDraw(ID3D11DeviceContext* c,UINT n) noexcept {
    if(presentMutationWitness||!spatialEnabled||!spatialArmed||overlayInternal||!discoverRender.load()||n<3||n>6||!onOwner(c)||!captureChain())return false;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto sha=pixelDigest(ps.Get());const std::string_view key(sha.data(),64);
    if(key==fc4native::SpatialPreview::producer){spatialPreview.observeProducer(c,captureChain(),commandOrdinal);return false;}
    if(key!=fc4native::SpatialPreview::blit)return false;
    overlayInternal=true;
    const auto hr=spatialPreview.replace(device.Get(),c,captureChain(),commandOrdinal);
    overlayInternal=false;
    if(hr==S_OK){note(27,"spatial_preview_drawn");return true;}
    if(FAILED(hr))note(28,"spatial_preview_failed",hr);
    return false;
}
// FC5 Map/Unmap bracketing adapted to the existing single MinHook owner.
// Never install another MinHook instance; always forward the original call.
bool uploadOwner(ID3D11DeviceContext* c) noexcept {
    return c==context.Get()&&captureThread()&&!contextConflict.load();
}
// Check actual immediate-context writes before forwarding, even when no
// watched resource matches. Do not touch render-owned state on a foreign
// thread. Deferred/other contexts retain existing resource invalidation.
void checkNativeWriteOwner(ID3D11DeviceContext* c,bool mutation=true,ID3D11Resource* upload=nullptr,
    unsigned operation=PresentTail::opUnknown,bool readbackAllowed=false) noexcept {
    if(mutation){
        unsigned kind=PresentTail::other;
        if(presentTailWitness&&upload&&!overlayInternal&&c==context.Get()){
            D3D11_RESOURCE_DIMENSION dimension=D3D11_RESOURCE_DIMENSION_UNKNOWN;upload->GetType(&dimension);
            if(dimension==D3D11_RESOURCE_DIMENSION_BUFFER)kind=PresentTail::bufferUpload;
            else if(readbackAllowed&&dimension==D3D11_RESOURCE_DIMENSION_TEXTURE2D&&
                fc4native::prototypePresentReadback(upload))kind=PresentTail::nonImage;
        }
        notePresentMutation(c,kind,operation);
    }
    if(active.load()&&nativeUploadEnabled&&c==context.Get()&&!captureThread()&&
       (liveDlaaActive.load()||geometryActive.load()))(void)onOwner(c);
}
HRESULT STDMETHODCALLTYPE hookMap(ID3D11DeviceContext* c,ID3D11Resource* r,UINT sub,D3D11_MAP type,UINT flags,D3D11_MAPPED_SUBRESOURCE* mapped) noexcept {
    if(privateTerminalBypass())return origMap(c,r,sub,type,flags,mapped);
    checkNativeWriteOwner(c,true,r,PresentTail::opMap,type==D3D11_MAP_READ);
    UploadScope scope;
    const auto hr=origMap(c,r,sub,type,flags,mapped);
    if(privateTerminalBypass())return hr;
    if(scope.outer&&active.load()){
        if(hr==S_OK&&type!=D3D11_MAP_READ&&uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(r,"map_write");
        if(SUCCEEDED(hr))cameraCapture.uploadMap(r,sub,type,mapped,uploadOwner(c));
        if(nativeUploadEnabled){
            const bool own=uploadOwner(c);
            // Learn eligible buffers at first successful full upload, not
            // after the consuming draw. Internal scratch/NGX calls excluded.
            if(own&&liveDlaaActive.load()&&!insideDraw&&!overlayInternal&&
               !sub&&type==D3D11_MAP_WRITE_DISCARD&&hr==S_OK&&mapped&&mapped->pData)
                fc4native::watchNativeUploadCandidate(r,false,nativeUploadMirror,motionUpload112,motionUpload128);
            fc4native::visitNativeUploadMirror(fc4native::nativeUploadSize(r),nativeUploadMirror,motionUpload112,motionUpload128,
                [&](auto& mirror) noexcept {mirror.map(r,sub,type,hr==S_OK?mapped:nullptr,own);});
        }
    }
    return hr;
}
void STDMETHODCALLTYPE hookUnmap(ID3D11DeviceContext* c,ID3D11Resource* r,UINT sub) noexcept {
    if(privateTerminalBypass())return origUnmap(c,r,sub);
    checkNativeWriteOwner(c,true,r,PresentTail::opUnmap,true);
    UploadScope scope;
    const bool observe=scope.outer&&active.load();
    // Reuse only immutable resource size across the original call; owner
    // authorization is rechecked after Unmap, as before.
    const UINT bytes=observe&&nativeUploadEnabled?fc4native::nativeUploadSize(r):0;
    if(observe){cameraCapture.uploadBeforeUnmap(r,sub,uploadOwner(c));
        if(bytes){const bool own=uploadOwner(c);
            fc4native::visitNativeUploadMirror(bytes,nativeUploadMirror,motionUpload112,motionUpload128,
                [&](auto& mirror) noexcept {mirror.beforeUnmap(r,sub,own);});}}
    origUnmap(c,r,sub);
    if(privateTerminalBypass())return;
    if(observe){cameraCapture.uploadAfterUnmap(r,sub,uploadOwner(c));
        if(bytes){const bool own=uploadOwner(c);
            fc4native::visitNativeUploadMirror(bytes,nativeUploadMirror,motionUpload112,motionUpload128,
                [&](auto& mirror) noexcept {mirror.afterUnmap(r,sub,own);});}}
}
// Invalidate before native writes. Never publish a nested legacy update
// reached through an extended API with different copy flags.
void invalidateNativeUpload(ID3D11Resource* dst) noexcept {
    fc4native::visitNativeUploadMirror(fc4native::nativeUploadSize(dst),nativeUploadMirror,motionUpload112,motionUpload128,
        [&](auto& mirror) noexcept {mirror.invalidate(dst);});
}
void publishNativeUpdate(ID3D11DeviceContext* c,ID3D11Resource* dst,UINT sub,const D3D11_BOX* box,const void* data) noexcept {
    const bool own=uploadOwner(c)&&!overlayInternal;
    if(own&&liveDlaaActive.load()&&!insideDraw&&!sub&&!box&&data)
        fc4native::watchNativeUploadCandidate(dst,true,nativeUploadMirror,motionUpload112,motionUpload128);
    fc4native::visitNativeUploadMirror(fc4native::nativeUploadSize(dst),nativeUploadMirror,motionUpload112,motionUpload128,
        [&](auto& mirror) noexcept {mirror.update(dst,sub,box,data,own);});
}
void recoverNativeSceneCopy(ID3D11DeviceContext* c,ID3D11Resource* dst,ID3D11Resource* src,
    UINT sub=0,UINT x=0,UINT y=0,UINT z=0,UINT srcSub=0,const D3D11_BOX* box=nullptr) noexcept {
    // Only the explicit shared private trial uses copied origin evidence.
    // Copy commands do not advance the draw/dispatch ordinal: preserve
    // the original producer and allow the immediately preceding draw.
    if(uploadOwner(c)&&sceneWriterActive()&&combinedCallbacks.viewportTrial&&publicationActivationSink&&
       !insideDraw&&commandOrdinal!=UINT64(-1)&&
       fc4native::fullSceneCopyRegion(geometryWidth,geometryHeight,sub,x,y,z,srcSub,box))
        sceneWriters.recoverFullCopy(c,dst,src,geometryWidth,geometryHeight,geometryInterval,commandOrdinal+1);
}
void STDMETHODCALLTYPE hookCopyRegion(ID3D11DeviceContext* c,ID3D11Resource* dst,UINT sub,UINT x,UINT y,UINT z,ID3D11Resource* src,UINT srcSub,const D3D11_BOX* box) noexcept {
    if(privateTerminalBypass())return origCopyRegion(c,dst,sub,x,y,z,src,srcSub,box);
    checkNativeWriteOwner(c,true,dst,PresentTail::opCopyRegion,true);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"copy_region");
    origCopyRegion(c,dst,sub,x,y,z,src,srcSub,box);
    if(privateTerminalBypass())return;
    if(scope.outer)recoverNativeSceneCopy(c,dst,src,sub,x,y,z,srcSub,box);
}
void STDMETHODCALLTYPE hookCopyResource(ID3D11DeviceContext* c,ID3D11Resource* dst,ID3D11Resource* src) noexcept {
    if(privateTerminalBypass())return origCopyResource(c,dst,src);
    checkNativeWriteOwner(c,true,dst,PresentTail::opCopyResource,true);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"copy_resource");
    origCopyResource(c,dst,src);
    if(privateTerminalBypass())return;
    if(scope.outer)recoverNativeSceneCopy(c,dst,src);
}
void STDMETHODCALLTYPE hookUpdate(ID3D11DeviceContext* c,ID3D11Resource* dst,UINT sub,const D3D11_BOX* box,const void* data,UINT row,UINT slice) noexcept {
    if(privateTerminalBypass())return origUpdate(c,dst,sub,box,data,row,slice);
    checkNativeWriteOwner(c,true,dst,PresentTail::opUpdate);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"update");
    origUpdate(c,dst,sub,box,data,row,slice);
    if(privateTerminalBypass())return;
    if(scope.outer&&active.load()&&nativeUploadEnabled)publishNativeUpdate(c,dst,sub,box,data);
}
void STDMETHODCALLTYPE hookCopyRegion1(ID3D11DeviceContext1* c,ID3D11Resource* dst,UINT sub,UINT x,UINT y,UINT z,ID3D11Resource* src,UINT srcSub,const D3D11_BOX* box,UINT flags) noexcept {
    if(privateTerminalBypass())return origCopyRegion1(c,dst,sub,x,y,z,src,srcSub,box,flags);
    checkNativeWriteOwner(c,true,dst,PresentTail::opCopyRegion1,true);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"copy_region1");
    origCopyRegion1(c,dst,sub,x,y,z,src,srcSub,box,flags);
    if(privateTerminalBypass())return;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(scope.outer&&!flags)recoverNativeSceneCopy(c,dst,src,sub,x,y,z,srcSub,box);
}
void STDMETHODCALLTYPE hookUpdate1(ID3D11DeviceContext1* c,ID3D11Resource* dst,UINT sub,const D3D11_BOX* box,const void* data,UINT row,UINT slice,UINT flags) noexcept {
    if(privateTerminalBypass())return origUpdate1(c,dst,sub,box,data,row,slice,flags);
    checkNativeWriteOwner(c,true,dst,PresentTail::opUpdate1);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"update1");
    origUpdate1(c,dst,sub,box,data,row,slice,flags);
    if(privateTerminalBypass())return;
    if(active.load()&&nativeUploadEnabled){
        invalidateNativeUpload(dst);
        // Complete DISCARD or legacy replacement establishes exact bytes.
        // Other flagged/partial writes remain invalid.
        if(scope.outer&&fc4native::fullNativeUpdate1(sub,box,flags))publishNativeUpdate(c,dst,sub,box,data);
    }
}
void STDMETHODCALLTYPE hookDiscardResource(ID3D11DeviceContext1* c,ID3D11Resource* dst) noexcept {
    if(privateTerminalBypass())return origDiscardResource(c,dst);
    checkNativeWriteOwner(c,true,nullptr,PresentTail::opDiscard);
    UploadScope scope;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
    if(uploadOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"discard_resource");
    origDiscardResource(c,dst);
    if(privateTerminalBypass())return;
    if(active.load()&&nativeUploadEnabled)invalidateNativeUpload(dst);
}
void STDMETHODCALLTYPE hookBegin(ID3D11DeviceContext* c,ID3D11Asynchronous* a) noexcept {
    if(privateTerminalBypass())return origBegin(c,a);
    checkNativeWriteOwner(c,false);
    std::unique_lock<std::mutex> queryLock;
    const bool observe=active.load()&&queryObserverEnabled&&c==context.Get()&&!overlayInternal;
    if(observe){
        queryLock=nativeQueries.lockSubmission();
        nativeQueries.beginLocked(a,captureThread()?commandOrdinal:0);
        noteObservedQueryLoss();
    }
    origBegin(c,a);
}
void STDMETHODCALLTYPE hookEnd(ID3D11DeviceContext* c,ID3D11Asynchronous* a) noexcept {
    if(privateTerminalBypass())return origEnd(c,a);
    checkNativeWriteOwner(c,false);
    std::unique_lock<std::mutex> queryLock;
    const bool observe=active.load()&&queryObserverEnabled&&c==context.Get()&&!overlayInternal;
    if(observe)queryLock=nativeQueries.lockSubmission();
    // Keep the observer lock across the real End. Otherwise an HDR draw
    // could slip between End submission and removal from the active set.
    origEnd(c,a);
    if(privateTerminalBypass())return;
    if(observe){
        nativeQueries.endLocked(a);
        noteObservedQueryLoss();
    }
}
void STDMETHODCALLTYPE hookExecute(ID3D11DeviceContext* c,ID3D11CommandList* list,BOOL restore) noexcept {
    if(privateTerminalBypass())return origExecute(c,list,restore);
    checkNativeWriteOwner(c,true,nullptr,PresentTail::opExecute);
    // The native-upload observer has no proof of the contents of an
    // opaque deferred list. Lose query qualification before forwarding,
    // even before geometry attachment; do not reset it at Present.
    if(active.load()&&queryObserverEnabled&&c==context.Get()&&!overlayInternal){
        // A command list has no query inventory. Mark the observer unknown
        // before forwarding so a guarded HDR pass cannot race its playback.
        nativeQueries.opaqueExecution();
        noteObservedQueryLoss();
    }
    if(active.load()&&nativeUploadEnabled){nativeUploadMirror.boundary();motionUpload112.boundary();motionUpload128.boundary();}
    if(captureThread()&&c==context.Get()){
        if(geometryActive.load()&&combinedGeometry){trialHit(TS::command_list);geometryFrame.reject();}
        // An opaque command list may write any previously joined resource.
        // Cancel outside SDK/draw callbacks; do not invent a Present boundary.
        if(liveDlaaActive.load()&&!insideDraw&&!overlayInternal){
            liveDlaaRoute.invalidateLiveInterval();
            livePublication.invalidateInterval();
            privateSrPublisher.boundary();privateSrAwaiting=privateSrBlitSubmitted=false;
            privateTrialEvaluated=false;composeClock.reset();
        }
    }
    origExecute(c,list,restore);
    if(privateTerminalBypass())return;
    if(active.load()&&nativeUploadEnabled){nativeUploadMirror.boundary();motionUpload112.boundary();motionUpload128.boundary();}
}
// Resource-altering calls retain the original D3D11 behavior. Treat
// every observed destination as opaque until another candidate draw.
void opaqueViewWrite(ID3D11DeviceContext* c,ID3D11View* view,const char* operation) noexcept {
    checkNativeWriteOwner(c,true,nullptr,PresentTail::opViewWrite);
    if(!view||!active.load()||!nativeUploadEnabled||overlayInternal)return;
    ComPtr<ID3D11Resource> r;view->GetResource(r.GetAddressOf());
    invalidateNativeUpload(r.Get());
    if(onOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(r.Get(),operation);
}
void STDMETHODCALLTYPE hookClearRtv(ID3D11DeviceContext* c,ID3D11RenderTargetView* v,const FLOAT* color) noexcept {
    if(privateTerminalBypass())return origClearRtv(c,v,color);
    opaqueViewWrite(c,v,"clear_rtv");origClearRtv(c,v,color);
}
void STDMETHODCALLTYPE hookClearDsv(ID3D11DeviceContext* c,ID3D11DepthStencilView* v,UINT flags,FLOAT depth,UINT8 stencil) noexcept {
    if(privateTerminalBypass())return origClearDsv(c,v,flags,depth,stencil);
    checkNativeWriteOwner(c,true,nullptr,PresentTail::opClearDepth);
    if(v&&uploadOwner(c)&&sceneWriterActive()&&
       ((flags&D3D11_CLEAR_DEPTH)||((flags&D3D11_CLEAR_STENCIL)&&geometryFrame.ready()&&!geometryFrame.viewportClosed()))){
        ComPtr<ID3D11Resource> r;v->GetResource(r.GetAddressOf());
        if(r){
            const auto prior=geometryFrame.firstRefusal();
            const bool completedBlit=privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&
                privateTrialComposed&&!insideDraw&&!presentMutationWitness&&nativeQueries.clear()&&!nativeQueries.lossMask()&&
                mainDepthSelection.currentMatchesSelection()&&liveDlaaRoute.completedNativePublication()&&livePublication.matchedCurrent();
            if(geometryFrame.notePrototypeRetiredDepth(v,flags,completedBlit)){
                // The native clear still runs once. No private input remains
                // dependent on this DSV; no later raster is admitted here.
                char label[128]{};
                std::snprintf(label,sizeof(label),"diagnostic_postcompose_depth_retired interval=%llu ordinal=%llu",
                    static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal));
                privatePostComposeTrace.event(L".ngx-postcompose.log",2,label);
            }else{
                geometryFrame.opaqueDepthWrite(r.Get());
                notePostComposeOpaqueDepth(prior,(flags&D3D11_CLEAR_DEPTH)?"clear_dsv_depth":"clear_dsv_stencil");
            }
            liveDlaaRoute.opaqueLiveWrite(r.Get());
        }
    }
    origClearDsv(c,v,flags,depth,stencil);
}
void STDMETHODCALLTYPE hookClearUavUint(ID3D11DeviceContext* c,ID3D11UnorderedAccessView* v,const UINT* values) noexcept {
    if(privateTerminalBypass())return origClearUavUint(c,v,values);
    opaqueViewWrite(c,v,"clear_uav_uint");origClearUavUint(c,v,values);
}
void STDMETHODCALLTYPE hookClearUavFloat(ID3D11DeviceContext* c,ID3D11UnorderedAccessView* v,const FLOAT* values) noexcept {
    if(privateTerminalBypass())return origClearUavFloat(c,v,values);
    opaqueViewWrite(c,v,"clear_uav_float");origClearUavFloat(c,v,values);
}
void STDMETHODCALLTYPE hookDiscardView(ID3D11DeviceContext1* c,ID3D11View* v) noexcept {
    if(privateTerminalBypass())return origDiscardView(c,v);
    opaqueViewWrite(c,v,"discard_view");origDiscardView(c,v);
}
void STDMETHODCALLTYPE hookClearView(ID3D11DeviceContext1* c,ID3D11View* v,const FLOAT* color,const D3D11_RECT* rects,UINT n) noexcept {
    if(privateTerminalBypass())return origClearView(c,v,color,rects,n);
    opaqueViewWrite(c,v,"clear_view");origClearView(c,v,color,rects,n);
}
void STDMETHODCALLTYPE hookDiscardView1(ID3D11DeviceContext1* c,ID3D11View* v,const D3D11_RECT* rects,UINT n) noexcept {
    if(privateTerminalBypass())return origDiscardView1(c,v,rects,n);
    opaqueViewWrite(c,v,"discard_view1");origDiscardView1(c,v,rects,n);
}
void STDMETHODCALLTYPE hookDispatchIndirect(ID3D11DeviceContext* c,ID3D11Buffer* args,UINT offset) noexcept {
    if(privateTerminalBypass())return origDispatchIndirect(c,args,offset);
    notePresentMutation(c,PresentTail::other,PresentTail::opIndirect);
    if(!overlayInternal&&onOwner(c)){
        ++commandOrdinal;recordSceneCompute(c);
        // Do not interpret the GPU-generated dispatch dimensions.
    }
    origDispatchIndirect(c,args,offset);
}
void STDMETHODCALLTYPE hookResolve(ID3D11DeviceContext* c,ID3D11Resource* dst,UINT ds,ID3D11Resource* src,UINT ss,DXGI_FORMAT fmt) noexcept {
    if(privateTerminalBypass())return origResolve(c,dst,ds,src,ss,fmt);
    checkNativeWriteOwner(c,true,nullptr,PresentTail::opResolve);
    if(active.load()&&nativeUploadEnabled&&!overlayInternal){
        invalidateNativeUpload(dst);
        if(onOwner(c)&&sceneWriterActive())recordOpaqueResourceWrite(dst,"resolve");
    }
    if(!overlayInternal&&publicationTraceOnly&&onOwner(c)&&observationEnabled)
        passTrace.resolve(dst,ds,src,ss,fmt,++commandOrdinal,captureChain());
    origResolve(c,dst,ds,src,ss,fmt);
}
void discoverNativePublication(ID3D11DeviceContext* c,UINT n,UINT start) noexcept {
    if(!discoverPublication.load()||!active.load()||overlayInternal||!captureThread()||
       contextConflict.load()||c!=context.Get()||(selectedChain.load()&&!deferredPending)||n!=4||start||!latePublication.inspecting())return;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto digest=pixelDigest(ps.Get());const std::string_view key(digest.data(),64);
    latePublication.draw(c,commandOrdinal,key==fc4native::FrameSurfaceProbe::composeShader,
        key==fc4native::PassTrace::singleSampleBlit);
}
// Internal exact-route callback: may run while overlayInternal is true.
// No public bypass of the upload-candidate export's reentrancy guard.
HRESULT WINAPI readMotionUpload(ID3D11DeviceContext* c,ID3D11Buffer* cb,float* words,UINT count,UINT64* epoch) noexcept {
    if(!nativeUploadEnabled||!active.load()||!uploadOwner(c)||!overlayInternal||!cb||!words||!epoch||!combinedGeometry)return E_INVALIDARG;
    if(count!=28&&count!=32)return E_INVALIDARG;
    const bool ready=count==28?motionUpload112.read(cb,words,count,epoch):motionUpload128.read(cb,words,count,epoch);
    if(!ready)trialHit(TS::motion_upload_missing);
    return ready?S_OK:S_FALSE;
}
bool nativeDlaaDraw(ID3D11DeviceContext* c,UINT n,UINT start) noexcept {
    // Never start a private temporal operation inside original Present.
    // The ordinary native draw still executes; pass62 retains its mutation refusal.
    if(presentMutationWitness||!liveDlaaActive.load()||overlayInternal||!captureThread()||contextConflict.load()||privateResizeGuard.suspended()||
       c!=context.Get()||captureChain()!=liveDlaaChain)return false;
    PrivateTemporalCall temporal(publicationActivationSink&&nativeUploadEnabled);
    const bool querySafe=(!nativeUploadEnabled||nativeQueries.clear())&&temporal.valid();
    // Preserve native nonwriter exemptions: an unrelated direct draw
    // under a query is not itself an attempted temporal intervention.
    // Attribute the first lost isolated snapshot before clearing its state.
    const auto pendingRefusal=[&](const char* reason) noexcept {
        if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&liveDlaaRoute.liveStage()==3){
            const auto detail=nativeQueries.describeActive(commandOrdinal);
            char label[208]{};
            std::snprintf(label,sizeof(label),"diagnostic_pending_lost_%s interval=%llu ordinal=%llu ready=%u fault=%u rejected=%u first=%u types=%u count=%u age_commands=%llu",
                reason,static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),
                unsigned(geometryFrame.ready()),unsigned(geometryFault),unsigned(geometryFrame.rejected()),
                unsigned(geometryFrame.firstRefusal()),detail.typeMask,detail.count,static_cast<unsigned long long>(detail.maxAge));
            privateTrialTrace.event(L".ngx-trial.log",29,label,S_FALSE);
        }
    };
    // Stage 3 contains isolated private inputs, not an active SDK call.
    // Retain only across known native-only query work. No intervention
    // under a query; require a fresh clear witness at actual composition.
    const bool queryWaitCandidate=!querySafe&&nativeUploadEnabled&&combinedGeometry&&publicationActivationSink&&
        privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&
        geometryWarmup.armed()&&!privateNoEvaluation()&&geometryFrame.diagnosticReady()&&
        livePublication.ready()&&liveDlaaRoute.liveInterval()==geometryInterval&&
        nativeQueries.knownActive()&&liveDlaaRoute.canAwaitLiveCompose(commandOrdinal);
    bool queryRoutePass=false;
    if(queryWaitCandidate&&n==4&&!start){
        ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        const auto digest=pixelDigest(ps.Get());const std::string_view key(digest.data(),64);
        queryRoutePass=key==fc4native::FrameSurfaceProbe::composeShader||
            key==fc4native::PassTrace::singleSampleBlit||key==fc4native::FrameSurfaceProbe::motionShader||
            key==fc4native::FrameSurfaceProbe::copyShader;
    }
    const bool queryWait=fc4native::prototypePendingQueryWait(queryWaitCandidate,nativeQueries.knownActive(),
        liveDlaaRoute.canAwaitLiveCompose(commandOrdinal),queryRoutePass);
    if(!querySafe&&!queryWait){
        pendingRefusal(queryRoutePass?"query_route_pass":"query");
        liveDlaaRoute.validatePendingGeometry(false);
    }
    // A known failed geometry interval cannot resume a pending temporal
    // acquisition. Cancel before any further motion/copy/compose inspection,
    // but keep observing the native publication pair for future recovery.
    if(combinedGeometry&&liveDlaaRoute.liveStage()){
        const bool valid=geometryReady&&!geometryFault&&!geometryWarmup.experimentalFailed()&&geometryFrame.ready()&&
            (!publicationActivationSink||fc4native::nativeFunctionalCaptureAllowed(
                combinedCallbacks.viewportTrial==TRUE,geometryFrame.coverageReady()));
        if(!valid)pendingRefusal("geometry");
        liveDlaaRoute.validatePendingGeometry(valid);
    }
    if(queryWait&&liveDlaaRoute.liveStage()==3){
        static thread_local bool queryWaitLogged=false;
        if(!queryWaitLogged){
            queryWaitLogged=true;
            const auto detail=nativeQueries.describeActive(commandOrdinal);
            char label[192]{};
            std::snprintf(label,sizeof(label),"diagnostic_pending_query_wait interval=%llu ordinal=%llu epoch=%llu types=%u count=%u age_commands=%llu",
                static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal),
                static_cast<unsigned long long>(nativeQueries.beginEpoch()),detail.typeMask,detail.count,
                static_cast<unsigned long long>(detail.maxAge));
            privateTrialTrace.event(L".ngx-trial.log",12,label);
        }
    }
    // Corroborate the preselected chain using the native compose/blit pair,
    // including the initial native-only interval. Only bounded Draw(4,0)
    // inspection; no readback, trace export or additional GPU work.
    if(n!=4||start){
        if(querySafe&&!privateNoEvaluation()&&livePublication.ready()&&liveDlaaRoute.wantsPixel()){
            if(!temporal.valid())temporal.reject();
            else {
                notePrivateResizeTemporalAttempt();
                liveDlaaRoute.liveDraw(c,{},commandOrdinal,n,start);
                if(!temporal.valid())temporal.reject();
            }
        }
        return false;
    }
    if(!livePublication.inspect())return false;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto digest=pixelDigest(ps.Get());const std::string_view key(digest.data(),64);
    if(combinedGeometry&&key==fc4native::FrameSurfaceProbe::motionShader){
        if(publicationActivationSink){
            auto candidate=liveDlaaRoute.nativeMotionDepthCandidate(c);
            trialHit(TS::motion_shader);if(candidate)trialHit(TS::motion_candidate);
            if(mainDepthSelection.motion(candidate.Get(),commandOrdinal))trialHit(TS::depth_pair);
        }
        // Learn only b0 at the exact audited matrix shader. First occurrence
        // may be too late for this interval; later complete uploads qualify.
        ComPtr<ID3D11Buffer> cb;c->PSGetConstantBuffers(0,1,cb.GetAddressOf());
        if(cb){if(!motionUpload112.watchExact(cb.Get()))motionUpload128.watchExact(cb.Get());}
    }
    const bool trialCompose=combinedGeometry&&publicationActivationSink&&key==fc4native::FrameSurfaceProbe::composeShader;
    if(trialCompose)trialHit(TS::compose_seen);
    if(key==fc4native::FrameSurfaceProbe::composeShader||key==fc4native::PassTrace::singleSampleBlit){
        ComPtr<ID3D11Texture2D> back;
        liveDlaaChain->GetBuffer(0,IID_PPV_ARGS(back.GetAddressOf()));
        if(key==fc4native::FrameSurfaceProbe::composeShader){
            if(combinedGeometry&&(combinedCallbacks.viewportTrial||
                (publicationActivationSink&&!combinedCallbacks.unjitteredEvaluationOnly)))geometryFrame.closeViewport();
            if(!livePublication.compose(c,back.Get(),commandOrdinal)){
                if(trialCompose)trialHit(TS::compose_pub_blocked);
                if(combinedGeometry)composeClock.reset();
                return false;
            }
            if(combinedGeometry){
                static const LONGLONG frequency=[]() noexcept {LARGE_INTEGER f{};return QueryPerformanceFrequency(&f)?f.QuadPart:0ll;}();
                LARGE_INTEGER now{};
                if(frequency>0&&QueryPerformanceCounter(&now))composeClock.tick(geometryInterval,now.QuadPart,frequency);
                else composeClock.reset();
            }
        }else{
            const bool joined=livePublication.blit(c,back.Get(),commandOrdinal);
            if(privateSrAwaiting&&!privateSrBlitSubmitted){
                overlayInternal=true;
                const bool covered=geometryFrame.coverageReady()&&!geometryFault&&geometryReady;
                const bool safeReplacement=querySafe&&joined&&covered&&temporal.valid();
                if(safeReplacement)notePrivateResizeTemporalAttempt();
                const auto hr=safeReplacement?privateSrPublisher.replace(device.Get(),c,liveDlaaChain,commandOrdinal):S_FALSE;
                overlayInternal=false;
                if(!temporal.valid()){
                    temporal.reject();
                    return hr==S_OK; // an issued replacement is not repeated
                }
                if(hr==S_OK){privateSrBlitSubmitted=true;return true;}
                privateSrPublisher.boundary();privateSrAwaiting=false;
                liveDlaaRoute.confirmLivePublication(false);
            }
        }
    }
    if(!livePublication.ready()){
        if(trialCompose)trialHit(TS::compose_pub_blocked);
        return false;
    }
    if(!querySafe||!liveDlaaRoute.wantsPixel()){
        if(trialCompose)trialHit(TS::compose_route_blocked);
        return false;
    }
    if(combinedGeometry&&(privateNoEvaluation()||!geometryFrame.ready()||geometryFault||
        // A native late color-only miss can preserve the seal while revoking
        // full coverage. Stop further GPU capture before motion/copy/compose.
        (publicationActivationSink&&!fc4native::nativeFunctionalCaptureAllowed(
            combinedCallbacks.viewportTrial==TRUE,geometryFrame.coverageReady()))||
        (publicationActivationSink&&!combinedCallbacks.unjitteredEvaluationOnly&&!combinedCallbacks.viewportTrial&&!geometryWarmup.armed()))){
        if(trialCompose)trialHit(TS::compose_geom_blocked);
        return false;
    }
    // A competing depth/motion pair may have appeared after the seal.
    // Never submit replacement composition using only the previous interval's main-depth selection.
    if(combinedGeometry&&publicationActivationSink&&key==fc4native::FrameSurfaceProbe::composeShader&&
       !mainDepthSelection.currentMatchesSelection()){
        if(trialCompose)trialHit(TS::compose_depth_blocked);
        pendingRefusal("depth_identity");
        geometryFrame.reject();
        liveDlaaRoute.validatePendingGeometry(false);
        return false;
    }
    if(!temporal.valid()){pendingRefusal("temporal");temporal.reject();return false;}
    const auto priorStage=liveDlaaRoute.liveStage();
    const bool composeAttempt=trialCompose&&priorStage==3;
    if(trialCompose&&!composeAttempt)trialHit(TS::compose_route_blocked);
    if(composeAttempt){
        if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt())geometryWarmup.notePrototypeComposeAttempt();
        trialHit(TS::compose_attempt);privateTrialTrace.event(L".ngx-trial.log",9,"native_compose_attempted");
    }
    overlayInternal=true;
    HRESULT composeStatus=E_UNEXPECTED;
    const bool privateSr=combinedGeometry&&combinedCallbacks.privateSrComposition;
    notePrivateResizeTemporalAttempt();
    if(composeAttempt&&liveDlaaRoute.prototypeLateDepthDirty()){
        const auto refreshed=temporal.valid()?liveDlaaRoute.refreshPrototypeLateDepth(c,commandOrdinal):E_UNEXPECTED;
        if(refreshed!=S_OK||!temporal.valid()){
            privateLateDepthTrace.event(L".ngx-late-depth.log",2,"diagnostic_late_depth_refresh_failed",refreshed==S_OK?E_UNEXPECTED:refreshed);
            overlayInternal=false;temporal.reject();return false;
        }
        privateLateDepthTrace.event(L".ngx-late-depth.log",1,"diagnostic_late_depth_refreshed");
    }
    fc4native::FrameSurfaceProbe::LiveComposeDetails routeDetails{};
    const bool traceRoute=composeAttempt&&privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt();
    const bool submitted=liveDlaaRoute.liveDraw(c,key,commandOrdinal,n,start,&composeStatus,
        traceRoute?&routeDetails:nullptr);
    if(traceRoute){
        char label[220]{};
        std::snprintf(label,sizeof(label),"diagnostic_compose_route reason=%u mask=%u candidates=%u accepted=%u refused=%u matrix=%08lx camera=%08lx callback=%u",
            unsigned(routeDetails.reason),routeDetails.guardMask,routeDetails.candidateCount,routeDetails.accepted,routeDetails.refused,
            static_cast<unsigned long>(routeDetails.matrixResult),static_cast<unsigned long>(routeDetails.cameraResult),
            unsigned(routeDetails.callbackReached));
        privateRouteTrace.event(L".ngx-route.log",unsigned(routeDetails.reason),label,composeStatus);
        if(routeDetails.restorationMask){
            std::snprintf(label,sizeof(label),"diagnostic_compose_restoration_failed interval=%llu mask=%u submitted=%u",
                static_cast<unsigned long long>(geometryInterval),routeDetails.restorationMask,unsigned(submitted));
            privateFaultTrace.event(L".ngx-fault.log",2,label,E_UNEXPECTED);
            // Preserve the already-issued draw fact, reject its history and
            // disable later experimental submissions. Never draw it twice.
            geometryFault=true;
            overlayInternal=false;
            temporal.reject();
            if(submitted&&publicationActivationSink)privateTrialComposed=true;
            return submitted;
        }
    }
    if(composeStatus==FC4_NATIVE_SUBMITTED_CANCELLED){
        // The native replacement was submitted, but the host revoked its
        // history. Fail closed without replay or successful compose count.
        geometryFault=true;
        privateFaultTrace.event(L".ngx-fault.log",3,"native_compose_submitted_cancelled",E_ABORT);
        overlayInternal=false;
        temporal.reject();
        if(submitted&&publicationActivationSink)privateTrialComposed=true;
        return submitted;
    }
    if(!temporal.valid()){
        overlayInternal=false;
        temporal.reject();
        // Keep the issued-composition fact for the final abort/history
        // predicate, but never acknowledge this operation as a valid join.
        if(submitted&&publicationActivationSink)privateTrialComposed=true;
        return submitted;
    }
    if(privateSr&&!combinedCallbacks.unjitteredEvaluationOnly&&composeStatus==FC4_NATIVE_PRIVATE_COMPOSED){
        ComPtr<ID3D11ShaderResourceView> privateColor;
        if(liveDlaaRoute.readPrivateColor(privateColor.GetAddressOf())==S_OK&&
           privateSrPublisher.observePrivateProducer(c,liveDlaaChain,commandOrdinal,privateColor.Get(),true)){
            privateSrAwaiting=true;privateSrBlitSubmitted=false;
        }else liveDlaaRoute.confirmLivePublication(false);
    }
    const bool evaluated=liveDlaaRoute.takeLiveEvaluationOnly();
    overlayInternal=false;
    if(evaluated&&combinedGeometry&&publicationActivationSink&&
       (combinedCallbacks.unjitteredEvaluationOnly||(combinedCallbacks.viewportTrial&&!geometryWarmup.armed()))){
        privateTrialEvaluated=true;
        privateTrialTrace.event(L".ngx-trial.log",27,privateSr?"native_quality_isolated_evaluation_succeeded":"native_isolated_evaluation_succeeded");
    }
    if(combinedGeometry&&publicationActivationSink){
        const auto stage=liveDlaaRoute.liveStage();
        if(priorStage==1&&stage==2&&key==fc4native::FrameSurfaceProbe::motionShader){trialHit(TS::motion_captured);privateTrialTrace.event(L".ngx-trial.log",7,"native_motion_captured");}
        if(priorStage==2&&stage==3&&key==fc4native::FrameSurfaceProbe::copyShader){trialHit(TS::copy_joined);privateTrialTrace.event(L".ngx-trial.log",8,"native_motion_copy_joined");}
        if(composeAttempt)privateTrialTrace.event(L".ngx-trial.log",28,"native_compose_returned",composeStatus);
    }
    if(submitted&&publicationActivationSink){
        privateTrialComposed=true;
        if(privatePermissiveDiagnostic){trialHit(TS::diagnostic_compose);privateDiagnosticTrace.event(L".ngx-permissive.log",3,"diagnostic_compose_submitted");}
        else {trialHit(TS::compose_ok);privateTrialTrace.event(L".ngx-trial.log",1,"native_dlaa_compose_submitted");}
    }
    return submitted;
}
bool sceneGeometryDepthExtent(ID3D11DeviceContext* c,ComPtr<ID3D11DepthStencilView>& depth,UINT& width,UINT& height) noexcept {
    width=height=0;
    c->OMGetRenderTargets(0,nullptr,depth.GetAddressOf());
    if(!depth)return false;
    D3D11_DEPTH_STENCIL_VIEW_DESC dv{};depth->GetDesc(&dv);
    if(dv.Format!=DXGI_FORMAT_D32_FLOAT_S8X24_UINT||dv.ViewDimension!=D3D11_DSV_DIMENSION_TEXTURE2D||dv.Texture2D.MipSlice)return false;
    ComPtr<ID3D11Resource> dr;depth->GetResource(dr.GetAddressOf());ComPtr<ID3D11Texture2D> dt;
    if(!dr||FAILED(dr.As(&dt)))return false;
    D3D11_TEXTURE2D_DESC dd{};dt->GetDesc(&dd);
    if(!dd.Width||!dd.Height||dd.SampleDesc.Count!=1||dd.SampleDesc.Quality||
       dd.ArraySize!=1||dd.MipLevels!=1)return false;
    width=dd.Width;height=dd.Height;return true;
}
bool sceneGeometryDepth(ID3D11DeviceContext* c,ComPtr<ID3D11DepthStencilView>& depth) noexcept {
    UINT width{},height{};
    return sceneGeometryDepthExtent(c,depth,width,height)&&width==geometryWidth&&height==geometryHeight;
}
bool sharedCameraCandidate(ID3D11DeviceContext* c) noexcept {
    ComPtr<ID3D11GeometryShader> gs;c->GSGetShader(gs.GetAddressOf(),nullptr,nullptr);
    if(gs){
        std::array<char,65> sha{};auto source=geometryCameraRegistry.boundSource(c,sha);
        return source&&(geometryStageLinks.matches(c)||geometryStageLinks.matchesTessellatedGeometry(c,gs.Get(),nullptr,nullptr,nullptr,source.Get()));
    }
    ComPtr<ID3D11DomainShader> ds;c->DSGetShader(ds.GetAddressOf(),nullptr,nullptr);
    if(ds){
        std::array<char,65> sha{};ComPtr<ID3D11DomainShader> exact;
        auto source=domainCameraRegistry.boundSource(c,sha,&exact);
        return source&&exact.Get()==ds.Get()&&geometryStageLinks.matchesTessellation(c,exact.Get());
    }
    char sha[65]{};return cameraCapture.geometryCandidate(c,sha)!=0;
}
void observeSharedCamera(ID3D11DeviceContext* c,bool compare=false) noexcept {
    auto wants=[&]() noexcept {return compare?liveDlaaRoute.wantsLiveCameraComparison():liveDlaaRoute.wantsLiveCamera();};
    if(!wants())return;
    // Select the final raster stage first. A VS-only camera witness
    // cannot pass observeLiveCamera while a GS is bound; avoid the
    // doomed inspection and duplicate stage/viewport/CB queries.
    ComPtr<ID3D11GeometryShader> boundGS;c->GSGetShader(boundGS.GetAddressOf(),nullptr,nullptr);
    if(boundGS){
        std::array<char,65> gsSha{};ComPtr<ID3D11GeometryShader> gs;
        auto source=geometryCameraRegistry.boundSource(c,gsSha,&gs);
        if(source&&gs.Get()==boundGS.Get()){
            if(geometryStageLinks.matches(c))
                liveDlaaRoute.observeLiveCamera(c,true,commandOrdinal,true,gs.Get(),compare);
            else{
                ComPtr<ID3D11HullShader> hs;ComPtr<ID3D11DomainShader> ds;
                D3D11_PRIMITIVE_TOPOLOGY topology{};
                if(geometryStageLinks.matchesTessellatedGeometry(c,gs.Get(),&hs,&ds,&topology,source.Get())&&nativeUploadMirror.watch(source.Get()))
                    liveDlaaRoute.observeLiveCamera(c,true,commandOrdinal,true,gs.Get(),compare,ds.Get(),hs.Get(),topology);
            }
        }
        return;
    }
    ComPtr<ID3D11DomainShader> boundDS;c->DSGetShader(boundDS.GetAddressOf(),nullptr,nullptr);
    if(boundDS){
        std::array<char,65> sha{};ComPtr<ID3D11DomainShader> ds;ComPtr<ID3D11HullShader> hs;
        auto source=domainCameraRegistry.boundSource(c,sha,&ds);
        if(source&&ds.Get()==boundDS.Get()&&geometryStageLinks.matchesTessellation(c,ds.Get(),&hs)&&
           nativeUploadMirror.watch(source.Get()))
            liveDlaaRoute.observeLiveCamera(c,true,commandOrdinal,true,nullptr,compare,ds.Get(),hs.Get());
        return;
    }
    ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
    char sha[65]{};
    if(cameraCapture.geometryCandidateForShader(vs.Get(),sha)){
        const auto reflected=blitVertices.lookup(vs.Get());
        liveDlaaRoute.observeLiveCamera(c,true,commandOrdinal,
            reflected.viewportIndex==fc4native::ViewportIndexOutput::absent,nullptr,compare);
    }
}
// Private selected-raster witness, stack-local under the existing
// synchronous owner contract. Query generation catches an entire observed
// Begin/End between early qualification and the actual draw trampoline.
struct PrivateRasterWitness {
    bool enabled{},query{};
    UINT64 interval{},epoch{};
    explicit PrivateRasterWitness(bool check,bool checkQuery) noexcept:
        enabled(check),query(check&&checkQuery),interval(geometryInterval),
        epoch(query?nativeQueries.beginEpoch():0){}
    bool valid() const noexcept {
        return !enabled||(!presentMutationWitness&&active.load()&&captureThread()&&geometryActive.load()&&geometryReady&&!geometryFault&&
            !contextConflict.load()&&!privateResizeGuard.suspended()&&captureChain()==geometryChain&&
            interval==geometryInterval&&!geometryFrame.rejected()&&(!query||nativeQueries.clearSince(epoch)));
    }
    static bool admit(void* p) noexcept {return static_cast<PrivateRasterWitness*>(p)->valid();}
    void reject() const noexcept {
        geometryFrame.reject();
        liveDlaaRoute.validatePendingGeometry(false);
    }
};
template<class Draw> bool nativeViewportDraw(ID3D11DeviceContext* c,ID3D11DepthStencilView* depth,FC4DrawKind kind,UINT elements,UINT instances,Draw& original) noexcept {
    if(geometryFrame.viewportClosed())return false;
    auto miss=[&]() noexcept {geometryFrame.uncovered(depth);return false;};
    // Existing exact screen-pass exemptions remain useful, but material
    // admission below uses actual state, not a list of VS/PS digests.
    if(kind==FC4DrawDirect&&elements<=6&&instances==1){
        ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        const auto known=blitVertices.lookup(vs.Get());
        if(fc4native::archivedNonCameraVertex(std::string_view(known.sha.data(),64))&&
           fc4native::nonCameraColorPass(c,depth,std::string_view(known.sha.data(),64))){trialHit(TS::non_camera_exempt);return false;}
    }
    // The selected main-depth native camera witness is independent of
    // material coverage while all original draws are still unshifted.
    // The camera observer retains its exact shader/range/viewport/depth
    // and fresh CPU upload checks. Armed draws retain the old ordering.
    const bool nativePreflight=publicationActivationSink&&!geometryWarmup.armed();
    if(nativePreflight&&!geometryFrame.ready()&&elements&&instances)observeSharedCamera(c,true);
    auto pass=fc4native::viewportPassState(c,depth,geometryWidth,geometryHeight,pixelColorSlots);
    if(pass.role==fc4native::ViewportPassRole::nativeOverlay){trialHit(TS::non_camera_exempt);return false;}
    // A query may end before compose. Do not shift subsequent selected
    // scene draws after forwarding an unsafe one, or count this interval
    // as a successful native preflight. Native overlays stay exempt.
    PrivateRasterWitness rasterWitness(publicationActivationSink!=nullptr,nativeUploadEnabled);
    if(publicationActivationSink&&nativeUploadEnabled&&
       !geometryFrame.requireRasterBoundary(nativeQueries.clear())){
        liveDlaaRoute.validatePendingGeometry(false);return false;
    }
    if(pass.role!=fc4native::ViewportPassRole::scene){
        trialHit(TS::binding_rejected);trialHit(TS::bind_viewport);
        // On an unarmed private interval no draw has been shifted. Continue
        // validating native inputs independently; never count this draw as
        // covered and never arm jitter from this interval.
        if(nativePreflight&&pass.nativeInputReadOnly&&geometryFrame.canViewportLate(depth))
            geometryFrame.viewportLatePreflightRefused(depth,S_FALSE,true);
        else if(!geometryFrame.viewportCapturedRasterMiss(depth,nativePreflight,liveDlaaRoute.liveStage()==3))
            geometryFrame.viewportClassificationMiss(depth,nativePreflight);
        return false;
    }
    const bool late=geometryFrame.ready();
    if(late){
        // The number of ordinary color outputs is not a raster constraint.
        // The shared viewport hypothesis covers depth-tested color-only
        // passes with the same shift; depth/stencil/motion writers are still
        // forbidden after the seal, as are unknown render roles.
        if(!pass.lateNativeColorOnly()||!geometryFrame.canViewportLate(depth)){
            if(geometryFrame.viewportCapturedRasterMiss(depth,nativePreflight,liveDlaaRoute.liveStage()==3))return false;
            return miss();
        }
    }
    else if(!geometryFrame.canAttempt(depth)||!geometryFrame.begin(combinedCallbacks,geometryInterval,geometryWidth,geometryHeight))return miss();
    if(!nativePreflight&&!late&&elements&&instances)observeSharedCamera(c,true);
    FC4NativeGeometryDraw info{};info.context=c;info.depth=depth;info.width=geometryWidth;info.height=geometryHeight;
    info.interval=geometryInterval;info.ordinal=commandOrdinal;info.kind=kind;info.elements=elements;info.instances=instances;
    info.fixedJitter=TRUE;info.jitter[0]=geometryFrame.jitter()[0];info.jitter[1]=geometryFrame.jitter()[1];
    info.vertexClass=6;info.viewportMotionTarget=pass.motion.Get();info.viewportLateColorOnly=late?TRUE:FALSE;
    // Reuse creation-time reflection, not a material/digest allowlist.
    // The host rechecks any supplied final-stage identity on every layout.
    // A verified slot-zero route leaves every unused viewport untouched.
    ComPtr<ID3D11VertexShader> viewportVS;c->VSGetShader(viewportVS.GetAddressOf(),nullptr,nullptr);
    ComPtr<ID3D11GeometryShader> viewportGS;
    ComPtr<ID3D11DomainShader> viewportDS;
    c->GSGetShader(viewportGS.GetAddressOf(),nullptr,nullptr);
    if(!viewportGS)c->DSGetShader(viewportDS.GetAddressOf(),nullptr,nullptr);
    if(viewportGS){
        // Exact creation-time output reflection proves viewport routing
        // independently of camera layout. Camera capture/linkage is unchanged.
        if(geometryStageLinks.viewportZero(viewportGS.Get())){
            info.geometry=viewportGS.Get();info.viewportZeroVerified=TRUE;
        }
    }else if(viewportDS){
        if(geometryStageLinks.viewportZeroDomain(viewportDS.Get())){
            info.viewportDomain=viewportDS.Get();info.viewportZeroVerified=TRUE;
        }
    }else if(viewportVS&&blitVertices.lookup(viewportVS.Get()).viewportIndex==fc4native::ViewportIndexOutput::absent){
        info.vertex=viewportVS.Get();info.viewportZeroVerified=TRUE;
    }
    fc4native::NativeGeometryFrame::PreparedRaster prepared;
    if(!geometryFrame.prepareRaster(depth,late,prepared))return miss();
    if(!rasterWitness.valid()){rasterWitness.reject();return false;}
    if(!geometryWarmup.armed()){
        info.preflightOnly=TRUE;bool called=false;
        const auto forbidden=[](void* p) noexcept {*static_cast<bool*>(p)=true;};
        notePrivateResizeTemporalAttempt();
        const auto hr=geometryCallbacks.apply(geometryCallbacks.user,&info,forbidden,&called);
        if(called){geometryFault=true;geometryFrame.reject();trialHit(TS::preflight_rejected);}
        else if(!rasterWitness.valid()){rasterWitness.reject();trialHit(TS::preflight_rejected);}
        else if(hr==S_OK&&geometryFrame.commitRaster(prepared)){trialHit(TS::preflight_ok);}
        else {
            trialHit(TS::preflight_rejected);
            // Layout refusal before seal does not block isolated native
            // evaluation, but does block arming. Other failures stay hard.
            if(late)geometryFrame.viewportLatePreflightRefused(depth,hr,nativePreflight);
            else geometryFrame.viewportPreflightRefused(depth,hr,nativePreflight);
        }
        return false;
    }
    fc4native::NativeDrawSubmission<Draw> submit{original};bool consistent=false;
    if(rasterWitness.enabled){submit.admit=PrivateRasterWitness::admit;submit.admissionUser=&rasterWitness;}
    notePrivateResizeTemporalAttempt();
    const bool issued=submit.apply(geometryCallbacks,info,consistent);
    if(publicationActivationSink&&!privateJitterOnly)geometryWarmup.noteExperimentalSubmission(issued);
    bool committed=false;
    if(!consistent){geometryFault=true;geometryFrame.reject();}
    else if(submit.boundaryRefused)rasterWitness.reject();
    else if(issued){
        committed=geometryFrame.commitRaster(prepared);
        if(committed)privateTrialTrace.event(L".ngx-trial.log",4,"native_viewport_geometry_submitted");
    }else geometryFrame.uncovered(depth);
    trialHit(committed?TS::jitter_ok:TS::jitter_rejected);return issued;
}
template<class Draw> bool nativeGeometryDraw(ID3D11DeviceContext* c,FC4DrawKind kind,UINT elements,UINT instances,RasterDraw& census,Draw&& original) noexcept {
    if(presentMutationWitness){census.set(RasterDisposition::pipelineBlocked);return false;} // native raster only during original Present
    // Do not freeze the private chain or create NGX during a mere loading
    // screen publication. Use the archived camera identity before selection.
    if((publicationActivationSink||latePublication.qualityDiscovery())&&discoverPublication.load()&&active.load()&&
       captureThread()&&(!selectedChain.load()||deferredPending)&&!overlayInternal&&!contextConflict.load()&&
       c==context.Get()&&elements&&instances&&latePublication.inspecting()&&
       ((sharedRasterDiscovery||latePublication.qualityDiscovery())?sharedCameraCandidate(c):cameraCapture.matchesLiveCamera(c))){
        ComPtr<ID3D11DepthStencilView> depth;UINT width{},height{};
        if(sceneGeometryDepthExtent(c,depth,width,height)&&latePublication.camera(width,height))
            privateTrialTrace.event(L".ngx-trial.log",22,"native_selection_camera_seen");
    }
    if(!geometryActive.load()||!active.load()||overlayInternal||!captureThread()||privateResizeGuard.suspended()||
       contextConflict.load()||c!=context.Get()||captureChain()!=geometryChain||
       !geometryReady||geometryFault||geometryWarmup.experimentalFailed()||((!elements||!instances)&&!(combinedGeometry&&combinedCallbacks.viewportTrial&&kind==FC4DrawUnknown))||
       (combinedGeometry&&(!livePublication.ready()||geometryFrame.rejected()))){census.set(RasterDisposition::pipelineBlocked);return false;}
    // Private discovery intervals remain entirely native. Once learned,
    // never jitter auxiliary depth or ignore an unknown main-depth draw.
    if(combinedGeometry&&publicationActivationSink&&!mainDepthSelection.ready()){census.set(RasterDisposition::noPrimaryDepth);return false;}
    // An unknown VS must not silently count as coverage. Track the actual
    // candidate depth identity even before the first approved camera draw.
    ComPtr<ID3D11DepthStencilView> depth;
    if(!sceneGeometryDepth(c,depth)){census.set(RasterDisposition::noSceneExtent);return false;}
    if(combinedGeometry&&publicationActivationSink&&!mainDepthSelection.matches(depth.Get())){census.set(RasterDisposition::otherDepth);return false;}
    trialHit(TS::main_draw);
    // Owner Pass114: a color-masked stencil preparation follows the
    // completed native blit and retired-depth clear. Do not feed it into
    // the closed 3D projection classifier; forward exactly once natively.
    if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&privateTrialComposed&&
       nativeQueries.clear()&&!nativeQueries.lossMask()&&mainDepthSelection.currentMatchesSelection()&&
       liveDlaaRoute.completedNativePublication()&&livePublication.matchedCurrent()&&
       geometryFrame.prototypeRetiredStencilPass(c,depth.Get())){
        ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
        ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        const auto vertex=blitVertices.lookup(vs.Get());const auto pixel=pixelDigest(ps.Get());
        if(std::string_view(vertex.sha.data(),64)=="7b308974ced279d56f4d899abd3c426201018a8e4aaeb8a056521961f48d8236"&&
           std::string_view(pixel.data(),64)=="5983c82ad630d1ded2f4827cc46f75dfc72fc9125f43aebdf51d97469f8d379c"){
            char label[144]{};
            std::snprintf(label,sizeof(label),"diagnostic_postcompose_stencil_native interval=%llu ordinal=%llu",
                static_cast<unsigned long long>(geometryInterval),static_cast<unsigned long long>(commandOrdinal));
            privatePostComposeTrace.event(L".ngx-postcompose.log",4,label);
            census.set(RasterDisposition::outsideProjection);return false;
        }
    }
    // Native writer already classified at this exact ordinal. Leave its
    // raster untouched and do not extend the sealed jitter witness.
    if(privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&
       liveDlaaRoute.prototypeLateDepthWriter(commandOrdinal)){
        census.set(RasterDisposition::outsideProjection);return false;
    }
    if(combinedGeometry&&combinedCallbacks.viewportTrial){census.set(RasterDisposition::outsideProjection);return nativeViewportDraw(c,depth.Get(),kind,elements,instances,original);}
    if(combinedGeometry&&combinedCallbacks.unjitteredEvaluationOnly){
        census.set(RasterDisposition::outsideProjection);
        // Deliberately leave every native draw unmodified, including
        // unknown shaders. Capture only a fresh exact camera witness on
        // the selected depth; the existing typed route joins at conversion.
        // Both explicit isolated modes select against the actual native
        // temporal matrix, rather than retaining the first plausible upload.
        const bool first=liveDlaaRoute.wantsLiveCamera();
        if(liveDlaaRoute.wantsLiveCameraComparison()){
            observeSharedCamera(c,true);
            // Only the first accepted witness establishes the native depth
            // and begin/seal contract. Later candidates are CPU comparisons
            // on that depth; they may veto or refine, never add coverage.
            if(first){
                ComPtr<ID3D11Resource> resource;depth->GetResource(resource.GetAddressOf());
                if(liveDlaaRoute.matchesLiveCameraDepth(resource.Get(),commandOrdinal+1)&&
                   geometryFrame.begin(combinedCallbacks,geometryInterval,geometryWidth,geometryHeight))geometryFrame.observeNative(depth.Get());
            }
        }
        return false;
    }
    // Classify proven nonwriters before any camera policy or adapter call.
    // A recognized shader can still be an occlusion/masked pass; its
    // invalid or irrelevant camera constants must not veto scene coverage.
    // No callback, camera witness or coverage count is produced here.
    if(combinedGeometry&&publicationActivationSink&&nativeUploadEnabled&&
       fc4native::projectionNativeNonwriter(c,depth.Get(),geometryWidth,geometryHeight,pixelColorSlots)){
        census.set(RasterDisposition::exemptNonwriter);trialHit(TS::non_camera_exempt);return false;
    }
    // Same rule for projection preflight and actual shifted raster. Keep
    // coverage-only census inspecting native shaders without injection.
    PrivateRasterWitness rasterWitness(combinedGeometry&&publicationActivationSink,nativeUploadEnabled&&!privateCoverageOnly);
    if(combinedGeometry&&publicationActivationSink&&nativeUploadEnabled&&!privateCoverageOnly&&
       !geometryFrame.requireRasterBoundary(nativeQueries.clear())){
        census.set(RasterDisposition::pipelineBlocked);liveDlaaRoute.validatePendingGeometry(false);return false;
    }
    ComPtr<ID3D11VertexShader> vs;c->VSGetShader(vs.GetAddressOf(),nullptr,nullptr);
    char vertexSha[65]{};
    bool stableVaryings=false;
    fc4native::GeometryRefusal refusal{};
    auto vertexClass=cameraCapture.geometryCandidateForShader(vs.Get(),vertexSha,&stableVaryings,&refusal);
    // Prefer the actual final raster stage. A positive upstream VS
    // candidate must not prevent the separately guarded GS/DS route.
    // Public VS-only callback behavior remains unchanged.
    if(vertexClass&&combinedGeometry&&publicationActivationSink&&nativeUploadEnabled&&
       !fc4native::finalVertexProjectionStage(c)){
        vertexClass=0;stableVaryings=false;std::memset(vertexSha,0,sizeof(vertexSha));
    }
    if(!vertexClass&&!combinedGeometry){census.set(RasterDisposition::outsideProjection);return false;}
    ComPtr<ID3D11Buffer> geometrySource;
    ComPtr<ID3D11GeometryShader> exactGeometry;
    ComPtr<ID3D11DomainShader> exactDomain;
    ComPtr<ID3D11HullShader> exactHull;
    D3D11_PRIMITIVE_TOPOLOGY exactTopology{};
    if(!vertexClass&&vs&&combinedGeometry&&publicationActivationSink&&nativeUploadEnabled){
        std::array<char,65> geometrySha{};
        auto source=geometryCameraRegistry.boundSource(c,geometrySha,&exactGeometry);
        if(source&&exactGeometry&&geometryStageLinks.matches(c)){
            nativeUploadMirror.watch(source.Get());
            ComPtr<ID3D11PixelShader> pixel;c->PSGetShader(pixel.GetAddressOf(),nullptr,nullptr);
            bool coverage=false,materialCandidate=false;
            unsigned slots=fc4native::unknownPixelColorSlots;
            const auto psIdentity=pixelDigest(pixel.Get(),&coverage,&materialCandidate,nullptr,nullptr,nullptr,nullptr,&slots);
            const auto vsIdentity=blitVertices.lookup(vs.Get());
            // Depth-only or an archived motion PS linked to a GS whose
            // previous clip varying is proven stable at every emission.
            if(vsIdentity.sha[0]&&!vsIdentity.sha[64]){
                if((!pixel||(psIdentity[0]&&coverage))&&
                   fc4native::depthOnlyRasterState(c,depth.Get(),pixel.Get(),bool(pixel)))vertexClass=4;
                else if(pixel&&materialCandidate&&psIdentity[0]&&
                    fc4native::projectionMaterialColorCandidate(c,depth.Get(),geometryWidth,geometryHeight,pixel.Get(),slots,nullptr,!geometryFrame.ready())){
                    // Registered GS analysis already proves other outputs
                    // invariant at each emission; matches() joins VS->GS->PS.
                    vertexClass=11;
                }else if(pixel&&fc4native::archivedMotionPixel(std::string_view(psIdentity.data(),64))){
                    fc4native::CameraLayout layout{};std::array<char,65> verifiedSha{};
                    if(geometryCameraRegistry.lookup(exactGeometry.Get(),layout,verifiedSha)&&verifiedSha==geometrySha&&
                       layout.motionVaryingCandidate){
                        ComPtr<ID3D11Buffer> pixelSource;c->PSGetConstantBuffers(0,1,pixelSource.GetAddressOf());
                        if(fc4native::watchProjectionUpload(nativeUploadMirror,pixelSource.Get()))vertexClass=5;
                    }
                }
                if(vertexClass&&fc4native::watchProjectionUpload(nativeUploadMirror,source.Get())){geometrySource=source;std::memcpy(vertexSha,vsIdentity.sha.data(),65);}
                else vertexClass=0;
            }
        }
        if(!geometrySource&&source&&exactGeometry&&
           geometryStageLinks.matchesTessellatedGeometry(c,exactGeometry.Get(),&exactHull,&exactDomain,&exactTopology,source.Get())){
            // Registered final GS guarantees invariant ordinary outputs.
            // Depth and ordinary material are separate from motion admission.
            const auto vsIdentity=blitVertices.lookup(vs.Get());
            ComPtr<ID3D11PixelShader> pixel;c->PSGetShader(pixel.GetAddressOf(),nullptr,nullptr);
            if(vsIdentity.sha[0]&&!vsIdentity.sha[64]){
                bool coverage=false,materialCandidate=false;
                unsigned slots=fc4native::unknownPixelColorSlots;
                const auto psIdentity=pixelDigest(pixel.Get(),&coverage,&materialCandidate,nullptr,nullptr,nullptr,nullptr,&slots);
                if((!pixel||(psIdentity[0]&&coverage))&&
                   fc4native::depthOnlyRasterState(c,depth.Get(),pixel.Get(),bool(pixel)))vertexClass=12;
                else if(pixel&&materialCandidate&&psIdentity[0]&&
                    fc4native::projectionMaterialColorCandidate(c,depth.Get(),geometryWidth,geometryHeight,pixel.Get(),slots,nullptr,!geometryFrame.ready()))vertexClass=13;
                else if(pixel&&fc4native::archivedMotionPixel(std::string_view(psIdentity.data(),64))){
                    fc4native::CameraLayout layout{};std::array<char,65> verifiedSha{};
                    if(geometryCameraRegistry.lookup(exactGeometry.Get(),layout,verifiedSha)&&verifiedSha==geometrySha&&layout.motionVaryingCandidate){
                        ComPtr<ID3D11Buffer> pixelSource;c->PSGetConstantBuffers(0,1,pixelSource.GetAddressOf());
                        if(fc4native::watchProjectionUpload(nativeUploadMirror,pixelSource.Get()))vertexClass=14;
                    }
                }
                if(vertexClass&&fc4native::watchProjectionUpload(nativeUploadMirror,source.Get())){
                    geometrySource=source;std::memcpy(vertexSha,vsIdentity.sha.data(),65);
                }else vertexClass=0;
            }
        }
        if(!geometrySource){exactGeometry.Reset();exactDomain.Reset();exactHull.Reset();exactTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;}
        // Final DS projection is narrower than viewport camera discovery.
        // Do not infer upstream camera invariance from structural linkage.
        if(!vertexClass){
            std::array<char,65> domainSha{};
            auto dsSource=domainCameraRegistry.boundSource(c,domainSha,&exactDomain);
            ComPtr<ID3D11PixelShader> pixel;c->PSGetShader(pixel.GetAddressOf(),nullptr,nullptr);
            const auto vsIdentity=blitVertices.lookup(vs.Get());
            if(dsSource&&exactDomain&&vsIdentity.sha[0]&&!vsIdentity.sha[64]&&
               geometryStageLinks.matchesTessellation(c,exactDomain.Get(),&exactHull,&exactTopology,true,dsSource.Get())){
                bool coverage=false,materialCandidate=false;
                unsigned slots=fc4native::unknownPixelColorSlots;
                const auto psIdentity=pixelDigest(pixel.Get(),&coverage,&materialCandidate,nullptr,nullptr,nullptr,nullptr,&slots);
                if((!pixel||(psIdentity[0]&&coverage&&geometryStageLinks.matchesDomainMaterial(exactDomain.Get(),pixel.Get())))&&
                   fc4native::depthOnlyRasterState(c,depth.Get(),pixel.Get(),bool(pixel)))vertexClass=8;
                else if(pixel&&materialCandidate&&psIdentity[0]&&
                    geometryStageLinks.matchesDomainMaterial(exactDomain.Get(),pixel.Get())&&
                    fc4native::projectionMaterialColorCandidate(c,depth.Get(),geometryWidth,geometryHeight,pixel.Get(),slots,nullptr,!geometryFrame.ready()))vertexClass=9;
                else if(pixel&&fc4native::archivedMotionPixel(std::string_view(psIdentity.data(),64))&&
                    geometryStageLinks.matchesDomainMaterial(exactDomain.Get(),pixel.Get())){
                    fc4native::CameraLayout layout{};std::array<char,65> verifiedSha{};
                    if(domainCameraRegistry.lookup(exactDomain.Get(),layout,verifiedSha)&&verifiedSha==domainSha&&
                       layout.motionVaryingCandidate){
                        ComPtr<ID3D11Buffer> pixelSource;c->PSGetConstantBuffers(0,1,pixelSource.GetAddressOf());
                        if(fc4native::watchProjectionUpload(nativeUploadMirror,pixelSource.Get()))vertexClass=10;
                    }
                }
                // DS registration excludes patched-row dependencies in
                // other outputs; motion additionally requires previous clip.
                if(vertexClass&&fc4native::watchProjectionUpload(nativeUploadMirror,dsSource.Get())){
                    geometrySource=dsSource;std::memcpy(vertexSha,vsIdentity.sha.data(),65);
                }else vertexClass=0;
            }
            if(!geometrySource){exactDomain.Reset();exactHull.Reset();exactTopology=D3D11_PRIMITIVE_TOPOLOGY_UNDEFINED;}
        }
    }
    if(!vertexClass){
        // Only the built-in private route has this exact offline evidence.
        // Do not count exempt native passes as preflight/jitter submissions.
        // The draw hook still submits the original and the existing scene
        // writer ledger has already observed its outputs.
        if(publicationActivationSink&&combinedGeometry&&refusal==fc4native::GeometryRefusal::unregistered){
            const auto identity=blitVertices.lookup(vs.Get());
            if(!identity.sha[64]){
                const std::string_view sha(identity.sha.data(),64);
                if(fc4native::archivedNonCameraVertex(sha)){
                    if(fc4native::nonCameraColorPass(c,depth.Get(),sha)){
                        census.set(RasterDisposition::exemptNonwriter);trialHit(TS::non_camera_exempt);return false;
                    }
                    trialHit(TS::non_camera_state_rejected);
                }
            }
        }
        census.set(RasterDisposition::rejected);
        trialHit(TS::vertex_rejected);
        if(publicationActivationSink){
            using R=fc4native::GeometryRefusal;
            switch(refusal){
            case R::missingShader:trialHit(TS::vs_null);break;
            case R::unregistered:trialHit(TS::vs_unknown);break;
            case R::layout:trialHit(TS::vs_layout);break;
            case R::dependencyAnalysis:trialHit(TS::vs_analysis);break;
            case R::missingProjectionRows:trialHit(TS::vs_projection);break;
            case R::additionalRows:trialHit(TS::vs_extra_rows);break;
            default:break;
            }
            const auto identity=blitVertices.lookup(vs.Get());
            if(!identity.sha[0])trialHit(TS::vs_no_identity);
            else {
                // At most eight unique rejected shader identities, no shader
                // contents or per-draw disk writes after the bounded sample.
                static std::array<std::array<char,65>,8> rejected{};
                for(unsigned i=0;i<rejected.size();++i){
                    if(rejected[i]==identity.sha)break;
                    if(!rejected[i][0]){
                        rejected[i]=identity.sha;
                        char label[128]{};
                        std::snprintf(label,sizeof(label),"rejected_vs_reason_%u_sha_%s",static_cast<unsigned>(refusal),identity.sha.data());
                        privateTrialTrace.event(L".ngx-trial.log",14+i,label,S_FALSE);break;
                    }
                }
            }
        }
        if(privateRasterSurvey()){
            const auto identity=blitVertices.lookup(vs.Get());
            ComPtr<ID3D11PixelShader> rejectedPixel;c->PSGetShader(rejectedPixel.GetAddressOf(),nullptr,nullptr);
            const auto rejectedPs=pixelDigest(rejectedPixel.Get());
            privatePreflightRefusals.hit(identity.sha.data(),rejectedPs.data(),0,false,false,0,0,S_FALSE,
                static_cast<unsigned>(fc4native::PreflightRefusalStage::vertexUnregistered),static_cast<unsigned>(refusal));
            privateRasterRefusals.hit(identity.sha.data(),rejectedPs.data(),
                static_cast<unsigned>(fc4native::PreflightRefusalStage::vertexUnregistered),fc4native::observeRasterBindings(c,depth.Get(),mainDepthSelection.matches(depth.Get())));
        }
        geometryFrame.uncovered(depth.Get());return false;
    }
    trialHit(TS::camera_candidate);
    const bool late=combinedGeometry&&publicationActivationSink&&geometryFrame.ready();
    bool callbackRefusalRecorded=false;
    auto miss=[&](unsigned stage=static_cast<unsigned>(fc4native::PreflightRefusalStage::candidateRejected)) noexcept {
        census.set(RasterDisposition::rejected);
        if(privateRasterSurvey()&&!callbackRefusalRecorded){
            ComPtr<ID3D11PixelShader> rejectedPixel;c->PSGetShader(rejectedPixel.GetAddressOf(),nullptr,nullptr);
            const auto rejectedPs=pixelDigest(rejectedPixel.Get());
            privatePreflightRefusals.hit(vertexSha,rejectedPs.data(),vertexClass,false,false,0,0,S_FALSE,stage,
                static_cast<unsigned>(refusal));
            privateRasterRefusals.hit(vertexSha,rejectedPs.data(),stage,fc4native::observeRasterBindings(c,depth.Get(),mainDepthSelection.matches(depth.Get())));
        }
        // Proven nonwriters were handled on the original state before
        // shader selection. A remaining failure must not be reclassified
        // using state potentially observed after a callback.
        if(combinedGeometry)geometryFrame.uncovered(depth.Get());
        return false;
    };
    if(late){if(!geometryFrame.canProjectionLate(depth.Get()))return miss();}
    else if(combinedGeometry&&!geometryFrame.canAttempt(depth.Get()))
        return miss(static_cast<unsigned>(fc4native::PreflightRefusalStage::frameIdentity));
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> vb,pb;
    c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    if(exactGeometry||exactDomain)vb=geometrySource;
    else c->VSGetConstantBuffers(0,1,vb.GetAddressOf());
    c->PSGetConstantBuffers(0,1,pb.GetAddressOf());
    if(!vs||!vb){trialHit(TS::binding_rejected);trialHit(TS::bind_source);return miss();}
    const auto reflected=blitVertices.lookup(vs.Get());
    const bool exactReflection=std::memcmp(reflected.sha.data(),vertexSha,65)==0;
    const bool viewportZero=bool(exactGeometry)||bool(exactDomain)||(exactReflection&&reflected.viewportIndex==fc4native::ViewportIndexOutput::absent);
    bool coverageOnly=false,materialPixel=false,materialCameraB0=false,materialCompensatedXY=false;
    auto materialRefusal=fc4native::MaterialReflectionRefusal::unavailable;
    UINT nativeChromaBytes{};
    unsigned materialColorSlots=fc4native::unknownPixelColorSlots;
    const auto psSha=pixelDigest(ps.Get(),&coverageOnly,&materialPixel,&materialCameraB0,&materialCompensatedXY,&materialRefusal,&nativeChromaBytes,&materialColorSlots);
    const bool coverageOutputProof=combinedGeometry&&publicationActivationSink&&ps&&psSha[0]&&coverageOnly&&
        (exactGeometry?((exactDomain&&vertexClass==12&&geometryStageLinks.matchesTessellatedGeometry(c,exactGeometry.Get(),nullptr,nullptr,nullptr,vb.Get()))||
                         (!exactDomain&&vertexClass==4&&geometryStageLinks.matches(c))):
         exactDomain?(vertexClass==8&&geometryStageLinks.matchesDomainMaterial(exactDomain.Get(),ps.Get())):
         (stableVaryings&&geometryStageLinks.matchesProjectionMaterial(vs.Get(),ps.Get())));
    const bool depthOnly=combinedGeometry&&publicationActivationSink&&
        (exactGeometry?(!ps||coverageOutputProof):
        exactDomain?(!ps||coverageOutputProof):
        fc4native::depthOnlyShaderCandidate(viewportZero,reflected.positionOnly,stableVaryings,
            bool(ps),psSha[0]!=0,coverageOnly,reflected.onlyUserVaryings))&&
        fc4native::depthOnlyRasterState(c,depth.Get(),ps.Get(),coverageOutputProof);
    if((exactGeometry&&((vertexClass==4||vertexClass==12)!=depthOnly))||
       (!exactGeometry&&exactDomain&&((vertexClass==8)!=depthOnly))){trialHit(TS::binding_rejected);trialHit(TS::bind_depth_class);return miss();}
    // Only the explicit private trial adapter may prove separate b0
    // identities equivalent using their complete fresh CPU snapshots.
    const bool equivalentAllowed=combinedGeometry&&publicationActivationSink;
    bool material=false;
    unsigned materialReason=0;
    fc4native::MaterialRasterEvidence materialRaster{};
    if(equivalentAllowed&&!depthOnly){
        // Preserve the original short-circuit admission order. This
        // telemetry describes failed material candidacy, NOT uncovered
        // draws: an archived motion pair can still succeed afterwards.
        auto& reason=materialReason;
        if(!viewportZero)reason=1;
        else if(!materialPixel||!psSha[0])reason=2;
        else if(nativeChromaBytes&&!fc4native::plainNativeChromaBinding(c,vb.Get(),nativeChromaBytes,geometryWidth,geometryHeight))reason=3;
        else if(materialCameraB0&&!fc4native::projectionMaterialCameraBinding(c,vb.Get(),materialCompensatedXY,true))reason=3;
        else if(materialCameraB0&&vb.Get()!=pb.Get()&&!fc4native::watchProjectionUpload(nativeUploadMirror,pb.Get()))reason=4;
        else if(!(exactGeometry?((vertexClass==11&&geometryStageLinks.matches(c))||
            (vertexClass==13&&geometryStageLinks.matchesTessellatedGeometry(c,exactGeometry.Get(),nullptr,nullptr,nullptr,vb.Get()))):
            exactDomain?(vertexClass==9&&geometryStageLinks.matchesDomainMaterial(exactDomain.Get(),ps.Get())):
            (stableVaryings&&geometryStageLinks.matchesProjectionMaterial(vs.Get(),ps.Get()))))reason=5;
        else if(!fc4native::projectionMaterialColorCandidate(c,depth.Get(),geometryWidth,geometryHeight,ps.Get(),materialColorSlots,&materialRaster,!late))reason=6;
        else material=true;
        // Do not count ordinary archived motion candidates as material
        // refusals unless they independently claim material eligibility.
        if(material)trialHit(materialCompensatedXY?TS::material_xy_ok:TS::material_ok);
        else if(reason&&(materialPixel||!fc4native::archivedMotionPixel(std::string_view(psSha.data(),64)))){
            constexpr TS reasons[]{TS::material_viewport,TS::material_reflect,TS::material_camera,TS::material_slots,TS::material_link,TS::material_raster};
            trialHit(reasons[reason-1]);
            // One bounded identity example per reason, not a per-draw log.
            if(psSha[0]&&!psSha[64]&&!vertexSha[64]){
                if(reason==6&&std::string_view(psSha.data(),64)==fc4native::auditedMetalCheckerboard){
                    char detail[208]{};
                    std::snprintf(detail,sizeof(detail),"metal_raster_stage_%u_role_%u_colors_%u_depth_%u_stencil_%u_motion_%u_othermotion_%u_readonly_%u_vs_%.64s",
                        unsigned(materialRaster.stage),materialRaster.role,materialRaster.colors,unsigned(materialRaster.depthWrites),
                        unsigned(materialRaster.stencilWrites),unsigned(materialRaster.motion),unsigned(materialRaster.otherMotion),
                        unsigned(materialRaster.nativeReadOnly),vertexSha);
                    privateMaterialTrace.event(L".ngx-material.log",21,detail,S_FALSE);
                }
                if(reason==2){
                    const auto sub=static_cast<unsigned>(materialRefusal);
                    char detail[160]{};
                    std::snprintf(detail,sizeof(detail),"mr_%u_ps_%.64s",sub,psSha.data());
                    privateMaterialTrace.event(L".ngx-material.log",8+sub,detail,S_FALSE);
                }
                static unsigned reportedMaterialReasons=0;
                const unsigned bit=1u<<(reason-1);
                if(!(reportedMaterialReasons&bit)){
                    reportedMaterialReasons|=bit;
                    char label[160]{};
                    std::snprintf(label,sizeof(label),"m_%u_vs_%.64s_ps_%.64s",reason,vertexSha,psSha.data());
                    privateMaterialTrace.event(L".ngx-material.log",reason-1,label,S_FALSE);
                }
            }
        }
    }
    if(((exactDomain&&vertexClass==9)||(exactGeometry&&(vertexClass==11||vertexClass==13)))&&!material){trialHit(TS::binding_rejected);trialHit(TS::bind_material);return miss();}
    if(material&&!exactDomain&&!exactGeometry)vertexClass=7;
    if(!depthOnly&&!material&&(!ps||!pb||(!equivalentAllowed&&vb.Get()!=pb.Get())||!psSha[0])){trialHit(TS::binding_rejected);trialHit(TS::bind_pixel);return miss();}
    // The exact archived motion consumer can rotate PS b0 independently
    // of the projection source. Keep it watched even on a VS-only path,
    // without attesting a fresh upload or accepting an unproven pair.
    if(equivalentAllowed&&nativeUploadEnabled&&!depthOnly&&!material&&pb&&vb.Get()!=pb.Get()&&
       fc4native::archivedMotionPixel(std::string_view(psSha.data(),64))&&
       !fc4native::watchProjectionUpload(nativeUploadMirror,pb.Get())){
        trialHit(TS::binding_rejected);trialHit(TS::bind_pixel);return miss();
    }
    if(combinedGeometry&&!late&&!geometryFrame.begin(combinedCallbacks,geometryInterval,geometryWidth,geometryHeight)){trialHit(TS::begin_rejected);return miss();}
    D3D11_BUFFER_DESC bd{};vb->GetDesc(&bd);
    // Only the private combined CPU mirror can attest a fresh full
    // DEFAULT upload. Preserve the dynamic-only public callback contract.
    const bool defaultUpload=combinedGeometry&&publicationActivationSink&&nativeUploadEnabled;
    if(!fc4native::nativeUploadDescriptor(bd,960,defaultUpload)){trialHit(TS::buffer_rejected);return miss();}
    FC4NativeGeometryDraw info{c,vb.Get(),vs.Get(),ps.Get(),depth.Get(),geometryWidth,geometryHeight,
        geometryInterval,commandOrdinal,kind,elements,instances,combinedGeometry?TRUE:FALSE,
        {geometryFrame.jitter()[0],geometryFrame.jitter()[1]},vertexClass,{},{}};
    std::memcpy(info.vertexSha256,vertexSha,65);std::memcpy(info.pixelSha256,psSha.data(),65);
    info.viewportZeroVerified=viewportZero;
    info.depthOnlyVerified=depthOnly;
    info.geometry=exactGeometry.Get();
    info.projectionHull=exactHull.Get();info.projectionDomain=exactDomain.Get();info.projectionTopology=exactTopology;
    info.projectionCoveragePixel=depthOnly&&coverageOutputProof;
    info.projectionMaterialSlots=material?materialColorSlots:0u;
    info.projectionMaterialCameraB0=material&&materialCameraB0?TRUE:FALSE;
    info.projectionMaterialCompensatedXY=material&&materialCompensatedXY?TRUE:FALSE;
    info.projectionMaterialNativeChromaBytes=material?nativeChromaBytes:0u;
    if(late&&!material&&!fc4native::projectionLateColorCandidate(info)){trialHit(TS::binding_rejected);trialHit(TS::bind_late);return miss();}
    fc4native::NativeGeometryFrame::PreparedRaster prepared;
    if(combinedGeometry&&!geometryFrame.prepareRaster(depth.Get(),late,prepared))return miss();
    if(!rasterWitness.valid()){
        rasterWitness.reject();
        return miss(static_cast<unsigned>(fc4native::PreflightRefusalStage::rasterWitness));
    }
    if(combinedGeometry&&publicationActivationSink&&(privateCoverageOnly||!geometryWarmup.armed())){
        info.preflightOnly=TRUE;
        bool called=false;
        const auto forbiddenSubmit=[](void* p) noexcept {*static_cast<bool*>(p)=true;};
        CallbackTimer callbackTimer(false);
        notePrivateResizeTemporalAttempt();
        const auto hr=geometryCallbacks.apply(geometryCallbacks.user,&info,forbiddenSubmit,&called);
        callbackTimer.finish(hr==S_OK&&!called);
        const auto rejectedCallback=[&](unsigned stage) noexcept {
            census.set(RasterDisposition::rejected);
            callbackRefusalRecorded=true;
            privatePreflightRefusals.hit(vertexSha,psSha.data(),vertexClass,depthOnly,material,materialReason,
                static_cast<unsigned>(materialRefusal),hr,stage,static_cast<unsigned>(refusal));
            if(privateRasterSurvey())privateRasterRefusals.hit(vertexSha,psSha.data(),stage,
                fc4native::observeRasterBindings(c,depth.Get(),mainDepthSelection.matches(depth.Get())));
        };
        if(called){rejectedCallback(1);trialHit(TS::preflight_rejected);geometryFault=true;geometryFrame.reject();}
        else if(!rasterWitness.valid()){
            rasterWitness.reject();rejectedCallback(static_cast<unsigned>(fc4native::PreflightRefusalStage::rasterWitness));
            trialHit(TS::preflight_rejected);
        }
        else if(hr==S_OK){
            if(geometryFrame.commitRaster(prepared)){
                trialHit(TS::preflight_ok);
                census.set(RasterDisposition::preflightAccepted);
                if(!late){
                    // validateOnly kept every native binding unchanged.
                    // Observe the same motion-camera candidate before the
                    // original draw; this is not a GPU input capture.
                    if(privatePermissiveDiagnostic&&!geometryFrame.rejected())observeSharedCamera(c,true);
                    else if(!depthOnly&&!material&&!geometryFrame.rejected()&&liveDlaaRoute.wantsLiveCameraComparison()&&
                       fc4native::archivedMotionTarget(info))
                        liveDlaaRoute.observeProjectionCamera(info,true);
                }
            }else {rejectedCallback(2);trialHit(TS::preflight_rejected);}
        }
        else {
            rejectedCallback(0);
            trialHit(TS::preflight_rejected);
            // S_FALSE from the built-in validate-only callback did not
            // submit or mutate native bindings. Hard errors stay hard.
            if(hr==S_FALSE){
                // Correlate the actual rejected class-2 pair with its own
                // creation-time reflection and mutable material refusal.
                // Earlier successful motion passes can consume the
                // generic material trace slots, so reserve a separate ID.
                if(vertexClass==2&&!depthOnly&&!material&&psSha[0]&&!psSha[64]&&!vertexSha[64]){
                    char detail[192]{};
                    std::snprintf(detail,sizeof(detail),"blocked_c2_m%u_mr%u_vs_%.64s_ps_%.64s",
                        materialReason,static_cast<unsigned>(materialRefusal),vertexSha,psSha.data());
                    privateMaterialTrace.event(L".ngx-material.log",20,detail,S_FALSE);
                }
                return miss();
            }
            if(privatePermissiveDiagnostic&&!fc4native::privateDiagnosticSoftRefusal(hr,false,true,false))geometryFrame.reject();
            else geometryFrame.uncovered(depth.Get());
        }
        return false; // hook submits original native draw exactly once
    }
    // A coverage-only draw must never enter the modifying route, even
    // if an unexpected mode/activation combination escaped configuration.
    if(privateCoverageOnly){census.set(RasterDisposition::outsideProjection);return false;}
    fc4native::NativeDrawSubmission<Draw> submit{original};
    if(rasterWitness.enabled){submit.admit=PrivateRasterWitness::admit;submit.admissionUser=&rasterWitness;}
    CallbackTimer callbackTimer(true);
    notePrivateResizeTemporalAttempt();
    bool consistent=false;const bool issued=submit.apply(geometryCallbacks,info,consistent);
    callbackTimer.finish(issued&&consistent);
    if(combinedGeometry&&publicationActivationSink&&!privateJitterOnly)geometryWarmup.noteExperimentalSubmission(issued);
    if(!consistent)geometryFault=true;
    if(combinedGeometry){
        const bool committed=issued&&consistent&&!submit.boundaryRefused&&geometryFrame.commitRaster(prepared);
        trialHit(committed?TS::jitter_ok:TS::jitter_rejected);
        if(privatePermissiveDiagnostic){
            census.set(committed?RasterDisposition::diagnosticSubmitted:RasterDisposition::rejected);
            if(!committed){
                const unsigned stage=static_cast<unsigned>(submit.boundaryRefused?fc4native::PreflightRefusalStage::rasterWitness:
                    !consistent?fc4native::PreflightRefusalStage::forbiddenSubmit:
                    issued?fc4native::PreflightRefusalStage::rasterCommit:fc4native::PreflightRefusalStage::callbackHresult);
                privatePreflightRefusals.hit(vertexSha,psSha.data(),vertexClass,depthOnly,material,materialReason,
                    static_cast<unsigned>(materialRefusal),submit.result,stage,static_cast<unsigned>(refusal));
                privateRasterRefusals.hit(vertexSha,psSha.data(),stage,
                    fc4native::observeRasterBindings(c,depth.Get(),mainDepthSelection.matches(depth.Get())));
            }
        }
        if(!consistent)geometryFrame.reject();
        else if(submit.boundaryRefused)rasterWitness.reject();
        else if(issued){
            if(committed){
                if(!geometryFrame.rejected()&&publicationActivationSink){
                    if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",1,"diagnostic_geometry_submitted");
                    else privateTrialTrace.event(L".ngx-trial.log",4,"native_geometry_submitted");
                }
                // The combined route already verified the exact b0 bytes,
                // shader layout and synchronous jitter submission. Acquire
                // unmodified CPU camera bytes after the draw restored b0,
                // on the same committed depth, not an earlier auxiliary pass.
                const bool compare=publicationActivationSink!=nullptr;
                if(privatePermissiveDiagnostic&&!late&&!geometryFrame.rejected())observeSharedCamera(c,true);
                else if(!late&&!depthOnly&&!material&&!geometryFrame.rejected()&&
                   (compare?liveDlaaRoute.wantsLiveCameraComparison():liveDlaaRoute.wantsLiveCamera())&&
                   (!compare||fc4native::archivedMotionTarget(info)))
                    liveDlaaRoute.observeProjectionCamera(info,compare);
            }
        }else if(privatePermissiveDiagnostic&&!fc4native::privateDiagnosticSoftRefusal(submit.result,issued,consistent,submit.boundaryRefused))geometryFrame.reject();
        else geometryFrame.uncovered(depth.Get());
    }
    return issued;
}
void STDMETHODCALLTYPE hookDraw(ID3D11DeviceContext* c,UINT n,UINT start) noexcept {
    if(privateTerminalBypass())return origDraw(c,n,start);
    DrawScope scope;if(scope.outer){RasterDraw census(privateRasterCensus);observe(c,n,1,FC4DrawDirect,start,census);discoverNativePublication(c,n,start);if(nativeDlaaDraw(c,n,start)||spatialDraw(c,n)||nativeGeometryDraw(c,FC4DrawDirect,n,1,census,[&]() noexcept {origDraw(c,n,start);}))return;}origDraw(c,n,start);
}
void STDMETHODCALLTYPE hookDrawIndexed(ID3D11DeviceContext* c,UINT n,UINT start,INT base) noexcept {
    if(privateTerminalBypass())return origIndexed(c,n,start,base);
    DrawScope scope;if(scope.outer){RasterDraw census(privateRasterCensus);observe(c,n,1,FC4DrawIndexed,start,census,base);if(spatialDraw(c,n)||nativeGeometryDraw(c,FC4DrawIndexed,n,1,census,[&]() noexcept {origIndexed(c,n,start,base);}))return;}origIndexed(c,n,start,base);
}
void STDMETHODCALLTYPE hookDrawInstanced(ID3D11DeviceContext* c,UINT n,UINT instances,UINT start,UINT firstInstance) noexcept {
    if(privateTerminalBypass())return origInstanced(c,n,instances,start,firstInstance);
    DrawScope scope;if(scope.outer){RasterDraw census(privateRasterCensus);observe(c,n,instances,FC4DrawInstanced,start,census,0,firstInstance);if((instances==1&&spatialDraw(c,n))||nativeGeometryDraw(c,FC4DrawInstanced,n,instances,census,[&]() noexcept {origInstanced(c,n,instances,start,firstInstance);}))return;}origInstanced(c,n,instances,start,firstInstance);
}
void STDMETHODCALLTYPE hookDrawIndexedInstanced(ID3D11DeviceContext* c,UINT n,UINT instances,UINT start,INT base,UINT firstInstance) noexcept {
    if(privateTerminalBypass())return origIndexedInstanced(c,n,instances,start,base,firstInstance);
    DrawScope scope;if(scope.outer){RasterDraw census(privateRasterCensus);observe(c,n,instances,FC4DrawIndexedInstanced,start,census,base,firstInstance);if((instances==1&&spatialDraw(c,n))||nativeGeometryDraw(c,FC4DrawIndexedInstanced,n,instances,census,[&]() noexcept {origIndexedInstanced(c,n,instances,start,base,firstInstance);}))return;}origIndexedInstanced(c,n,instances,start,base,firstInstance);
}
// GPU-generated draw counts are not mapped/read back. Forward untouched,
// invalidate geometry if these opaque submissions target the scene depth.
template<class Draw> bool opaqueGeometryDraw(ID3D11DeviceContext* c,Draw&& original) noexcept {
    notePresentMutation(c,PresentTail::other,PresentTail::opIndirect);
    if(!overlayInternal&&active.load())incrementCounter(c==context.Get()?drawsImmediate:drawsOther);
    if(overlayInternal||!active.load()||!geometryActive.load()||!combinedGeometry||c!=context.Get())return false;
    if(!onOwner(c))return false;
    ++commandOrdinal;
    RasterDraw census(privateRasterCensus);
    recordSceneDraw(c,0,0,FC4DrawDirect,0,census,true);
    if(combinedCallbacks.viewportTrial)return nativeGeometryDraw(c,FC4DrawUnknown,0,0,census,original);
    if(!geometryReady||geometryFault||!livePublication.ready()||geometryFrame.rejected()||combinedCallbacks.unjitteredEvaluationOnly)return false;
    ComPtr<ID3D11DepthStencilView> depth;
    if(sceneGeometryDepth(c,depth)&&(!publicationActivationSink||mainDepthSelection.matches(depth.Get()))){
        // Counts are opaque, but the absence of possible raster writes
        // can be proven independently. Never infer a covered submission.
        if(publicationActivationSink&&nativeUploadEnabled&&
           fc4native::viewportPassState(c,depth.Get(),geometryWidth,geometryHeight,pixelColorSlots).noRasterWrites()){
            census.set(RasterDisposition::exemptNonwriter);trialHit(TS::non_camera_exempt);return false;
        }
        trialHit(TS::opaque_draw);if(privatePermissiveDiagnostic)geometryFrame.reject();else geometryFrame.uncovered(depth.Get());
    }
    return false;
}
void STDMETHODCALLTYPE hookDrawAuto(ID3D11DeviceContext* c) noexcept {
    if(privateTerminalBypass())return origDrawAuto(c);
    DrawScope scope;if(scope.outer&&opaqueGeometryDraw(c,[&]() noexcept {origDrawAuto(c);}))return;origDrawAuto(c);
}
void STDMETHODCALLTYPE hookIndexedIndirect(ID3D11DeviceContext* c,ID3D11Buffer* args,UINT offset) noexcept {
    if(privateTerminalBypass())return origIndexedIndirect(c,args,offset);
    DrawScope scope;if(scope.outer&&opaqueGeometryDraw(c,[&]() noexcept {origIndexedIndirect(c,args,offset);}))return;origIndexedIndirect(c,args,offset);
}
void STDMETHODCALLTYPE hookIndirect(ID3D11DeviceContext* c,ID3D11Buffer* args,UINT offset) noexcept {
    if(privateTerminalBypass())return origIndirect(c,args,offset);
    DrawScope scope;if(scope.outer&&opaqueGeometryDraw(c,[&]() noexcept {origIndirect(c,args,offset);}))return;origIndirect(c,args,offset);
}
HRESULT STDMETHODCALLTYPE hookCreateSwapChain(IDXGIFactory* f,IUnknown* d,DXGI_SWAP_CHAIN_DESC* desc,IDXGISwapChain** out) noexcept {
    if(privateTerminalBypass())return origChain(f,d,desc,out);
    const auto hr=origChain(f,d,desc,out);
    if(privateTerminalBypass())return hr;
    note(0,"factory_create_called",hr);
    if(active.load()&&hr==S_OK&&out&&*out&&
       (GetCurrentThreadId()==owner||multithreadedDevice))
        startupIdentity.record("factory_create",nullptr,*out,0,_ReturnAddress());
    if(active.load()&&GetCurrentThreadId()!=owner)note(1,"factory_thread_mismatch",E_FAIL);
    if(active.load()&&!publishedChain.load()&&SUCCEEDED(hr)&&out&&*out&&d){
        // DXGI creation may run on a different thread. Do not access the
        // immediate context here. Reject devices created SINGLETHREADED.
        if(GetCurrentThreadId()==owner||multithreadedDevice){
            ComPtr<IUnknown> expected,actual;
            if(SUCCEEDED(device.As(&expected))&&SUCCEEDED(d->QueryInterface(IID_PPV_ARGS(actual.GetAddressOf())))&&expected.Get()==actual.Get())
                adoptChain(*out);
            else note(10,"factory_device_mismatch",E_FAIL);
        }else note(11,"singlethreaded_device_rejected",E_FAIL);
    }
    return hr;
}
bool validPresentChain(IDXGISwapChain* chain) noexcept {
    ComPtr<ID3D11Device> actualDevice;ComPtr<IUnknown> actual,expected;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(actualDevice.GetAddressOf())))||
       FAILED(actualDevice.As(&actual))||FAILED(device.As(&expected))||actual.Get()!=expected.Get()){
        note(14,"present_device_mismatch",E_FAIL);return false;
    }
    DXGI_SWAP_CHAIN_DESC desc{};
    if(FAILED(chain->GetDesc(&desc))||!desc.OutputWindow){
        note(15,"present_descriptor_rejected",E_FAIL);return false;
    }
    return true;
}
// Device failure is a session-wide condition, not a property of one
// swapchain. A positively independent device must not poison this session.
// Lifecycle still requires external serialization; foreign threads latch
// only atomics and never release render-owned resources.
void suspendLostDevice(IDXGISwapChain* chain,HRESULT hr,bool priorSameDevice=false) noexcept {
    if(!fc4native::terminalDeviceFailure(hr)||!active.load())return;
    auto* selected=captureChain();
    if(!chain||(chain!=selected&&!priorSameDevice&&
       ((GetCurrentThreadId()!=owner&&!captureThread()&&!multithreadedDevice)||
        !fc4native::samePresentDevice(chain,device.Get()))))return;
    contextConflict.store(true);
    const bool suspended=privateResizeGuard.suspend(selected);
    if(suspended){
        privateTrialTrace.event(L".ngx-trial.log",24,"fc4_ngx_trial_suspended_device_lost",hr);
        OutputDebugStringA("fc4_ngx_trial_suspended_device_lost");
    }
    // Preserve device-loss reporting and sticky suspension, but never
    // reenter private cancellation after the terminal owner boundary.
    if(!privateTerminalBypass()&&captureThread()&&!insideDraw&&!overlayInternal&&liveDlaaActive.load()&&
       !(fc4native::privatePrototypeLiveBuilt()&&privatePermissiveDiagnostic&&presentMutationWitness)){
        liveDlaaRoute.invalidateLiveInterval();
        livePublication.invalidateInterval();
        privateSrPublisher.boundary();privateSrAwaiting=privateSrBlitSubmitted=false;
        privateTrialEvaluated=false;geometryReady=false;composeClock.reset();
    }
}
bool suspendPrivateResize(IDXGISwapChain* chain) noexcept {
    if(active.load()&&privateResizeGuard.suspend(chain)){
        // Suspend BEFORE forwarding. Never stop NGX or wait for the GPU in
        // ResizeBuffers. On another thread no render-owned state is touched.
        // Terminal history was already retired by the selected owner.
        // Do not reset warmup or touch retained private resources on resize.
        if(!privateTerminalBypass()&&captureThread()&&fc4native::privatePrototypeLiveBuilt()&&
           privatePermissiveDiagnostic&&presentMutationWitness){
            // The outer Present still owns the failed-interval accounting.
            // Preserve its issued/compose evidence; poison both witnesses.
            presentMutationWitness->observe(false);
            if(presentTailWitness)presentTailWitness->observe(PresentTail::other);
            // Same-thread only. A draw/internal callback may still borrow
            // this texture: in that case retain it and forward unchanged.
            if(presentComposedHold)presentComposedHold->retireForResize(insideDraw,overlayInternal);
        }else if(!privateTerminalBypass()&&captureThread()&&!insideDraw&&!overlayInternal){
            if(liveDlaaActive.load())liveDlaaRoute.invalidateLiveInterval();
            privateTrialComposed=privateTrialEvaluated=false;
            privateSrPublisher.boundary();privateSrAwaiting=privateSrBlitSubmitted=false;
            geometryReady=false;privateDepthUsage.finish();privateCoverageStall.reset();geometryFrame.reset();mainDepthSelection.reset();geometryWarmup.reset();sceneWriters.reset();composeClock.reset();
            livePublication={};
        }
        privateTrialTrace.event(L".ngx-trial.log",23,"fc4_ngx_trial_suspended_resize",S_FALSE);
        OutputDebugStringA("fc4_ngx_trial_suspended_resize");
        return true;
    }
    return false;
}
void recordPrivateResizeReturn(bool suspended,bool ownerBefore,HRESULT hr) noexcept {
    if(!suspended)return;
    privateResizeTrace.event(L".ngx-resize.log",0,"native_resize_return",hr);
    // Foreign-thread suspension is still permanent, but is not positive
    // owner-correlated recovery evidence. No owner state touched there.
    if(!privateTerminalBypass()&&ownerBefore&&captureThread()&&!insideDraw&&!overlayInternal)
        privateResizeWitness.returned(hr==S_OK&&!contextConflict.load()&&privateResizeGuard.suspended());
}
HRESULT STDMETHODCALLTYPE hookPrivateResizeBuffers(IDXGISwapChain* chain,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags) noexcept {
    const bool ownerBefore=captureThread()&&!insideDraw&&!overlayInternal;
    const bool suspended=suspendPrivateResize(chain);
    const auto hr=origResizeBuffers(chain,count,width,height,format,flags);
    suspendLostDevice(chain,hr);
    recordPrivateResizeReturn(suspended,ownerBefore,hr);
    return hr;
}
HRESULT STDMETHODCALLTYPE hookPrivateResizeBuffers1(IDXGISwapChain3* chain,UINT count,UINT width,UINT height,DXGI_FORMAT format,UINT flags,
    const UINT* nodeMasks,IUnknown* const* queues) noexcept {
    const bool ownerBefore=captureThread()&&!insideDraw&&!overlayInternal;
    const bool suspended=suspendPrivateResize(chain);
    const auto hr=origResizeBuffers1(chain,count,width,height,format,flags,nodeMasks,queues);
    suspendLostDevice(chain,hr);
    recordPrivateResizeReturn(suspended,ownerBefore,hr);
    return hr;
}
bool installPrivateResizeGuard(IDXGISwapChain* chain) noexcept {
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!chain||!captureThread()||chain!=selectedChain.load()||installed>=targets.size())return false;
    ComPtr<IDXGISwapChain3> chain3;
    const auto query=chain->QueryInterface(IID_PPV_ARGS(chain3.GetAddressOf()));
    if(query!=S_OK&&query!=E_NOINTERFACE)return false;
    if(query==S_OK&&!chain3)return false;
    const unsigned count=chain3?2u:1u;
    if(installed>targets.size()-count)return false;
    auto v=*reinterpret_cast<void***>(chain);
    auto target=v[13]; // IDXGISwapChain::ResizeBuffers
    void* extended=chain3?(*reinterpret_cast<void***>(chain3.Get()))[39]:nullptr; // IDXGISwapChain3::ResizeBuffers1
    if(!target||(chain3&&(!extended||extended==target)))return false;
    const auto first=installed;
    if(MH_CreateHook(target,reinterpret_cast<void*>(&hookPrivateResizeBuffers),
        reinterpret_cast<void**>(&origResizeBuffers))!=MH_OK)return false;
    targets[installed++]=target;
    if(extended){
        if(MH_CreateHook(extended,reinterpret_cast<void*>(&hookPrivateResizeBuffers1),
            reinterpret_cast<void**>(&origResizeBuffers1))!=MH_OK)return false;
        targets[installed++]=extended;
    }
    // Activation is one-shot. On a partial setup failure keep ownership
    // of every created hook for normal quiescent cleanup; never activate.
    if(!privateResizeGuard.arm(chain))return false;
    for(unsigned i=first;i<installed;++i){
        if(MH_EnableHook(targets[i])!=MH_OK){
            privateResizeGuard.suspend(chain);return false;
        }
    }
    return !privateResizeGuard.suspended();
}
HRESULT STDMETHODCALLTYPE hookPresent(IDXGISwapChain* chain,UINT interval,UINT flags) noexcept {
    if(privateTerminalBypass())return origPresent(chain,interval,flags);
    // Some DXGI wrappers forward into the same implementation. Count the
    // outer successful call only, never nested Present calls.
    static thread_local bool inside=false;
    if(inside)return origPresent(chain,interval,flags);
    inside=true;
    static thread_local fc4native::StartupPresentSeen identitySeen;
    const bool traceIdentity=active.load()&&!presentationOnly&&fc4native::StartupIdentityTrace::enabled()&&
        (GetCurrentThreadId()==owner||multithreadedDevice);
    // Only flags==0 can advance the ordinary diagnostic boundary. TEST
    // and other special calls have independent bounded identity slots.
    const bool ordinary=flags==0;
    const bool test=(flags&DXGI_PRESENT_TEST)!=0;
    if(deferredShaderWatch.load(std::memory_order_relaxed)&&selectedChain.load()&&!captureThread())
        deferredForeignBoundary.store(true);
    // Count the original hook-log predicates as well as the selected
    // publication owner predicates. No D3D state reads on foreign threads.
    if(active.load()&&ordinary){
        if(GetCurrentThreadId()!=owner){
            trialLegacyThreadMismatch.fetch_add(1,std::memory_order_relaxed);
            if(!legacyThreadCallerSeen.exchange(true,std::memory_order_relaxed))noteLegacyPresentCaller(_ReturnAddress(),0);
        }
        if(chain!=publishedChain.load()){
            trialLegacyChainMismatch.fetch_add(1,std::memory_order_relaxed);
            if(!legacyChainCallerSeen.exchange(true,std::memory_order_relaxed))noteLegacyPresentCaller(_ReturnAddress(),1);
        }
        if(captureChain()){
            if(!captureThread())trialOwnerMismatch.fetch_add(1,std::memory_order_relaxed);
            if(chain!=captureChain())trialChainMismatch.fetch_add(1,std::memory_order_relaxed);
        }
    }
    if(traceIdentity&&identitySeen.first(chain,test?4u:ordinary?1u:8u))
        startupIdentity.record(test?"present_test_enter":ordinary?"present_enter":"present_special_enter",nullptr,chain,flags,_ReturnAddress());
    // A different presenting thread invalidates the explicit owner contract.
    // No attempt to migrate D3D context state or discover an owner in this mode.
    if((presentationOnly||((liveDlaaActive.load()||geometryActive.load()||discoverPublication.load())&&!test))&&active.load()&&chain==captureChain()&&!captureThread())
        contextConflict.store(true);
    const bool eligible=active.load()&&captureThread()&&!contextConflict.load()&&chain==captureChain()&&flags==0;
    HRESULT overlayResult=S_FALSE;
    if(eligible){
        const UINT requested=fpsRequested.load();
        if(requested!=fpsApplied){
            // Timing must not carry across a disabled interval or mode change.
            fpsOverlay.resetTiming();
            fpsOverlay.showFrameTime(requested==FC4FpsDiagnosticFrameTime);
            fpsApplied=requested;
        }
        if(fpsApplied!=FC4FpsOff&&(!nativeUploadEnabled||nativeQueries.clear())){
            overlayInternal=true;
            overlayResult=fpsOverlay.draw(device.Get(),context.Get(),chain);
            overlayInternal=false;
            // Minimal presentation retains atomic status, not draw traces.
            if(!presentationOnly){
                if(FAILED(overlayResult))note(25,"fps_overlay_unavailable",overlayResult);
                else if(overlayResult==S_OK)note(26,"fps_overlay_drawn");
            }
        }
    }
    // The selected publication defines the private logical frame, not
    // every DXGI call. Same-device alternate chains qualify only with
    // positive distinct chain/backbuffer identities and the selected owner.
    // All actual immediate-context writes remain tracked; no skipped draw.
    const bool independent=(liveDlaaActive.load()||geometryActive.load())&&captureChain()&&
        chain!=captureChain()&&fc4native::independentPresentDevice(chain,device.Get());
    // The combined route is render-owner state, mutable while hooks are
    // installed. Do not read it from a foreign Present thread, even when
    // the helper below would eventually reject that thread.
    const auto* selectedBeforePresent=captureChain();
    const bool alternate=captureThread()&&!independent&&combinedGeometry&&publicationActivationSink&&
        liveDlaaActive.load()&&!contextConflict.load()&&!privateResizeGuard.suspended()&&
        fc4native::privateAlternatePresent(chain,captureChain(),device.Get(),flags,captureThread());
    // TEST is not a frame boundary. Apply the existing guarded viewport
    // preservation to the private partial-raster route as well. Strict
    // projection, failed TEST, mixed flags and unsafe states stay unchanged.
    const bool selectedTest=fc4native::privateSelectedTestPresent(chain,captureChain(),flags,captureThread())&&
        combinedGeometry&&publicationActivationSink&&(combinedCallbacks.viewportTrial||privatePermissiveDiagnostic)&&
        liveDlaaActive.load()&&geometryActive.load()&&geometryReady&&!geometryFault&&livePublication.ready()&&
        !contextConflict.load()&&!privateResizeGuard.suspended();
    auto expireUploads=[&]() noexcept {
        if(nativeUploadEnabled&&active.load()){nativeUploadMirror.boundary();motionUpload112.boundary();motionUpload128.boundary();}
    };
    auto expireInputs=[&]() noexcept {
        expireUploads();
        if(liveDlaaActive.load()&&captureThread())liveDlaaRoute.boundary();
    };
    if(!independent&&!alternate&&!selectedTest)expireInputs();
    const bool coveredBeforePresent=!independent&&!alternate&&captureThread()&&combinedGeometry&&
        (publicationActivationSink||combinedCallbacks.privateSrComposition)&&!geometryFault&&geometryFrame.coverageReady();
    const bool diagnosticBeforePresent=!independent&&!alternate&&captureThread()&&privatePermissiveDiagnostic&&combinedGeometry&&
        publicationActivationSink&&!geometryFault&&geometryFrame.diagnosticReady();
    const bool diagnosticSealBeforePresent=!independent&&!alternate&&captureThread()&&privatePermissiveDiagnostic&&
        combinedGeometry&&publicationActivationSink&&geometryFrame.diagnosticSealObserved();
    const bool rejectedBeforePresent=!independent&&!alternate&&captureThread()&&combinedGeometry&&publicationActivationSink&&(geometryFrame.rejected()||geometryFrame.coverageMiss());
    const auto firstRefusalBeforePresent=captureThread()&&combinedGeometry&&publicationActivationSink?
        geometryFrame.firstRefusal():fc4native::GeometryFirstRefusal::none;
    const bool selectedDepthBeforePresent=!independent&&!alternate&&captureThread()&&combinedGeometry&&
        publicationActivationSink&&mainDepthSelection.currentMatchesSelection();
    const bool coveragePairBeforePresent=!independent&&!alternate&&captureThread()&&privateCoverageOnly&&
        combinedGeometry&&publicationActivationSink&&mainDepthSelection.currentPairObserved();
    // A whole observed Begin/End can occur within original Present.
    // Preserve the clear-state guards and require the Begin epoch to
    // remain unchanged across the call. This is not proof of unobserved
    // pre-hook/deferred queries or arbitrary concurrent submissions.
    const auto queryBeginBeforePresent=captureThread()&&nativeUploadEnabled?nativeQueries.beginEpoch():0;
    const bool queryClearBeforePresent=captureThread()&&(!nativeUploadEnabled||nativeQueries.clear());
    const bool resizeWitnessBefore=captureThread()&&privateResizeWitness.armed();
    fc4native::NativeTemporalCallWitness presentMutation;
    const bool observedPrivateOwner=captureThread()&&nativeUploadEnabled&&publicationActivationSink&&liveDlaaActive.load();
    const bool completedPrototypeTail=observedPrivateOwner&&eligible&&ordinary&&
        privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&privateTrialComposed&&
        diagnosticBeforePresent&&selectedDepthBeforePresent&&queryClearBeforePresent&&!nativeQueries.lossMask()&&
        liveDlaaRoute.completedNativePublication()&&livePublication.matchedCurrent();
    fc4native::PrototypePresentTailWitness tailMutation;
    // The preceding exact blit was to this selected chain's buffer 0.
    // The owner can retire this reference before a same-thread selected
    // resize outside a draw. Foreign threads cannot touch the stack hold.
    fc4native::ScopedPresentBackbuffer composedSource(completedPrototypeTail?chain:nullptr);
    if(observedPrivateOwner)presentMutationWitness=&presentMutation;
    if(completedPrototypeTail){presentTailWitness=&tailMutation;presentComposedHold=&composedSource;}
    const auto hr=origPresent(chain,interval,flags);
    presentComposedHold=nullptr;composedSource.reset();
    presentTailWitness=nullptr;
    presentMutationWitness=nullptr;
    // A concurrent native Present may return after the selected owner
    // published terminal passthrough. Retire this call's borrowed state
    // first, then skip all further observation. Never change the HRESULT.
    if(privateTerminalBypass()){inside=false;return hr;}
    const bool queryClearAfterPresent=captureThread()&&(!nativeUploadEnabled||nativeQueries.clearSince(queryBeginBeforePresent));
    const bool presentMutationObserved=!presentMutation.valid();
    const bool finalPresentWitness=presentMutation.observe(queryClearAfterPresent);
    const bool queryClearAtReturn=captureThread()&&(!nativeUploadEnabled||nativeQueries.clear());
    const bool stableSelected=selectedBeforePresent&&selectedBeforePresent==captureChain()&&
        !contextConflict.load()&&!privateResizeGuard.suspended();
    const bool safePrototypeTail=completedPrototypeTail&&stableSelected&&hr==S_OK&&
        queryClearAfterPresent&&queryClearAtReturn&&!nativeQueries.lossMask()&&tailMutation.safe()&&
        geometryFrame.diagnosticReady()&&mainDepthSelection.currentMatchesSelection()&&
        liveDlaaRoute.completedNativePublication()&&livePublication.matchedCurrent();
    const bool safeUnjoinedPrototypeTail=completedPrototypeTail&&stableSelected&&hr==S_OK&&
        queryClearAfterPresent&&queryClearAtReturn&&!nativeQueries.lossMask()&&tailMutation.recoverableUnjoined()&&
        geometryFrame.diagnosticReady()&&mainDepthSelection.currentMatchesSelection()&&
        liveDlaaRoute.completedNativePublication()&&livePublication.matchedCurrent();
    // A valid native Present alone cannot revalidate an abandoned compose.
    // Owner authorization precedes every read of the owner-only route.
    const bool composedHistoryReady=captureThread()&&(!privateTrialComposed||liveDlaaRoute.completedNativePublication());
    const bool finalDiagnosticPresentWitness=(finalPresentWitness||safePrototypeTail)&&composedHistoryReady;
    if(completedPrototypeTail&&presentMutationObserved){
        char label[176]{};
        std::snprintf(label,sizeof(label),"diagnostic_postcompose_tail interval=%llu kinds=%u accepted=%u",
            static_cast<unsigned long long>(geometryInterval),tailMutation.mask(),unsigned(safePrototypeTail));
        privatePostComposeTrace.event(L".ngx-postcompose.log",3,label,safePrototypeTail?S_OK:S_FALSE);
        std::snprintf(label,sizeof(label),"diagnostic_present_operations interval=%llu observed=%u refused=%u",
            static_cast<unsigned long long>(geometryInterval),tailMutation.operations(),tailMutation.unsafeOperations());
        privatePostComposeTrace.event(L".ngx-postcompose.log",5,label,safePrototypeTail?S_OK:S_FALSE);
        // Do not retain any mirror uploads performed reentrantly by Present.
        if(safePrototypeTail)expireUploads();
    }
    const bool preserveAlternate=fc4native::privateNonlogicalPresentPreserves(alternate,hr,stableSelected,
        queryClearBeforePresent,finalPresentWitness);
    const bool preserveTest=fc4native::privateNonlogicalPresentPreserves(selectedTest,hr,stableSelected&&chain==captureChain(),
        queryClearBeforePresent,finalPresentWitness);
    // Device identity alone does not exclude reentrant work on our
    // selected context. Reuse the scoped witness for independent calls
    // without making foreign/public Present calls selected boundaries.
    const bool preserveIndependent=fc4native::nativeIndependentPresentPreserves(independent,observedPrivateOwner,
        stableSelected,queryClearBeforePresent,finalPresentWitness);
    const bool ignoreBoundary=preserveIndependent||preserveAlternate||preserveTest;
    if((independent&&!preserveIndependent)||(alternate&&!preserveAlternate)||(selectedTest&&!preserveTest))expireInputs();
    // A native-only prototype boundary can start a fresh interval even
    // if original Present did observed native work. Do not carry camera
    // or motion uploads written reentrantly inside that call into it.
    // The mode is owner-only and can change during route attachment.
    // Recheck current ownership after original Present before reading it.
    if(!ignoreBoundary&&captureThread()&&eligible&&privatePermissiveDiagnostic&&fc4native::privatePrototypeLiveBuilt()&&
        hr==S_OK&&stableSelected&&queryClearBeforePresent&&queryClearAtReturn&&
        !finalPresentWitness&&!geometryWarmup.armed()&&!privateTrialComposed)
        expireUploads(); // refresh mirrors only: the logical interval advanced before Present
    if(captureThread()&&publicationActivationSink&&liveDlaaActive.load()){
        if(preserveAlternate)trialHit(TS::alternate_ignored);
        if(hr!=S_OK)trialHit(TS::present_failed);
    }
    // The alternate proof was obtained before Present; reuse it if the
    // failed device no longer answers COM queries.
    suspendLostDevice(chain,hr,alternate);
    if(resizeWitnessBefore&&captureThread()&&privateResizeWitness.present(
        active.load()&&privateResizeGuard.suspended()&&!contextConflict.load()&&liveDlaaActive.load(),
        chain==captureChain()&&ordinary,hr==S_OK))
        privateResizeTrace.event(L".ngx-resize.log",1,"native_resize_60_selected_presents");
    fc4native::PrivateDepthUsage::Report finishedDepthUsage{};
    if(!ignoreBoundary&&geometryActive.load()&&captureThread()){
        if(privateCoverageOnly)finishedDepthUsage=privateDepthUsage.finish();
        geometryFrame.reset(privateCoverageOnly,privatePermissiveDiagnostic);sceneWriters.reset();
        FC4TargetInfo extent{};
        geometryReady=false;
        if(eligible&&hr==S_OK&&!contextConflict.load()&&!geometryFault&&
            chain==geometryChain&&!privateResizeGuard.suspended()){
            geometryReady=FC4ReadBackBuffer(&extent)&&extent.samples==1&&
                extent.width==geometryOutputWidth&&extent.height==geometryOutputHeight;
            // Secondary check for a change not seen by the legacy resize hook.
            if(!geometryReady&&privateResizeGuard.suspend(chain)){
                privateTrialTrace.event(L".ngx-trial.log",25,"fc4_ngx_trial_suspended_extent",S_FALSE);
                OutputDebugStringA("fc4_ngx_trial_suspended_extent");
            }
        }
        if(geometryInterval==UINT64(-1)){geometryFault=true;geometryReady=false;}else ++geometryInterval;
    }
    if(!ignoreBoundary&&liveDlaaActive.load()&&captureThread()){
        livePublication.present(eligible&&hr==S_OK&&!contextConflict.load()&&!privateResizeGuard.suspended());
        bool exactGeometryPublication=false,exactDiagnosticPublication=false,prototypeNativeRouteReady=false;
        unsigned diagnosticMask=0;
        if(combinedGeometry&&publicationActivationSink){
            mainDepthSelection.present(geometryReady&&livePublication.ready());
            if(mainDepthSelection.ready()){trialHit(TS::depth_selected);privateTrialTrace.event(L".ngx-trial.log",11,"native_main_depth_selected");}
            if(rejectedBeforePresent){
                if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",7,"diagnostic_partial_raster_miss",S_FALSE);
                else {trialHit(TS::geometry_rejected);privateTrialTrace.event(L".ngx-trial.log",12,"native_geometry_coverage_rejected",S_FALSE);}
            }
            const bool prior=geometryWarmup.armed();
            const bool covered=coveredBeforePresent&&geometryReady&&livePublication.ready()&&mainDepthSelection.ready();
            exactGeometryPublication=fc4native::nativeGeometryPublicationVerified(covered,selectedDepthBeforePresent,rejectedBeforePresent,
                queryClearBeforePresent,finalPresentWitness)&&composedHistoryReady;
            if(privatePermissiveDiagnostic){
                const auto mask=fc4native::diagnosticPublicationRefusals(diagnosticBeforePresent,geometryReady,livePublication.ready(),
                    mainDepthSelection.ready(),selectedDepthBeforePresent,queryClearBeforePresent,finalDiagnosticPresentWitness,
                    eligible,hr==S_OK,!contextConflict.load(),!privateResizeGuard.suspended());
                exactDiagnosticPublication=mask==0;
                // The unmodified previous frame need not attest temporal
                // continuity to arm the NEW interval. Both query endpoints,
                // selected identity and all other route guards stay mandatory.
                // Exact publication/history for a shifted frame still uses mask==0.
                diagnosticMask=mask;
                if(fc4native::privatePrototypeLiveBuilt()&&privateTrialComposed&&mask){
                    char label[192]{};
                    std::snprintf(label,sizeof(label),"diagnostic_postcompose_present interval=%llu mask=%u mutation=%u query_epoch=%u query_end_clear=%u first=%u",
                        static_cast<unsigned long long>(geometryInterval-1),mask,unsigned(presentMutationObserved),
                        unsigned(!queryClearAfterPresent),unsigned(queryClearAtReturn),unsigned(firstRefusalBeforePresent));
                    privatePostComposeTrace.event(L".ngx-postcompose.log",1,label,S_FALSE);
                }
                prototypeNativeRouteReady=fc4native::prototypeNativeArmReady(mask,queryClearAtReturn,stableSelected);
                // Only first occurrence per missing predicate after a real
                // seal, and first exact native join. Not a frame-frequency
                // census, not qualification, and no extra D3D calls.
                if(diagnosticSealBeforePresent&&mask){
                    for(unsigned bit=0;bit<11;++bit)if(mask&(1u<<bit)){
                        char label[112]{};
                        std::snprintf(label,sizeof(label),"diagnostic_sealed_present_refusal bit=%u mask=%u streak=%u",
                            bit,mask,geometryWarmup.streak());
                        privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",bit,label,S_FALSE);
                    }
                }
                if(exactDiagnosticPublication&&!prior)
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",11,"diagnostic_exact_native_present");
            }
            if(privateCoverageOnly)geometryWarmup.reset();
            else if(privateJitterOnly){
                const auto submitted=trialProgress.value(TS::jitter_ok);
                const auto refused=trialProgress.value(TS::jitter_rejected);
                const bool actual=submitted>priorJitterOk;
                const bool rejected=refused>priorJitterRejected||rejectedBeforePresent;
                const bool exact=exactGeometryPublication&&eligible&&hr==S_OK&&
                    trialProgress.value(TS::main_draw)>previousMainDraw;
                privateJitterGate.present(exact,actual,rejected);
                priorJitterOk=submitted;priorJitterRejected=refused;
                // The dedicated 600+600 diagnostic owns its own threshold.
                geometryWarmup.followJitterOnly(privateJitterGate.armed());
                if(privateJitterGate.failed())privateTrialTrace.event(L".ngx-trial.log",30,"native_jitter_only_aborted",S_FALSE);
                if(privateJitterGate.completed())privateTrialTrace.event(L".ngx-trial.log",31,"native_jitter_only_completed");
            }
            else if(privatePermissiveDiagnostic){
                // Prototype recovery is limited to classified, native
                // pre-compose raster refusals; never retain failed history.
                if(fc4native::privatePrototypeLiveBuilt()){
                    using First=fc4native::GeometryFirstRefusal;
                    const bool recoverable=eligible&&ordinary&&hr==S_OK&&stableSelected&&
                        geometryReady&&!geometryFault&&queryClearBeforePresent&&queryClearAtReturn&&
                        !nativeQueries.lossMask()&&prototypeNativeRouteReady&&
                        (firstRefusalBeforePresent==First::sealedDepthWrite||
                         firstRefusalBeforePresent==First::rasterBoundary||
                         firstRefusalBeforePresent==First::closedRaster);
                    const auto aborts=geometryWarmup.prototypeAborts(),retries=geometryWarmup.prototypeRetries();
                    const auto cooldown=geometryWarmup.prototypeCooldown();
                    // A completed, structurally known DXGI conversion with
                    // a distinct SDR source is not a published DLAA frame.
                    // Only this positively bounded mismatch may recover.
                    const bool recoverablePostCompose=firstRefusalBeforePresent==First::none&&
                        diagnosticMask==64u&&safeUnjoinedPrototypeTail&&
                        eligible&&ordinary&&hr==S_OK&&stableSelected&&geometryReady&&!geometryFault&&
                        queryClearBeforePresent&&queryClearAfterPresent&&queryClearAtReturn&&
                        !nativeQueries.lossMask()&&prototypeNativeRouteReady;
                    geometryWarmup.presentPrototype(prototypeNativeRouteReady,exactDiagnosticPublication,privateTrialComposed,recoverable,recoverablePostCompose);
                    if(geometryWarmup.prototypeAborts()!=aborts){
                        // expireInputs already cancelled pending capture;
                        // do not create a second logical frame boundary.
                        expireUploads();
                        // A pre-compose abort may have no pending capture
                        // left to cancel, but old confirmed history must
                        // still be invalidated explicitly.
                        if(!privateTrialComposed){
                            liveDlaaRoute.discardLiveHistory();
                            privateDiagnosticTrace.event(L".ngx-permissive.log",8,"diagnostic_history_discarded",S_FALSE);
                        }
                        privateDiagnosticTrace.event(L".ngx-permissive.log",5,"diagnostic_shifted_interval_aborted",S_FALSE);
                        const auto total=geometryWarmup.prototypeAborts();
                        char label[192]{};
                        std::snprintf(label,sizeof(label),"diagnostic_prototype_abort interval=%llu count=%u first=%u mask=%u retries=%u cooldown=%u terminal=%u",
                            static_cast<unsigned long long>(geometryInterval-1),total,unsigned(firstRefusalBeforePresent),
                            diagnosticMask,geometryWarmup.prototypeRetries(),geometryWarmup.prototypeCooldown(),
                            unsigned(geometryWarmup.experimentalFailed()));
                        if(total<=16)privatePrototypeRetryTrace.event(L".ngx-retry.log",total-1,label,S_FALSE);
                    }
                    if(cooldown&&geometryWarmup.armed()&&retries&&retries<=16){
                        char label[112]{};
                        std::snprintf(label,sizeof(label),"diagnostic_prototype_rearmed interval=%llu retry=%u",
                            static_cast<unsigned long long>(geometryInterval),retries);
                        privatePrototypeRetryTrace.event(L".ngx-retry.log",15+retries,label);
                    }
                    if(!prior&&geometryWarmup.armed()){
                        privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",20,"diagnostic_prototype_fast_arm");
                        if(diagnosticMask&64u){
                            char label[128]{};
                            std::snprintf(label,sizeof(label),"diagnostic_prototype_endpoint_arm mask=%u mutation=%u query_epoch=%u",
                                diagnosticMask,unsigned(presentMutationObserved),unsigned(!queryClearAfterPresent));
                            privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",21,label);
                        }
                    }
                }else geometryWarmup.presentExperimental(exactDiagnosticPublication,false,privateTrialComposed,false);
                if(!prior&&geometryWarmup.streak()){
                    char label[80]{};
                    const auto streak=geometryWarmup.streak();
                    std::snprintf(label,sizeof(label),"diagnostic_native_streak count=%u",streak);
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",11+streak,label);
                }
                if(geometryWarmup.experimentalFailed())privateDiagnosticTrace.event(L".ngx-permissive.log",5,"diagnostic_shifted_interval_aborted",S_FALSE);
            }
            else if(!combinedCallbacks.unjitteredEvaluationOnly){
                // Requalify on actual selected main-depth joins, never on
                // a merely learned replacement or an uncovered interval.
                const bool failed=geometryWarmup.experimentalFailed();
                geometryWarmup.presentExperimental(exactGeometryPublication,privateTrialEvaluated,
                    privateTrialComposed,combinedCallbacks.viewportTrial==TRUE);
                if(!failed&&geometryWarmup.experimentalFailed()){
                    // The next logical interval stays native even if
                    // eight (or more) new native intervals qualify.
                    if(!rejectedBeforePresent)trialHit(TS::geometry_rejected);
                    privateFaultTrace.event(L".ngx-fault.log",1,"native_shifted_raster_aborted",S_FALSE);
                    OutputDebugStringA("fc4_ngx_trial_aborted_after_shifted_interval");
                }
            }
            if(!prior&&geometryWarmup.armed()){
                if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",6,"diagnostic_warmup_armed");
                else {trialHit(TS::preflight_ready);privateTrialTrace.event(L".ngx-trial.log",10,"native_geometry_preflight_ready");}
            }
        }
        if(combinedGeometry&&geometryReady&&livePublication.ready()&&publicationActivationSink){
            if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",9,"diagnostic_native_interval_ready");
            else {trialHit(TS::publication_ready);privateTrialTrace.event(L".ngx-trial.log",3,"native_render_interval_ready");}
        }
        if(privateSrAwaiting){
            liveDlaaRoute.confirmLivePublication(privateSrBlitSubmitted&&livePublication.ready()&&geometryReady&&coveredBeforePresent&&
                eligible&&hr==S_OK&&!contextConflict.load()&&!privateResizeGuard.suspended()&&
                queryClearBeforePresent&&finalPresentWitness);
        }
        privateSrPublisher.boundary();privateSrAwaiting=privateSrBlitSubmitted=false;
        if(privateTrialComposed){
            const bool joined=livePublication.ready()&&eligible&&hr==S_OK&&!contextConflict.load()&&!privateResizeGuard.suspended();
            const bool retainHistory=joined&&exactGeometryPublication;
            const bool retainDiagnosticHistory=joined&&exactDiagnosticPublication;
            liveDlaaRoute.confirmLivePublication(retainHistory||retainDiagnosticHistory);
            if(retainDiagnosticHistory){trialHit(TS::diagnostic_present);privateDiagnosticTrace.event(L".ngx-permissive.log",4,"diagnostic_compose_present_join");}
            if(retainHistory){trialHit(TS::present_join);privateTrialTrace.event(L".ngx-trial.log",2,"native_dlaa_compose_present_join");}
            if(!retainHistory&&!retainDiagnosticHistory){
                if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",8,"diagnostic_history_discarded",S_FALSE);
                else {trialHit(TS::history_discard);privateTrialTrace.event(L".ngx-trial.log",13,"native_dlaa_history_discarded",S_FALSE);}
            }
        }
        privateTrialComposed=privateTrialEvaluated=false;
        if(combinedGeometry&&!livePublication.ready())composeClock.reset();
    }
    if(captureThread()&&combinedGeometry&&publicationActivationSink&&liveDlaaActive.load()&&chain==captureChain()&&ordinary){
        trialHit(TS::present);
        const auto presents=trialProgress.value(TS::present),mainDraw=trialProgress.value(TS::main_draw);
        // Count a typed native depth/motion pair even when no draw passed
        // primary-depth admission. Otherwise a stalled selector erases
        // native scene activity from the denominator. Pair-only intervals
        // are never allowed to count as sealed.
        if(privateCoverageOnly&&hr==S_OK&&(mainDraw!=previousMainDraw||coveragePairBeforePresent)){
            trialHit(TS::coverage_scene_present);
            if(mainDraw!=previousMainDraw&&fc4native::nativeGeometryPublicationVerified(coveredBeforePresent,selectedDepthBeforePresent,rejectedBeforePresent,
                queryClearBeforePresent,finalPresentWitness)&&eligible&&geometryReady&&livePublication.ready())
                trialHit(TS::coverage_sealed_present);
        }
        if(mainDraw!=previousMainDraw){sceneDrawPreviouslySeen=true;noMainDrawPresents=0;}
        else if(sceneDrawPreviouslySeen&&hr==S_OK&&noMainDrawPresents!=UINT64(-1))++noMainDrawPresents;
        else if(hr!=S_OK)noMainDrawPresents=0;
        previousMainDraw=mainDraw;
        bool coverageStalled=false;
        if(privateCoverageOnly){
            if(hr!=S_OK){privateCoverageStall.reset();coverageStallFirstDepth={};}
            else {
                coverageStalled=privateCoverageStall.observe(counters[drawsSelected].load(std::memory_order_relaxed),
                    trialProgress.value(TS::coverage_sealed_present));
                if(privateCoverageStall.stagnantPresents()==1)coverageStallFirstDepth=finishedDepthUsage;
            }
        }
        if(coverageStalled){
            char detail[224]{};
            std::snprintf(detail,sizeof(detail),"coverage_stall_p_%llu_d_%llu_sealed_%llu_seal_%llu_selected_%llu_pair_%llu",
                static_cast<unsigned long long>(presents),
                static_cast<unsigned long long>(counters[drawsSelected].load(std::memory_order_relaxed)),
                static_cast<unsigned long long>(trialProgress.value(TS::coverage_sealed_present)),
                static_cast<unsigned long long>(trialProgress.value(TS::seal_ok)),
                static_cast<unsigned long long>(trialProgress.value(TS::depth_selected)),
                static_cast<unsigned long long>(trialProgress.value(TS::depth_pair)));
            privateStallTrace.event(L".ngx-stall.log",6,detail,S_FALSE);
            for(unsigned i=0;i<coverageStallFirstDepth.top.size();++i){
                const auto& e=coverageStallFirstDepth.top[i];const auto& w=e.words;
                std::snprintf(detail,sizeof(detail),"coverage_stall_dsv_r%u_alias%u_fmt%u_dim%u_res%u_w%u_h%u_s%u_sel%u_n%llu",
                    i+1,w[0],w[1],w[2],w[6],w[7],w[8],w[9],unsigned(e.selected),
                    static_cast<unsigned long long>(e.count));
                privateStallTrace.event(L".ngx-stall.log",7+i,detail,S_FALSE);
            }
            std::snprintf(detail,sizeof(detail),"coverage_stall_dsv_overflow_%llu",
                static_cast<unsigned long long>(coverageStallFirstDepth.overflow));
            privateStallTrace.event(L".ngx-stall.log",10,detail,S_FALSE);
            std::snprintf(detail,sizeof(detail),"coverage_stall_candidates_%llu_motion_%llu_preflight_%llu_refused_%llu_main_%llu",
                static_cast<unsigned long long>(trialProgress.value(TS::depth_candidate)),
                static_cast<unsigned long long>(trialProgress.value(TS::motion_candidate)),
                static_cast<unsigned long long>(trialProgress.value(TS::preflight_ok)),
                static_cast<unsigned long long>(trialProgress.value(TS::preflight_rejected)),
                static_cast<unsigned long long>(mainDraw));
            privateStallTrace.event(L".ngx-stall.log",11,detail,S_FALSE);
        }
        if(privateCoverageOnly&&noMainDrawPresents==1)stallDepthUsage=finishedDepthUsage;
        if(noMainDrawPresents==60){
            // Only the selected owner samples window/context state, once
            // per trial via the bounded startup trace; no pointers logged.
            DXGI_SWAP_CHAIN_DESC desc{};
            const bool windowKnown=SUCCEEDED(chain->GetDesc(&desc))&&desc.OutputWindow;
            const bool foreground=windowKnown&&GetForegroundWindow()==desc.OutputWindow;
            const bool iconic=windowKnown&&IsIconic(desc.OutputWindow);
            const bool focus=windowKnown&&GetFocus()==desc.OutputWindow;
            char detail[224]{};
            std::snprintf(detail,sizeof(detail),
                "stall_present_%llu_main_%llu_owner_%lu_context_type_%u_chain_selected_1_window_%u_foreground_%u_focus_%u_iconic_%u",
                static_cast<unsigned long long>(presents),static_cast<unsigned long long>(mainDraw),
                static_cast<unsigned long>(GetCurrentThreadId()),context?unsigned(context->GetType()):99u,
                unsigned(windowKnown),unsigned(foreground),unsigned(focus),unsigned(iconic));
            privateStallTrace.event(L".ngx-stall.log",0,detail,S_FALSE);
            std::snprintf(detail,sizeof(detail),
                "stall_gate_ready_%u_publication_%u_depth_%u_conflict_%u_resize_%u_fault_%u_draw_immediate_%llu_draw_other_%llu",
                unsigned(geometryReady),unsigned(livePublication.ready()),unsigned(mainDepthSelection.ready()),
                unsigned(contextConflict.load()),unsigned(privateResizeGuard.suspended()),unsigned(geometryFault),
                static_cast<unsigned long long>(counters[drawsImmediate].load()),
                static_cast<unsigned long long>(counters[drawsOther].load()));
            privateStallTrace.event(L".ngx-stall.log",1,detail,S_FALSE);
            if(privateCoverageOnly){
                for(unsigned i=0;i<stallDepthUsage.top.size();++i){
                    const auto& e=stallDepthUsage.top[i];const auto& w=e.words;
                    std::snprintf(detail,sizeof(detail),
                        "stall_first_depth_rank_%u_id_%u_format_%u_resource_%u_width_%u_height_%u_samples_%u_selected_%u_count_%llu",
                        i+1,w[0],w[1],w[6],w[7],w[8],w[9],unsigned(e.selected),static_cast<unsigned long long>(e.count));
                    privateStallTrace.event(L".ngx-stall.log",2+i,detail,S_FALSE);
                }
                std::snprintf(detail,sizeof(detail),"stall_first_depth_overflow_%llu",static_cast<unsigned long long>(stallDepthUsage.overflow));
                privateStallTrace.event(L".ngx-stall.log",5,detail,S_FALSE);
            }
        }
        if(fc4native::PrivateTrialProgress::due(presents)){
            trialProgress.sampleAbsolute(TS::hooked_draw_immediate,counters[drawsImmediate].load());
            trialProgress.sampleAbsolute(TS::hooked_draw_other,counters[drawsOther].load());
            trialProgress.sampleAbsolute(TS::present_owner_mismatch,trialOwnerMismatch.load(std::memory_order_relaxed));
            trialProgress.sampleAbsolute(TS::present_selected_chain_mismatch,trialChainMismatch.load(std::memory_order_relaxed));
            trialProgress.sampleAbsolute(TS::present_legacy_thread_mismatch,trialLegacyThreadMismatch.load(std::memory_order_relaxed));
            trialProgress.sampleAbsolute(TS::present_legacy_chain_mismatch,trialLegacyChainMismatch.load(std::memory_order_relaxed));
            // Sample owner-safe observer state even when a deferred list
            // invalidated the proof before geometry attachment.
            trialProgress.sampleAbsolute(TS::query_loss,nativeQueries.lossMask());
            if(!nativeQueries.clear())trialProgress.hit(TS::query_blocked_samples);
            trialProgress.sampleAbsolute(TS::raster_abort,(geometryWarmup.experimentalFailed()||geometryWarmup.prototypeAborts())?1:0);
            trialProgress.sampleAbsolute(TS::prototype_retry,geometryWarmup.prototypeRetries());
            if(privateJitterOnly){
                trialProgress.sampleAbsolute(TS::jitter_only_native_frames,privateJitterGate.nativeFrames());
                trialProgress.sampleAbsolute(TS::jitter_only_shifted_frames,privateJitterGate.shiftedFrames());
                trialProgress.sampleAbsolute(TS::jitter_only_failed,privateJitterGate.failed()?1:0);
            }
            privatePreflightRefusals.snapshot(presents);
            if(privateRasterSurvey()){
                privateRasterRefusals.snapshot(presents);
                privateRasterCensus.snapshot(presents,true);
                privateStructuralCensus.snapshot(presents,false,true);
            }
        }
        trialProgress.snapshot();
        snapshotCallbackTiming(presents);
    }
    // At this point the owner has already executed the original Present,
    // retired pending inputs, handled terminal history and recorded the
    // final normal counters. Keep resize/device-loss hooks installed for
    // their existing lifecycle guards; no rearm even if they reset warmup.
    // Short-circuit owner authorization BEFORE reading the owner-only
    // warmup state (function argument evaluation cannot do that).
    if(fc4native::privatePrototypeLiveBuilt()&&captureThread()&&!ignoreBoundary&&
        privatePermissiveDiagnostic&&combinedGeometry&&publicationActivationSink&&
        chain==captureChain()&&!insideDraw&&!overlayInternal){
        const bool failedInterval=geometryWarmup.experimentalFailed();
        const bool terminal=fc4native::prototypeTerminalRequired(failedInterval,geometryFault,contextConflict.load(),
            privateResizeGuard.suspended(),nativeQueries.lossMask());
        if(terminal){
            // A sticky geometry fault, owner conflict, resize or lost query
            // proof can occur before the first shifted draw or between
            // otherwise valid intervals. No future private operation is admissible. Retire
            // any confirmed history not already cancelled by failed-interval
            // accounting. This is owner-side logical invalidation, not SDK
            // destruction, a GPU wait or another frame boundary.
            if(!failedInterval)liveDlaaRoute.invalidateLiveInterval();
            if(privateTerminalPassthrough.latchAfterBoundary(true,terminal,true)){
                privateTerminalTrace.event(L".ngx-terminal.log",0,"diagnostic_terminal_native_passthrough");
                inside=false;
                return hr;
            }
        }
    }
    if(traceIdentity&&hr==S_OK&&!test&&identitySeen.first(chain,ordinary?2u:16u))
        startupIdentity.record(ordinary?"present_success":"present_special_success",nullptr,chain,flags,_ReturnAddress());
    if(eligible){
        if(fpsApplied!=FC4FpsOff){
            if(hr==S_OK&&overlayResult==S_OK)fpsOverlay.presented();
            else fpsOverlay.resetTiming();
        }
        // S_OK describes a draw plus successful Present, not visual confirmation.
        fpsLast.store(fpsStatus(fpsApplied,hr==S_OK?overlayResult:hr));
    }
    // Selected render owner only, after original Present. No timing of UI
    // threads, other chains, TEST/nonzero flags or failed Present calls.
    // The diagnostic instrumentation itself contributes to these intervals.
    if(!presentationOnly&&active.load()&&captureThread()&&observationEnabled){
        if(eligible&&hr==S_OK){
            static const LONGLONG frequency=[]() noexcept {LARGE_INTEGER f{};return QueryPerformanceFrequency(&f)?f.QuadPart:0ll;}();
            LARGE_INTEGER now{};
            if(frequency>0&&QueryPerformanceCounter(&now))presentIntervals.tick(now.QuadPart,frequency);
            else presentIntervals.discontinuity();
        }else presentIntervals.discontinuity();
    }
    inside=false;
    if(presentationOnly)return hr;
    // Join the already captured exact destination to a later ordinary
    // Present on the same selected chain and owner. Any intervening observed
    // Present (including failure or special flags) invalidates the segment.
    if(active.load()&&publicationTraceOnly&&captureThread()&&observationEnabled){
        if(eligible&&hr==S_OK&&!contextConflict.load()&&publicationBoundaryValid){
            if(auto* pair=passTrace.publicationPair())
                pair->startupPresentSeq=startupIdentity.record("publication_present",device.Get(),chain,0,_ReturnAddress());
        }
        publicationBoundaryValid=false;
        if(!ordinary||hr!=S_OK){
            // This is not a successful presentation interval. Expire all
            // provisional routes/identity links without advancing the camera
            // sampling cadence or calling the successful-Present sink.
            clearProducers();cameraCapture.invalidateLinks();
            if(publicationInterruptedBoundaries!=UINT_MAX)++publicationInterruptedBoundaries;
        }
    }
    // Only log once per condition. Avoid per-frame locking after first event.
    static std::atomic<unsigned> flagsSeen{0};
    unsigned bits=1;
    if(hr==S_OK&&ordinary)bits|=2;
    if(GetCurrentThreadId()!=owner)bits|=4;
    if(chain!=publishedChain.load())bits|=8;
    const unsigned fresh=bits&~flagsSeen.fetch_or(bits,std::memory_order_relaxed);
    if(fresh&1)note(2,"present_called",hr);
    if(fresh&2)note(3,"present_success");
    if(fresh&4)note(4,"present_thread_mismatch",E_FAIL);
    if(fresh&8)note(5,"present_chain_mismatch",E_FAIL);
    if(discoverPublication.load()&&active.load()&&presentWatching&&presentSink){
        // The initial ordinary Present identifies only a candidate thread.
        // Unlike diagnostic discovery, do not select its chain by order.
        if(!renderOwner.load()&&hr==S_OK&&ordinary&&contextGeneration==generation.load()&&validPresentChain(chain)){
            std::lock_guard<std::mutex> lock(adoptionMutex);
            if(!renderOwner.load())renderOwner.store(GetCurrentThreadId());
        }
        if(!captureThread())return hr;
        if(contextConflict.load()){
            if(deferredPending){
                privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",29,"native_deferred_activation_terminal",E_FAIL);
                deferredPending=false;deferredShaderWatch.store(false);latePublication.endSelectedObservation();
            }
            return hr;
        }
        if(!selectedChain.load()){
            auto* chosen=latePublication.present(chain,hr==S_OK&&ordinary&&validPresentChain(chain),publicationActivationSink!=nullptr);
            if(chosen){
                renderChain=chosen;selectedChain.store(chosen);
                startupIdentity.record("capture_selected",device.Get(),chosen);
                note(16,"native_publication_chain_selected");
                presentSink();
                // Keep the observer read-only; the separate opt-in activation
                // has its own one-shot lifecycle, owner and quiescence contract.
                if(publicationActivationSink&&deferredShaderWatch.load()){
                    // Protect the frozen chain throughout the native delay,
                    // including a resize before any SDK state exists.
                    inside=true;
                    const bool guarded=installPrivateResizeGuard(chosen);
                    inside=false;
                    deferredPending=guarded&&latePublication.beginSelectedObservation();
                    deferredPriorCreates=deferredShaderCreates.load();
                    if(!deferredPending)deferredShaderWatch.store(false);
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",30,
                        deferredPending?"native_deferred_activation_wait":"native_deferred_activation_rejected",
                        deferredPending?S_OK:E_FAIL);
                }
                else if(publicationActivationSink&&publicationActivation.claim(
                    chosen==chain,hr==S_OK&&ordinary,captureThread()&&!contextConflict.load()&&!insideDraw&&!overlayInternal)){
                    inside=true; // suppress nested discovery/activation
                    // No private activation unless the exact selected chain
                    // can be guarded before any subsequent legacy resize.
                    const auto activation=installPrivateResizeGuard(chosen)?
                        publicationActivationSink(device.Get(),context.Get(),chosen):E_FAIL;
                    inside=false;
                    const bool quality=latePublication.qualityDiscovery();
                    const char* label=quality?(activation==S_OK?"fc4_ngx_quality_prepared_only":"fc4_ngx_quality_prepare_rejected"):
                        (activation==S_OK?"fc4_ngx_auto_attach_ready":"fc4_ngx_auto_attach_rejected");
                    privateTrialTrace.event(L".ngx-trial.log",0,label,activation);
                    OutputDebugStringA(label);
                }
            }
        }else{
            auto* chosen=selectedChain.load();
            if(deferredPending){
                const bool foreign=deferredForeignBoundary.exchange(false);
                const bool safe=hr==S_OK&&ordinary&&chain==chosen&&validPresentChain(chain)&&
                    !privateResizeGuard.suspended()&&!insideDraw&&!overlayInternal&&
                    queryClearBeforePresent&&queryClearAfterPresent&&queryClearAtReturn&&!nativeQueries.lossMask()&&!foreign;
                const bool witness=latePublication.selectedInterval(chain,safe);
                const auto creates=deferredShaderCreates.load();
                const auto delta=creates-deferredPriorCreates;deferredPriorCreates=creates;
                const bool busy=deferredShaderInFlight.load()!=0;
                // First-occurrence evidence only; no per-Present disk writes.
                // Separate the blockers rather than report all as no witness.
                if(!safe)privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",22,"native_deferred_activation_boundary",S_FALSE);
                if(safe&&!witness)privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",23,"native_deferred_activation_witness_missing",S_FALSE);
                if(delta>fc4native::DeferredNativeActivation::maxShaderCreatesPerInterval)
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",24,"native_deferred_activation_shader_burst",S_FALSE);
                if(busy)privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",25,"native_deferred_activation_shader_busy",S_FALSE);
                if(foreign)privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",26,"native_deferred_activation_foreign",S_FALSE);
                if(witness&&!busy&&delta<=fc4native::DeferredNativeActivation::maxShaderCreatesPerInterval)
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",27,"native_deferred_activation_sample");
                // GetTickCount64 has a coarse 10-16ms tick. On fast frames
                // equal timestamps spuriously reset the stable window. Use
                // monotonic steady_clock with millisecond quantization.
                using Clock=std::chrono::steady_clock;
                static const auto epoch=Clock::now();
                const auto now=static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now()-epoch).count());
                const bool ready=safe&&!witness?
                    deferredActivation.missSafeWitness(now,delta,busy):
                    deferredActivation.sample(now,witness,delta,busy);
                if(deferredCensus.observe(now,safe,witness,delta,busy,deferredActivation.windowMilliseconds())){
                    char label[224]{};
                    const auto& s=deferredCensus;
                    const int n=std::snprintf(label,sizeof(label),"deferred_census seq=%u ms=%u n=%u ok=%u unsafe=%u miss=%u burst=%u busy=%u dup=%u max_create=%u best_ms=%u max_gap=%u",
                        s.seq,s.ms,s.n,s.ok,s.unsafe,s.miss,s.burst,s.busy,s.dup,s.maxCreate,s.bestMs,s.maxGap);
                    if(n>0&&n<static_cast<int>(sizeof(label)))deferredCensusTrace.event(L".ngx-deferred-census.log",s.seq-1,label);
                }
                if(privateResizeGuard.suspended()||nativeQueries.lossMask()||contextConflict.load()){
                    privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",29,"native_deferred_activation_terminal",E_FAIL);
                    deferredPending=false;deferredShaderWatch.store(false);latePublication.endSelectedObservation();
                }else if(ready){
                    // Do not consume the external attempt on a transient
                    // final-check race. SDK is not called in this branch.
                    const bool stillSafe=!deferredForeignBoundary.exchange(false)&&deferredShaderInFlight.load()==0&&
                        deferredShaderCreates.load()==creates&&!privateResizeGuard.suspended()&&!contextConflict.load();
                    if(!stillSafe){
                        deferredActivation.restartUnclaimed();
                        privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",28,"native_deferred_activation_recheck",S_FALSE);
                    }else{
                        deferredPending=false;deferredShaderWatch.store(false);latePublication.endSelectedObservation();
                        if(publicationActivation.claim(chain==chosen,hr==S_OK&&ordinary,captureThread()&&!insideDraw&&!overlayInternal)){
                            privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",31,"native_deferred_activation_stable");
                            inside=true;
                            const auto activation=publicationActivationSink(device.Get(),context.Get(),chosen);
                            inside=false;
                            const char* label=activation==S_OK?"fc4_ngx_auto_attach_ready":"fc4_ngx_auto_attach_rejected";
                            privateTrialTrace.event(L".ngx-trial.log",0,label,activation);
                            OutputDebugStringA(label);
                        }else privateDiagnosticWarmupTrace.event(L".ngx-warmup.log",29,"native_deferred_activation_terminal",E_FAIL);
                    }
                }
            }
            if(hr==S_OK&&ordinary&&chain==chosen){clearProducers();presentSink();}
        }
        // Freeze identity. No diagnostic 30-Present following or guessed
        // migration. Replacement requires explicit lifecycle teardown.
        return hr;
    }
    if(hr!=S_OK||!ordinary||!active.load()||!presentWatching||!presentSink)return hr;
    if(!discoverRender.load()){
        if(!contextConflict.load()&&GetCurrentThreadId()==owner&&chain==publishedChain.load()){clearProducers();cameraCapture.present();presentSink();}
        return hr;
    }
    // Only a thread already observed using the exact immediate context may
    // claim capture. Validate the actual presenting chain's COM device, not
    // merely the first factory result. Never migrate after selection.
    if(!renderOwner.load()&&contextGeneration==generation.load()){
        if(!validPresentChain(chain))return hr;
        std::lock_guard<std::mutex> lock(adoptionMutex);
        if(!renderOwner.load()){
            renderChain=chain;selectedChain.store(chain);
            renderOwner.store(GetCurrentThreadId());
            note(16,"render_thread_selected");
            startupIdentity.record("capture_selected",device.Get(),chain);
        }
    }
    if(!captureThread())return hr;
    // A context conflict invalidates rendering work, not the observation of
    // an already-successful original Present. Retain bounded CPU-only
    // coverage on this thread so the conflict can actually be diagnosed.
    if(chain==selectedChain.load()&&flags==0&&txaaCallTrace.coverageDue(chainChanges)){
        std::uint64_t known=0;unsigned dropped=0;
        {std::lock_guard<std::mutex> lock(mutex);for(auto n:txaaCreated)known+=n;dropped=txaaDropped;}
        txaaCallTrace.coverage(chainChanges,created.load(),known,dropped,
            counters[bindsSelected].load(),counters[bindsOther].load(),
            counters[drawsSelected].load(),counters[drawsOther].load(),contextConflict.load());
    }
    if(contextConflict.load())return hr;
    if(chain==selectedChain.load()){
        clearProducers();cameraCapture.present();pendingChain.Reset();pendingPresents=0;
        // Spatial preview is independent of the diagnostic marker. Only the
        // selected presenting chain can arm it; all exact draw gates remain.
        if(spatialEnabled)spatialArmed=true;
        presentSink();return hr;
    }
    // During the manual-marker wait no temporal samples or constant readback
    // are armed. Follow a persistent replacement on the same render thread
    // and COM device. Never mix observations across chains after arming.
    if(!observationEnabled&&gate.remaining()==32&&constantCapture.state()==fc4native::CaptureState::idle&&chainChanges<4){
        if(pendingChain.Get()!=chain){
            pendingChain.Reset();pendingPresents=0;
            if(!validPresentChain(chain))return hr;
            pendingChain=chain;note(17,"alternate_present_candidate");
        }
        if(++pendingPresents>=30){
            renderChain=pendingChain;
            fpsOverlay.resetTiming();
            clearProducers();selectedChain.store(renderChain.Get());
            if(spatialEnabled)spatialArmed=true;
            pendingChain.Reset();pendingPresents=0;++chainChanges;
            note(18,"present_chain_followed");
            startupIdentity.record("capture_followed",device.Get(),chain);
            presentSink();
        }
    }else if(observationEnabled){clearProducers();cameraCapture.pause();note(19,"alternate_present_during_capture",E_FAIL);}
    return hr;
}
bool installPresent() noexcept {
    if((!presentSink&&!presentationOnly)||!watchedChain||presentAttempted||installed>=targets.size()||fpsRevision==maxFpsRevision)return false;
    presentAttempted=true;
    auto v=*reinterpret_cast<void***>(watchedChain.Get());
    auto target=v[8]; // IDXGISwapChain::Present
    if(MH_CreateHook(target,reinterpret_cast<void*>(&hookPresent),reinterpret_cast<void**>(&origPresent))!=MH_OK)return false;
    targets[installed++]=target;
    if(MH_EnableHook(target)!=MH_OK){
        if(MH_RemoveHook(target)==MH_OK)--installed;
        return false;
    }
    ++fpsRevision;presentWatching=true;return true;
}
BOOL adoptChain(IDXGISwapChain* chain) noexcept {
    if(!active.load()||!chain)return FALSE;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load())return FALSE;
    if(watchedChain)return watchedChain.Get()==chain?TRUE:FALSE;
    ComPtr<IUnknown> expected,actual;
    ComPtr<ID3D11Device> chainDevice;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(chainDevice.GetAddressOf())))||
       FAILED(chainDevice.As(&actual))||FAILED(device.As(&expected))||actual.Get()!=expected.Get()){
        note(12,"chain_device_mismatch",E_FAIL);return FALSE;
    }
    watchedChain=chain;
    publishedChain.store(chain);
    note(6,"swapchain_adopted");
    if(!presentationOnly)startupIdentity.record("adopted",device.Get(),chain);
    if(presentSink||presentationOnly)note(7,"present_hook",installPresent()?S_OK:E_FAIL);
    return TRUE;
}
// Lifecycle calls require exclusive ownership and no concurrent D3D work.
bool cleanup() noexcept {
    active=false;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    for(unsigned i=0;i<installed;++i){auto s=MH_DisableHook(targets[i]);if(s!=MH_OK&&s!=MH_ERROR_DISABLED&&s!=MH_ERROR_NOT_CREATED)return false;}
    while(installed){auto s=MH_RemoveHook(targets[installed-1]);if(s!=MH_OK&&s!=MH_ERROR_NOT_CREATED)return false;--installed;}
    if(initialized && MH_Uninitialize()!=MH_OK)return false;
    if(shaProvider){BCryptCloseAlgorithmProvider(shaProvider,0);shaProvider=nullptr;}
    txaaCallTrace.stop();txaaTraceBound=nullptr;txaaTraceMode=-1;
    // These traces retain canonical texture identities until a boundary.
    // Release them at confirmed teardown, even if there is no later start.
    passTrace.boundary();discoveryTrace.boundary();lateTrace.boundary();
    nativeQueries.reset();origBegin=origEnd=nullptr;origExecute=nullptr;
    nativeUploadMirror.reset();motionUpload112.reset();motionUpload128.reset();geometryCameraRegistry.reset();domainCameraRegistry.reset();geometryStageLinks.reset();nativeUploadEnabled=false;hdrQueryGuardEnabled=false;queryObserverEnabled=false;origGeometry=nullptr;origDomain=nullptr;origHull=nullptr;
    geometryActive=false;geometryCallbacks={};geometryChain=nullptr;geometryWidth=geometryHeight=geometryOutputWidth=geometryOutputHeight=0;geometryInterval=1;geometryReady=geometryFault=false;
    privateDepthUsage.finish();privateCoverageStall.reset();coverageStallFirstDepth={};privateCoverageOnly=privateJitterOnly=privatePermissiveDiagnostic=false;callbackTimingFrequency=0;privateJitterGate.reset();priorJitterOk=priorJitterRejected=0;
    combinedGeometry=false;combinedCallbacks={};geometryFrame.reset();mainDepthSelection.reset();geometryWarmup.reset();sceneWriters.reset();composeClock.reset();
    publicationActivation={};deferredActivation={};deferredCensus={};deferredPending=false;deferredShaderWatch=false;deferredForeignBoundary=false;deferredShaderCreates=0;deferredShaderInFlight=0;deferredPriorCreates=0;publicationActivationSink=nullptr;sharedRasterDiscovery=false;privateResizeGuard.reset();privateResizeWitness.reset();origResizeBuffers=nullptr;origResizeBuffers1=nullptr;privateTrialComposed=privateTrialEvaluated=false;
    privateTerminalPassthrough.resetQuiescent();
    initialized=false;presentationOnly=false;presentSink=nullptr;presentWatching=false;presentAttempted=false;constantCapture.reset();prepassConstants.reset();prepassConstantOrdinal=0;prepassConstantBytes=0;cameraCapture.reset();blitVertices.reset();surfaceProbe={};fpsOverlay={};fpsRequested=FC4FpsOff;fpsApplied=FC4FpsOff;fpsLast=fpsStatus(FC4FpsOff,E_PENDING);spatialPreview={};spatialEnabled=false;spatialArmed=false;publicationTraceOnly=false;spatialDrawsBeforeCapture=0;discoverPublication=false;latePublication={};discoverRender=false;renderOwner=0;contextConflict=false;selectedChain.store(nullptr);pendingChain.Reset();pendingPresents=0;chainChanges=0;renderChain.Reset();publishedChain.store(nullptr);watchedChain.Reset();watchedFactory.Reset();bound={};for(auto& e:entries)e={};for(auto& e:txaaEntries)e={};txaaUsage={};txaaBound=nullptr;for(auto& e:candidateEntries)e={};candidateUsage={};candidateBound=nullptr;computeIndex.reset();for(auto& e:computeEntries)e={};pixelIdentities.reset();for(auto& e:pixelPrepasses)e={};prepassBound={};prepassPending=false;clearProducers();device.Reset();context.Reset();sink=nullptr;owner=0;return true;
}
}
extern "C" void WINAPI FC4RecordStartupCreation(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,BOOL combined) noexcept {
    if(!fc4native::StartupIdentityTrace::enabled())return;
    ComPtr<ID3D11Device> actual;
    if(!d&&c){c->GetDevice(actual.GetAddressOf());d=actual.Get();}
    startupIdentity.record(combined?"combined_device":"device_create",d,nullptr);
    if(combined&&chain)startupIdentity.record("combined_chain",d,chain);
}
extern "C" BOOL WINAPI FC4StartTracked(ID3D11Device* d,ID3D11DeviceContext* c,FC4Sink out,BOOL* retained) noexcept {
    if(!retained)return FALSE;
    *retained=FALSE;
    if(initialized||!d||!c||!out||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return FALSE;
    ComPtr<ID3D11Device> actual;c->GetDevice(actual.GetAddressOf());if(actual.Get()!=d)return FALSE;
    // Reject a shared MinHook instance; do not manipulate another mod's hooks.
    if(MH_Initialize()!=MH_OK)return FALSE;
    // Ownership begins at successful MinHook initialization, not at the
    // final enable. Report a failed rollback to the requesting host only.
    initialized=true;owner=GetCurrentThreadId();*retained=TRUE;
    const auto rollback=[&]() noexcept -> BOOL {
        if(cleanup())*retained=FALSE;
        return FALSE;
    };
    if(BCryptOpenAlgorithmProvider(&shaProvider,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0){
        shaProvider=nullptr;return rollback();
    }
    presentIntervals.reset();publicationInterruptedBoundaries=0;
    txaaTraceBound=nullptr;txaaTraceMode=-1;
    wchar_t txaaFlag[2]{};
    if(GetEnvironmentVariableW(L"FC4_ENHANCED_TXAA_PROVENANCE",txaaFlag,2)==1&&txaaFlag[0]==L'1'){
        const bool ready=txaaCallTrace.prepare();
        note(29,ready?"txaa_provenance_ready":"txaa_provenance_unavailable",ready?S_OK:E_FAIL);
    }
    prePresentationTransferred=false;++generation;device=d;context=c;multithreadedDevice=(d->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED)==0;owner=GetCurrentThreadId();sink=out;gate={};selectedDrawOrdinal=0;commandOrdinal=0;prepassBound={};prepassPending=false;clearProducers();passTrace.reset();discoveryTrace.reset();lateTrace.reset();blitVertices.reset();lateAnchor=false;lateInspections=0;discoveryPixelInspections=0;wchar_t discoveryFlag[2]{};discoveryTraceEnabled=GetEnvironmentVariableW(L"FC4_ENHANCED_DISCOVERY_TRACE",discoveryFlag,2)==1&&discoveryFlag[0]==L'1';wchar_t publicationFlag[2]{};publicationTraceOnly=GetEnvironmentVariableW(L"FC4_ENHANCED_PUBLICATION_TRACE",publicationFlag,2)==1&&publicationFlag[0]==L'1';if(publicationTraceOnly)discoveryTraceEnabled=false;wchar_t spatialFlag[2]{};spatialEnabled=!publicationTraceOnly&&GetEnvironmentVariableW(L"FC4_ENHANCED_SPATIAL_PREVIEW",spatialFlag,2)==1&&spatialFlag[0]==L'1';consumerCount=0;consumerLinks={};observationEnabled=true;created=0;inventoryCount=0;inventoryDropped=0;txaaCreated={};txaaDropped=0;txaaUsage={};txaaBound=nullptr;candidateCreated={};candidateDropped=0;candidateUsage={};candidateBound=nullptr;activePixelDraws=activePixelUnknown=activePixelNull=0;computeIndex.reset();computeCount=computeDropped=computeCreated=computeHashFailed=computeSubmissions=computeUnknown=0;for(auto& c:counters)c.store(0);
    auto dv=*reinterpret_cast<void***>(d);auto cv=*reinterpret_cast<void***>(c);
    // ID3D11Device / ID3D11DeviceContext COM ABI, including IUnknown slots.
    targets={dv[15],cv[9],cv[13],cv[12],cv[21],cv[20],dv[18],cv[41],dv[12],nullptr,nullptr};
    const void* hooks[]{reinterpret_cast<void*>(&hookCreatePixelShader),reinterpret_cast<void*>(&hookPSSetShader),reinterpret_cast<void*>(&hookDraw),reinterpret_cast<void*>(&hookDrawIndexed),
        reinterpret_cast<void*>(&hookDrawInstanced),reinterpret_cast<void*>(&hookDrawIndexedInstanced),reinterpret_cast<void*>(&hookCreateComputeShader),reinterpret_cast<void*>(&hookDispatch),reinterpret_cast<void*>(&hookCreateVertexShader)};
    void** originals[]{reinterpret_cast<void**>(&origCreate),reinterpret_cast<void**>(&origBind),reinterpret_cast<void**>(&origDraw),reinterpret_cast<void**>(&origIndexed),
        reinterpret_cast<void**>(&origInstanced),reinterpret_cast<void**>(&origIndexedInstanced),reinterpret_cast<void**>(&origCompute),reinterpret_cast<void**>(&origDispatch),reinterpret_cast<void**>(&origVertex)};
    static_assert(std::size(hooks)==baseHookCount&&std::size(originals)==baseHookCount);
    for(unsigned i=0;i<baseHookCount;++i){if(MH_CreateHook(targets[i],const_cast<void*>(hooks[i]),originals[i])!=MH_OK){return rollback();}++installed;}
    if(publicationTraceOnly){
        // ID3D11DeviceContext::ResolveSubresource, documented COM slot 57.
        targets[installed]=cv[57];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookResolve),reinterpret_cast<void**>(&origResolve))!=MH_OK){return rollback();}
        ++installed;
    }
    wchar_t uploadFlag[2]{};
    uploadCompareEnabled=publicationTraceOnly&&GetEnvironmentVariableW(L"FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES",uploadFlag,2)==1&&uploadFlag[0]==L'1';
    wchar_t nativeUploadFlag[2]{};
    nativeUploadEnabled=!publicationTraceOnly&&GetEnvironmentVariableW(L"FC4_ENHANCED_NATIVE_UPLOAD_MIRROR",nativeUploadFlag,2)==1&&nativeUploadFlag[0]==L'1';
    wchar_t hdrQueryFlag[2]{};
    hdrQueryGuardEnabled=!publicationTraceOnly&&GetEnvironmentVariableW(L"FC4_ENHANCED_HDR_QUERY_GUARD",hdrQueryFlag,2)==1&&hdrQueryFlag[0]==L'1';
    queryObserverEnabled=nativeUploadEnabled||hdrQueryGuardEnabled;
    if(uploadCompareEnabled||nativeUploadEnabled){
        targets[installed]=cv[14];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookMap),reinterpret_cast<void**>(&origMap))!=MH_OK){return rollback();}++installed;
        targets[installed]=cv[15];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookUnmap),reinterpret_cast<void**>(&origUnmap))!=MH_OK){return rollback();}++installed;
    }
    if(queryObserverEnabled){
        // ID3D11DeviceContext::ExecuteCommandList (58), Begin (27), End (28).
        // The same bounded observer protects native upload and opt-in HDR.
        const UINT slots[]{58,27,28};
        const void* detours[]{reinterpret_cast<void*>(&hookExecute),reinterpret_cast<void*>(&hookBegin),reinterpret_cast<void*>(&hookEnd)};
        void** originals[]{reinterpret_cast<void**>(&origExecute),reinterpret_cast<void**>(&origBegin),reinterpret_cast<void**>(&origEnd)};
        static_assert(std::size(slots)==std::size(detours)&&std::size(slots)==std::size(originals));
        for(unsigned i=0;i<std::size(slots);++i){
            targets[installed]=cv[slots[i]];
            if(MH_CreateHook(targets[installed],const_cast<void*>(detours[i]),originals[i])!=MH_OK){return rollback();}
            ++installed;
        }
    }
    if(nativeUploadEnabled){
        // ID3D11Device::CreateGeometryShader follows CreateVertexShader
        // (slot 12). Only the native-upload mode needs this hook.
        targets[installed]=dv[13];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookCreateGeometryShader),reinterpret_cast<void**>(&origGeometry))!=MH_OK){return rollback();}
        ++installed;
        // ID3D11Device::CreateHullShader, COM slot 16. Same opt-in
        // creation scope and rollback accounting as GS/DS.
        targets[installed]=dv[16];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookCreateHullShader),reinterpret_cast<void**>(&origHull))!=MH_OK){return rollback();}
        ++installed;
        // ID3D11Device::CreateDomainShader, COM slot 17.
        targets[installed]=dv[17];
        if(MH_CreateHook(targets[installed],reinterpret_cast<void*>(&hookCreateDomainShader),reinterpret_cast<void**>(&origDomain))!=MH_OK){return rollback();}
        ++installed;
        // Query boundaries are installed separately for native upload and
        // the opt-in HDR guard; keep this block limited to resource writers.
        const UINT slots[]{46,47,48,38,39,40,42,50,51,52,57,53};
        const void* detours[]{reinterpret_cast<void*>(&hookCopyRegion),reinterpret_cast<void*>(&hookCopyResource),
            reinterpret_cast<void*>(&hookUpdate),reinterpret_cast<void*>(&hookDrawAuto),reinterpret_cast<void*>(&hookIndexedIndirect),
            reinterpret_cast<void*>(&hookIndirect),reinterpret_cast<void*>(&hookDispatchIndirect),reinterpret_cast<void*>(&hookClearRtv),
            reinterpret_cast<void*>(&hookClearUavUint),reinterpret_cast<void*>(&hookClearUavFloat),reinterpret_cast<void*>(&hookResolve),
            reinterpret_cast<void*>(&hookClearDsv)};
        void** originals[]{reinterpret_cast<void**>(&origCopyRegion),reinterpret_cast<void**>(&origCopyResource),
            reinterpret_cast<void**>(&origUpdate),reinterpret_cast<void**>(&origDrawAuto),reinterpret_cast<void**>(&origIndexedIndirect),
            reinterpret_cast<void**>(&origIndirect),reinterpret_cast<void**>(&origDispatchIndirect),reinterpret_cast<void**>(&origClearRtv),
            reinterpret_cast<void**>(&origClearUavUint),reinterpret_cast<void**>(&origClearUavFloat),reinterpret_cast<void**>(&origResolve),
            reinterpret_cast<void**>(&origClearDsv)};
        static_assert(std::size(slots)==std::size(detours)&&std::size(slots)==std::size(originals));
        for(unsigned i=0;i<std::size(slots);++i){
            targets[installed]=cv[slots[i]];
            if(MH_CreateHook(targets[installed],const_cast<void*>(detours[i]),originals[i])!=MH_OK){return rollback();}
            ++installed;
        }
    }
    if(nativeUploadEnabled){
        ComPtr<ID3D11DeviceContext1> extended;
        // Scoped jitter already requires Context1. Do not silently leave
        // its resource writers unobserved when native upload mode is armed.
        if(FAILED(c->QueryInterface(IID_PPV_ARGS(extended.GetAddressOf())))){return rollback();}
        auto v1=*reinterpret_cast<void***>(extended.Get());
        // ID3D11DeviceContext1 extends the 115-slot base interface.
        const UINT slots[]{115,116,117,118,132,133};
        const void* detours[]{reinterpret_cast<void*>(&hookCopyRegion1),reinterpret_cast<void*>(&hookUpdate1),reinterpret_cast<void*>(&hookDiscardResource),
            reinterpret_cast<void*>(&hookDiscardView),reinterpret_cast<void*>(&hookClearView),reinterpret_cast<void*>(&hookDiscardView1)};
        void** originals[]{reinterpret_cast<void**>(&origCopyRegion1),reinterpret_cast<void**>(&origUpdate1),reinterpret_cast<void**>(&origDiscardResource),
            reinterpret_cast<void**>(&origDiscardView),reinterpret_cast<void**>(&origClearView),reinterpret_cast<void**>(&origDiscardView1)};
        static_assert(std::size(slots)==std::size(detours)&&std::size(slots)==std::size(originals));
        for(unsigned i=0;i<std::size(slots);++i){
            targets[installed]=v1[slots[i]];
            if(MH_CreateHook(targets[installed],const_cast<void*>(detours[i]),originals[i])!=MH_OK){return rollback();}
            ++installed;
        }
    }
    for(unsigned i=0;i<installed;++i)if(MH_QueueEnableHook(targets[i])!=MH_OK){return rollback();}
    if(MH_ApplyQueued()!=MH_OK){return rollback();}
    wchar_t fps[2]{};
    const bool fpsConfigured=GetEnvironmentVariableW(L"FC4_ENHANCED_FPS",fps,2)==1;
    fpsRequested=fpsConfigured&&fps[0]==L'1'?FC4FpsDiagnosticFrameTime:
                 fpsConfigured&&fps[0]==L'2'?FC4FpsOnly:FC4FpsOff;
    fpsApplied=FC4FpsOff;fpsLast=fpsStatus(FC4FpsOff,E_PENDING);
    active=true;note(8,"draw_hooks_ready");return TRUE;
}
extern "C" BOOL WINAPI FC4Start(ID3D11Device* d,ID3D11DeviceContext* c,FC4Sink out) noexcept {
    BOOL retained=FALSE;return FC4StartTracked(d,c,out,&retained);
}
extern "C" BOOL WINAPI FC4StartPresentationOnlyTracked(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain,BOOL* retained) noexcept {
    if(!retained)return FALSE;
    *retained=FALSE;
    // An explicit host supplies the actual already-created primary chain.
    // No guessing, factory interception, shader hashing or draw hooks.
    if(initialized||!d||!c||!chain||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return FALSE;
    ComPtr<ID3D11Device> actual;c->GetDevice(actual.GetAddressOf());if(actual.Get()!=d)return FALSE;
    ComPtr<ID3D11Device> chainDevice;ComPtr<IUnknown> expected,identity;
    if(FAILED(chain->GetDevice(IID_PPV_ARGS(chainDevice.GetAddressOf())))||
       FAILED(chainDevice.As(&identity))||FAILED(d->QueryInterface(IID_PPV_ARGS(expected.GetAddressOf())))||
       identity.Get()!=expected.Get())return FALSE;
    DXGI_SWAP_CHAIN_DESC desc{};
    if(FAILED(chain->GetDesc(&desc))||!desc.OutputWindow)return FALSE;
    if(MH_Initialize()!=MH_OK)return FALSE;
    initialized=true;presentationOnly=true;owner=GetCurrentThreadId();*retained=TRUE;device=d;context=c;
    multithreadedDevice=(d->GetCreationFlags()&D3D11_CREATE_DEVICE_SINGLETHREADED)==0;
    observationEnabled=false;created=0;fpsRequested=FC4FpsOff;fpsApplied=FC4FpsOff;
    fpsLast=fpsStatus(FC4FpsOff,E_PENDING);contextConflict=false;
    active=true;
    if(!adoptChain(chain)||!presentWatching.load()){
        if(cleanup())*retained=FALSE;
        return FALSE;
    }
    return TRUE;
}
extern "C" BOOL WINAPI FC4StartPresentationOnly(ID3D11Device* d,ID3D11DeviceContext* c,IDXGISwapChain* chain) noexcept {
    BOOL retained=FALSE;return FC4StartPresentationOnlyTracked(d,c,chain,&retained);
}
extern "C" BOOL WINAPI FC4Stop() noexcept {if(!initialized)return TRUE;if(GetCurrentThreadId()!=owner||liveDlaaActive.load()||geometryActive.load())return FALSE;return cleanup()?TRUE:FALSE;}
namespace {
HRESULT runNativeQueryGuard(ID3D11DeviceContext* requested,fc4native::QueryGuardCallback callback,void* user) noexcept {
    if(!requested||!callback||!active.load()||!hdrQueryGuardEnabled||presentationOnly||
       requested!=context.Get()||!captureThread()||contextConflict.load()||
       privateResizeGuard.suspended()||privateTerminalBypass()||overlayInternal)
        return E_UNEXPECTED;
    fc4native::NativeActiveQueries::SubmissionLock queryLock;
    if(!nativeQueries.lockIfClear(queryLock))return DXGI_ERROR_INVALID_CALL;
    struct OverlayScope {
        bool previous{overlayInternal};
        OverlayScope() noexcept {overlayInternal=true;}
        ~OverlayScope(){overlayInternal=previous;}
    } suppress;
    return callback(user);
}
}
namespace fc4native {
HRESULT withNativeQueryGuard(ID3D11DeviceContext* context,QueryGuardCallback callback,void* user) noexcept {
    return runNativeQueryGuard(context,callback,user);
}
}
extern "C" HRESULT WINAPI FC4TransferPrePresentationOwner(DWORD target,BOOL quiescent,
    FC4NativeOwnerTransfer transfer,void* user) noexcept {
    // External host serializes all graphics and lifecycle operations. Only
    // the pre-chain selected startup path may retain installed shader hooks.
    if(!active.load()||GetCurrentThreadId()!=owner||!quiescent||!transfer||!target||target==owner||
       prePresentationTransferred||!multithreadedDevice||presentationOnly||observationEnabled||
       discoverRender.load()||publicationTraceOnly||discoveryTraceEnabled||spatialEnabled||uploadCompareEnabled||
       liveDlaaActive.load()||contextConflict.load()||watchedFactory||watchedChain||
       !presentSink||presentWatching.load()||presentAttempted||overlayInternal)
        return E_INVALIDARG;
    HANDLE thread=OpenThread(THREAD_QUERY_LIMITED_INFORMATION|SYNCHRONIZE,FALSE,target);
    if(!thread)return HRESULT_FROM_WIN32(GetLastError());
    const bool valid=GetProcessIdOfThread(thread)==GetCurrentProcessId()&&WaitForSingleObject(thread,0)==WAIT_TIMEOUT;
    CloseHandle(thread);
    if(!valid)return E_INVALIDARG;
    // SDK callback owns no native hooks. After success, assignment is the
    // only remaining operation, so a rejected SDK transfer cannot split owners.
    const auto hr=transfer(user,target,TRUE);
    if(hr!=S_OK)return hr;
    owner=target;prePresentationTransferred=true;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4RequestFpsOverlayMode(UINT mode) noexcept {
    if(mode>FC4FpsDiagnosticFrameTime)return E_INVALIDARG;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load()||!presentWatching.load())return E_UNEXPECTED;
    return setFpsLocked(mode);
}
extern "C" HRESULT WINAPI FC4CompareRequestFpsOverlayMode(UINT expected,UINT desired) noexcept {
    if(expected>FC4FpsDiagnosticFrameTime||desired>FC4FpsDiagnosticFrameTime)return E_INVALIDARG;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load()||!presentWatching.load())return E_UNEXPECTED;
    if(fpsRequested.load()!=expected)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    return setFpsLocked(desired);
}
extern "C" HRESULT WINAPI FC4ReadFpsPreference(FC4FpsPreference* out) noexcept {
    if(!out)return E_POINTER;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load()||!presentWatching.load())return E_UNEXPECTED;
    *out={fpsRevision,fpsRequested.load()};return S_OK;
}
extern "C" HRESULT WINAPI FC4CompareFpsPreference(UINT64 expectedRevision,UINT desired,FC4FpsPreference* out) noexcept {
    if(!out)return E_POINTER;
    if(desired>FC4FpsDiagnosticFrameTime||!expectedRevision)return E_INVALIDARG;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load()||!presentWatching.load())return E_UNEXPECTED;
    if(fpsRevision!=expectedRevision)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    const auto hr=setFpsLocked(desired);
    if(hr==S_OK)*out={fpsRevision,fpsRequested.load()};
    return hr;
}
extern "C" HRESULT WINAPI FC4ReadFpsOverlayState(FC4FpsOverlayState* out) noexcept {
    if(!out)return E_POINTER;
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(!active.load()||!presentWatching.load())return E_UNEXPECTED;
    const auto last=fpsLast.load();
    *out={fpsRequested.load(),static_cast<UINT>(last>>32),
          static_cast<HRESULT>(static_cast<UINT>(last))};
    return S_OK;
}
extern "C" UINT WINAPI FC4CreatedShaders() noexcept {return created.load();}
extern "C" BOOL WINAPI FC4ReadShaderStats(FC4ShaderStats* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    *out={counters[signatureCreated].load(),counters[reflectionCreated].load(),counters[registryFull].load(),counters[hashed].load(),
          counters[bindsImmediate].load(),counters[bindsOther].load(),counters[bindsSelected].load(),counters[bindsMatched].load(),
          counters[drawsImmediate].load(),counters[drawsOther].load(),counters[drawsSelected].load(),counters[drawsCandidate].load(),
          counters[shaderChanged].load(),counters[observations].load(),inventoryCount,inventoryDropped,
          counters[drawInstancedSelected].load(),counters[drawIndexedInstancedSelected].load()};
    return TRUE;
}
extern "C" BOOL WINAPI FC4ReadTxaaUsage(FC4TxaaUsage* out) noexcept {
    if(!out)return FALSE;*out={};
    if(presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    out->bindingBudget=fc4native::TxaaUsage::budget;
    out->bindingEpisodes=txaaUsage.episodes();
    out->registryDropped=txaaDropped;
    for(unsigned i=0;i<12;++i){
        out->modes[i]={txaaCreated[i],txaaUsage.binds(i),txaaUsage.draws(i)};
    }
    return TRUE;
}
extern "C" BOOL WINAPI FC4ReadCandidateUsage(FC4CandidateUsage* out) noexcept {
    if(!out)return FALSE;*out={};
    if(presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    out->bindingBudget=fc4native::CandidateUsage::budget;
    out->bindingEpisodes=candidateUsage.episodes();
    out->registryDropped=candidateDropped;
    static_assert(fc4native::candidateDigests.size()<=128);
    for(unsigned i=0;i<fc4native::candidateDigests.size();++i){
        if(!candidateCreated[i])continue;
        auto& row=out->rows[out->count++];
        std::memcpy(row.sha256,fc4native::candidateDigests[i].data(),64);
        row.created=candidateCreated[i];row.bindings=candidateUsage.binds(i);row.drawEpisodes=candidateUsage.draws(i);
    }
    return TRUE;
}
extern "C" BOOL WINAPI FC4ReadConsumerLinks(FC4ConsumerLinks* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    *out={};out->count=consumerCount;
    for(unsigned i=0;i<consumerCount;++i)out->rows[i]=consumerLinks[i];
    return TRUE;
}
extern "C" BOOL WINAPI FC4ReadComputeStats(FC4ComputeStats* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    *out={computeCreated,computeHashFailed,computeCount,computeDropped,computeBudget,computeSubmissions,computeUnknown};return TRUE;
}
extern "C" BOOL WINAPI FC4ReadComputeRow(UINT index,FC4ComputeRow* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    if(index>=computeCount)return FALSE;
    const auto& row=computeEntries[index];*out={};
    std::memcpy(out->sha256,row.digest.data(),65);out->bytes=row.bytes;out->dispatches=row.dispatches;
    out->depthSlot=row.depthSlot;out->uavSlot=row.uavSlot;out->depth=row.depth;out->output=row.output;
    std::memcpy(out->groups,row.groups,sizeof(row.groups));std::memcpy(out->threads,row.threads,sizeof(row.threads));
    std::memcpy(out->boundSrvs,row.boundSrvs,sizeof(row.boundSrvs));std::memcpy(out->boundUavs,row.boundUavs,sizeof(row.boundUavs));return TRUE;
}
extern "C" HRESULT WINAPI FC4WriteComputeInventory(const wchar_t* path) noexcept {
    if(!path||presentationOnly||!active.load()||!captureThread())return E_INVALIDARG;
    try{
        std::wstring dest(path);
        if(dest.size()<4||dest.size()>1000||dest[1]!=L':'||dest[2]!=L'\\')return E_INVALIDARG;
        dest+=L".compute.csv";
        FC4ComputeStats stats{};if(!FC4ReadComputeStats(&stats))return E_FAIL;
        std::string data="sha256,bytes,dispatches,depth_slot,uav_slot,depth_w,depth_h,depth_samples,depth_format,out_w,out_h,out_samples,out_format,groups_x,groups_y,groups_z,threads_x,threads_y,threads_z,bound_srvs,bound_uavs\n";
        for(UINT i=0;i<stats.registryCount;++i){
            FC4ComputeRow row{};if(!FC4ReadComputeRow(i,&row))return E_FAIL;
            char line[512]{};
            const int n=std::snprintf(line,sizeof(line),"%s,%u,%u,%d,%d,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
                row.sha256,row.bytes,row.dispatches,row.depthSlot,row.uavSlot,row.depth.width,row.depth.height,row.depth.samples,row.depth.format,
                row.output.width,row.output.height,row.output.samples,row.output.format,row.groups[0],row.groups[1],row.groups[2],row.threads[0],row.threads[1],row.threads[2]);
            if(n<=0||n>=static_cast<int>(sizeof(line)))return E_FAIL;
            data.append(line,static_cast<size_t>(n));
            auto appendViews=[&](const FC4TargetInfo* views,unsigned count){
                data+=',';bool first=true;
                for(unsigned i=0;i<count;++i){const auto& v=views[i];if(!v.width||!v.height||!v.samples||!v.format)continue;
                    const int len=std::snprintf(line,sizeof(line),"%s%u:%u:%u:%u:%u",first?"":";",i,v.width,v.height,v.samples,v.format);
                    if(len<=0||len>=static_cast<int>(sizeof(line)))return false;
                    data.append(line,static_cast<size_t>(len));first=false;
                }return true;
            };
            if(!appendViews(row.boundSrvs,16)||!appendViews(row.boundUavs,8))return E_FAIL;
            data+='\n';
        }
        if(data.size()>2000000)return E_FAIL;
        HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;BOOL ok=WriteFile(f,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
        const DWORD err=ok?ERROR_WRITE_FAULT:GetLastError();CloseHandle(f);
        if(!ok||written!=data.size()){DeleteFileW(dest.c_str());return HRESULT_FROM_WIN32(err);}
        return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" BOOL WINAPI FC4ReadActivePixelStats(FC4ActivePixelStats* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    *out={activePixelBudget,activePixelDraws,activePixelUnknown,activePixelNull};return TRUE;
}
extern "C" BOOL WINAPI FC4ReadActivePixelRow(UINT index,FC4ActivePixelRow* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread()||index>=pixelIdentityCapacity)return FALSE;
    std::lock_guard<std::mutex> lock(mutex);
    const auto* e=pixelIdentities.at(index);
    *out=e?e->usage:FC4ActivePixelRow{};return out->draws!=0;
}
extern "C" HRESULT WINAPI FC4WriteActivePixelInventory(const wchar_t* path) noexcept {
    if(!path||presentationOnly||!active.load()||!captureThread())return E_INVALIDARG;
    try{
        std::wstring dest(path);
        if(dest.size()<4||dest.size()>1000||dest[1]!=L':'||dest[2]!=L'\\')return E_INVALIDARG;
        dest+=L".active.json";
        FC4ActivePixelStats stats{};if(!FC4ReadActivePixelStats(&stats))return E_FAIL;
        std::string data="{\"schema\":1,\"capture_pid\":"+std::to_string(GetCurrentProcessId())+
            ",\"capture_tid\":"+std::to_string(GetCurrentThreadId())+",\"draw_budget\":"+std::to_string(stats.budget)+
            ",\"observed_draws\":"+std::to_string(stats.draws)+",\"unknown_draws\":"+std::to_string(stats.unknown)+
            ",\"null_shader_draws\":"+std::to_string(stats.nullShader)+",\"rows\":[";
        bool first=true;
        auto target=[&](const FC4TargetInfo& t){
            data+="["+std::to_string(t.width)+","+std::to_string(t.height)+","+
                  std::to_string(t.samples)+","+std::to_string(t.format)+"]";
        };
        UINT rowCount=0;
        {std::lock_guard<std::mutex> lock(mutex);rowCount=static_cast<UINT>(pixelIdentities.size());}
        for(UINT i=0;i<rowCount;++i){
            FC4ActivePixelRow row{};if(!FC4ReadActivePixelRow(i,&row))continue;
            if(!first)data+=',';first=false;
            data+="{\"sha256\":\""+std::string(row.sha256)+"\",\"draws\":"+std::to_string(row.draws)+
                ",\"first_ordinal\":"+std::to_string(row.firstOrdinal)+",\"fullscreen_ordinal\":"+std::to_string(row.fullscreenOrdinal)+
                ",\"depth_bound\":"+std::string(row.depthBound?"true":"false")+",\"output\":";
            target(row.output);data+=",\"inputs\":[";
            for(unsigned j=0;j<8;++j){if(j)data+=',';target(row.inputs[j]);}
            data+="]}";
        }
        {std::lock_guard<std::mutex> lock(mutex);data+="],\"camera_stats\":"+cameraCapture.diagnosticStats()+",\"spatial_preview_enabled\":"+(spatialEnabled?std::string("true"):std::string("false"))+",\"spatial_preview_armed\":"+(spatialArmed?std::string("true"):std::string("false"))+",\"spatial_preview_drawn_before_capture\":"+std::to_string(spatialDrawsBeforeCapture)+",\"spatial_preview_stats\":"+spatialPreview.stats()+",\"pass_trace\":"+passTrace.json();if(discoveryTraceEnabled)data+=",\"discovery_trace\":"+discoveryTrace.json()+",\"late_trace\":"+lateTrace.json();data+="}";
            // Append a separate root object, keeping the primary report's
            // one-observation provenance contract intact.
            data.pop_back();surfaceProbe.poll();
            if(surfaceProbe.nativeSplitEnabled())data+=",\"motion_matrix_sample\":"+surfaceProbe.matrixJson();
            else {
            const auto state=prepassConstants.poll();
            data+=",\"motion_matrix_sample\":{\"state\":"+std::to_string(static_cast<UINT>(state))+
                ",\"command_ordinal\":"+std::to_string(prepassConstantOrdinal)+",\"buffer_bytes\":"+std::to_string(prepassConstantBytes);
            unsigned char words[112]{};char digest[65]{};
            if(prepassConstants.read(words,digest)){
                data+=",\"sha256\":\""+std::string(digest)+"\",\"matrix_hex\":\"";
                constexpr char digits[]="0123456789abcdef";
                for(unsigned i=0;i<64;++i){data+=digits[words[i]>>4];data+=digits[words[i]&15];}
                data+='\"';
            }
            data+='}';
            }
            data+=",\"publication_interrupted_boundaries\":"+std::to_string(publicationInterruptedBoundaries)+
                ",\"surface_probe\":"+surfaceProbe.json()+
                ",\"present_intervals\":{\"frequency\":"+std::to_string(presentIntervals.frequency())+
                ",\"dropped\":"+std::to_string(presentIntervals.dropped())+
                ",\"discontinuities\":"+std::to_string(presentIntervals.breaks())+
                ",\"ticks\":[";
            for(std::size_t i=0;i<presentIntervals.count();++i){if(i)data+=',';data+=std::to_string(presentIntervals.at(i));}
            data+="]}}\n";
        }if(data.size()>2000000)return E_FAIL;
        HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;BOOL ok=WriteFile(f,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
        DWORD err=ok?ERROR_WRITE_FAULT:GetLastError();CloseHandle(f);
        if(!ok||written!=data.size()){DeleteFileW(dest.c_str());return HRESULT_FROM_WIN32(err);}
        return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4WriteShaderInventory(const wchar_t* path) noexcept {
    if(!path||presentationOnly||!active.load()||!captureThread())return E_INVALIDARG;
    try{
        std::wstring dest(path);
        if(dest.size()<4||dest.size()>1000||dest[1]!=L':'||dest[2]!=L'\\')return E_INVALIDARG;
        dest+=L".shaders.csv";
        std::vector<InventoryRow> rows;
        {std::lock_guard<std::mutex> lock(mutex);rows.assign(inventory.begin(),inventory.begin()+inventoryCount);}
        std::string data="sha256,match,bytes\n";
        data.reserve(20+rows.size()*85);
        for(const auto& r:rows){
            char line[100]{};
            int n=std::snprintf(line,sizeof(line),"%s,%u,%u\n",r.sha.data(),r.kind,r.bytes);
            if(n<=0||n>=static_cast<int>(sizeof(line)))return E_FAIL;
            data.append(line,static_cast<size_t>(n));
        }
        if(data.size()>400000)return E_FAIL;
        HANDLE f=CreateFileW(dest.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;BOOL ok=WriteFile(f,data.data(),static_cast<DWORD>(data.size()),&written,nullptr);
        DWORD err=ok?ERROR_WRITE_FAULT:GetLastError();CloseHandle(f);
        if(!ok||written!=data.size()){DeleteFileW(dest.c_str());return HRESULT_FROM_WIN32(err);}
        return S_OK;
    }catch(...){return E_FAIL;}
}
extern "C" BOOL WINAPI FC4EnableRenderDiscovery() noexcept {
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(presentationOnly||!active.load()||GetCurrentThreadId()!=owner||!multithreadedDevice||presentSink||watchedChain||discoverRender.load())return FALSE;
    clearProducers();prepassBound={};prepassPending=false;observationEnabled=false;bound={};gate.bind(false);txaaUsage.cancel();txaaBound=nullptr;candidateUsage.cancel();candidateBound=nullptr;
    discoverRender=true;return TRUE;
}

extern "C" BOOL WINAPI FC4EnableNativePublicationDiscovery() noexcept {
    // Exclusive startup owner, before observer/chain configuration.
    if(publicationTraceOnly||discoveryTraceEnabled||spatialEnabled||uploadCompareEnabled||
       !FC4EnableRenderDiscovery())return FALSE;
    latePublication={};
    wchar_t quality[2]{};
    if(GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_QUALITY_DISCOVERY",quality,2)==1&&quality[0]==L'1')
        latePublication.configureQualityDiscovery();
    discoverPublication.store(true);return TRUE;
}
extern "C" BOOL WINAPI FC4EnableNativePublicationActivation(FC4NativePublicationActivation callback,BOOL qualityPrepareOnly) noexcept {
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if((qualityPrepareOnly!=FALSE&&qualityPrepareOnly!=TRUE)||
       !callback||!active.load()||!discoverPublication.load()||
       latePublication.qualityDiscovery()!=(qualityPrepareOnly==TRUE)||GetCurrentThreadId()!=owner||
       presentSink||watchedChain||watchedFactory||publicationActivationSink||selectedChain.load()||
       !publicationActivation.arm())return FALSE;
    auto enabled=[](const wchar_t* name) noexcept {wchar_t value[2]{};return GetEnvironmentVariableW(name,value,2)==1&&value[0]==L'1';};
    // The private camera-only diagnostic uses the shared final-raster-stage
    // camera observer after attach; use the same candidate family during
    // native discovery. This is selection evidence only, never draw admission.
    const bool diagnosticDiscovery=qualityPrepareOnly==FALSE&&fc4native::privatePermissiveBuilt()&&
        fc4native::privatePermissiveRequested();
    sharedRasterDiscovery=enabled(L"FC4_ENHANCED_NGX_EVALUATION_ONLY")||enabled(L"FC4_ENHANCED_NGX_VIEWPORT_TRIAL")||
        diagnosticDiscovery||(qualityPrepareOnly==TRUE&&enabled(L"FC4_ENHANCED_NGX_QUALITY_EVALUATION_ONLY"));
    deferredShaderWatch.store(diagnosticDiscovery&&fc4native::privatePrototypeLiveBuilt());
    publicationActivationSink=callback;return TRUE;
}
extern "C" HRESULT WINAPI FC4ReadSelectedPublicationChain(IDXGISwapChain** out) noexcept {
    if(!out||*out||!active.load()||!discoverPublication.load()||!captureThread()||
       contextConflict.load())return E_INVALIDARG;
    auto* chain=selectedChain.load();if(!chain)return S_FALSE;
    chain->AddRef();*out=chain;return S_OK;
}
extern "C" HRESULT WINAPI FC4ReadSelectedQualityGeometry(FC4QualityGeometry* out) noexcept {
    if(!out)return E_POINTER;*out={};
    if(!active.load()||!discoverPublication.load()||!captureThread()||
       contextConflict.load()||privateResizeGuard.suspended())return E_INVALIDARG;
    FC4QualityGeometry observed{};
    if(!selectedChain.load()||latePublication.selected()!=selectedChain.load()||
       !latePublication.selectedQualityGeometry(observed.renderWidth,observed.renderHeight,observed.outputWidth,observed.outputHeight))
        return S_FALSE;
    FC4TargetInfo actual{};
    if(!FC4ReadBackBuffer(&actual)||actual.width!=observed.outputWidth||actual.height!=observed.outputHeight||
       actual.samples!=1||actual.format!=DXGI_FORMAT_B8G8R8A8_UNORM)return E_INVALIDARG;
    *out=observed;return S_OK;
}
extern "C" BOOL WINAPI FC4WatchFactory(IDXGIFactory* factory) noexcept {
    std::lock_guard<std::mutex> lock(adoptionMutex);
    // Native temporal mode adds Map/Unmap after the publication Resolve hook.
    // Reserve two slots for factory and Present; reject any unexpected state.
    const auto expected=baseHookCount+(publicationTraceOnly?1u:0u)+((uploadCompareEnabled||nativeUploadEnabled)?2u:0u)+(nativeUploadEnabled?nativeWriterHookCount+nativeGeometryHookCount:0u);
    if(!active.load()||GetCurrentThreadId()!=owner||!factory||installed!=expected||
       installed>targets.size()-2||watchedFactory)return FALSE;
    auto v=*reinterpret_cast<void***>(factory);
    // IUnknown (3), IDXGIObject (4), IDXGIFactory methods: slot 10 = CreateSwapChain.
    const auto index=installed;targets[index]=v[10];
    if(MH_CreateHook(targets[index],reinterpret_cast<void*>(&hookCreateSwapChain),reinterpret_cast<void**>(&origChain))!=MH_OK)return FALSE;
    ++installed;watchedFactory=factory;
    if(MH_EnableHook(targets[index])!=MH_OK){
        if(MH_RemoveHook(targets[index])==MH_OK){--installed;watchedFactory.Reset();}
        // If removal failed, FC4Stop still owns this hook. Do not unload.
        return FALSE;
    }
    return TRUE;
}
static HRESULT setNativeDlaaRoute(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* callbacks,FC4NativeDlaaMatrixSink matrix,FC4NativeDlaaCameraSink camera=nullptr,bool incomingMotion=false,bool cpuCamera=false,bool temporalCameraSelection=false,UINT renderWidth=0,UINT renderHeight=0,bool privateComposition=false,bool privateInputOnly=false,bool prototypeLateDepth=false) noexcept {
    if(!active.load()||!captureThread()||presentationOnly||overlayInternal||insideDraw||combinedGeometry)return E_UNEXPECTED;
    if(!callbacks){
        if(liveDlaaActive.exchange(false)){liveDlaaRoute.boundary();liveDlaaRoute.confirmLivePublication(false);liveDlaaRoute={};livePublication={};liveDlaaChain=nullptr;}
        privateSrPublisher={};privateSrAwaiting=privateSrBlitSubmitted=false;
        return S_OK;
    }
    if(privateTerminalBypass())return E_UNEXPECTED;
    if(liveDlaaActive.load()||geometryActive.load()||observationEnabled||publicationTraceOnly||spatialEnabled||
       contextConflict.load()||privateResizeGuard.suspended()||!presentWatching.load()||!primary||primary!=captureChain())return E_INVALIDARG;
    FC4TargetInfo extent{};
    if(!FC4ReadBackBuffer(&extent)||extent.samples!=1)return E_INVALIDARG;
    if(!renderWidth&&!renderHeight){renderWidth=extent.width;renderHeight=extent.height;}
    fc4native::NativePublicationGate gate;
    if(privateComposition&&(!gate.configureSubresolution(renderWidth,renderHeight,extent.width,extent.height)||
       !fc4::qualityRenderGeometry(renderWidth,renderHeight,extent.width,extent.height)))return E_INVALIDARG;
    const auto hr=liveDlaaRoute.armLive(context.Get(),renderWidth,renderHeight,*callbacks,matrix,camera,incomingMotion,cpuCamera?FC4ReadNativeUploadCandidate:nullptr,cpuCamera?readMotionUpload:nullptr,temporalCameraSelection,extent.width,extent.height,privateComposition,privateInputOnly,prototypeLateDepth);
    if(hr!=S_OK)return hr;
    livePublication=std::move(gate);privateSrPublisher={};privateSrAwaiting=privateSrBlitSubmitted=false;
    liveDlaaChain=primary;liveDlaaActive.store(true);return S_OK;
}
extern "C" HRESULT WINAPI FC4SetNativeDlaaRoute(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* callbacks) noexcept {
    return setNativeDlaaRoute(primary,callbacks,nullptr);
}
extern "C" HRESULT WINAPI FC4SetNativeDlaaRouteWithMatrix(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* callbacks,FC4NativeDlaaMatrixSink matrix) noexcept {
    if(callbacks&&!matrix)return E_INVALIDARG;
    return setNativeDlaaRoute(primary,callbacks,matrix);
}
extern "C" HRESULT WINAPI FC4SetNativeDlaaRouteWithInputs(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* callbacks,FC4NativeDlaaMatrixSink matrix,FC4NativeDlaaCameraSink camera) noexcept {
    if(callbacks&&(!matrix||!camera))return E_INVALIDARG;
    return setNativeDlaaRoute(primary,callbacks,matrix,camera);
}
extern "C" HRESULT WINAPI FC4SetNativeDlaaRouteWithIncoming(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* callbacks,FC4NativeDlaaMatrixSink matrix,FC4NativeDlaaCameraSink camera) noexcept {
    if(callbacks&&(!matrix||!camera))return E_INVALIDARG;
    return setNativeDlaaRoute(primary,callbacks,matrix,camera,true);
}
extern "C" HRESULT WINAPI FC4SetNativeGeometryRoute(IDXGISwapChain* primary,const FC4NativeGeometryCallbacks* cb) noexcept {
    if(!active.load()||!captureThread()||presentationOnly||overlayInternal||insideDraw||combinedGeometry)return E_UNEXPECTED;
    if(!cb){
        geometryActive=false;geometryCallbacks={};geometryChain=nullptr;
        geometryWidth=geometryHeight=geometryOutputWidth=geometryOutputHeight=0;geometryInterval=1;geometryReady=geometryFault=false;
        return S_OK;
    }
    if(privateTerminalBypass())return E_UNEXPECTED;
    if(geometryActive.load()||liveDlaaActive.load()||!nativeUploadEnabled||observationEnabled||
       publicationTraceOnly||spatialEnabled||contextConflict.load()||privateResizeGuard.suspended()||!presentWatching.load()||
       !primary||primary!=captureChain()||!cb->apply)return E_INVALIDARG;
    FC4TargetInfo extent{};
    if(!FC4ReadBackBuffer(&extent)||extent.samples!=1||!extent.width||!extent.height)return E_INVALIDARG;
    geometryCallbacks=*cb;geometryChain=primary;geometryWidth=geometryOutputWidth=extent.width;geometryHeight=geometryOutputHeight=extent.height;
    geometryInterval=1;geometryReady=geometryFault=false;geometryActive=true;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4SetNativeDlaaCombinedRoute(IDXGISwapChain* primary,const FC4NativeDlaaCallbacks* cb,
    FC4NativeDlaaMatrixSink matrix,FC4NativeDlaaCameraSink camera,const FC4NativeCombinedGeometry* geometry) noexcept {
    if(!active.load()||!captureThread()||presentationOnly||overlayInternal||insideDraw)return E_UNEXPECTED;
    if(!cb){
        if(!combinedGeometry)return S_FALSE;
        privateDepthUsage.finish();privateCoverageStall.reset();coverageStallFirstDepth={};privateCoverageOnly=privateJitterOnly=privatePermissiveDiagnostic=false;callbackTimingFrequency=0;privateJitterGate.reset();priorJitterOk=priorJitterRejected=0;
        privateTrialComposed=privateTrialEvaluated=false;
        combinedGeometry=false;combinedCallbacks={};geometryActive=false;geometryCallbacks={};geometryChain=nullptr;
        geometryWidth=geometryHeight=geometryOutputWidth=geometryOutputHeight=0;geometryInterval=1;geometryReady=geometryFault=false;geometryFrame.reset();mainDepthSelection.reset();geometryWarmup.reset();sceneWriters.reset();composeClock.reset();
        return setNativeDlaaRoute(nullptr,nullptr,nullptr);
    }
    if(privateTerminalBypass())return E_UNEXPECTED;
    if(!geometry||!geometry->draw.apply||!geometry->begin||!geometry->seal||!matrix||!camera||
       !nativeUploadEnabled||combinedGeometry||geometryActive.load()||liveDlaaActive.load()||
       (geometry->unjitteredEvaluationOnly!=FALSE&&geometry->unjitteredEvaluationOnly!=TRUE)||
       (geometry->viewportTrial!=FALSE&&geometry->viewportTrial!=TRUE)||
       (geometry->viewportTrial&&geometry->unjitteredEvaluationOnly)||
       ((geometry->unjitteredEvaluationOnly||geometry->viewportTrial)&&(!publicationActivationSink||!sharedRasterDiscovery)))return E_INVALIDARG;
    FC4TargetInfo extent{};
    if(!FC4ReadBackBuffer(&extent)||extent.samples!=1||!extent.width||!extent.height)return E_INVALIDARG;
    const bool sr=geometry->renderWidth||geometry->renderHeight;
    // Explicit SR is distinct from the automated archived hypothesis route.
    // It requires an external engine host with verified geometry callbacks.
    if((geometry->privateSrComposition!=FALSE&&geometry->privateSrComposition!=TRUE)||
       (geometry->privateSrComposition&&!sr))return E_INVALIDARG;
    // The sole automatic SR exception is a bounded, explicitly opted-in
    // zero-jitter isolated evaluation. It never supplies a private image.
    wchar_t isolatedFlag[2]{};
    const bool isolatedSr=sr&&geometry->privateSrComposition&&geometry->unjitteredEvaluationOnly&&
        !geometry->viewportTrial&&publicationActivationSink&&latePublication.qualityDiscovery()&&sharedRasterDiscovery&&
        GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_QUALITY_EVALUATION_ONLY",isolatedFlag,2)==1&&isolatedFlag[0]==L'1';
    FC4QualityGeometry observed{};
    if(isolatedSr&&(FC4ReadSelectedQualityGeometry(&observed)!=S_OK||
       observed.renderWidth!=geometry->renderWidth||observed.renderHeight!=geometry->renderHeight))return E_INVALIDARG;
    if(sr&&((!isolatedSr&&(publicationActivationSink||geometry->unjitteredEvaluationOnly))||geometry->viewportTrial||
        !fc4::compatibleRenderGeometry(geometry->renderWidth,geometry->renderHeight,extent.width,extent.height)))
        return E_INVALIDARG;
    wchar_t coverageFlag[2]{},jitterFlag[2]{};
    const bool coverageOnly=GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_COVERAGE_ONLY",coverageFlag,2)==1&&coverageFlag[0]==L'1';
    const bool jitterOnly=GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_JITTER_ONLY",jitterFlag,2)==1&&jitterFlag[0]==L'1';
    if((coverageOnly&&jitterOnly)||((coverageOnly||jitterOnly)&&(!publicationActivationSink||sr||geometry->viewportTrial||geometry->unjitteredEvaluationOnly)))return E_INVALIDARG;
    const bool diagnostic=fc4native::privatePermissiveRequested();
    wchar_t automatic[2]{},serial[2]{},archived[2]{};
    if(diagnostic&&(!fc4native::privatePermissiveBuilt()||!publicationActivationSink||sr||coverageOnly||jitterOnly||
        geometry->viewportTrial||geometry->unjitteredEvaluationOnly||geometry->privateSrComposition||
        GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_AUTO_ATTACH",automatic,2)!=1||automatic[0]!=L'1'||
        GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_SERIAL_RENDER_TRIAL",serial,2)!=1||serial[0]!=L'1'||
        GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_ARCHIVED_TRIAL",archived,2)!=1||archived[0]!=L'1'))return E_INVALIDARG;
    const auto hr=setNativeDlaaRoute(primary,cb,matrix,camera,true,true,diagnostic||geometry->viewportTrial==TRUE||geometry->unjitteredEvaluationOnly==TRUE,
        geometry->renderWidth,geometry->renderHeight,geometry->privateSrComposition==TRUE,geometry->unjitteredEvaluationOnly==TRUE,diagnostic&&fc4native::privatePrototypeLiveBuilt());
    if(hr!=S_OK)return hr;
    privateCoverageOnly=coverageOnly;privateJitterOnly=jitterOnly;privatePermissiveDiagnostic=diagnostic;privateCoverageStall.reset();coverageStallFirstDepth={};
    callbackTimingFrequency=0;callbackTiming[0]={};callbackTiming[1]={};
    // Sampling is confined to explicitly requested private A61/A62 modes.
    LARGE_INTEGER frequency{};
    if((coverageOnly||jitterOnly)&&QueryPerformanceFrequency(&frequency)&&frequency.QuadPart>0)
        callbackTimingFrequency=frequency.QuadPart;
    privateTrialComposed=privateTrialEvaluated=false;
    privateJitterGate.reset();priorJitterOk=priorJitterRejected=0;
    combinedCallbacks=*geometry;geometryCallbacks=geometry->draw;geometryChain=primary;
    if(privateCoverageOnly)privateTrialTrace.event(L".ngx-trial.log",29,"native_projection_coverage_only");
    if(privatePermissiveDiagnostic)privateDiagnosticTrace.event(L".ngx-permissive.log",0,"diagnostic_permissive_mode");
    geometryWidth=sr?geometry->renderWidth:extent.width;geometryHeight=sr?geometry->renderHeight:extent.height;
    geometryOutputWidth=extent.width;geometryOutputHeight=extent.height;geometryInterval=1;
    geometryFrame.reset(privateCoverageOnly,privatePermissiveDiagnostic);mainDepthSelection.reset();geometryWarmup.reset();sceneWriters.reset();composeClock.reset();geometryReady=geometryFault=false;combinedGeometry=true;geometryActive=true;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4ReadNativeSceneWriter(ID3D11DeviceContext* c,FC4NativeSceneWriter* out) noexcept {
    if(!out)return E_POINTER;
    *out={};
    if(!active.load()||!captureThread()||!combinedGeometry||!geometryActive.load()||!liveDlaaActive.load()||
       !overlayInternal||contextConflict.load()||c!=context.Get()||captureChain()!=geometryChain||!geometryFrame.ready())return E_INVALIDARG;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto digest=pixelDigest(ps.Get());
    if(std::string_view(digest.data(),64)!=fc4native::FrameSurfaceProbe::composeShader)return E_INVALIDARG;
    return sceneWriters.readSceneInput(c,geometryWidth,geometryHeight,geometryInterval,commandOrdinal,*out)?S_OK:S_FALSE;
}
extern "C" HRESULT WINAPI FC4ReadNativeFrameDelta(ID3D11DeviceContext* c,UINT64 interval,float* out) noexcept {
    if(!out)return E_POINTER;
    *out=0;
    if(!active.load()||!captureThread()||!combinedGeometry||!geometryActive.load()||!liveDlaaActive.load()||
       !overlayInternal||contextConflict.load()||c!=context.Get()||captureChain()!=geometryChain||
       interval!=geometryInterval||!geometryFrame.ready())return E_INVALIDARG;
    return composeClock.read(interval,*out)?S_OK:S_FALSE;
}
extern "C" HRESULT WINAPI FC4MatchNativeIncomingMotion(ID3D11DeviceContext* c,UINT64 interval,IUnknown* identity) noexcept {
    if(!identity||!active.load()||!captureThread()||!combinedGeometry||!geometryActive.load()||!liveDlaaActive.load()||
       !overlayInternal||contextConflict.load()||c!=context.Get()||captureChain()!=geometryChain||
       interval!=geometryInterval||!geometryFrame.ready())return E_INVALIDARG;
    return liveDlaaRoute.matchesLiveIncomingMotion(identity)?S_OK:S_FALSE;
}
extern "C" HRESULT WINAPI FC4ReadNativeGeometryFrame(ID3D11DeviceContext* c,UINT64 interval,float* jitter) noexcept {
    if(!jitter||!active.load()||!captureThread()||!combinedGeometry||!geometryActive.load()||!liveDlaaActive.load()||
       !overlayInternal||contextConflict.load()||c!=context.Get()||
       captureChain()!=geometryChain||interval!=geometryInterval||geometryFault||!geometryFrame.ready())return E_INVALIDARG;
    // A coverage-only private projection preflight did not apply its
    // planned jitter. Never expose that offset as actual raster evidence.
    if(privateNoEvaluation()||(publicationActivationSink&&!combinedCallbacks.viewportTrial&&
       !combinedCallbacks.unjitteredEvaluationOnly&&!geometryWarmup.armed()))return E_INVALIDARG;
    // Viewport preflight validates the planned Halton shift but forwards
    // every draw natively. Expose the actual zero shift to NGX.
    if(combinedCallbacks.viewportTrial&&!geometryWarmup.armed()){
        jitter[0]=jitter[1]=0.f;
        // A sealed input join is not a covered raster. S_FALSE explicitly
        // carries zero-shift input evidence, not publication readiness.
        return geometryFrame.coverageReady()?S_OK:S_FALSE;
    }
    if(combinedCallbacks.unjitteredEvaluationOnly){
        jitter[0]=jitter[1]=0.f;return S_FALSE; // input witness only, DLAA or SR
    }
    const auto* offset=geometryFrame.jitter();jitter[0]=offset[0];jitter[1]=offset[1];
    if(privatePermissiveDiagnostic)return geometryFrame.diagnosticReady()&&!liveDlaaRoute.prototypeLateDepthDirty()?FC4_NATIVE_DIAGNOSTIC_RASTER:E_INVALIDARG;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4ReadNativeUploadCandidate(ID3D11DeviceContext* c,ID3D11Buffer* buffer,float* words,UINT count,UINT64* epoch) noexcept {
    if(!nativeUploadEnabled||!active.load()||!uploadOwner(c)||!captureChain()||overlayInternal||!buffer||!words||count!=240||!epoch)return E_INVALIDARG;
    const bool ready=nativeUploadMirror.read(buffer,words,count,epoch);
    if(!ready)trialHit(TS::upload_missing);
    return ready?S_OK:S_FALSE;
}
extern "C" HRESULT WINAPI FC4ReadNativeDlaaComposeVertex(ID3D11DeviceContext* c,ID3D11VertexShader** out) noexcept {
    if(!out||*out||!active.load()||!liveDlaaActive.load()||!overlayInternal||!captureThread()||
       contextConflict.load()||c!=context.Get()||captureChain()!=liveDlaaChain)return E_INVALIDARG;
    ComPtr<ID3D11PixelShader> ps;c->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
    const auto digest=pixelDigest(ps.Get());
    if(std::string_view(digest.data(),64)!=fc4native::FrameSurfaceProbe::composeShader)return E_INVALIDARG;
    FC4TargetInfo extent{};
    if(!FC4ReadBackBuffer(&extent)||extent.samples!=1)return E_INVALIDARG;
    const bool privateSr=combinedGeometry&&combinedCallbacks.privateSrComposition;
    return blitVertices.composeVertex(c,privateSr?geometryWidth:extent.width,privateSr?geometryHeight:extent.height,out);
}
extern "C" BOOL WINAPI FC4ReadSwapChain(FC4SwapInfo* out) noexcept {
    if(!out)return FALSE;
    *out={};
    if(!active.load()||!captureThread())return FALSE;
    auto* chain=captureChain();if(!chain)return FALSE;
    DXGI_SWAP_CHAIN_DESC desc{};
    if(FAILED(chain->GetDesc(&desc)))return FALSE;
    FC4TargetInfo b{};
    if(!FC4ReadBackBuffer(&b))return FALSE;
    out->width=b.width;out->height=b.height;out->format=b.format;out->samples=b.samples;
    out->bufferCount=desc.BufferCount;out->swapEffect=static_cast<UINT>(desc.SwapEffect);out->windowed=desc.Windowed;
    fc4::hdr::OutputSupport hdr{};out->hdrQueryResult=fc4::hdr::inspectOutput(chain,hdr);
    if(SUCCEEDED(out->hdrQueryResult)){
        out->hdrDisplay=hdr.displayHdr;out->float16Flip=hdr.float16Flip;out->scRgbPresent=hdr.scRgbPresent;out->maxLuminance=hdr.maxLuminance;
    }
    return TRUE;
}

extern "C" BOOL WINAPI FC4AdoptSwapChain(IDXGISwapChain* chain) noexcept {
    if(!active.load()||GetCurrentThreadId()!=owner)return FALSE;
    return adoptChain(chain);
}
extern "C" BOOL WINAPI FC4ReadBackBuffer(FC4TargetInfo* out) noexcept {
    if(!out)return FALSE;
    *out={};
    if(!active.load()||!captureThread())return FALSE;
    auto* chain=captureChain();if(!chain)return FALSE;
    ComPtr<ID3D11Texture2D> buffer;
    if(FAILED(chain->GetBuffer(0,IID_PPV_ARGS(buffer.GetAddressOf()))))return FALSE;
    D3D11_TEXTURE2D_DESC d{};buffer->GetDesc(&d);
    *out={d.Width,d.Height,d.SampleDesc.Count,static_cast<UINT>(d.Format)};
    return TRUE;
}

extern "C" HRESULT WINAPI FC4ArmCamera() noexcept {
    if(presentationOnly||!active.load()||!captureThread())return E_INVALIDARG;
    // CI281's unrestricted camera budget filled with 512x512 draws.
    // Publication mode is native-resolution observation only: target the
    // actual output extent as a candidate, never infer internal geometry.
    if(discoverRender.load()&&publicationTraceOnly){
        FC4TargetInfo b{};if(!FC4ReadBackBuffer(&b))return E_INVALIDARG;
        wchar_t nativeSamples[2]{};
        const bool split=GetEnvironmentVariableW(L"FC4_ENHANCED_NATIVE_TEMPORAL_SAMPLES",nativeSamples,2)==1&&nativeSamples[0]==L'1';
        // Spread the eight bounded camera slots over the observation window only for the native split mode.
        const auto hr=cameraCapture.arm(b.width,b.height,true,split?15u:1u,uploadCompareEnabled&&split);
        if(SUCCEEDED(hr)&&split)
            surfaceProbe.arm(context.Get(),b.width,b.height,false,true);
        return hr;
    }
    wchar_t flag[2]{};
    if(discoverRender.load()&&GetEnvironmentVariableW(L"FC4_ENHANCED_FOCUSED_CAMERA",flag,2)==1&&flag[0]==L'1'){
        FC4TargetInfo b{};if(!FC4ReadBackBuffer(&b)||b.width%3||b.height%3)return E_INVALIDARG;
        const auto hr=cameraCapture.arm(b.width/3*2,b.height/3*2);
        if(SUCCEEDED(hr)){
            wchar_t dense[2]{};
            const bool full=GetEnvironmentVariableW(L"FC4_ENHANCED_DENSE_SURFACE",dense,2)==1&&dense[0]==L'1';
            surfaceProbe.arm(context.Get(),b.width/3*2,b.height/3*2,full);
        }
        return hr;
    }
    return cameraCapture.arm();
}
extern "C" UINT WINAPI FC4CameraSampleCount() noexcept {
    return !presentationOnly&&active.load()&&captureThread()?cameraCapture.count():0;
}
extern "C" BOOL WINAPI FC4ReadCameraSample(UINT i,FC4CameraSample* out) noexcept {
    if(!out||presentationOnly||!active.load()||!captureThread())return FALSE;
    cameraCapture.poll();
    return cameraCapture.read(i,*out)?TRUE:FALSE;
}
extern "C" HRESULT WINAPI FC4WriteCameraInventory(const wchar_t* path) noexcept {
    if(!path||presentationOnly||!active.load()||!captureThread())return E_INVALIDARG;
    return cameraCapture.write(path);
}
extern "C" HRESULT WINAPI FC4ArmConstants() noexcept {
    if(presentationOnly||!active.load()||!captureThread()||!gate.remaining())return E_INVALIDARG;
    const auto hr=constantCapture.arm(context.Get());
    if(SUCCEEDED(hr)&&discoverRender.load()){prepassConstants.arm(context.Get());spatialDrawsBeforeCapture=spatialPreview.drawnCount();}
    return hr;
}
extern "C" UINT WINAPI FC4PollConstants() noexcept {
    if(presentationOnly||!active.load()||!captureThread())return FC4ConstantsFailed;
    return static_cast<UINT>(constantCapture.poll());
}
extern "C" BOOL WINAPI FC4ReadConstants(FC4ConstantSample* out) noexcept {
    if(!out)return FALSE;*out={};
    if(presentationOnly||!active.load()||!captureThread())return FALSE;
    return constantCapture.read(out->bytes,out->sha256)?TRUE:FALSE;
}

extern "C" BOOL WINAPI FC4EnablePresentObserver(FC4PresentSink callback) noexcept {
    std::lock_guard<std::mutex> lock(adoptionMutex);
    if(presentationOnly||!active.load()||GetCurrentThreadId()!=owner||!callback||presentSink||watchedChain)return FALSE;
    presentSink=callback;return TRUE;
}
extern "C" BOOL WINAPI FC4PresentWatching() noexcept {
    return active.load()&&GetCurrentThreadId()==owner&&presentWatching?TRUE:FALSE;
}

extern "C" BOOL WINAPI FC4SetObservationEnabled(BOOL enabled) noexcept {
    if(presentationOnly||!active.load()||!captureThread()||(enabled&&(liveDlaaActive.load()||geometryActive.load()||discoverPublication.load())))return FALSE;
    clearProducers();prepassBound={};prepassPending=false;observationEnabled=enabled!=FALSE;
    if(!observationEnabled)cameraCapture.pause();
    bound={};gate.bind(false);txaaUsage.cancel();txaaBound=nullptr;candidateUsage.cancel();candidateBound=nullptr;
    if(observationEnabled){
        presentIntervals.reset();
        ComPtr<ID3D11PixelShader> ps;context->PSGetShader(ps.GetAddressOf(),nullptr,nullptr);
        selectTxaa(ps.Get());selectCandidate(ps.Get());selectPrepass(ps.Get());
        if(ps){std::lock_guard<std::mutex> lock(mutex);for(const auto& e:entries)if(e.shader.Get()==ps.Get()){bound=e;break;}}
        gate.bind(bound.kind!=FC4MatchUnknown);
    }
    return TRUE;
}
