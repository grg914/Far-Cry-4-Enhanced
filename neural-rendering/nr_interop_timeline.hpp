#pragma once
// Single-slot timeline for a controlled round trip. No GPU calls or waits.
// Each fence has a single signaling queue: D3D11 signals odd input and even
// retirement values; D3D12 signals one result value per round trip.
#include <cstdint>
#include <limits>
namespace fc4nr {
struct FenceValues { std::uint64_t input{}, result{}, retired{}; };
class InteropTimeline {
    std::uint64_t serial_{};
    bool busy_{}, poisoned_{};
public:
    bool begin(std::uint64_t completed11, std::uint64_t completed12,
               FenceValues& v) noexcept {
        v = {};
        constexpr auto max = (std::numeric_limits<std::uint64_t>::max)();
        if (completed11 == max || completed12 == max) poisoned_ = true;
        if (poisoned_ || busy_ || serial_ >= (max-1)/2 ||
            completed11 != 2*serial_ || completed12 != serial_) return false;
        ++serial_; busy_ = true;
        v = {2*serial_-1,serial_,2*serial_};
        return true;
    }
    bool retire(std::uint64_t completed11, std::uint64_t completed12) noexcept {
        constexpr auto max = (std::numeric_limits<std::uint64_t>::max)();
        if (completed11 == max || completed12 == max) poisoned_ = true;
        if (poisoned_ || !busy_ || completed11 != 2*serial_ ||
            completed12 != serial_) return false;
        busy_ = false; return true;
    }
    void poison() noexcept { poisoned_ = true; }
};
}
