#include "dunia_constants.hpp"
#include <cstring>
#include <limits>
namespace fc4 {
bool decodeDuniaTemporal(const void* bytes,std::size_t n,DuniaTemporalRaw& out) noexcept {
    static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559,"IEEE binary32 required");
    out={};if(!bytes||n!=duniaTemporalBytes)return false;
    const auto* p=static_cast<const unsigned char*>(bytes);
    auto read=[&](auto& arr,std::size_t offset){
        for(std::size_t i=0;i<arr.size();++i){
            auto b=p+offset+i*4;
            std::uint32_t u=std::uint32_t(b[0])|(std::uint32_t(b[1])<<8)|(std::uint32_t(b[2])<<16)|(std::uint32_t(b[3])<<24);
            std::memcpy(&arr[i],&u,4);
        }
    };
    read(out.currentToPrev,0);read(out.jitter,64);read(out.sceneSize,80);read(out.temporal,96);return true;
}
}
