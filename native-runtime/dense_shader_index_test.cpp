#include "dense_shader_index.hpp"
#include <array>
#include <cstdint>
int main(){
    constexpr std::size_t n=1024;
    using Index=fc4native::DenseShaderIndex<n>;
    static_assert(sizeof(Index)==4096);
    Index index;
    std::array<std::uintptr_t,n> keys{};
    auto keyAt=[&](std::size_t row) noexcept{return keys[row];};
    auto key=[](std::size_t row) noexcept{return std::uintptr_t(0x100000)+16*row;};
    unsigned comparisons=0;
    auto counted=[&](std::size_t row) noexcept{++comparisons;return keys[row];};
    if(index.find(0,counted)!=Index::missing||index.find(key(0),counted)!=Index::missing||comparisons)return 1;
    for(std::size_t i=0;i<n;++i){
        keys[i]=key(i);
        if(index.find(keys[i],keyAt)!=Index::missing||!index.insert(keys[i],i,keyAt))return 2;
    }
    for(std::size_t i=0;i<n;++i)if(index.find(keys[i],keyAt)!=i)return 3;
    if(!index.insert(keys[0],0,keyAt)||index.insert(keys[0],n,keyAt)||index.insert(0,0,keyAt))return 4;
    comparisons=0;
    if(index.find(key(n-1),counted)!=n-1||comparisons>=n)return 5;
    if(index.find(0x12345,keyAt)!=Index::missing)return 6;
    index.reset();
    for(auto k:keys)if(index.find(k,keyAt)!=Index::missing)return 7;
    // Collide deliberately: after dropping low four bits, all keys have
    // identical hash low bits for these two distinct aligned values.
    keys[0]=16;keys[1]=std::uintptr_t(16)*2048;
    if(!index.insert(keys[0],0,keyAt)||!index.insert(keys[1],1,keyAt)||
       index.find(keys[0],keyAt)!=0||index.find(keys[1],keyAt)!=1)return 8;
    comparisons=0;
    if(index.find(keys[1],counted)!=1||comparisons!=2)return 11;
    keys[2]=keys[0];
    if(index.insert(keys[2],2,keyAt)||index.find(keys[0],keyAt)!=0)return 9;
    index.reset();keys[0]=0xabcdef0;
    if(!index.insert(keys[0],0,keyAt)||index.find(keys[0],keyAt)!=0||
       index.find(keys[1],keyAt)!=Index::missing)return 10;
}
