#pragma once
#include "latewarp_camera_policy.hpp"
#include "../native-runtime/native_upload_mirror.hpp"
#include "../native-runtime/startup_identity.hpp"
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdint>
#include <cstring>
namespace fc4direct {
// A bounded, asynchronous diagnostic witness. It never maps game buffers,
// waits for the GPU, predicts a camera, or supplies matrices to NGX.
// A short, anchored call chain, not a callable native ABI. Only emit
// executable return-PC metadata from the game's EXE/FC64 module. The
// immediate hook caller MUST occur in the captured stack; otherwise do
// not attribute unrelated frames to this upload.
struct WarpWriterChain {
    std::array<fc4native::StartupCaller,4> frames{};
    unsigned count{};
    bool anchored{};
};
inline WarpWriterChain warpWriterChainFromStack(const void* caller,void* const* stack,unsigned count) noexcept {
    WarpWriterChain result{};
    if(!caller||!stack||!count||count>24)return result;
    unsigned first=0;while(first<count&&stack[first]!=caller)++first;
    if(first==count)return result;
    result.anchored=true;
    for(unsigned i=first;i<count&&result.count<result.frames.size();++i){
        auto site=fc4native::startupCaller(stack[i]);
        if(site.rva)result.frames[result.count++]=site;
    }
    return result;
}
inline WarpWriterChain captureWarpWriterChain(const void* caller) noexcept {
    if(!caller)return {};
    void* stack[24]{};
    const auto count=CaptureStackBackTrace(0,24,stack,nullptr);
    return warpWriterChainFromStack(caller,stack,count);
}
class LatewarpCameraCapture final {
    using Buffer=ID3D11Buffer;
    using Ptr=Microsoft::WRL::ComPtr<Buffer>;
public:
    // Return PCs only, never inferred callable addresses or ABI. The map
    // site records map completion, not the actual CPU store instruction.
    struct ProducerWitness {
        fc4native::StartupCaller draw{},renderUpdate{},renderMap{},renderUnmap{},lateUpdate{},lateMap{},lateUnmap{};
        WarpWriterChain renderChain{},lateChain{};
        unsigned unknownSites{},budgetExceeded{},lateEvents{},consumerRoles{},lastConsumerRole{},stackBudgetExceeded{};
        bool cpuPair{},cpuMatchesGpu{},colorPaired{};
        WarpCameraResult cpuResult{WarpCameraResult::none};
    };
    // First possible consumer of a written buffer, with its actual stage
    // and slot. Binding alone is conservative evidence, never read proof.
    struct ConsumerRefusal {std::uint64_t frame{};unsigned stage{},slot{};ProducerWitness writer{};};
    bool tracks(ID3D11DeviceContext* c,ID3D11Resource* r)const noexcept{return matches(c,r);}
    bool pending() const noexcept{return pending_;}
    bool observing() const noexcept{return bool(source_);}
    void invalidate() noexcept {
        source_.Reset();owner_.Reset();staging_[0].Reset();staging_[1].Reset();
        pending_=ambiguous_=false;read_[0]=read_[1]=false;updatesAfterDraw_=discardsAfterDraw_=0;mapOpen_=false;dynamic_=false;provenance_={};sites_={};
        cpuRenderValid_=cpuLateValid_=false;stackBudget_=0;clearPreDraw();
    }
    bool begin(ID3D11DeviceContext* c,Buffer* source,std::uint64_t frame,unsigned w,unsigned h,const void* caller=nullptr,unsigned consumerRole=1) noexcept {
        if(pending_||ambiguous_||!c||!source||!w||!h||(consumerRole!=1&&consumerRole!=2)||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        if(source_){
            if(source_.Get()==source&&frame_==frame&&owner_.Get()==c&&width_==w&&height_==h&&!mapOpen_){
                // Refresh render snapshot only when a recognized write occurred
                // before this recognized draw. Not proof of all draw/writer coverage.
                if(updatesAfterDraw_||discardsAfterDraw_){
                    c->CopyResource(staging_[0].Get(),source);
                    // CPU bytes belong to this recognized consumer only after
                    // a completed full upload. No prior-frame reuse.
                    cpuRenderValid_=cpuLateValid_;
                    if(cpuRenderValid_)cpuRender_=cpuLate_;
                    cpuLateValid_=false;
                }
                // Fold the observed upload into the render phase. Keep
                // the last completed writer per API, not a guessed origin.
                if(updatesAfterDraw_)provenance_.renderUpdate=provenance_.lateUpdate;
                if(discardsAfterDraw_){provenance_.renderMap=provenance_.lateMap;provenance_.renderUnmap=provenance_.lateUnmap;}
                if(updatesAfterDraw_||discardsAfterDraw_)provenance_.renderChain=provenance_.lateChain;
                provenance_.lateChain={};
                provenance_.lateUpdate={};provenance_.lateMap={};provenance_.lateUnmap={};provenance_.lateEvents=0;
                provenance_.consumerRoles|=consumerRole;provenance_.lastConsumerRole=consumerRole;
                provenance_.draw=site(caller);
                updatesAfterDraw_=discardsAfterDraw_=0;return true;
            }
            source_.Reset();ambiguous_=true;return false;
        }
        D3D11_BUFFER_DESC d{};source->GetDesc(&d);
        if((d.ByteWidth!=928&&d.ByteWidth!=960)||!fc4native::nativeUploadDescriptor(d,d.ByteWidth,true))return false;
        Microsoft::WRL::ComPtr<ID3D11Device> device,actual;c->GetDevice(device.GetAddressOf());source->GetDevice(actual.GetAddressOf());
        if(!device||actual.Get()!=device.Get())return false;
        // Allocate a new pair for each accepted witness. No staging reuse
        // across unresolved GPU work, device changes or rejected frames.
        D3D11_BUFFER_DESC s{};s.ByteWidth=d.ByteWidth;s.Usage=D3D11_USAGE_STAGING;s.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
        if(FAILED(device->CreateBuffer(&s,nullptr,staging_[0].ReleaseAndGetAddressOf()))||
           FAILED(device->CreateBuffer(&s,nullptr,staging_[1].ReleaseAndGetAddressOf()))){invalidate();return false;}
        owner_=c;source_=source;frame_=frame;width_=w;height_=h;dynamic_=d.Usage==D3D11_USAGE_DYNAMIC;
        c->CopyResource(staging_[0].Get(),source);
        provenance_.consumerRoles=provenance_.lastConsumerRole=consumerRole;
        provenance_.draw=site(caller);
        // A full completed CPU upload before the first recognized draw can
        // seed its rendered candidate. Still compare independently to GPU.
        if(auto* p=preSlot(c,source,frame,false);p&&p->completed&&!p->open){
            // Dynamic Moteur buffers may not have a RAM shadow. Preserve
            // producer attribution even without CPU matrix bytes; the GPU
            // witness remains independent and cpuPair stays false.
            cpuRenderValid_=p->ready;
            if(cpuRenderValid_)cpuRender_=p->words;
            if(p->dynamic){provenance_.renderMap=site(p->mapPc);provenance_.renderUnmap=site(p->unmapPc);}
            else provenance_.renderUpdate=site(p->updatePc);
            provenance_.renderChain=p->chain;
            provenance_.stackBudgetExceeded=preStackRefusals_;
        }
        clearPreDraw();return true;
    }
    // Reuse the existing descriptor and hook boundaries. Observe only
    // map lifetime, not the write-only mapped bytes. WRITE_DISCARD does
    // not prove all fields were initialized; GPU snapshots decide validity.
    void noteMap(ID3D11DeviceContext* c,ID3D11Resource* res,UINT sub,D3D11_MAP type,const void* caller=nullptr,
                 std::uint64_t frame=0) noexcept {
        if(!matches(c,res)){
            if(source_||pending_)return;
            if(auto* p=preSlot(c,res,frame,!sub&&type==D3D11_MAP_WRITE_DISCARD)){
                const bool valid=p->dynamic&&!p->open&&!sub&&type==D3D11_MAP_WRITE_DISCARD;
                p->completed=p->ready=p->staged=false;p->chain={};p->open=valid;p->mapPc=valid?caller:nullptr;
            }
            return;
        }
        if(!dynamic_||sub||type!=D3D11_MAP_WRITE_DISCARD||mapOpen_){ambiguous_=true;return;}
        mapOpen_=true;cpuLateValid_=false;provenance_.lateChain={};provenance_.lateMap=site(caller);
    }
    // Only an ordinary cached CPU shadow already supplied by Enhanced's
    // existing Map path may enter here. NEVER pass driver's mapped pData.
    // Stage before original Unmap; mapOpen_ prevents use until completion.
    void noteShadowBeforeUnmap(ID3D11DeviceContext* c,ID3D11Resource* res,UINT sub,
                               const void* shadow,UINT bytes,std::uint64_t frame=0) noexcept {
        if(!matches(c,res)){
            if(source_||pending_)return;
            if(auto* p=preSlot(c,res,frame,false);p&&p->open&&p->dynamic){
                p->staged=!sub&&shadow&&bytes==p->bytes;
                if(p->staged)std::memcpy(p->words.data(),shadow,sizeof(p->words));
            }
            return;
        }
        if(!mapOpen_||ambiguous_||sub||!shadow||!dynamic_||
           (bytes!=928&&bytes!=960))return;
        D3D11_BUFFER_DESC d{};source_->GetDesc(&d);
        if(d.ByteWidth!=bytes)return;
        std::memcpy(cpuLate_.data(),shadow,sizeof(cpuLate_));
        cpuLateValid_=true;
    }
    void noteUnmap(ID3D11DeviceContext* c,ID3D11Resource* res,UINT sub,const void* caller=nullptr,
                   std::uint64_t frame=0) noexcept {
        if(!matches(c,res)){
            if(source_||pending_)return;
            if(auto* p=preSlot(c,res,frame,false)){
                p->completed=p->open&&p->dynamic&&!sub;
                p->ready=p->completed&&p->staged;p->open=p->staged=false;
                p->unmapPc=p->completed?caller:nullptr;
                p->chain=p->completed?preChain(caller):WarpWriterChain{};
            }
            return;
        }
        if(!mapOpen_||sub){ambiguous_=true;return;}
        mapOpen_=false;provenance_.lateUnmap=site(caller);provenance_.lateChain=lateChain(caller);countLate();if(discardsAfterDraw_!=0xffffffffu)++discardsAfterDraw_;
    }
    void noteFullUpdate(ID3D11DeviceContext* c,ID3D11Resource* res,const void* caller=nullptr,
                        const void* data=nullptr,std::uint64_t frame=0) noexcept {
        if(!matches(c,res)){
            if(source_||pending_)return;
            if(auto* p=preSlot(c,res,frame,data!=nullptr)){
                p->completed=!p->dynamic&&!p->open&&data;p->ready=p->completed;p->open=p->staged=false;
                p->chain={};
                if(p->ready){std::memcpy(p->words.data(),data,sizeof(p->words));p->updatePc=caller;p->chain=preChain(caller);}
            }
            return;
        }
        if(dynamic_||mapOpen_){ambiguous_=true;return;}
        cpuLateValid_=data!=nullptr;
        if(cpuLateValid_)std::memcpy(cpuLate_.data(),data,sizeof(cpuLate_));
        provenance_.lateUpdate=site(caller);provenance_.lateChain=lateChain(caller);countLate();if(updatesAfterDraw_!=0xffffffffu)++updatesAfterDraw_;
    }
    void noteOpaqueWrite(ID3D11DeviceContext* c,ID3D11Resource* res) noexcept {
        if(matches(c,res))ambiguous_=true;
        if(c&&c==preOwner_.Get())for(auto& p:pre_)if(p.buffer.Get()==res)p={};
    }
    void noteCommandList(ID3D11DeviceContext* c) noexcept {
        if(source_&&owner_.Get()==c)ambiguous_=true;
        if(c&&c==preOwner_.Get())clearPreDraw();
    }
    // A write after the last recognized camera draw is not necessarily
    // late input: any subsequent unclassified draw/dispatch may consume
    // that buffer (weapon, shadow, UI, etc.). Inspect bindings only during
    // this narrow diagnostic interval. Binding is conservatively treated
    // as possible consumption, not proof the shader actually read it.
    bool noteBoundConsumer(ID3D11DeviceContext* c,bool compute,ConsumerRefusal* refusal=nullptr) noexcept {
        if(!c||!source_||owner_.Get()!=c||pending_||ambiguous_||
           (!mapOpen_&&!updatesAfterDraw_&&!discardsAfterDraw_))return false;
        constexpr UINT n=D3D11_COMMONSHADER_CONSTANT_BUFFER_API_SLOT_COUNT;
        ID3D11Buffer* bound[n]{};
        auto match=[&](unsigned stage) noexcept {
            bool found=false;
            for(unsigned slot=0;slot<n;++slot){
                auto*& b=bound[slot];
                if(b){
                    if(b==source_.Get()&&!found){
                        found=true;if(refusal)*refusal={frame_,stage,slot,provenance_};
                    }
                    b->Release();b=nullptr;
                }
            }
            return found;
        };
        bool found=false;
        if(compute){c->CSGetConstantBuffers(0,n,bound);found=match(6);}
        else {
            c->VSGetConstantBuffers(0,n,bound);found=match(1);
            if(!found){c->PSGetConstantBuffers(0,n,bound);found=match(2);}
            if(!found){c->GSGetConstantBuffers(0,n,bound);found=match(3);}
            if(!found){c->HSGetConstantBuffers(0,n,bound);found=match(4);}
            if(!found){c->DSGetConstantBuffers(0,n,bound);found=match(5);}
        }
        if(found)ambiguous_=true;
        return found;
    }
    // A synchronous same-frame candidate, not independent late input
    // proof and not a live NGX input. The first recognized draw cannot
    // manufacture CPU bytes; both phases require observed full uploads.
    WarpCameraResult currentCpuResult(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired)const noexcept {
        if(!colorPaired||pending_||ambiguous_||mapOpen_||!source_||owner_.Get()!=c||frame!=frame_||
           !cpuRenderValid_||!cpuLateValid_||(!updatesAfterDraw_&&!discardsAfterDraw_))return WarpCameraResult::none;
        return compareWarpCamera(cpuRender_,cpuLate_,width_,height_);
    }
    // Export a CURRENT observed pair for the decoder, never a verified
    // independent late-input pose. No prior-frame replay or guessed delta.
    bool currentCpuObservation(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired,
                               WarpCameraObservation& out)const noexcept {
        if(currentCpuResult(c,frame,colorPaired)!=WarpCameraResult::viewChanged)return false;
        out={cpuRender_,cpuLate_,width_,height_};return true;
    }
    bool seal(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired) noexcept {
        if(pending_)return false;
        if(!colorPaired){invalidate();return false;}
        return sealDiagnostic(c,frame,true);
    }
    // A camera-only observation at an independently checked Present
    // boundary must not be discarded just because the HUD capture failed.
    // The resulting report records lack of a paired color frame.
    bool sealDiagnostic(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired) noexcept {
        if(pending_)return false;
        if(ambiguous_||mapOpen_||!source_||owner_.Get()!=c||frame!=frame_){invalidate();return false;}
        provenance_.colorPaired=colorPaired;
        provenance_.cpuResult=currentCpuResult(c,frame,true);
        provenance_.cpuPair=provenance_.cpuResult!=WarpCameraResult::none&&provenance_.cpuResult!=WarpCameraResult::invalid;
        c->CopyResource(staging_[1].Get(),source_.Get());
        source_.Reset();pending_=true;read_[0]=read_[1]=false;return true;
    }
    WarpCameraResult poll(ID3D11DeviceContext* c,std::uint64_t& frame,unsigned* updates=nullptr,WarpCameraObservation* observation=nullptr,unsigned* discards=nullptr,ProducerWitness* producer=nullptr) noexcept {
        if(!pending_)return WarpCameraResult::none;
        if(!c||owner_.Get()!=c){invalidate();return WarpCameraResult::invalid;}
        for(unsigned i=0;i<2;++i)if(!read_[i]){
            D3D11_MAPPED_SUBRESOURCE m{};
            const auto hr=c->Map(staging_[i].Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&m);
            if(hr==DXGI_ERROR_WAS_STILL_DRAWING)return WarpCameraResult::pending;
            if(FAILED(hr)){invalidate();return WarpCameraResult::invalid;}
            if(!m.pData){c->Unmap(staging_[i].Get(),0);invalidate();return WarpCameraResult::invalid;}
            std::memcpy(words_[i].data(),m.pData,sizeof(WarpCameraWords));c->Unmap(staging_[i].Get(),0);
            read_[i]=true;
        }
        frame=frame_;if(updates)*updates=updatesAfterDraw_;if(discards)*discards=discardsAfterDraw_;const auto result=compareWarpCamera(words_[0],words_[1],width_,height_);
        if(observation&&result!=WarpCameraResult::invalid)*observation={words_[0],words_[1],width_,height_};
        if(provenance_.cpuPair)
            provenance_.cpuMatchesGpu=result==provenance_.cpuResult&&
                std::memcmp(cpuRender_.data(),words_[0].data(),sizeof(cpuRender_))==0&&
                std::memcmp(cpuLate_.data(),words_[1].data(),sizeof(cpuLate_))==0;
        if(producer)*producer=provenance_;
        invalidate();return result;
    }
private:
    // Eight retained candidate buffers per current render interval. No
    // eviction of current candidates, no driver Map reads, no cross-frame
    // bytes. Only the exact recognized shader consumer may select a slot.
    struct PreDraw {
        Ptr buffer;WarpCameraWords words{};WarpWriterChain chain{};UINT bytes{};bool dynamic{},open{},staged{},ready{},completed{};
        const void* updatePc{};const void* mapPc{};const void* unmapPc{};
    };
    std::array<PreDraw,8> pre_{};
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> preOwner_;
    std::uint64_t preFrame_{};DWORD preThread_{};
    unsigned preStackBudget_{},preStackRefusals_{},stackBudget_{};
    void clearPreDraw()noexcept {for(auto& p:pre_)p={};preOwner_.Reset();preFrame_=0;preThread_=0;preStackBudget_=preStackRefusals_=0;}
    WarpWriterChain preChain(const void* caller) noexcept {
        if(!caller)return {};
        if(preStackBudget_>=8){if(preStackRefusals_!=0xffffffffu)++preStackRefusals_;return {};}
        ++preStackBudget_;return captureWarpWriterChain(caller);
    }
    WarpWriterChain lateChain(const void* caller) noexcept {
        if(!caller)return {};
        if(stackBudget_>=8){if(provenance_.stackBudgetExceeded!=0xffffffffu)++provenance_.stackBudgetExceeded;return {};}
        ++stackBudget_;return captureWarpWriterChain(caller);
    }
    PreDraw* preSlot(ID3D11DeviceContext* c,ID3D11Resource* res,std::uint64_t frame,bool create)noexcept {
        if(!frame||!c||!res)return nullptr;
        if(preFrame_!=frame){clearPreDraw();if(!create)return nullptr;}
        if(preOwner_&&(preOwner_.Get()!=c||preThread_!=GetCurrentThreadId())){clearPreDraw();return nullptr;}
        for(auto& p:pre_)if(p.buffer.Get()==res)return &p;
        if(!create||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return nullptr;
        const auto bytes=fc4native::nativeUploadSize(res);
        if(bytes!=928&&bytes!=960)return nullptr;
        auto* buffer=static_cast<Buffer*>(res);D3D11_BUFFER_DESC d{};buffer->GetDesc(&d);
        if(!fc4native::nativeUploadDescriptor(d,bytes,true))return nullptr;
        for(auto& p:pre_)if(!p.buffer){
            p.buffer=buffer;p.bytes=bytes;p.dynamic=d.Usage==D3D11_USAGE_DYNAMIC;
            preOwner_=c;preFrame_=frame;preThread_=GetCurrentThreadId();return &p;
        }
        return nullptr;
    }
    // Cache at most 8 distinct return PCs per observation to bound the
    // existing VirtualQuery/unwind metadata lookup even on many draws.
    // Addresses are process-local, never logged, and cleared at invalidate.
    struct Site {const void* pc{};fc4native::StartupCaller caller{};};
    std::array<Site,8> sites_{};
    ProducerWitness provenance_{};
    void countLate()noexcept {if(provenance_.lateEvents!=0xffffffffu)++provenance_.lateEvents;}
    fc4native::StartupCaller site(const void* pc) noexcept {
        if(!pc){if(provenance_.unknownSites!=0xffffffffu)++provenance_.unknownSites;return {};}
        for(const auto& s:sites_)if(s.pc==pc)return s.caller;
        for(auto& s:sites_)if(!s.pc){
            s={pc,fc4native::startupCaller(pc)};
            if(!s.caller.rva&&provenance_.unknownSites!=0xffffffffu)++provenance_.unknownSites;
            return s.caller;
        }
        if(provenance_.budgetExceeded!=0xffffffffu)++provenance_.budgetExceeded;
        return {};
    }
    bool matches(ID3D11DeviceContext* c,ID3D11Resource* res)const noexcept{return source_&&owner_.Get()==c&&res==source_.Get();}
    Ptr source_,staging_[2];Microsoft::WRL::ComPtr<ID3D11DeviceContext> owner_;
    WarpCameraWords words_[2]{};std::uint64_t frame_{};unsigned width_{},height_{},updatesAfterDraw_{},discardsAfterDraw_{};
    WarpCameraWords cpuRender_{},cpuLate_{};
    bool cpuRenderValid_{},cpuLateValid_{};
    bool pending_{},ambiguous_{},read_[2]{},mapOpen_{},dynamic_{};
};
}
