#pragma once
#include <cstdint>
#include <array>
#include <cstring>
namespace fc4native {
// Render-thread only. A bounded diagnostic budget, not a per-frame GPU pass.
class Gate {
    bool pending_ = false;
    std::uint32_t remaining_ = 32;
    struct Seen {std::array<char,65> digest{};unsigned count{};};
    std::array<Seen,24> reflected_{};
    unsigned reflectedCount_{},reflectedUsed_{};
public:
    void bind(bool known) noexcept { pending_ = known && remaining_ != 0; }
    bool take() noexcept {
        if (!pending_ || !remaining_) return false;
        pending_ = false; --remaining_; return true;
    }
    // Game-discovery policy: at most four samples per reflection-only digest,
    // at most 24 reflection samples in total. Eight slots remain available
    // for exact signatures and their optional constant capture.
    // Called only after a candidate's actual PS identity has been checked.
    bool takeDiverse(const char* digest,bool exact) noexcept {
        if(!pending_||!remaining_)return false;
        pending_=false;
        if(!digest||std::strlen(digest)!=64)return false;
        if(exact){--remaining_;return true;}
        if(reflectedUsed_>=24||remaining_<=8)return false;
        for(unsigned i=0;i<reflectedCount_;++i){
            auto& entry=reflected_[i];
            if(std::memcmp(entry.digest.data(),digest,64)==0){
                if(entry.count>=4)return false;
                ++entry.count;++reflectedUsed_;--remaining_;return true;
            }
        }
        if(reflectedCount_>=reflected_.size())return false;
        auto& entry=reflected_[reflectedCount_++];
        std::memcpy(entry.digest.data(),digest,65);entry.count=1;
        ++reflectedUsed_;--remaining_;return true;
    }
    bool pending() const noexcept{return pending_&&remaining_!=0;}
    // Cheap precheck before querying the actual PS. Does not consume budget.
    bool allowsDiverse(const char* digest,bool exact) const noexcept {
        if(!pending())return false;
        if(exact)return true;
        if(reflectedUsed_>=24||remaining_<=8||!digest)return false;
        for(unsigned i=0;i<reflectedCount_;++i)
            if(std::memcmp(reflected_[i].digest.data(),digest,64)==0)return reflected_[i].count<4;
        return true;
    }
    std::uint32_t remaining() const noexcept { return remaining_; }
};
}
