#include "hybrid_guide_policy.hpp"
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
    std::puts("Post guide center mapping, UV scale and K/L/M/Auto policy passed.");return 0;
}
