#include "report.hpp"
#include <sstream>
#include <locale>
#include <string>
#include <string_view>
#include <cwchar>
#include <cmath>
#include <iomanip>
#include <limits>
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
    UINT created,bool watching,UINT captureState,const FC4ConstantSample* sample,const FC4ShaderStats* stats,const FC4TxaaUsage* txaa,const FC4CandidateUsage* candidates) noexcept {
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
            s<<",\"backbuffer\":";target(s,f.backBuffer);
            if(o.passGeometryKnown){
                if(o.sampledDepthSlot < -2||o.sampledDepthSlot>=128||o.viewportCount>16||o.renderTargetCount>8||
                   (o.viewportValid&&o.viewportCount!=1))return E_INVALIDARG;
                s<<",\"pass_geometry\":{\"sampled_depth_slot\":"<<o.sampledDepthSlot<<",\"sampled_depth\":";
                target(s,o.sampledDepth);
                s<<",\"render_target_count\":"<<o.renderTargetCount<<",\"viewport_count\":"<<o.viewportCount<<",\"viewport\":";
                if(o.viewportValid){
                    s<<'['<<std::setprecision(std::numeric_limits<float>::max_digits10);
                    for(unsigned j=0;j<6;++j){if(!std::isfinite(o.viewport[j]))return E_INVALIDARG;if(j)s<<',';s<<o.viewport[j];}
                    s<<']';
                }else s<<"null";
                s<<'}';
            }
            if(o.drawKind!=FC4DrawUnknown){
                if(o.drawKind>FC4DrawIndexedInstanced||(o.drawKind<=FC4DrawIndexed&&o.instanceCount!=1))return E_INVALIDARG;
                s<<",\"draw\":{\"kind\":"<<o.drawKind<<",\"elements\":"<<o.elementCount<<",\"instances\":"<<o.instanceCount<<'}';
            }
            s<<'}';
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
             <<",\"inventory_count\":"<<stats->inventoryCount<<",\"inventory_dropped\":"<<stats->inventoryDropped
             <<",\"draw_instanced_selected\":"<<stats->drawInstancedSelected
             <<",\"draw_indexed_instanced_selected\":"<<stats->drawIndexedInstancedSelected<<'}';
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
        if(candidates){
            if(candidates->count>128||!candidates->bindingBudget||candidates->bindingEpisodes>candidates->bindingBudget)return E_INVALIDARG;
            s<<",\"candidate_usage\":{\"binding_budget\":"<<candidates->bindingBudget
             <<",\"binding_episodes\":"<<candidates->bindingEpisodes<<",\"registry_dropped\":"<<candidates->registryDropped<<",\"rows\":[";
            UINT64 total=0;
            for(unsigned i=0;i<candidates->count;++i){
                const auto& m=candidates->rows[i];
                if(!digest(m.sha256)||!m.created||m.drawEpisodes>m.bindings||
                   (i&&std::string_view(candidates->rows[i-1].sha256)>=std::string_view(m.sha256)))return E_INVALIDARG;
                total+=m.bindings;if(i)s<<',';
                s<<"{\"sha256\":\""<<m.sha256<<"\",\"created\":"<<m.created<<",\"bindings\":"<<m.bindings<<",\"draw_episodes\":"<<m.drawEpisodes<<'}';
            }
            if(total>candidates->bindingEpisodes)return E_INVALIDARG;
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
