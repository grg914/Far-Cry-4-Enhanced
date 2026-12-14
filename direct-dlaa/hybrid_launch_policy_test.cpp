#include "hybrid_launch_policy.hpp"
#include <cstdio>
#include <initializer_list>
using namespace fc4direct;
int main(){
    for(auto r:{HybridRequest::off,HybridRequest::pre,HybridRequest::post,HybridRequest::invalid}) {
        for(unsigned m=0;m<32;++m){
            const auto a=admitHybrid(r,m&1,m&2,m&4,m&8,m&16);
            const auto expected=r==HybridRequest::off?HybridAdmission::off:
                m==15&&r==HybridRequest::pre?HybridAdmission::pre:
                m==15&&r==HybridRequest::post?HybridAdmission::post:HybridAdmission::refused;
            if(a!=expected)return 1;
        }
    }
    std::puts("Hybrid launch policy: 128 cases passed.");return 0;
}
