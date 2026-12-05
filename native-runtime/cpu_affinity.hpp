#pragma once
// Single-group x64 process affinity: opt-in only; no startup/DllMain call.
#include <windows.h>
#include <array>
#include <cstdint>
#include <vector>
#include <algorithm>
#include <cstddef>
namespace fc4native {
enum class CpuProfile { native, physical, legacy4, legacy4SkipCpu0 };
struct CpuTopology {
    std::array<DWORD_PTR,64> cores{};
    unsigned count{};
    DWORD_PTR original{};
};
inline DWORD_PTR lowestCpu(DWORD_PTR x) noexcept {return x & (DWORD_PTR(0)-x);}
inline bool affinityPlan(const CpuTopology& t,CpuProfile profile,DWORD_PTR& mask) noexcept {
    if(!t.original||!t.count||t.count>t.cores.size())return false;
    DWORD_PTR seen=0;
    std::array<DWORD_PTR,64> chosen{};unsigned count=0;
    for(unsigned i=0;i<t.count;++i){
        if(!t.cores[i]||(seen&t.cores[i]))return false;
        seen|=t.cores[i];
        auto available=t.cores[i]&t.original;
        // Exclude the physical core containing logical CPU0 for alternate profile.
        if(profile==CpuProfile::legacy4SkipCpu0&&(t.cores[i]&1))continue;
        if(available)chosen[count++]=lowestCpu(available);
    }
    if(t.original&~seen)return false;
    std::sort(chosen.begin(),chosen.begin()+count);
    DWORD_PTR proposed=0;
    if(profile==CpuProfile::native)proposed=t.original;
    else if(profile==CpuProfile::physical){
        for(unsigned i=0;i<count;++i)proposed|=chosen[i];
    }else if(profile==CpuProfile::legacy4||profile==CpuProfile::legacy4SkipCpu0){
        if(count<4)return false;
        for(unsigned i=0;i<4;++i)proposed|=chosen[i];
    }else return false;
    if(!proposed||(proposed&~t.original))return false;
    mask=proposed;return true;
}
inline bool queryCpuTopology(CpuTopology& out) {
    // Deliberately refuse multi-group/hybrid scheduling. No guessed CPU pairs.
    if(GetActiveProcessorGroupCount()!=1)return false;
    DWORD_PTR process=0,system=0;
    if(!GetProcessAffinityMask(GetCurrentProcess(),&process,&system)||!process||(process&~system))return false;
    DWORD size=0;
    if(GetLogicalProcessorInformationEx(RelationProcessorCore,nullptr,&size)||
       GetLastError()!=ERROR_INSUFFICIENT_BUFFER||!size||size>1024*1024)return false;
    std::vector<std::uint64_t> storage((size+7)/8);
    if(!GetLogicalProcessorInformationEx(RelationProcessorCore,
        reinterpret_cast<PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX>(storage.data()),&size))return false;
    CpuTopology t{};t.original=process;DWORD pos=0;
    int efficiency=-1;
    const auto* bytes=reinterpret_cast<const unsigned char*>(storage.data());
    while(pos<size){
        constexpr auto minimum=offsetof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX,Processor)+
            offsetof(PROCESSOR_RELATIONSHIP,GroupMask)+sizeof(GROUP_AFFINITY);
        if(size-pos<minimum)return false;
        const auto* p=reinterpret_cast<const SYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX*>(bytes+pos);
        if(p->Size<minimum||p->Size>size-pos||p->Relationship!=RelationProcessorCore||
           p->Processor.GroupCount!=1||p->Processor.GroupMask[0].Group!=0||
           t.count>=t.cores.size())return false;
        const int cls=p->Processor.EfficiencyClass;
        if(efficiency>=0&&cls!=efficiency)return false;
        efficiency=cls;
        t.cores[t.count++]=p->Processor.GroupMask[0].Mask;
        pos+=p->Size;
    }
    DWORD_PTR check=0;if(!affinityPlan(t,CpuProfile::native,check))return false;
    out=t;return true;
}
// Apply only on explicit selection at a verified safe boundary. Preserve the
// initial process mask, never widen it, refuse to overwrite an external change.
class CpuAffinitySession {
    CpuTopology topology_{};
    DWORD_PTR applied_{};
public:
    bool begin(){
        if(applied_)return false;
        CpuTopology t{};if(!queryCpuTopology(t))return false;
        topology_=t;applied_=t.original;return true;
    }
    bool select(CpuProfile profile) noexcept {
        if(!applied_)return false;
        DWORD_PTR current=0,system=0,desired=0;
        if(!GetProcessAffinityMask(GetCurrentProcess(),&current,&system)||current!=applied_||
           !affinityPlan(topology_,profile,desired)||(desired&~system))return false;
        if(desired!=current&&!SetProcessAffinityMask(GetCurrentProcess(),desired))return false;
        applied_=desired;return true;
    }
    bool restore() noexcept {
        if(!applied_)return true;
        if(!select(CpuProfile::native))return false;
        applied_=0;topology_={};return true;
    }
    CpuAffinitySession()=default;
    CpuAffinitySession(const CpuAffinitySession&)=delete;
    CpuAffinitySession& operator=(const CpuAffinitySession&)=delete;
    // Explicit restore with error reporting is required before release.
};
}
