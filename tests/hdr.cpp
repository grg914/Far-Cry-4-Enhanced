#include "hdr.hpp"
#include <cassert>
#include <cmath>
#include <limits>
int main(){using namespace fc4::hdr;Settings s{};assert(valid(s));assert(!valid({100,203,180}));assert(!canActivate(s,{}));Evidence e{true,true,true,true,true,true,true};assert(canActivate(s,e));e.uiSeparate=false;assert(!canActivate(s,e));
 auto b=sceneToScRgb({},s);assert(b.r==0);auto w=sceneToScRgb({1,1,1},s);assert(std::abs(w.r*80-203)<.01);
 float last=0;for(int i=0;i<100000;i++){auto r=sceneToScRgb({i*.01f,i*.005f,0},s);assert(r.r>=last-1e-5&&r.r<=12.50001&&std::abs(r.r-2*r.g)<1e-5);last=r.r;}
 auto a=compositeUi(w,{1,1,1},1,s);assert(a.r==180.f/80.f);assert(compositeUi(w,{},0,s).r==w.r);assert(sceneToScRgb({std::numeric_limits<float>::infinity(),0,0},s).r==0);
 // Use explicit return checks even if assertions are disabled in Release.
 Settings calibrated{1000,200,160,1.f,0.5f};
 if(!valid(calibrated)||valid({1000,200,160,5,0})||valid({1000,200,160,0,-0.1f})||
    valid({1000,200,160,0,std::numeric_limits<float>::quiet_NaN()}))return 1;
 if(sceneToScRgb({0.001f,0.001f,0.001f},calibrated).r!=0)return 2;
 const auto x=sceneToScRgb({0.25f,0.125f,0.0625f},calibrated);
 if(std::abs(x.r-1.2468672f)>0.001f||std::abs(x.r-2*x.g)>1e-5f)return 3;
 const auto ui=compositeUi(x,{1,1,1},1,calibrated);
 if(ui.r!=2||ui.g!=2||ui.b!=2)return 4;
 const auto extreme=sceneToScRgb({std::numeric_limits<float>::max(),1,0},calibrated);
 if(!std::isfinite(extreme.r)||extreme.r>12.5001f)return 5;
}
