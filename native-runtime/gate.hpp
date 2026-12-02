#pragma once
#include <cstdint>
namespace fc4native {
// Render-thread only. A bounded diagnostic budget, not a per-frame GPU pass.
class Gate {
    bool pending_ = false;
    std::uint32_t remaining_ = 32;
public:
    void bind(bool known) noexcept { pending_ = known && remaining_ != 0; }
    bool take() noexcept {
        if (!pending_ || !remaining_) return false;
        pending_ = false; --remaining_; return true;
    }
    std::uint32_t remaining() const noexcept { return remaining_; }
};
}
