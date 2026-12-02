#include "report.hpp"
#include <sstream>
#include <locale>
#include <string>
#include <cwchar>
namespace fc4native {
namespace {
void target(std::ostream& s,FC4TargetInfo t){
    s<<"{\"width\":"<<t.width<<",\"height\":"<<t.height<<",\"samples\":"<<t.samples<<",\"format\":"<<t.format<<"}";
}
bool digest(const char* s){
    for(unsigned i=0;i<64;++i)if(!((s[i]>='0'&&s[i]<='9')||(s[i]>='a'&&s[i]<='f')))return false;
    return s[64]==0;
}
}
HRESULT writeDiagnosticReport(const wchar_t* path,const FC4FrameEvidence* frames,UINT count,
    UINT created,bool watching,UINT captureState,const FC4ConstantSample* sample,const FC4ShaderStats* stats,const FC4TxaaUsage* txaa) noexcept {
    if(!path||std::wcslen(path)<4||path[1]!=L':'||path[2]!=L'\\'||count>32||(!frames&&count)||
       captureState>FC4ConstantsFailed||(sample&&(!digest(sample->sha256)||captureState!=FC4ConstantsReady))||
       (!sample&&captureState==FC4ConstantsReady))return E_INVALIDARG;
    try{
        std::ostringstream s;s.imbue(std::locale::classic());
        s<<"{\"schema\":1,\"diagnostic_only\":true,\"created_shaders\":"<<created
         <<",\"factory_watching\":"<<(watching?"true":"false")<<",\"frames\":[";
        for(UINT i=0;i<count;++i){
            const auto& f=frames[i];const auto& o=f.temporal;
            if(!digest(o.shaderSha256)||(o.matchKind!=FC4MatchSignature&&o.matchKind!=FC4MatchReflection))return E_INVALIDARG;
            if(i)s<<',';
            s<<"{\"sha256\":\""<<o.shaderSha256<<"\",\"match\":"<<o.matchKind<<",\"constant_bytes\":"<<o.constantBytes<<",\"inputs\":[";
            for(UINT j=0;j<5;++j){if(j)s<<',';target(s,{o.width[j],o.height[j],o.samples[j],o.format[j]});}
            s<<"],\"output\":";target(s,o.output);s<<",\"depth_attachment\":";target(s,o.depth);
            s<<",\"backbuffer\":";target(s,f.backBuffer);s<<'}';
        }
        s<<"],\"constant_state\":"<<captureState<<",\"constant_sample\":";
        if(sample){
            s<<"{\"sha256\":\""<<sample->sha256<<"\",\"hex\":\"";
            constexpr char hex[]="0123456789abcdef";
            for(auto b:sample->bytes)s<<hex[b>>4]<<hex[b&15];
            s<<"\"}";
        }else s<<"null";
        if(stats){
            s<<",\"shader_stats\":{\"signature_created\":"<<stats->signatureCreated
             <<",\"reflection_created\":"<<stats->reflectionCreated<<",\"registry_full\":"<<stats->registryFull<<",\"hashed\":"<<stats->hashed
             <<",\"binds_immediate\":"<<stats->bindsImmediate<<",\"binds_other\":"<<stats->bindsOther
             <<",\"binds_selected\":"<<stats->bindsSelected<<",\"binds_matched\":"<<stats->bindsMatched
             <<",\"draws_immediate\":"<<stats->drawsImmediate<<",\"draws_other\":"<<stats->drawsOther
             <<",\"draws_selected\":"<<stats->drawsSelected<<",\"draws_candidate\":"<<stats->drawsCandidate
             <<",\"shader_changed\":"<<stats->shaderChanged<<",\"observations\":"<<stats->observations
             <<",\"inventory_count\":"<<stats->inventoryCount<<",\"inventory_dropped\":"<<stats->inventoryDropped<<'}';
        }
        if(txaa){
            s<<",\"txaa_usage\":{\"binding_budget\":"<<txaa->bindingBudget
             <<",\"binding_episodes\":"<<txaa->bindingEpisodes<<",\"registry_dropped\":"<<txaa->registryDropped<<",\"modes\":[";
            for(unsigned i=0;i<12;++i){
                if(i)s<<',';
                const auto& m=txaa->modes[i];
                s<<"{\"mode\":"<<i<<",\"created\":"<<m.created<<",\"bindings\":"<<m.bindings<<",\"draw_episodes\":"<<m.drawEpisodes<<'}';
            }
            s<<"]}";
        }
        s<<"}\n";const std::string json=s.str();
        if(json.size()>65536)return E_FAIL;
        HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
        DWORD written=0;const auto size=static_cast<DWORD>(json.size());
        const BOOL ok=WriteFile(f,json.data(),size,&written,nullptr);
        const DWORD err=ok?ERROR_WRITE_FAULT:GetLastError();
        CloseHandle(f);
        if(!ok||written!=size){DeleteFileW(path);return HRESULT_FROM_WIN32(err);}
        return S_OK;
    }catch(...){return E_FAIL;}
}
}
