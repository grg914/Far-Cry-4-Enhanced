#include "deferred_native_activation.hpp"
#include <cstdlib>
#include <cstdio>
using fc4native::DeferredNativeActivation;
static void require(bool v){if(!v)std::abort();}
int main(){
    DeferredNativeActivation g;
    for(unsigned i=0;i<300;++i)require(!g.sample(i*100,true,0,false));
    require(g.sample(30000,true,0,false));
    require(g.consumed());require(!g.sample(30100,true,0,false));
    g.interrupt();require(!g.sample(60000,true,0,false));
    for(unsigned reason=0;reason<5;++reason){
        DeferredNativeActivation x;
        for(unsigned i=0;i<300;++i)require(!x.sample(i*100,true,0,false));
        if(reason==0)require(!x.sample(30000,false,0,false));
        if(reason==1)require(!x.sample(30000,true,9,false));
        if(reason==2)require(!x.sample(30000,true,0,true));
        if(reason==3)require(!x.sample(30200,true,0,false));
        if(reason==4)require(!x.sample(29900,true,0,false));
        const unsigned restart=30500;
        for(unsigned i=0;i<300;++i)require(!x.sample(restart+i*100,true,0,false));
        require(x.sample(restart+30000,true,0,false));
    }
    DeferredNativeActivation race;
    for(unsigned i=0;i<=300;++i)require(race.sample(i*100,true,0,false)==(i==300));
    race.restartUnclaimed();
    require(!race.consumed());
    for(unsigned i=0;i<=300;++i)require(race.sample(30100+i*100,true,0,false)==(i==300));
    DeferredNativeActivation slow;
    for(unsigned i=0;i<120;++i)require(!slow.sample(i*250,true,8,false));
    require(slow.sample(30000,true,8,false));
    // Isolated safe missing witness does not extend the exact-witness gap
    // and cannot itself activate. Eight consecutive fresh samples required.
    DeferredNativeActivation sparse;
    for(unsigned i=0;i<300;++i){
        if(i%20==19)require(!sparse.missSafeWitness(i*100,0,false));
        else require(!sparse.sample(i*100,true,0,false));
    }
    for(unsigned i=300;i<=307;++i)require(sparse.sample(i*100,true,0,false)==(i==307));
    for(unsigned cause=0;cause<4;++cause){
        DeferredNativeActivation blocked;
        for(unsigned i=0;i<300;++i)require(!blocked.sample(i*100,true,0,false));
        if(cause==0){require(!blocked.missSafeWitness(30000,0,false));require(!blocked.missSafeWitness(30200,0,false));}
        if(cause==1)require(!blocked.missSafeWitness(30000,9,false));
        if(cause==2)require(!blocked.missSafeWitness(30000,0,true));
        if(cause==3)require(!blocked.sample(30000,false,0,false));
        for(unsigned i=0;i<=300;++i)require(blocked.sample(30500+i*100,true,0,false)==(i==300));
    }
    DeferredNativeActivation noWitness;
    for(unsigned i=0;i<500;++i)require(!noWitness.missSafeWitness(i*100,0,false));
    require(!noWitness.sample(50000,true,0,false));
    std::puts("deferred_native_activation: all fixtures passed");
}
