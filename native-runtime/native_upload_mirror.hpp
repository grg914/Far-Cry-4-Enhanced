#pragma once
#include <d3d11_1.h>
#include <wrl/client.h>
#include <array>
#include <mutex>
#include <utility>
#include "../third_party/fc5-dlss/upload_snapshot.h"
namespace fc4native {
// Shared descriptor contract for full CPU uploads and their consumers.
// This only classifies storage; a current owner-thread upload is still required.
inline bool nativeUploadDescriptor(const D3D11_BUFFER_DESC& d,UINT bytes,bool allowDefault) noexcept {
    const bool dynamic=d.Usage==D3D11_USAGE_DYNAMIC&&d.CPUAccessFlags==D3D11_CPU_ACCESS_WRITE;
    const bool update=allowDefault&&d.Usage==D3D11_USAGE_DEFAULT&&!d.CPUAccessFlags;
    return d.ByteWidth==bytes&&(dynamic||update)&&d.BindFlags==D3D11_BIND_CONSTANT_BUFFER&&!d.MiscFlags;
}
// CPU upload candidate only; not a proof of GPU authority or all writers.
template<UINT Bytes,bool DefaultUpdates=false,size_t Slots=4,size_t ExactSlots=0> class SizedNativeUploadMirror {
    static_assert(Slots>0);
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        FC5::UploadSnapshot<Bytes> snapshot;
        UINT64 serial{};
        bool defaultUsage{}; // immutable descriptor of the retained buffer
    };
    std::mutex mutex_;
    std::array<Slot,Slots+ExactSlots> slots_{};
    UINT64 interval_{1},serial_{};
    size_t replacement_{},exactReplacement_{};
    Slot* find(ID3D11Resource* r) noexcept {
        for(auto& s:slots_)if(s.buffer&&static_cast<ID3D11Resource*>(s.buffer.Get())==r)return &s;
        return nullptr;
    }
    static bool eligible(ID3D11Buffer* buffer,bool& defaultUsage) noexcept {
        D3D11_BUFFER_DESC d{};buffer->GetDesc(&d);
        if(!nativeUploadDescriptor(d,Bytes,DefaultUpdates))return false;
        defaultUsage=d.Usage==D3D11_USAGE_DEFAULT;return true;
    }
    static bool reclaimable(const Slot& s) noexcept {
        return !s.serial&&!s.snapshot.valid&&!s.snapshot.pending&&!s.snapshot.awaiting_unmap;
    }
public:
    bool watch(ID3D11Buffer* buffer) noexcept {
        if(!buffer)return false;
        // A retained buffer has an immutable descriptor. Repeated watches
        // of the same identity need no driver descriptor query.
        std::lock_guard<std::mutex> lock(mutex_);
        if(find(buffer))return true;
        bool defaultUsage{};if(!eligible(buffer,defaultUsage))return false;
        for(size_t i=0;i<Slots;++i)if(!slots_[i].buffer){slots_[i].buffer=buffer;slots_[i].defaultUsage=defaultUsage;return true;}
        // The initial identities may belong to a loading/menu scene.
        // Reclaim only an invalid, unmapped slot. Never evict a current
        // upload, publish old bytes, or capture an already completed map.
        for(size_t i=0;i<Slots;++i){
            const size_t index=(replacement_+i)%Slots;
            auto& s=slots_[index];
            if(reclaimable(s)){
                s={};s.buffer=buffer;s.defaultUsage=defaultUsage;replacement_=(index+1)%Slots;return true;
            }
        }
        return false;
    }
    // Called only at the exact audited consuming motion shader. Reserve
    // identities across interval boundaries, not bytes across intervals.
    // Generic size-only discovery cannot evict this small separate pool.
    bool watchExact(ID3D11Buffer* buffer) noexcept {
        if constexpr(!ExactSlots)return watch(buffer);
        else{
            if(!buffer)return false;
            std::lock_guard<std::mutex> lock(mutex_);
            auto* existing=find(buffer);
            if(existing&&existing>=slots_.data()+Slots)return true;
            bool defaultUsage{};if(!existing&&!eligible(buffer,defaultUsage))return false;
            if(existing&&(existing->snapshot.pending||existing->snapshot.awaiting_unmap))return false;
            Slot* target=nullptr;
            for(size_t i=0;i<ExactSlots;++i)
                if(!slots_[Slots+i].buffer){target=&slots_[Slots+i];break;}
            if(!target){
                for(size_t i=0;i<ExactSlots;++i){
                    const size_t index=(exactReplacement_+i)%ExactSlots;
                    auto& slot=slots_[Slots+index];
                    if(reclaimable(slot)){
                        target=&slot;exactReplacement_=(index+1)%ExactSlots;break;
                    }
                }
            }
            if(!target)return false;
            if(existing){*target=std::move(*existing);*existing={};}
            else{*target={};target->buffer=buffer;target->defaultUsage=defaultUsage;}
            return true;
        }
    }
    void map(ID3D11Resource* r,UINT sub,D3D11_MAP type,const D3D11_MAPPED_SUBRESOURCE* m,bool owner) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(r);if(!s)return;
        s->serial=0;
        if(!owner||sub||type!=D3D11_MAP_WRITE_DISCARD||!m||!m->pData){s->snapshot.Invalidate();return;}
        s->snapshot.Begin(m->pData,0,Bytes,Bytes,true,GetCurrentThreadId(),interval_,true);
    }
    void beforeUnmap(ID3D11Resource* r,UINT sub,bool owner) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(r);if(!s)return;
        s->serial=0;
        if(!owner||sub){s->snapshot.Invalidate();return;}
        s->snapshot.End(GetCurrentThreadId(),interval_);
    }
    void afterUnmap(ID3D11Resource* r,UINT sub,bool owner) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(r);if(!s)return;
        if(!owner||sub||serial_==UINT64(-1)){s->snapshot.Invalidate();s->serial=0;return;}
        if(s->snapshot.Publish(GetCurrentThreadId(),interval_))s->serial=++serial_;
        else s->serial=0;
    }
    bool read(ID3D11Buffer* buffer,float* words,UINT count,UINT64* epoch) noexcept {
        if(!buffer||!words||count!=Bytes/sizeof(float)||!epoch)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(buffer);
        if(!s||!s->serial||!s->snapshot.Fresh(interval_,GetCurrentThreadId()))return false;
        std::memcpy(words,s->snapshot.rows.data(),Bytes);*epoch=s->serial;return true;
    }
    // Called after the original full UpdateSubresource on the owner. The
    // source is still valid during the API call; no pointer is retained.
    void update(ID3D11Resource* r,UINT sub,const D3D11_BOX* box,const void* data,bool owner) noexcept {
        if constexpr(DefaultUpdates){
            std::lock_guard<std::mutex> lock(mutex_);
            auto* s=find(r);if(!s)return;
            s->snapshot.Invalidate();s->serial=0;
            // The slot retains the exact COM object and its immutable
            // descriptor classification through promotion and replacement.
            if(!owner||sub||box||!data||!s->defaultUsage||serial_==UINT64(-1))return;
            const auto thread=GetCurrentThreadId();
            s->snapshot.Begin(data,0,Bytes,Bytes,true,thread,interval_,true);
            if(s->snapshot.End(thread,interval_)&&s->snapshot.Publish(thread,interval_))s->serial=++serial_;
        }
    }
    void invalidate(ID3D11Resource* resource) noexcept {
        if(!resource)return;
        std::lock_guard<std::mutex> lock(mutex_);
        if(auto* s=find(resource)){s->snapshot.Invalidate();s->serial=0;}
    }
    void boundary() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto& s:slots_){s.snapshot.Invalidate();s.serial=0;}
        ++interval_;if(!interval_)interval_=1;
    }
    void reset() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto& s:slots_)s={};
        interval_=1;serial_=0;replacement_=exactReplacement_=0;
    }
};
// Bounded candidate cache, not shader authorization. Discover from full CPU
// uploads before the first consuming draw (which may rotate buffers).
// Match the upstream FC5 camera candidate budget; never evict valid current uploads.
// Capture both legal full-upload APIs; shader/extent/field validation still
// belongs to the consumer, not to this bounded candidate cache.
// Full-resource DISCARD replaces every byte, unlike a partial or
// NO_OVERWRITE update. Existing descriptor and owner checks still apply.
inline bool fullNativeUpdate1(UINT sub,const D3D11_BOX* box,UINT flags) noexcept {
    return !sub&&!box&&(flags==0||flags==D3D11_COPY_DISCARD);
}
using NativeUploadMirror=SizedNativeUploadMirror<960,true,64,16>;
// A proven consumer promotes a generic identity without losing a fresh
// snapshot. A full reserve must not reject a still-valid generic entry.
inline bool watchProjectionUpload(NativeUploadMirror& mirror,ID3D11Buffer* buffer) noexcept {
    return mirror.watchExact(buffer)||mirror.watch(buffer);
}
using MotionUpload112=SizedNativeUploadMirror<112,true,16,4>;
using MotionUpload128=SizedNativeUploadMirror<128,true,16,4>;
// Buffer extent and resource dimension are immutable. Route invalidation
// by size ONLY: even a failed/foreign/partial write must reach the mirror
// that could hold this exact identity. Never use eligibility as a filter.
inline UINT nativeUploadSize(ID3D11Resource* resource) noexcept {
    if(!resource)return 0;
    D3D11_RESOURCE_DIMENSION kind{};resource->GetType(&kind);
    if(kind!=D3D11_RESOURCE_DIMENSION_BUFFER)return 0;
    D3D11_BUFFER_DESC d{};static_cast<ID3D11Buffer*>(resource)->GetDesc(&d);
    return d.ByteWidth;
}
template<class Visit>
inline bool visitNativeUploadMirror(UINT bytes,NativeUploadMirror& camera,
    MotionUpload112& motion112,MotionUpload128& motion128,Visit&& visit) noexcept {
    switch(bytes){
    case 960:visit(camera);return true;
    case 112:visit(motion112);return true;
    case 128:visit(motion128);return true;
    default:return false;
    }
}
inline bool watchNativeUploadCandidate(ID3D11Resource* resource,bool update,
    NativeUploadMirror& camera,MotionUpload112& motion112,MotionUpload128& motion128) noexcept {
    if(!resource)return false;
    D3D11_RESOURCE_DIMENSION kind{};resource->GetType(&kind);
    if(kind!=D3D11_RESOURCE_DIMENSION_BUFFER)return false;
    auto* buffer=static_cast<ID3D11Buffer*>(resource);
    D3D11_BUFFER_DESC d{};buffer->GetDesc(&d);
    if(!nativeUploadDescriptor(d,d.ByteWidth,update)||
       d.Usage!=(update?D3D11_USAGE_DEFAULT:D3D11_USAGE_DYNAMIC))return false;
    switch(d.ByteWidth){
        case 960:return camera.watch(buffer);
        case 112:return motion112.watch(buffer);
        case 128:return motion128.watch(buffer);
        default:return false;
    }
}
}
