#include "hybrid_guide_policy.hpp"
#include "nr_hdr_guard_policy.hpp"
#include <limits>
#include <cstdio>
using namespace fc4direct;
int main(){
    for(unsigned s=1;s<=129;++s)for(unsigned d=s;d<=257;++d){
        unsigned prev=0;
        for(unsigned x=0;x<d;++x){
            auto p=guideSource(x,s,d);
            if(p>=s||p<prev||p!=((2*x+1)*s)/(2*d))return 1;
            prev=p;
        }
    }
    if(guideSource(1919,1280,1920)!=1279||guideSource(1079,720,1080)!=719||
       guideSource(16383,16383,16384)!=16382||guideScale(1280,1280,1920)!=1920||
       guideScale(720,720,1080)!=1080||guideScale(0,0,1080)!=0||
       qualityPreset(0)!='K'||qualityPreset(L'K')!='K'||qualityPreset(L'l')!='L'||
       qualityPreset(L'M')!='M'||qualityPreset(L'X')!=0)return 1;
    using P=std::array<float,4>;
    const P bright{4.f,.3f,-.1f,.75f},black{0.f,0.f,0.f,.25f},dark{.25f,.125f,-.125f,.6f};
    const P wild{100.f,-100.f,100.f,0.f};
    if(guardedNrPixel(bright,wild)!=bright||guardedNrPixel(black,wild)!=black||
       guardedNrPixel(dark,dark)!=dark||
       guardedNrPixel(dark,P{std::numeric_limits<float>::quiet_NaN(),0,0,0})!=dark)return 2;
    const auto adjusted=guardedNrPixel(dark,wild);
    if(adjusted[0]<=dark[0]||adjusted[1]>=dark[1]||adjusted[2]<=dark[2]||adjusted[3]!=dark[3])return 3;
    for(unsigned i=0;i<3;++i)if(std::abs(adjusted[i]-dark[i])>std::abs(dark[i])*.02501f)return 4;
    const P near{.99f,.3f,.2f,1.f};
    if(std::abs(guardedNrPixel(near,wild)[0]-near[0])>.00051f)return 5;
    std::puts("Post guide center mapping, UV scale, preset and NR HDR safety envelope passed.");return 0;
}
