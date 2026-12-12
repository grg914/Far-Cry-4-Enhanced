#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <array>
#include <atomic>
#include <mutex>
#include <cstdint>
namespace fc4native {
// Observed immediate-context Begin/End pairs. Not a proof of queries
// predating installation. Opaque deferred playback invalidates the
// observed-query proof, not the application's D3D state. Caller must
// serialize D3D submissions. No GPU queries, polling or waits are issued.
class NativeActiveQueries {
    using Identity=Microsoft::WRL::ComPtr<IUnknown>;
    std::array<Identity,64> active_{};
    std::array<std::uint64_t,64> activeOrdinal_{};
    std::mutex mutex_;
    std::atomic<bool> blocked_{false};
    bool unknown_{};
    std::atomic<unsigned> lossMask_{0};
    // Serialized observer; never wrap a boundary witness into an old value.
    static constexpr std::uint64_t exhausted=~std::uint64_t{0};
    std::atomic<std::uint64_t> beginEpoch_{0};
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
    using SubmissionLock=std::unique_lock<std::mutex>;
    // Serialize a query boundary with a private draw. Begin/End hooks hold
    // this lock across the original D3D call; the HDR path holds it for the
    // complete private pass. No waiting or GPU query is performed.
    SubmissionLock lockSubmission() noexcept {return SubmissionLock(mutex_);}
    // Nonblocking admission: contention, unknown history, epoch exhaustion,
    // or any outstanding query all fail closed. On success the caller keeps
    // the lock until its private draw has fully restored state.
    bool lockIfClear(SubmissionLock& lock) noexcept {
        if(lock.owns_lock())return false;
        lock=SubmissionLock(mutex_,std::try_to_lock);
        if(!lock.owns_lock())return false;
        if(unknown_||lossMask_.load()!=0||beginEpoch_.load()==exhausted){
            lock.unlock();return false;
        }
        for(const auto& q:active_)if(q){lock.unlock();return false;}
        return true;
    }
    bool clear()const noexcept{return !blocked_.load();}
    unsigned lossMask()const noexcept{return lossMask_.load();}
    // Observed outstanding pair, not lost tracking. Owner only; never
    // grants permission to execute private GPU work.
    bool knownActive()const noexcept{return !clear()&&!lossMask()&&beginEpoch()!=exhausted;}
    // A clear state on both sides of a call alone misses a whole paired
    // Begin/End within that call. A witness is valid only within this
    // observer lifetime and the existing serialized submission contract.
    std::uint64_t beginEpoch()const noexcept{return beginEpoch_.load();}
    bool clearSince(std::uint64_t epoch)const noexcept{
        return epoch!=exhausted&&clear()&&beginEpoch()==epoch;
    }
    // Observe BEFORE original Begin. End is observed AFTER forwarding.
    struct ActiveDetail {unsigned typeMask{},count{};std::uint64_t maxAge{};};
    // Owner diagnostic only. GetDesc reads metadata, never GetData/flush.
    ActiveDetail describeActive(std::uint64_t ordinal) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        ActiveDetail out{};
        for(unsigned i=0;i<active_.size();++i)if(active_[i]){
            ++out.count;Microsoft::WRL::ComPtr<ID3D11Query> q;
            if(SUCCEEDED(active_[i].As(&q))&&q){
                D3D11_QUERY_DESC d{};q->GetDesc(&d);
                const auto type=static_cast<unsigned>(d.Query);
                out.typeMask|=type<31?1u<<type:0x80000000u;
            }else out.typeMask|=0x80000000u;
            if(activeOrdinal_[i]&&ordinal>=activeOrdinal_[i]&&ordinal-activeOrdinal_[i]>out.maxAge)
                out.maxAge=ordinal-activeOrdinal_[i];
        }
        return out;
    }
    void beginLocked(ID3D11Asynchronous* a,std::uint64_t ordinal=0) noexcept {
        blocked_.store(true);
        const auto epoch=beginEpoch_.load();
        if(epoch!=exhausted)beginEpoch_.store(epoch+1);
        Identity id;
        if(!a||FAILED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))||!id){lose(invalidBegin);return;}
        for(const auto& q:active_)if(q.Get()==id.Get()){lose(duplicateBegin);return;}
        for(unsigned i=0;i<active_.size();++i)if(!active_[i]){active_[i]=std::move(id);activeOrdinal_[i]=ordinal;return;}
        lose(capacityExceeded);
    }
    void begin(ID3D11Asynchronous* a,std::uint64_t ordinal=0) noexcept {
        auto lock=lockSubmission();beginLocked(a,ordinal);
    }
    void endLocked(ID3D11Asynchronous* a) noexcept {
        Identity id;
        if(a&&SUCCEEDED(a->QueryInterface(IID_PPV_ARGS(id.GetAddressOf())))&&id){
            for(unsigned i=0;i<active_.size();++i)if(active_[i].Get()==id.Get()){active_[i].Reset();activeOrdinal_[i]=0;refresh();return;}
            if(endOnly(a))return;
        }
        lose(unknownEnd);
    }
    void end(ID3D11Asynchronous* a) noexcept {
        auto lock=lockSubmission();endLocked(a);
    }
    // No query inventory is exposed by ID3D11CommandList. Do not infer
    // that its playback is query-free or that later End proves recovery.
    void opaqueExecutionLocked() noexcept {lose(opaqueList);}
    void opaqueExecution() noexcept {
        auto lock=lockSubmission();opaqueExecutionLocked();
    }
    // Never reset at Present or route attachment. Only after quiescent
    // hook teardown; retained identities cannot be reused while tracked.
    void reset() noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        for(auto& q:active_)q.Reset();activeOrdinal_.fill(0);
        unknown_=false;lossMask_.store(0);beginEpoch_.store(0);refresh();
    }
};
}
