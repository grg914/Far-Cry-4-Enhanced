#pragma once
#include <cstdint>
#include <cmath>
#include <vector>
namespace fc4direct {
// CPU audit of tightly packed RGBA16F readbacks in the isolated probe.
// Exclude newly exposed columns. A cut starts a new reference, so its
// fingerprint, not a zero temporal error, is the cross-run comparison.
struct NrMetrics {
    std::size_t lit{},bright{},changed{},eligible{};
    unsigned long long meanMicro{},maxMicro{},fingerprint{14695981039346656037ull};
};
inline double nrHalf(std::uint16_t v) noexcept {
    const unsigned e=(v>>10)&31u,m=v&1023u;
    const double value=e?std::ldexp(double(1024+m),int(e)-25):std::ldexp(double(m),-24);
    return v&0x8000u?-value:value;
}
inline bool nrMetrics(const std::vector<std::uint16_t>& pixels,const std::vector<std::uint16_t>& prior,
                      unsigned width,unsigned height,unsigned shift,bool compare,bool checkAlpha,NrMetrics& out) noexcept {
    if(!width||!height||width>16384||height>16384||shift>=width||(!compare&&shift)||
       pixels.size()!=std::size_t(width)*height*4||(compare&&prior.size()!=pixels.size()))return false;
    NrMetrics next;
    double sum=0,maximum=0;
    for(std::size_t i=0;i<pixels.size()/4;++i){
        bool lit=false,bright=false,changed=false;
        const bool match=compare&&i%width>=shift;
        if(match)++next.eligible;
        for(unsigned k=0;k<(checkAlpha?4u:3u);++k){
            const auto v=pixels[i*4+k];
            if((v&0x7c00u)==0x7c00u||v==0xfbffu)return false;
            if(k==3)break;
            lit|=(v&0x7fffu)!=0;bright|=v>0x3c00u&&v<0x7c00u;
            next.fingerprint=(next.fingerprint^v)*1099511628211ull;
            if(match){
                const auto prev=prior[4*(i-shift)+k];
                if((prev&0x7c00u)==0x7c00u||prev==0xfbffu)return false;
                const double diff=std::abs(nrHalf(v)-nrHalf(prev));
                changed|=diff!=0;sum+=diff;if(diff>maximum)maximum=diff;
            }
        }
        next.lit+=lit;next.bright+=bright;next.changed+=changed;
    }
    if(next.eligible)next.meanMicro=std::llround(sum*1e6/double(next.eligible*3));
    next.maxMicro=std::llround(maximum*1e6);
    out=next;return true;
}
}
