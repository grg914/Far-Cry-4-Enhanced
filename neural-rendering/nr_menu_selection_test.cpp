#include "nr_menu_selection.hpp"
#include <cstdio>
#include "../direct-dlaa/hybrid_launch_policy.hpp"
using namespace fc4nr;
int main() {
    int failures=0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); ++failures; } } while(0)
    const OfficialEvidence ready{true,true,true,true,true};
    const MethodEvidence pre{ready,{}}, post{{},ready};
    for (int a=0;a<=2;++a) for (int b=0;b<=2;++b) {
        for (int mode=0;mode<=5;++mode) for(int route=0;route<=1;++route) {
            auto s=selectMenu(mode,route,false,{a,b});
            CHECK(s.effective==Request::off);
            if(mode==5) CHECK(s.requested==Request::off);
            else CHECK(int(s.requested)==(mode!=0&&route==1?b:a));
        }
    }
    CHECK(selectMenu(1,0,false,{1,2},pre,post).effective==Request::preSR);
    CHECK(selectMenu(1,1,false,{1,2},pre,post).effective==Request::postSR);
    CHECK(selectMenu(1,1,false,{1,2},pre,{}).effective==Request::off);
    CHECK(selectMenu(1,1,false,{1,1},pre,post).effective==Request::off);
    CHECK(selectMenu(0,1,false,{1,2},pre,post).effective==Request::preSR);
    CHECK(selectMenu(1,1,true,{1,2},pre,post).effective==Request::off);
    CHECK(selectMenu(5,1,false,{1,2},pre,post).effective==Request::off);
    CHECK(selectMenu(1,3,false,{1,2},pre,post).effective==Request::off);
    CHECK(selectMenu(1,0,false,{3,2},pre,post).effective==Request::off);
    for (int a=0;a<=1;++a) for (int b=0;b<=1;++b) {
        for (int mode=0;mode<=5;++mode) for(int route=0;route<=1;++route) {
            CHECK(latewarpRequested(mode,route,false,{a,b}) == (mode<5 && (mode!=0&&route==1?b:a)==1));
            CHECK(!latewarpRequested(mode,route,true,{a,b}));
            for (int classic=0;classic<=2;++classic) {
                const bool warp=mode<5 && (mode!=0&&route==1?b:a)==1;
                CHECK(reflexLevel(mode,route,false,classic,{a,b}) == (classic==0&&warp?1:classic));
                CHECK(reflexLevel(mode,route,true,classic,{a,b}) == classic);
            }
        }
    }
    CHECK(reflexLevel(-1,0,false,2,{})==0 && reflexLevel(6,0,false,1,{})==0);
    CHECK(reflexLevel(5,1,false,0,{1,1,1})==0 && reflexLevel(5,2,false,2,{1,1,1})==2);
    CHECK(!latewarpRequested(1,3,false,{1,1}));
    CHECK(!latewarpRequested(1,1,false,{1,2}));
    CHECK(reflexLevel(0,1,false,0,{1,0})==1);
    CHECK(reflexLevel(1,1,false,0,{1,0})==0);
    CHECK(reflexLevel(1,1,false,2,{0,1})==2);
    CHECK(reflexLevel(1,1,false,0,{0,0})==0);
    CHECK(methodPreference(1,2,{1,2,0})==0);
    CHECK(methodPreference(0,2,{1,2,0})==1);
    CHECK(selectMenu(1,2,false,{0,0,2},pre,post).requested==Request::postSR);
    CHECK(selectMenu(1,2,false,{0,0,2},pre,post).effective==Request::off);
    CHECK(latewarpRequested(1,2,false,{0,0,1}));
    CHECK(reflexLevel(1,2,false,2,{0,0,1})==2);
    // All menu routes, independent preferences and classic Reflex levels.
    using namespace fc4direct;
    for(int mode=0;mode<6;++mode)for(int route=0;route<3;++route)
    for(int nr=0;nr<27;++nr)for(int flags=0;flags<8;++flags)
    for(int classic=0;classic<3;++classic)for(int diag=0;diag<2;++diag){
        const Preferences settings{nr%3,(nr/3)%3,nr/9};
        const Preferences warp{flags&1,(flags>>1)&1,(flags>>2)&1};
        const int active=mode==0?0:route;
        const int placement=mode==5?0:(nr/(active==0?1:active==1?3:9))%3;
        const bool wanted=mode!=5&&!diag&&(flags&(1<<active));
        CHECK(methodPreference(mode,route,settings)==placement);
        CHECK(latewarpRequested(mode,route,diag,warp)==wanted);
        CHECK(latewarpCaptureAllowed(mode,route,diag,true)==(mode<5&&!diag));
        CHECK(!latewarpCaptureAllowed(mode,route,diag,false));
        CHECK(reflexLevel(mode,route,diag,classic,warp)==(classic?classic:int(wanted)));
        const auto actual=menuHybridRequest(mode,route,methodPreference(mode,route,settings));
        const auto expected=mode!=1?HybridRequest::off:placement==1?HybridRequest::pre:
            placement==2?HybridRequest::post:route==2?HybridRequest::srOnly:HybridRequest::off;
        CHECK(actual==expected);
        CHECK((admitHybrid(actual,true,true,mode==1,true,diag)==HybridAdmission::refused)==
              (diag && expected!=HybridRequest::off));
    }
    return failures?1:0;
}
