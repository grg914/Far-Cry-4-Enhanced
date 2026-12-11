#include "deferred_native_activation.hpp"
#include "private_terminal_passthrough.hpp"
#include "native_geometry_warmup.hpp"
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
    // At 125 FPS a 16ms quantized clock duplicates consecutive times.
    // The same sequence with a 1ms monotonic clock reaches the real 30s gate.
    DeferredNativeActivation coarse,fine;
    for(unsigned i=0;i<=3750;++i){
        require(!coarse.sample((i*8/16)*16,true,0,false));
        require(fine.sample(i*8,true,0,false)==(i==3750));
    }
    fc4native::DeferredActivationCensus census;
    require(!census.observe(0,true,true,0,false,0));
    require(!census.observe(0,true,false,9,false,0));
    require(!census.observe(100,false,false,12,true,0));
    require(census.observe(5000,true,true,8,false,250));
    require(census.seq==1&&census.n==4&&census.ok==2&&census.unsafe==1&&census.miss==1&&
        census.burst==2&&census.busy==1&&census.dup==1&&census.maxCreate==12&&
        census.bestMs==250&&census.maxGap==5000&&census.ms==5000);
    for(unsigned i=2;i<=32;++i)require(census.observe(i*5000,true,true,0,false,0));
    require(!census.observe(165000,true,true,0,false,0)&&census.seq==32);
    fc4native::PrivateTerminalPassthrough terminal;
    require(!terminal.bypass());
    require(!terminal.latchAfterBoundary(false,true,true));
    require(!terminal.latchAfterBoundary(true,false,true));
    require(!terminal.latchAfterBoundary(true,true,false));
    fc4native::NativeGeometryWarmup warmup;
    warmup.presentPrototype(true,false,false);
    require(warmup.armed());
    warmup.noteExperimentalSubmission(true);
    warmup.presentPrototype(true,false,false,true);
    require(warmup.prototypeCooldown()==8&&!warmup.experimentalFailed());
    require(!terminal.latchAfterBoundary(true,warmup.experimentalFailed(),true));
    for(unsigned i=0;i<8;++i)warmup.presentPrototype(true,false,false);
    require(warmup.armed());
    warmup.noteExperimentalSubmission(true);
    warmup.notePrototypeComposeAttempt();
    warmup.presentPrototype(true,false,false,true);
    require(warmup.experimentalFailed()&&warmup.prototypeCooldown()==0);
    require(terminal.latchAfterBoundary(true,warmup.experimentalFailed(),true));
    // Resize's existing warmup reset does not reopen the terminal latch.
    warmup.reset();
    require(terminal.bypass());
    unsigned nativeCalls=0,privateCalls=0;
    for(unsigned i=0;i<12000;++i){
        if(!terminal.bypass())++privateCalls;
        ++nativeCalls;
        require(!terminal.latchAfterBoundary(true,false,true));
    }
    require(nativeCalls==12000&&privateCalls==0&&terminal.bypass());
    require(!terminal.latchAfterBoundary(true,true,true));
    terminal.resetQuiescent();
    require(!terminal.bypass());
    // Model an entrant whose native call spans terminal publication.
    // Mandatory scope cleanup remains intact; optional observation stops.
    for(unsigned mode=0;mode<2;++mode){
        const bool terminalDuringCall=mode!=0;
        fc4native::PrivateTerminalPassthrough inFlight;
        unsigned forwards=0,cleanup=0,observations=0;
        require(!inFlight.bypass());
        ++forwards;
        if(terminalDuringCall)require(inFlight.latchAfterBoundary(true,true,true));
        ++cleanup;
        if(!inFlight.bypass())++observations;
        require(forwards==1&&cleanup==1&&observations==unsigned(!terminalDuringCall));
        require(inFlight.bypass()==terminalDuringCall);
    }
    std::puts("deferred_native_activation: all fixtures passed");
}
