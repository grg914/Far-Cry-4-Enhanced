#include "txaa_evidence.hpp"
#include <cassert>
#include <iostream>
using namespace fc4;
int main(){using R=TxaaRole;using E=TxaaEvidence;
for(unsigned i=0;i<12;i++){auto m=txaaMode(i,true);assert(m.known);assert(m.differenceDiagnostic==(i>=8));if(i>=6)assert(m.samples==(i%2?4:2));}
assert(!txaaMode(12,true).known&&!txaaMode(10,false).known);
assert(txaaMode(4,true).t1==R::depth_candidate&&txaaMode(5,true).t1==R::motion_candidate);
assert(txaaMode(8,true).t1==R::depth_candidate&&txaaMode(10,true).t1==R::motion_candidate);
ObservedView dst{2560,1440,1,true},color{2560,1440,2,true},motion=dst,hist=dst;
assert(checkTxaaViews(10,true,dst,color,motion,hist)==E::matching_candidates);
assert(checkTxaaViews(11,true,dst,color,motion,hist)==E::missing_or_incompatible_views);
assert(checkTxaaViews(10,false,dst,color,motion,hist)==E::unknown_build_or_mode);
assert(checkTxaaViews(10,true,dst,color,motion,{})==E::missing_or_incompatible_views);
color.width=1920;assert(checkTxaaViews(10,true,dst,color,motion,hist)==E::missing_or_incompatible_views);
std::cout<<"PASS: exact-build TXAA mode evidence; candidate classification only, no activation.\n";
}
