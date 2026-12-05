#include "cpu_affinity.hpp"
#include <cstdio>
using namespace fc4native;
#define CHECK(x) do{if(!(x)){std::fprintf(stderr,"line %d: %s\n",__LINE__,#x);return 1;}}while(0)
int main(){
    CpuTopology t{};t.count=8;t.original=0xffff;
    for(unsigned i=0;i<8;++i)t.cores[i]=DWORD_PTR(3)<<(2*i);
    DWORD_PTR mask=0;
    CHECK(affinityPlan(t,CpuProfile::native,mask)&&mask==0xffff);
    CHECK(affinityPlan(t,CpuProfile::physical,mask)&&mask==0x5555);
    CHECK(affinityPlan(t,CpuProfile::legacy4,mask)&&mask==0x55);
    CHECK(affinityPlan(t,CpuProfile::legacy4SkipCpu0,mask)&&mask==0x154);
    // Nonadjacent siblings, non-even IDs and preexisting external restrictions.
    for(unsigned i=0;i<8;++i)t.cores[i]=(DWORD_PTR(1)<<i)|(DWORD_PTR(1)<<(i+8));
    CHECK(affinityPlan(t,CpuProfile::legacy4,mask)&&mask==0xf);
    t.original=0xff00;
    CHECK(affinityPlan(t,CpuProfile::physical,mask)&&mask==0xff00);
    CHECK(affinityPlan(t,CpuProfile::legacy4SkipCpu0,mask)&&mask==0x1e00);
    t.original=0x300;mask=123;
    CHECK(!affinityPlan(t,CpuProfile::legacy4,mask)&&mask==123);
    t.cores[1]=t.cores[0];CHECK(!affinityPlan(t,CpuProfile::native,mask));
    CpuTopology real{};
    if(queryCpuTopology(real)){
        CHECK(affinityPlan(real,CpuProfile::native,mask)&&mask==real.original);
        CpuAffinitySession session;
        CHECK(session.begin());CHECK(session.select(CpuProfile::native));CHECK(session.restore());
        // Do not restrict runner affinity or claim game FPS gain.
    }else std::puts("Host topology unsupported; synthetic tests only.");
    std::puts("PASS: affinity plans, actual topology read and native no-op restore when supported.");
}
