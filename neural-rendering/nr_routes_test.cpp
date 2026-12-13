#include "nr_route.hpp"
#include "nr_interop_timeline.hpp"
#include <cstdio>
#include <limits>
using namespace fc4nr;
int main() {
    int failures=0;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); ++failures; } } while(0)
    const OfficialEvidence n{true,true,true,true,true};
    const InteropEvidence i{true,true,true,true,true,true};
    CHECK(admittedRoute(Route::off,0,false,n,i)==Route::off);
    CHECK(admittedRoute(Route::nativeD3D11,0,false,{},i)==Route::off);
    CHECK(admittedRoute(Route::sharedD3D12,0,false,n,{})==Route::off);
    for(int mode=0;mode<=4;++mode) {
        CHECK(admittedRoute(Route::nativeD3D11,mode,false,n,i)==Route::nativeD3D11);
        CHECK(admittedRoute(Route::sharedD3D12,mode,false,n,i)==Route::sharedD3D12);
        CHECK(admittedRoute(Route::sharedD3D12,mode,true,n,i)==Route::off);
    }
    CHECK(admittedRoute(Route::nativeD3D11,5,false,n,i)==Route::off);
    CHECK(admittedRoute(Route::sharedD3D12,5,false,n,i)==Route::off);
    auto bad=i; bad.compatibleSessions=false;
    CHECK(routeAdmission(Route::sharedD3D12,0,false,n,bad)==OfficialReason::session_conflict);
    bad=i; bad.transportQualified=false;
    CHECK(routeAdmission(Route::sharedD3D12,0,false,n,bad)==OfficialReason::integration_unqualified);
    InteropTimeline t; FenceValues v;
    for(unsigned j=1;j<=600;++j) {
        CHECK(t.begin(2*(j-1),j-1,v));
        CHECK(v.input==2*j-1 && v.result==j && v.retired==2*j);
        FenceValues rejected;
        CHECK(!t.begin(2*(j-1),j-1,rejected) && rejected.input==0);
        CHECK(!t.retire(v.input,v.result));
        CHECK(!t.retire(v.retired,v.result-1));
        CHECK(t.retire(v.retired,v.result));
    }
    CHECK(!t.begin(1199,600,v));
    t.poison(); CHECK(!t.begin(1200,600,v));
    InteropTimeline removed;
    CHECK(!removed.begin((std::numeric_limits<std::uint64_t>::max)(),0,v));
    CHECK(!removed.begin(0,0,v));
    return failures?1:0;
}
