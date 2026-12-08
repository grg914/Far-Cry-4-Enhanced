#include "native_geometry_warmup.hpp"
#include <cstdio>
using fc4native::NativeGeometryWarmup;
int main(){
    NativeGeometryWarmup w;
    for(unsigned i=0;i<w.required;++i){
        w.present(true,false);
        if(w.armed()!=(i+1==w.required)||w.streak()!=i+1)return 1;
    }
    for(unsigned i=0;i<100;++i){w.present(true,true);if(!w.armed()||w.streak()!=w.required)return 2;}
    w.present(false,true);if(w.armed()||w.streak())return 3;
    for(unsigned i=0;i<100;++i){
        w.present(true,false);if(w.armed())return 4;
        w.present(false,false);if(w.streak())return 5;
    }
    for(unsigned i=0;i<w.required-1;++i)w.present(true,false);
    w.present(true,true);if(w.armed()||w.streak())return 6;
    for(unsigned i=0;i<w.required;++i)w.present(true,false);
    if(!w.armed())return 7;
    w.present(true,false);if(w.armed()||w.streak())return 8;
    for(unsigned i=0;i<w.required-1;++i)w.presentViewport(true,true,false);
    w.presentViewport(true,false,false);if(w.armed()||w.streak())return 9;
    for(unsigned i=0;i<w.required-1;++i)w.presentViewport(true,true,false);
    w.presentViewport(false,true,false);if(w.armed()||w.streak())return 10;
    for(unsigned i=0;i<w.required;++i)w.presentViewport(true,true,false);
    if(!w.armed())return 11;
    w.presentViewport(true,false,true);if(!w.armed())return 12;
    w.presentViewport(true,true,false);if(w.armed()||w.streak())return 13;
    w.presentViewport(true,true,true);if(w.armed()||w.streak())return 14;
    w.followJitterOnly(true);if(!w.armed()||w.streak())return 15;
    w.followJitterOnly(false);if(w.armed()||w.streak())return 16;
    w.present(true,false);w.reset();if(w.armed()||w.streak())return 17;
    std::puts("native_geometry_warmup: all fixtures passed");
}
