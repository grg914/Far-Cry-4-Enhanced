#pragma once
#include "dense_shader_index.hpp"
#include <array>
#include <memory>
#include <new>
namespace fc4native {
// Dense append-only rows, allocated in small blocks. Key identity and
// ownership belong to Row; the index stores only 16-bit row numbers.
// Caller must serialize access, including destruction/reset.
template<class Row,std::size_t Capacity,std::size_t PageSize=64>
class PagedShaderRows {
    static_assert(PageSize&&Capacity%PageSize==0);
    using Index=DenseShaderIndex<Capacity>;
    using Page=std::array<Row,PageSize>;
    std::unique_ptr<Index> index_;
    std::array<std::unique_ptr<Page>,Capacity/PageSize> pages_{};
    std::size_t count_{};
    Row& row(std::size_t i) noexcept {return (*pages_[i/PageSize])[i%PageSize];}
    const Row& row(std::size_t i) const noexcept {return (*pages_[i/PageSize])[i%PageSize];}
public:
    template<class KeyOf>
    const Row* find(std::uintptr_t key,KeyOf keyOf) const noexcept {
        if(!index_||!key)return nullptr;
        const auto i=index_->find(key,[&](std::size_t n) noexcept{return keyOf(row(n));});
        return i==Index::missing?nullptr:&row(i);
    }
    // Mutable access is for payload updates only: keys must stay immutable.
    template<class KeyOf>
    Row* findMutable(std::uintptr_t key,KeyOf keyOf) noexcept {
        return const_cast<Row*>(static_cast<const PagedShaderRows&>(*this).find(key,keyOf));
    }
    const Row* at(std::size_t i) const noexcept {return i<count_?&row(i):nullptr;}
    // Fill is called only for a genuinely new row after storage exists.
    // On duplicate, preserve the first immutable metadata and reference.
    template<class KeyOf,class Fill>
    bool add(std::uintptr_t key,KeyOf keyOf,Fill fill) noexcept {
        if(!key)return false;
        if(find(key,keyOf))return true;
        if(count_>=Capacity)return false;
        if(!index_)index_.reset(new(std::nothrow) Index{});
        if(!index_)return false;
        auto& page=pages_[count_/PageSize];
        const bool fresh=!page;
        if(fresh)page.reset(new(std::nothrow) Page{});
        if(!page)return false;
        auto& entry=row(count_);
        fill(entry);
        if(!index_->insert(key,count_,[&](std::size_t n) noexcept{return keyOf(row(n));})){
            entry={};
            if(fresh)page.reset();
            return false;
        }
        ++count_;return true;
    }
    void reset() noexcept {
        index_.reset();
        for(auto& page:pages_)page.reset();
        count_=0;
    }
    std::size_t size() const noexcept {return count_;}
    std::size_t allocatedBytes() const noexcept {
        // Requested storage only; excludes allocator bookkeeping and this
        // small fixed directory. No GPU/COM allocation estimate.
        std::size_t bytes=index_?sizeof(Index):0;
        for(const auto& page:pages_)if(page)bytes+=sizeof(Page);
        return bytes;
    }
};
}
