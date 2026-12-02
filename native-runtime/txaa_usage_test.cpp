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
    return 0;
}
