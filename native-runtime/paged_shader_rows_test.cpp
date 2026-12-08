#include "paged_shader_rows.hpp"
#include <memory>
#include <cstdint>
struct Row {std::uintptr_t key{};unsigned value{};std::shared_ptr<int> owner;};
int main(){
    using Rows=fc4native::PagedShaderRows<Row,128,64>;
    Rows rows;
    auto keyOf=[](const Row& r) noexcept{return r.key;};
    auto owner=std::make_shared<int>(7);
    unsigned fills=0;
    auto insert=[&](std::uintptr_t key,unsigned value){
        return rows.add(key,keyOf,[&](Row& r) noexcept{++fills;r={key,value,owner};});
    };
    const std::size_t indexBytes=sizeof(fc4native::DenseShaderIndex<128>);
    if(rows.allocatedBytes()||rows.size()||rows.find(16,keyOf)||insert(0,0)||fills)return 1;
    for(unsigned i=0;i<64;++i)if(!insert(16*(i+1),i))return 2;
    if(rows.allocatedBytes()!=indexBytes+64*sizeof(Row)||rows.size()!=64||owner.use_count()!=65)return 3;
    auto* first=rows.find(16,keyOf);
    if(!first||first->value||!insert(16,999)||rows.find(16,keyOf)!=first||fills!=64)return 4;
    // Deliberate collision with key 16 (same initial hash bucket).
    if(!insert(16*257,64)||rows.allocatedBytes()!=indexBytes+128*sizeof(Row))return 5;
    for(unsigned i=65;i<128;++i)if(!insert(16*(i+1),i))return 6;
    if(rows.size()!=128||owner.use_count()!=129||fills!=128||insert(0xabcdef0,999)||fills!=128)return 7;
    for(unsigned i=0;i<128;++i){
        auto* r=rows.find(i==64?16*257:16*(i+1),keyOf);
        if(!r||r->value!=i)return 8;
    }
    if(rows.find(0xabcdef0,keyOf)||rows.find(16,keyOf)!=first)return 9;
    if(rows.at(0)!=first||rows.at(64)!=rows.find(16*257,keyOf)||rows.at(128))return 15;
    auto* mutableFirst=rows.findMutable(16,keyOf);
    if(mutableFirst!=first||rows.findMutable(0xabcdef0,keyOf))return 16;
    mutableFirst->value=123;
    if(rows.at(0)->value!=123||!insert(16,999)||rows.at(0)->value!=123||fills!=128)return 17;
    rows.reset();
    if(rows.allocatedBytes()||rows.size()||owner.use_count()!=1||rows.find(16,keyOf)||rows.at(0)||rows.findMutable(16,keyOf))return 10;
    if(!insert(16,77)||rows.find(16,keyOf)->value!=77)return 11;
    rows.reset();rows.reset();
    if(owner.use_count()!=1||rows.allocatedBytes())return 12;
    // Reject a mismatched populated identity and release its owner.
    if(rows.add(16,keyOf,[&](Row& r) noexcept{r={32,0,owner};})||
       rows.size()||owner.use_count()!=1||rows.find(32,keyOf))return 13;
    if(!insert(32,88)||rows.find(32,keyOf)->value!=88)return 14;
}
