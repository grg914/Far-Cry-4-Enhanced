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
    bool clear()const noexcept{return !blocked_.load();}
    // Observe BEFORE original Begin. End is observed AFTER forwarding.
    void begin(ID3D11Asynchronous* a) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        blocked_.store(true);
        Identity id;
        if(!a||FAILED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))||!id){unknown_=true;return;}
        for(const auto& q:active_)if(q.Get()==id.Get()){unknown_=true;return;}
        for(auto& q:active_)if(!q){q=std::move(id);return;}
        unknown_=true;
    }
    void end(ID3D11Asynchronous* a) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        Identity id;
        if(a&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))&&id){
            for(auto& q:active_)if(q.Get()==id.Get()){q.Reset();refresh();return;}
            if(endOnly(a))return;
        }
        unknown_=true;blocked_.store(true);
    }
    // No query inventory is exposed by ID3D11CommandList. Do not infer
    // that its playback is query-free or that later End proves recovery.
    void opaqueExecution() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        unknown_=true;blocked_.store(true);
    }
    // Never reset at Present or route attachment. Only after quiescent
    // hook teardown; retained identities cannot be reused while tracked.
    void reset() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto& q:active_)q.Reset();
        unknown_=false;refresh();
    }
};
}
