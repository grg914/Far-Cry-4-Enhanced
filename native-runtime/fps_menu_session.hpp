#pragma once
#include <cstdint>
#include <string_view>
#include <charconv>

namespace fc4native {
// Isolated controller for a single Enhanced-owned FPS row. Host must prove
// menu provenance and allocate the row/value mapping; none are game constants.
// Host serializes controller calls and keeps callback/module lifetime valid.
// Revision is unique within the loaded backend lifetime, including reattach.
class FpsMenuSession {
public:
    struct Mapping {std::uint32_t index,offValue,fpsValue;};
    enum class Result {ok,closed,busy,invalid,unsupported,stale,backendFailure};
    struct Snapshot {std::uint64_t revision;std::uint32_t mode;};
    struct Backend {
        void* context{};
        bool (*read)(void*,Snapshot&) noexcept{};
        Result (*compareRequest)(void*,std::uint64_t,std::uint32_t,Snapshot&) noexcept{};
    };
    struct View {std::uint32_t index,value;bool dirty;};
    FpsMenuSession()=default;
    FpsMenuSession(const FpsMenuSession&)=delete;
    FpsMenuSession& operator=(const FpsMenuSession&)=delete;
    Result open(Mapping map,Backend backend) noexcept {
        if(open_)return Result::busy;
        if(map.offValue==map.fpsValue||!backend.read||!backend.compareRequest)return Result::invalid;
        Snapshot initial{};
        if(!backend.read(backend.context,initial)||!initial.revision)return Result::backendFailure;
        if(initial.mode>1)return Result::unsupported; // no diagnostic frametime or fictitious latency
        map_=map;backend_=backend;baseline_=pending_=initial.mode;revision_=initial.revision;open_=true;
        return Result::ok;
    }
    Result view(View& out) const noexcept {
        if(!open_)return Result::closed;
        out={map_.index,pending_?map_.fpsValue:map_.offValue,pending_!=baseline_};
        return Result::ok;
    }
    Result change(std::uint32_t index,std::uint32_t value) noexcept {
        if(!open_)return Result::closed;
        std::uint32_t mode{};
        if(index!=map_.index||!decode(value,mode))return Result::invalid;
        pending_=mode;
        return Result::ok;
    }
    Result resetToInitial() noexcept {
        if(!open_)return Result::closed;
        pending_=baseline_;return Result::ok;
    }
    // Exact one-row serialization, based on the observed AVM1 delimiter
    // convention. Do not feed stock DataOptions or a mixed panel to this API.
    // Successful request means accepted preference, NOT visibility/persistence.
    Result apply(std::string_view payload,Snapshot* accepted=nullptr) noexcept {
        if(!open_)return Result::closed;
        if(payload.size()>22||payload.empty()||payload.back()!=',')return Result::invalid;
        payload.remove_suffix(1);
        const auto separator=payload.find(';');
        if(separator==std::string_view::npos)return Result::invalid;
        std::uint32_t index{},value{},mode{};
        if(!decimal(payload.substr(0,separator),index)||
           !decimal(payload.substr(separator+1),value)||index!=map_.index||
           !decode(value,mode)||mode!=pending_)return Result::invalid;
        // Even a no-op checks the exact revision; a read then compare by
        // mode alone cannot reject ABA or a replaced runtime.
        Snapshot applied{};
        const auto result=backend_.compareRequest(backend_.context,revision_,mode,applied);
        if(result!=Result::ok)return result==Result::stale?result:Result::backendFailure;
        if(applied.mode!=mode||applied.revision<revision_||
           (mode!=baseline_&&applied.revision==revision_)) {
            // Backend reported success but returned contradictory state.
            // Do not keep a session whose revision/ownership is uncertain.
            close();return Result::backendFailure;
        }
        revision_=applied.revision;baseline_=mode;
        if(accepted)*accepted=applied;
        return Result::ok;
    }
    void close() noexcept {
        open_=false;backend_={};map_={};baseline_=pending_=0;revision_=0;
    }
private:
    static bool decimal(std::string_view text,std::uint32_t& out) noexcept {
        if(text.empty()||text.size()>10||(text.size()>1&&text.front()=='0'))return false;
        for(char ch:text)if(ch<'0'||ch>'9')return false;
        auto result=std::from_chars(text.data(),text.data()+text.size(),out);
        return result.ec==std::errc{}&&result.ptr==text.data()+text.size();
    }
    bool decode(std::uint32_t value,std::uint32_t& mode) const noexcept {
        if(value==map_.offValue){mode=0;return true;}
        if(value==map_.fpsValue){mode=1;return true;}
        return false;
    }
    Mapping map_{};Backend backend_{};
    std::uint32_t baseline_{},pending_{};
    std::uint64_t revision_{};
    bool open_{};
};
}
