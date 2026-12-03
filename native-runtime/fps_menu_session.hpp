#pragma once
#include <cstdint>
#include <string_view>
#include <charconv>

namespace fc4native {
// Isolated controller for a single Enhanced-owned FPS row. Host must prove
// menu provenance and allocate the row/value mapping; none are game constants.
// Host serializes controller calls; backend compareRequest must compare/update
// atomically with respect to other preference writers. The host must close the
// menu before runtime teardown/replacement and keep callbacks alive until close().
class FpsMenuSession {
public:
    struct Mapping {std::uint32_t index,offValue,fpsValue;};
    enum class Result {ok,closed,busy,invalid,unsupported,stale,backendFailure};
    struct Backend {
        void* context{};
        bool (*read)(void*,std::uint32_t&) noexcept{};
        Result (*compareRequest)(void*,std::uint32_t,std::uint32_t) noexcept{};
    };
    struct View {std::uint32_t index,value;bool dirty;};
    FpsMenuSession()=default;
    FpsMenuSession(const FpsMenuSession&)=delete;
    FpsMenuSession& operator=(const FpsMenuSession&)=delete;
    Result open(Mapping map,Backend backend) noexcept {
        if(open_)return Result::busy;
        if(map.offValue==map.fpsValue||!backend.read||!backend.compareRequest)return Result::invalid;
        std::uint32_t mode{};
        if(!backend.read(backend.context,mode))return Result::backendFailure;
        if(mode>1)return Result::unsupported; // no diagnostic frametime or fictitious latency
        map_=map;backend_=backend;baseline_=pending_=mode;open_=true;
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
    Result apply(std::string_view payload) noexcept {
        if(!open_)return Result::closed;
        if(payload.size()>22||payload.empty()||payload.back()!=',')return Result::invalid;
        payload.remove_suffix(1);
        const auto separator=payload.find(';');
        if(separator==std::string_view::npos)return Result::invalid;
        std::uint32_t index{},value{},mode{};
        if(!decimal(payload.substr(0,separator),index)||
           !decimal(payload.substr(separator+1),value)||index!=map_.index||
           !decode(value,mode)||mode!=pending_)return Result::invalid;
        std::uint32_t current{};
        if(!backend_.read(backend_.context,current))return Result::backendFailure;
        if(current!=baseline_)return Result::stale;
        if(mode==baseline_)return Result::ok;
        const auto result=backend_.compareRequest(backend_.context,baseline_,mode);
        if(result!=Result::ok)return result==Result::stale?result:Result::backendFailure;
        baseline_=mode;return Result::ok;
    }
    void close() noexcept {
        open_=false;backend_={};map_={};baseline_=pending_=0;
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
    bool open_{};
};
}
