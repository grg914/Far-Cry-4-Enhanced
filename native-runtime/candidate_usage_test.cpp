#include "candidate_usage.hpp"
using namespace fc4native;
int main(){
    for(unsigned i=0;i<candidateDigests.size();++i){
        if(candidateIndexFromDigest(candidateDigests[i])!=static_cast<int>(i))return 1;
        if(i&&candidateDigests[i-1]>=candidateDigests[i])return 2;
    }
    if(candidateIndexFromDigest("")!=-1||candidateIndexFromDigest("abc")!=-1)return 3;
    CandidateUsage u;const int last=static_cast<int>(candidateDigests.size()-1);
    u.bind(last);u.draw(true);u.draw(true);
    if(u.binds(last)!=1||u.draws(last)!=1)return 4;
    u.bind(1);u.bind(-1);u.draw(true);if(u.draws(1))return 5;
    while(u.canBind())u.bind(-1);
    u.bind(last);u.draw(true);
    if(u.episodes()!=CandidateUsage::budget||u.binds(last)!=1||u.draws(last)!=1)return 6;
    return 0;
}
