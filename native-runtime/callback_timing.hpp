#pragma once
#include <cstdint>
#include <limits>
namespace fc4native {
// Owner-only arithmetic, independent of the clock and of D3D11.
// Every 128th invocation is selected, per phase. No dynamic allocation.
struct CallbackTiming {
    static constexpr std::uint64_t stride=128;
    std::uint64_t calls{},samples{},rejected{},invalid{},ticks{},peak{};
    bool begin() noexcept {
        if(calls==(std::numeric_limits<std::uint64_t>::max)())return false;
        return (++calls%stride)==0;
    }
    void finish(bool clockValid,std::uint64_t elapsed,bool accepted) noexcept {
        if(!clockValid||elapsed>(std::numeric_limits<std::uint64_t>::max)()-ticks){
            ++invalid;return;
        }
        ++samples;ticks+=elapsed;
        if(!accepted)++rejected;
        if(elapsed>peak)peak=elapsed;
    }
};
}
