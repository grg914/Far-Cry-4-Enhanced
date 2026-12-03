#include "fps_menu_session.hpp"
using Session=fc4native::FpsMenuSession;
using R=Session::Result;
struct Fake {std::uint32_t mode{};unsigned reads{},writes{};bool failRead{},failWrite{},raceWrite{};};
static bool read(void* p,std::uint32_t& mode) noexcept {
    auto& f=*static_cast<Fake*>(p);++f.reads;
    if(f.failRead)return false;
    mode=f.mode;return true;
}
static R request(void* p,std::uint32_t expected,std::uint32_t mode) noexcept {
    auto& f=*static_cast<Fake*>(p);
    if(f.raceWrite)f.mode=mode; // external write just before compare
    if(f.mode!=expected)return R::stale;
    ++f.writes;
    if(f.failWrite)return R::backendFailure;
    f.mode=mode;return R::ok;
}
int main(){
    Fake f;Session s;Session::View view{};
    Session::Backend backend{&f,read,request};
    // Deliberately arbitrary fixture mapping, NOT an allocation in Dunia.
    Session::Mapping map{4294967295u,17,4294967295u};
    if(s.apply("1;1,")!=R::closed||s.view(view)!=R::closed||
       s.open({1,7,7},backend)!=R::invalid||f.reads)return 1;
    f.mode=2;
    if(s.open(map,backend)!=R::unsupported||f.writes)return 2;
    f.mode=0;
    if(s.open(map,backend)!=R::ok||s.open(map,backend)!=R::busy||
       s.view(view)!=R::ok||view.value!=17||view.index!=map.index||view.dirty)return 3;
    if(s.change(1,17)!=R::invalid||s.change(map.index,2)!=R::invalid||
       s.change(map.index,map.fpsValue)!=R::ok||s.view(view)!=R::ok||!view.dirty||f.writes)return 4;
    const auto reads=f.reads;
    for(auto bad:{"","4294967295;17,","4294967295;4294967295","4294967295;4294967295,1;1,",
                  "4294967296;4294967295,","4294967295;4294967296,","4294967295;+4294967295,",
                  "4294967295; 4294967295,","4294967295;4294967295,,","4294967295;04294967295,"})
        if(s.apply(bad)!=R::invalid)return 5;
    if(f.reads!=reads||f.writes)return 6;
    if(s.resetToInitial()!=R::ok||s.apply("4294967295;17,")!=R::ok||f.writes)return 7;
    if(s.change(map.index,map.fpsValue)!=R::ok)return 8;
    f.mode=1;
    if(s.apply("4294967295;4294967295,")!=R::stale||f.writes)return 9;
    f.mode=0;f.raceWrite=true;
    if(s.apply("4294967295;4294967295,")!=R::stale||f.writes||
       s.view(view)!=R::ok||!view.dirty)return 16;
    f.raceWrite=false;
    f.mode=0;f.failRead=true;
    if(s.apply("4294967295;4294967295,")!=R::backendFailure||f.writes)return 10;
    f.failRead=false;f.failWrite=true;
    if(s.apply("4294967295;4294967295,")!=R::backendFailure||f.writes!=1||
       s.view(view)!=R::ok||!view.dirty)return 11;
    f.failWrite=false;
    if(s.apply("4294967295;4294967295,")!=R::ok||f.writes!=2||f.mode!=1||
       s.view(view)!=R::ok||view.dirty)return 12;
    if(s.apply("4294967295;4294967295,")!=R::ok||f.writes!=2)return 13;
    if(s.change(map.index,17)!=R::ok)return 14;
    s.close();
    if(f.mode!=1||f.writes!=2||s.apply("4294967295;17,")!=R::closed||
       s.open(map,backend)!=R::ok||s.view(view)!=R::ok||view.value!=map.fpsValue)return 15;
    return 0;
}
