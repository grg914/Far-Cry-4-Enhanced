#include "fps_menu_session.hpp"
using Session=fc4native::FpsMenuSession;
using R=Session::Result;
struct Fake {std::uint64_t revision{1};std::uint32_t mode{};unsigned reads{},compares{},writes{};bool failRead{},failWrite{},aba{},badReply{};};
static bool read(void* p,Session::Snapshot& snap) noexcept {
    auto& f=*static_cast<Fake*>(p);++f.reads;
    if(f.failRead)return false;
    snap={f.revision,f.mode};return true;
}
static R request(void* p,std::uint64_t revision,std::uint32_t mode,Session::Snapshot& snap) noexcept {
    auto& f=*static_cast<Fake*>(p);++f.compares;
    if(f.aba){f.revision+=2;f.aba=false;} // external A->B->A
    if(f.revision!=revision)return R::stale;
    if(f.failWrite)return R::backendFailure;
    if(f.mode!=mode){++f.writes;++f.revision;f.mode=mode;}
    snap={f.revision,f.badReply?2u:f.mode};return R::ok;
}
int main(){
    Fake f;Session s;Session::View view{};
    Session::Backend backend{&f,read,request};
    Session::Mapping map{4294967295u,17,4294967295u};
    if(s.apply("1;1,")!=R::closed||s.view(view)!=R::closed||
       s.open({1,7,7},backend)!=R::invalid||f.reads)return 1;
    f.mode=2;
    if(s.open(map,backend)!=R::unsupported||f.writes)return 2;
    f.mode=0;f.failRead=true;
    if(s.open(map,backend)!=R::backendFailure)return 3;
    f.failRead=false;
    if(s.open(map,backend)!=R::ok||s.open(map,backend)!=R::busy||
       s.view(view)!=R::ok||view.value!=17||view.index!=map.index||view.dirty)return 4;
    if(s.change(1,17)!=R::invalid||s.change(map.index,2)!=R::invalid||
       s.change(map.index,map.fpsValue)!=R::ok||s.view(view)!=R::ok||!view.dirty||f.writes)return 5;
    for(auto bad:{"","4294967295;17,","4294967295;4294967295","4294967295;4294967295,1;1,",
                  "4294967296;4294967295,","4294967295;4294967296,","4294967295;+4294967295,",
                  "4294967295; 4294967295,","4294967295;4294967295,,","4294967295;04294967295,"})
        if(s.apply(bad)!=R::invalid)return 6;
    if(f.compares||f.writes)return 7;
    if(s.resetToInitial()!=R::ok||s.apply("4294967295;17,")!=R::ok||f.writes||f.compares!=1)return 8;
    if(s.change(map.index,map.fpsValue)!=R::ok)return 9;
    f.aba=true;
    if(s.apply("4294967295;4294967295,")!=R::stale||f.writes||s.view(view)!=R::ok||!view.dirty)return 10;
    s.close();
    if(s.open(map,backend)!=R::ok||s.change(map.index,map.fpsValue)!=R::ok)return 11;
    f.failWrite=true;
    if(s.apply("4294967295;4294967295,")!=R::backendFailure||f.writes||s.view(view)!=R::ok||!view.dirty)return 12;
    f.failWrite=false;
    if(s.apply("4294967295;4294967295,")!=R::ok||f.writes!=1||f.mode!=1||s.view(view)!=R::ok||view.dirty)return 13;
    Session::Snapshot accepted{777,88};
    if(s.apply("4294967295;17,",&accepted)!=R::invalid||accepted.revision!=777||accepted.mode!=88)return 18;
    if(s.apply("4294967295;4294967295,",&accepted)!=R::ok||f.writes!=1||
       accepted.revision!=f.revision||accepted.mode!=1)return 14;
    ++f.revision; // same mode, new runtime lifetime
    if(s.apply("4294967295;4294967295,")!=R::stale||f.writes!=1)return 15;
    if(s.change(map.index,17)!=R::ok)return 16;
    s.close();
    if(f.mode!=1||f.writes!=1||s.apply("4294967295;17,")!=R::closed||
       s.open(map,backend)!=R::ok||s.view(view)!=R::ok||view.value!=map.fpsValue)return 17;
    f.badReply=true;
    if(s.apply("4294967295;4294967295,")!=R::backendFailure||s.view(view)!=R::closed)return 19;
    return 0;
}
