#include "hybrid_launch_policy.hpp"
#include <cstdio>
#include <initializer_list>
using namespace fc4direct;
int main(){
    for(auto r:{HybridRequest::off,HybridRequest::pre,HybridRequest::post,HybridRequest::invalid,HybridRequest::srOnly}) {
        for(unsigned m=0;m<32;++m){
            const auto a=admitHybrid(r,m&1,m&2,m&4,m&8,m&16);
            const auto expected=r==HybridRequest::off?HybridAdmission::off:
                m==15&&r==HybridRequest::pre?HybridAdmission::pre:
                m==15&&r==HybridRequest::post?HybridAdmission::post:
                m==15&&r==HybridRequest::srOnly?HybridAdmission::srOnly:HybridAdmission::refused;
            if(a!=expected)return 1;
        }
    }
    if(menuHybridRequest(1,2,0)!=HybridRequest::srOnly||menuHybridRequest(1,0,0)!=HybridRequest::off||
       menuHybridRequest(1,1,2)!=HybridRequest::post||menuHybridRequest(1,2,1)!=HybridRequest::pre||
       menuHybridRequest(0,2,2)!=HybridRequest::post||menuHybridRequest(4,0,1)!=HybridRequest::pre||
       menuHybridRequest(3,1,2)!=HybridRequest::post||menuHybridRequest(2,2,0)!=HybridRequest::srOnly||
       menuHybridRequest(5,2,2)!=HybridRequest::off||menuHybridRequest(-1,0,1)!=HybridRequest::off||
       menuHybridRequest(0,3,1)!=HybridRequest::invalid)return 1;
    std::puts("Hybrid launch policy: 160 gate cases and menu choices passed.");return 0;
}
