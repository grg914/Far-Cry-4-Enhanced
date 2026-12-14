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
class LatewarpCameraCapture final {
    using Buffer=ID3D11Buffer;
    using Ptr=Microsoft::WRL::ComPtr<Buffer>;
public:
    // Return PCs only, never inferred callable addresses or ABI. The map
    // site records map completion, not the actual CPU store instruction.
    struct ProducerWitness {
        fc4native::StartupCaller draw{},renderUpdate{},renderMap{},renderUnmap{},lateUpdate{},lateMap{},lateUnmap{};
        unsigned unknownSites{},budgetExceeded{},lateEvents{};
    };
    bool tracks(ID3D11DeviceContext* c,ID3D11Resource* r)const noexcept{return matches(c,r);}
    bool pending() const noexcept{return pending_;}
    bool observing() const noexcept{return bool(source_);}
    void invalidate() noexcept {
        source_.Reset();owner_.Reset();staging_[0].Reset();staging_[1].Reset();
        pending_=ambiguous_=false;read_[0]=read_[1]=false;updatesAfterDraw_=discardsAfterDraw_=0;mapOpen_=false;dynamic_=false;provenance_={};sites_={};
    }
    bool begin(ID3D11DeviceContext* c,Buffer* source,std::uint64_t frame,unsigned w,unsigned h,const void* caller=nullptr) noexcept {
        if(pending_||ambiguous_||!c||!source||!w||!h||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)return false;
        if(source_){
            if(source_.Get()==source&&frame_==frame&&owner_.Get()==c&&width_==w&&height_==h&&!mapOpen_){
                // Refresh render snapshot only when a recognized write occurred
                // before this recognized draw. Not proof of all draw/writer coverage.
                if(updatesAfterDraw_||discardsAfterDraw_)c->CopyResource(staging_[0].Get(),source);
                // Fold the observed upload into the render phase. Keep
                // the last completed writer per API, not a guessed origin.
                if(updatesAfterDraw_)provenance_.renderUpdate=provenance_.lateUpdate;
                if(discardsAfterDraw_){provenance_.renderMap=provenance_.lateMap;provenance_.renderUnmap=provenance_.lateUnmap;}
                provenance_.lateUpdate={};provenance_.lateMap={};provenance_.lateUnmap={};provenance_.lateEvents=0;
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
        provenance_.draw=site(caller);return true;
    }
    // Reuse the existing descriptor and hook boundaries. Observe only
    // map lifetime, not the write-only mapped bytes. WRITE_DISCARD does
    // not prove all fields were initialized; GPU snapshots decide validity.
    void noteMap(ID3D11DeviceContext* c,ID3D11Resource* res,UINT sub,D3D11_MAP type,const void* caller=nullptr) noexcept {
        if(!matches(c,res))return;
        if(!dynamic_||sub||type!=D3D11_MAP_WRITE_DISCARD||mapOpen_){ambiguous_=true;return;}
        mapOpen_=true;provenance_.lateMap=site(caller);
    }
    void noteUnmap(ID3D11DeviceContext* c,ID3D11Resource* res,UINT sub,const void* caller=nullptr) noexcept {
        if(!matches(c,res))return;
        if(!mapOpen_||sub){ambiguous_=true;return;}
        mapOpen_=false;provenance_.lateUnmap=site(caller);countLate();if(discardsAfterDraw_!=0xffffffffu)++discardsAfterDraw_;
    }
    void noteFullUpdate(ID3D11DeviceContext* c,ID3D11Resource* res,const void* caller=nullptr) noexcept {
        if(!matches(c,res))return;
        if(dynamic_||mapOpen_){ambiguous_=true;return;}
        provenance_.lateUpdate=site(caller);countLate();if(updatesAfterDraw_!=0xffffffffu)++updatesAfterDraw_;
    }
    void noteOpaqueWrite(ID3D11DeviceContext* c,ID3D11Resource* res) noexcept {
        if(matches(c,res))ambiguous_=true;
    }
    void noteCommandList(ID3D11DeviceContext* c) noexcept {
        if(source_&&owner_.Get()==c)ambiguous_=true;
    }
    bool seal(ID3D11DeviceContext* c,std::uint64_t frame,bool colorPaired) noexcept {
        if(pending_)return false;
        if(!colorPaired||ambiguous_||mapOpen_||!source_||owner_.Get()!=c||frame!=frame_){invalidate();return false;}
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
        if(producer)*producer=provenance_;
        invalidate();return result;
    }
private:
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
    bool pending_{},ambiguous_{},read_[2]{},mapOpen_{},dynamic_{};
};
}
