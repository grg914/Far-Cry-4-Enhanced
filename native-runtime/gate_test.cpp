#include "gate.hpp"
int main() {
    fc4native::Gate gate;
    if (gate.take()) return 1;
    gate.bind(true); gate.bind(false);
    if (gate.take() || gate.remaining()!=32) return 2;
    for (unsigned i=0;i<32;++i) {
        gate.bind(true);
        if (!gate.take() || gate.take()) return 3;
    }
    gate.bind(true);
    if(gate.take()||gate.remaining()!=0)return 4;
    fc4native::Gate diverse;
    char digest[65];for(unsigned i=0;i<64;++i)digest[i]='a';digest[64]=0;
    for(unsigned i=0;i<4;++i){diverse.bind(true);if(!diverse.allowsDiverse(digest,false)||!diverse.takeDiverse(digest,false))return 5;}
    diverse.bind(true);if(diverse.allowsDiverse(digest,false)||diverse.takeDiverse(digest,false)||diverse.remaining()!=28)return 6;
    for(unsigned i=0;i<20;++i){digest[0]=char('b'+i%5);digest[1]=char('0'+i/5);diverse.bind(true);if(!diverse.takeDiverse(digest,false))return 7;}
    diverse.bind(true);digest[0]='f';digest[1]='f';
    if(diverse.allowsDiverse(digest,false)||diverse.takeDiverse(digest,false)||diverse.remaining()!=8)return 8;
    for(unsigned i=0;i<8;++i){diverse.bind(true);if(!diverse.allowsDiverse(digest,true)||!diverse.takeDiverse(digest,true))return 9;}
    diverse.bind(true);if(diverse.takeDiverse(digest,true)||diverse.remaining())return 10;
    return 0;
}
