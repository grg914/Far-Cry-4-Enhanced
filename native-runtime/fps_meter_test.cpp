#include "fps_meter.hpp"
#include <cmath>
int main(){
    fc4native::FpsMeter m;
    if(m.tick(1000,1000)||m.fps()!=0)return 1;
    for(int i=1;i<30;++i)if(m.tick(1000+i*16,1000))return 2;
    if(!m.tick(1500,1000)||std::abs(m.fps()-60)>1e-9||std::abs(m.ms()-1000./60)>1e-9)return 3;
    if(m.tick(5000,1000)||m.fps()!=0)return 4;
    if(m.tick(4999,1000)||m.fps()!=0)return 5;
    m.reset();if(m.fps()!=0||m.ms()!=0)return 6;
    fc4native::PresentIntervals p;
    p.tick(100,1000);p.tick(116,1000);p.tick(4116,1000);
    if(p.count()!=2||p.at(0)!=16||p.at(1)!=4000||p.frequency()!=1000)return 7;
    p.discontinuity();p.tick(5000,1000);p.tick(5010,1000);
    if(p.breaks()!=1||p.count()!=3||p.at(2)!=10)return 8;
    p.tick(5000,1000);p.tick(5010,2000);
    if(p.breaks()!=3||p.count()!=3||p.frequency()!=1000)return 9;
    p.reset();for(int i=1;i<=4100;++i)p.tick(i,1000);
    if(p.count()!=4096||p.dropped()!=3||p.at(4095)!=1||p.at(4096)!=0)return 10;
    p.reset();if(p.count()||p.dropped()||p.breaks()||p.frequency())return 11;
    m.tick(100,1000);
    if(!m.tick(600,1000)||m.fps()!=2)return 12;
    if(m.tick(700,2000)||m.fps()!=0)return 13;
    if(!m.tick(1700,2000)||m.fps()!=2)return 14;
    if(m.tick(1800,0)||m.fps()!=0)return 15;
    constexpr std::int64_t large=0x7fffffffffffffffll;
    if(m.tick(1,large)||m.tick(2,large)||m.fps()!=0)return 16;
}
