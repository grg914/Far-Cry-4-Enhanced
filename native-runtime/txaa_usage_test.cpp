#include "txaa_usage.hpp"
using namespace fc4native;
int main(){
    for(unsigned i=0;i<12;++i)if(txaaModeFromDigest(txaaDigests[i])!=static_cast<int>(i))return 1;
    if(txaaModeFromDigest("")!=-1||txaaModeFromDigest("abc")!=-1)return 2;
    TxaaUsage u;
    u.bind(5);if(!u.pending()||u.binds(5)!=1)return 3;
    u.draw(false);u.draw(true);if(u.draws(5)||u.pending())return 4;
    u.bind(5);u.bind(10);u.draw(true);u.draw(true);
    if(u.binds(5)!=2||u.draws(5)||u.binds(10)!=1||u.draws(10)!=1)return 5;
    u.bind(11);u.cancel();u.draw(true);if(u.draws(11))return 6;
    while(u.canBind())u.bind(-1);
    u.bind(8);u.draw(true);
    if(u.episodes()!=TxaaUsage::budget||u.binds(8)||u.draws(8))return 7;
    TxaaStackBudget stackBudget;
    for(unsigned i=0;i<100;++i)if(stackBudget.take(0)!=(i<2))return 18;
    if(stackBudget.take(3)||stackBudget.take(12))return 19;
    if(!stackBudget.take(4)||!stackBudget.take(7)||stackBudget.take(6))return 20;
    for(unsigned mode=8;mode<12;++mode)if(!stackBudget.take(mode))return 21;
    if(stackBudget.take(10))return 22;
    TxaaGameplayGate marker;
    if(marker.armed()||!marker.pollDue())return 14;
    for(unsigned i=0;i<29;++i)if(marker.pollDue())return 15;
    if(!marker.pollDue())return 16;
    marker.arm();
    if(!marker.armed()||marker.pollDue())return 17;
    TxaaCoverageSchedule coverage;
    unsigned snapshots=0;
    for(unsigned i=1;i<=15000;++i){
        const bool expected=i==1||i==30||i==120||i==600||i==1800||i==3600||i==7200||i==14400;
        if(coverage.tick()!=expected)return 8;
        if(expected)++snapshots;
    }
    if(snapshots!=8||coverage.presents()!=14400)return 9;
    // Even after all eight startup checkpoints, following a replacement
    // chain starts its own schedule; never revive an earlier epoch.
    for(unsigned epoch=1;epoch<=4;++epoch){
        if(!coverage.tick(epoch)||coverage.presents()!=1)return 10;
        for(unsigned i=2;i<=30;++i)if(coverage.tick(epoch)!=(i==30))return 11;
        if(coverage.tick(epoch-1))return 12;
    }
    if(coverage.tick(5))return 13;
    return 0;
}
