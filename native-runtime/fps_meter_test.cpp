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
}
