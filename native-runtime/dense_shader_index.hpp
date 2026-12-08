#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace fc4native {
// Append-only index into an externally retained, densely numbered registry.
// The caller serializes lookup/append/reset and keeps row keys immutable.
// No pointers, COM references or heap allocations are owned by this index.
template<std::size_t Capacity>
class DenseShaderIndex {
    static_assert(Capacity && (Capacity&(Capacity-1))==0 && Capacity<=32768);
    static constexpr std::size_t slots=2*Capacity;
    std::array<std::uint16_t,slots> index_{};
    static std::size_t bucket(std::uintptr_t key) noexcept {
        key>>=4;key^=key>>11;key^=key>>23;
        return static_cast<std::size_t>(key)&(slots-1);
    }
public:
    static constexpr std::size_t missing=Capacity;
    template<class KeyAt>
    std::size_t find(std::uintptr_t key,KeyAt keyAt) const noexcept {
        if(!key)return missing;
        const auto start=bucket(key);
        for(std::size_t probe=0;probe<slots;++probe){
            const auto encoded=index_[(start+probe)&(slots-1)];
            if(!encoded)return missing;
            const auto row=static_cast<std::size_t>(encoded-1);
            if(keyAt(row)==key)return row;
        }
        return missing;
    }
    // The new row must already contain the key. Existing keys keep their
    // original row; no deletion or tombstones before full reset.
    template<class KeyAt>
    bool insert(std::uintptr_t key,std::size_t row,KeyAt keyAt) noexcept {
        if(!key||row>=Capacity||keyAt(row)!=key)return false;
        const auto start=bucket(key);
        for(std::size_t probe=0;probe<slots;++probe){
            auto& encoded=index_[(start+probe)&(slots-1)];
            if(!encoded){encoded=static_cast<std::uint16_t>(row+1);return true;}
            const auto previous=static_cast<std::size_t>(encoded-1);
            if(keyAt(previous)==key)return previous==row;
        }
        return false;
    }
    void reset() noexcept {index_.fill(0);}
};
}
