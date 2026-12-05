#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <mutex>
#include "../third_party/fc5-dlss/upload_snapshot.h"
namespace fc4native {
// CPU upload candidate only; not a proof of GPU authority or all writers.
class NativeUploadMirror {
    struct Slot {
        Microsoft::WRL::ComPtr<ID3D11Buffer> buffer;
        FC5::UploadSnapshot<960> snapshot;
        UINT64 serial{};
    };
    std::mutex mutex_;
    std::array<Slot,4> slots_{};
    UINT64 interval_{1},serial_{};
    Slot* find(ID3D11Resource* r) noexcept {
        for(auto& s:slots_)if(s.buffer&&static_cast<ID3D11Resource*>(s.buffer.Get())==r)return &s;
        return nullptr;
    }
public:
    bool watch(ID3D11Buffer* buffer) noexcept {
        if(!buffer)return false;
        D3D11_BUFFER_DESC d{};buffer->GetDesc(&d);
        if(d.ByteWidth!=960||d.Usage!=D3D11_USAGE_DYNAMIC||d.BindFlags!=D3D11_BIND_CONSTANT_BUFFER||
           d.CPUAccessFlags!=D3D11_CPU_ACCESS_WRITE||d.MiscFlags)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if(find(buffer))return true;
        for(auto& s:slots_)if(!s.buffer){s.buffer=buffer;return true;}
        return false;
    }
    void map(ID3D11Resource* r,UINT sub,D3D11_MAP type,const D3D11_MAPPED_SUBRESOURCE* m,bool owner) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(r);if(!s)return;
        s->serial=0;
        if(!owner||sub||type!=D3D11_MAP_WRITE_DISCARD||!m||!m->pData){s->snapshot.Invalidate();return;}
        s->snapshot.Begin(m->pData,0,960,960,true,GetCurrentThreadId(),interval_,true);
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
        if(!buffer||!words||count!=240||!epoch)return false;
        std::lock_guard<std::mutex> lock(mutex_);
        auto* s=find(buffer);
        if(!s||!s->serial||!s->snapshot.Fresh(interval_,GetCurrentThreadId()))return false;
        std::memcpy(words,s->snapshot.rows.data(),960);*epoch=s->serial;return true;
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
        interval_=1;serial_=0;
    }
};
}
