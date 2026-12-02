#include "hdr.hpp"
#include <cassert>
#include <cmath>
#include <limits>
int main(){using namespace fc4::hdr;Settings s{};assert(valid(s));assert(!valid({100,203,180}));assert(!canActivate(s,{}));Evidence e{true,true,true,true,true,true,true};assert(canActivate(s,e));e.uiSeparate=false;assert(!canActivate(s,e));
 auto b=sceneToScRgb({},s);assert(b.r==0);auto w=sceneToScRgb({1,1,1},s);assert(std::abs(w.r*80-203)<.01);
 float last=0;for(int i=0;i<100000;i++){auto r=sceneToScRgb({i*.01f,i*.005f,0},s);assert(r.r>=last-1e-5&&r.r<=12.50001&&std::abs(r.r-2*r.g)<1e-5);last=r.r;}
 auto a=compositeUi(w,{1,1,1},1,s);assert(a.r==180.f/80.f);assert(compositeUi(w,{},0,s).r==w.r);assert(sceneToScRgb({std::numeric_limits<float>::infinity(),0,0},s).r==0);
}
