#include "nr_temporal_metrics.hpp"
#include "hybrid_guide_policy.hpp"
#include "nr_hdr_guard_policy.hpp"
#include "nr_model_policy.hpp"
#include <limits>
#include <cstdio>
using namespace fc4direct;
int main(){
    std::vector<std::uint16_t> a(4*3*2,0);
    a[0]=0x3c00;a[4]=0x4000;a[12]=0xb800;
    auto b=a;b[4]=a[0];b[8]=a[4];b[16]=a[12];
    NrMetrics stats{};
    if(!nrMetrics(a,{},3,2,0,false,true,stats)||stats.eligible||stats.bright!=1||stats.lit!=3)return 20;
    const auto hash=stats.fingerprint;
    if(!nrMetrics(b,a,3,2,1,true,true,stats)||stats.eligible!=4||stats.changed||stats.fingerprint==hash)return 21;
    b[8]=0x3c00;
    if(!nrMetrics(b,a,3,2,1,true,true,stats)||stats.changed!=1||stats.maxMicro!=1000000||stats.meanMicro!=83333)return 22;
    b[3]=0x7e00;
    if(nrMetrics(b,a,3,2,1,true,true,stats)||!nrMetrics(b,a,3,2,1,true,false,stats))return 23;
    b[8]=0xfbff;
    if(nrMetrics(b,a,3,2,1,true,false,stats)||nrMetrics(a,{},3,2,0,true,true,stats)||
       nrMetrics(a,a,3,2,3,true,true,stats))return 24;
    for(unsigned s=1;s<=129;++s)for(unsigned d=s;d<=257;++d){
        unsigned prev=0;
        for(unsigned x=0;x<d;++x){
            auto p=guideSource(x,s,d);
            if(p>=s||p<prev||p!=((2*x+1)*s)/(2*d))return 1;
            prev=p;
        }
    }
    for(unsigned n=1;n<128;++n)for(unsigned x=0;x<2*n;++x){
        if(rasterGuideSource(x,n,2*n,0)!=x/2||
           rasterGuideSource(x,n,2*n,.5f)!=(std::min)(n-1,(x+1)/2)||
           rasterGuideSource(x,n,2*n,-.5f)!=(x?x-1:0)/2)return 11;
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
    // A candidate that invents an HDR highlight in a dark pixel is
    // rejected, not merely clipped independently into a new hue.
    if(guardedNrPixel(dark,wild)!=dark)return 13;
    const P moderate{.30f,.10f,-.10f,0.f};
    const auto adjusted=guardedNrPixel(dark,moderate);
    if(adjusted[0]<=dark[0]||adjusted[1]>=dark[1]||adjusted[2]<=dark[2]||adjusted[3]!=dark[3])return 3;
    for(unsigned i=0;i<3;++i)if(std::abs(adjusted[i]-dark[i])>std::abs(dark[i])*.02501f)return 4;
    const float factor=(adjusted[0]-dark[0])/(moderate[0]-dark[0]);
    for(unsigned k=1;k<3;++k)if(std::abs((adjusted[k]-dark[k])-
        factor*(moderate[k]-dark[k]))>1e-6f)return 14;
    // Neutral multiplicative change stays neutral even when bounded.
    const P neutral{.20f,.10f,.05f,.9f},scaled{.40f,.20f,.10f,0.f};
    const auto corrected=guardedNrPixel(neutral,scaled);
    if(corrected[0]<=neutral[0]||std::abs(corrected[0]-2*corrected[1])>1e-6f||
       std::abs(corrected[1]-2*corrected[2])>1e-6f||corrected[3]!=neutral[3])return 15;
    const P near{.99f,.3f,.2f,1.f};
    if(std::abs(guardedNrPixel(near,wild)[0]-near[0])>.00051f)return 5;
    for(int a=0;a<=4;++a)for(int b=0;b<=6;++b)for(int c=0;c<=2;++c){
        const auto code=nrGuardPack(a,b,c);const auto p=nrGuardParameters(code);
        if(p.strength!=a*.25f||p.fadeEnd<=p.fadeStart)return 6;
        setNrGuardPreferences(a,b,c);if(nrGuardSnapshot()!=code)return 7;
        const auto v=guardedNrPixel(dark,moderate,p);
        if(guardedNrPixel(dark,wild,p)!=dark)return 16;
        if(guardedNrPixel(dark,wild,p,p.fadeEnd)!=dark ||
           guardedNrPixel(dark,wild,p,4.f)!=dark)return 12;
        if(v[3]!=dark[3]||(!a&&v!=dark))return 8;
        for(unsigned k=0;k<3;++k)if(std::abs(v[k]-dark[k])>std::abs(dark[k])*(p.limit*p.strength+.00001f))return 9;
    }
    if(nrGuardPack(9,0,0)!=41u||nrGuardParameters(41).strength!=.25f||nrGuardParameters(41).limit!=.1f)return 10;
    constexpr float bounds[]{.05f,.10f,.20f,.40f,.60f,.80f,1.f};
    for(int i=0;i<7;++i)if(nrGuardParameters(nrGuardPack(4,i,1)).limit!=bounds[i])return 17;
    if(nrGuardPack(1,1,1)!=41u||nrGuardPack(4,7,1)!=41u||nrGuardParameters(0xffu).limit!=.1f)return 18;
    if(!nrPhotometricAllowed(0,false)||nrPhotometricAllowed(0,true)||nrPhotometricAllowed(1,false))return 25;
    {const auto none=nrGuardParameters(nrGuardPack(4,6,3));
     if(none.strength!=1.f||none.limit!=1.f||none.fadeStart<1000.f||nrGuardPack(4,6,3)>255u)return 34;
     const P bright{3.f,2.5f,2.f,1.f},lifted{3.3f,2.7f,2.1f,0.f};
     if(guardedNrPixel(bright,lifted,none)[0]!=3.3f)return 35;}
    {const auto split=nrGuardParameters(nrGuardPack(5,6,3));
     if(split.strength!=-1.f||nrGuardPack(5,6,3)>255u||nrGuardPack(6,6,3)!=41u)return 36;
     const P bright{3.f,2.5f,2.f,1.f},lifted{3.3f,2.7f,2.1f,0.f};
     if(guardedNrPixel(bright,lifted,split)[0]!=3.3f)return 37;} // left half: full mix
    for(int i=0;i<5;++i)for(int j=0;j<5;++j)for(int t=0;t<5;++t)for(int k=0;k<6;++k){
        auto p=nrModelPack(i,j,t,k);setNrModelPreferences(i,j,t,k);
        auto v=nrModelTuning(nrModelSnapshot());
        if(nrModelSnapshot()!=p||v.intensity!=i*.25f||v.structure!=j*.25f||v.tone!=t*.25f||v.skin!=(k?(k-1)*.25f:-1.f))return 26;
    }
    if(nrModelPack(5,0,0,0)!=36u||nrModelTuning(0xffffu).skin!=-1.f)return 27;
    for(int w=0;w<5;++w)for(int d=0;d<5;++d)for(int c=0;c<5;++c){
        constexpr float whites[]{1.f,0.f,.5f,2.f,4.f};
        setNrPhotoPreferences(w,d,c);const auto p=nrPhotoControls(nrPhotoSnapshot());
        if(p.white!=whites[w]||p.detail!=d*.25f||p.color!=c*.25f)return 28;
    }
    if(nrPhotoPack(5,4,4)!=288u||nrPhotoControls(0xffffu).white!=1.f)return 29;
    if(!nrReducedPostAllowed(1,true,true)||nrReducedPostAllowed(1,false,true)||nrReducedPostAllowed(1,true,false)||
       !nrReducedExtent(2560,1440,3840,2160)||nrReducedExtent(64,36,129,72)||nrReducedExtent(0,0,0,0))return 30;
    if(nrModelPresetValue(2,true)!=2||nrModelPresetValue(2,false)!=0||nrModelPresetValue(3,true)!=0)return 31;
    if(!nrDeferredPreAllowed(1,true,false)||nrDeferredPreAllowed(1,true,true)||nrDeferredPreAllowed(1,false,false)||
       nrPassCount(1,true)!=2||nrPassCount(1,false)!=1||nrPassCount(2,true)!=1)return 32;
    for(int d=0;d<5;++d)for(int c=0;c<5;++c){
        const auto p=nrPhotoPack(0,d,c);
        if(nrTransferActive(true,p)!=(d!=0||c!=0)||!nrTransferActive(false,p))return 33;
    }
    setNrPhotoPreferences(0,4,4);
    setNrModelPreferences(4,4,0,0);
    setNrGuardPreferences(1,1,1);
    std::puts("Post guide center mapping, UV scale, preset and NR HDR safety envelope passed.");return 0;
}
