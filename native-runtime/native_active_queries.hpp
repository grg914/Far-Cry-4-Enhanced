#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
namespace fc4native {
// Observed immediate-context Begin/End pairs. Not a proof of queries
// predating installation. Opaque deferred playback invalidates the
// observed-query proof, not the application's D3D state. Caller must
// serialize D3D submissions. No GPU queries, polling or waits are issued.
class NativeActiveQueries {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    std::array<Identity,64> active_{};
    std::mutex mutex_;
    std::atomic<bool> blocked_{false};
    bool unknown_{};
    std::atomic<unsigned> lossMask_{0};
    void lose(unsigned reason) noexcept {
        unknown_=true;lossMask_.fetch_or(reason);blocked_.store(true);
    }
    void refresh() noexcept {
        bool blocked=unknown_;
        for(const auto& q:active_)if(q){blocked=true;break;}
        blocked_.store(blocked);
    }
    static bool endOnly(ID3D11Asynchronous* a) noexcept {
        Microsoft::WRL::ComPtr<ID3D11Query> q;
        if(!a||FAILED(a->QueryInterface(IID_PPV_ARGS(q.GetAddressOf())))||!q)return false;
        D3D11_QUERY_DESC d{};q->GetDesc(&d);
        return d.Query==D3D11_QUERY_EVENT||d.Query==D3D11_QUERY_TIMESTAMP;
    }
public:
    enum Loss : unsigned {invalidBegin=1,duplicateBegin=2,capacityExceeded=4,unknownEnd=8,opaqueList=16};
    bool clear()const noexcept{return !blocked_.load();}
    unsigned lossMask()const noexcept{return lossMask_.load();}
    // Observe BEFORE original Begin. End is observed AFTER forwarding.
    void begin(ID3D11Asynchronous* a) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        blocked_.store(true);
        Identity id;
        if(!a||FAILED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))||!id){lose(invalidBegin);return;}
        for(const auto& q:active_)if(q.Get()==id.Get()){lose(duplicateBegin);return;}
        for(auto& q:active_)if(!q){q=std::move(id);return;}
        lose(capacityExceeded);
    }
    void end(ID3D11Asynchronous* a) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        Identity id;
        if(a&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))&&id){
            for(auto& q:active_)if(q.Get()==id.Get()){q.Reset();refresh();return;}
            if(endOnly(a))return;
        }
        lose(unknownEnd);
    }
    // No query inventory is exposed by ID3D11CommandList. Do not infer
    // that its playback is query-free or that later End proves recovery.
    void opaqueExecution() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        lose(opaqueList);
    }
    // Never reset at Present or route attachment. Only after quiescent
    // hook teardown; retained identities cannot be reused while tracked.
    void reset() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto& q:active_)q.Reset();
        unknown_=false;lossMask_.store(0);refresh();
    }
};
}
