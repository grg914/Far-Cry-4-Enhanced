#pragma once
#include "game_build_guard.hpp"
#include "txaa_usage.hpp"
#include "sampled_view.hpp"
#include <cstdint>
#include <cstdio>

namespace fc4native {
// Only executable image PCs within the supplied module. No raw addresses.
inline std::uint32_t traceImageRva(HMODULE module,const void* address) noexcept {
    if(!module||!address)return 0;
    MEMORY_BASIC_INFORMATION info{};
    if(VirtualQuery(address,&info,sizeof(info))!=sizeof(info)||info.AllocationBase!=module||
       info.Type!=MEM_IMAGE||info.State!=MEM_COMMIT||(info.Protect&PAGE_GUARD))return 0;
    const auto p=info.Protect&0xff;
    if(p!=PAGE_EXECUTE&&p!=PAGE_EXECUTE_READ&&p!=PAGE_EXECUTE_READWRITE&&p!=PAGE_EXECUTE_WRITECOPY)return 0;
    const auto base=reinterpret_cast<std::uintptr_t>(module),pc=reinterpret_cast<std::uintptr_t>(address);
    return pc>base&&pc-base<=0xffffffffull?static_cast<std::uint32_t>(pc-base):0;
}
// Startup initializes under exclusive host ownership. Bind/draw calls are
// confined to the existing selected diagnostic render owner. No new detours,
// function-pointer calls, stack argument reads, shader bytes or GPU operations.
class TxaaCallTrace {
    HANDLE file_=INVALID_HANDLE_VALUE,coverage_=INVALID_HANDLE_VALUE,views_=INVALID_HANDLE_VALUE;
    HMODULE engine_{},txaa_{};
    unsigned samples_{},binds_{},matched_{},checked_{},mismatches_{};
    std::array<unsigned,12> modeDraws_{};
    TxaaCoverageSchedule schedule_{};
    TxaaStackBudget stackBudget_{};
    TxaaGameplayGate gameplay_{};
    wchar_t gameplayPath_[1024]{};
    static bool exactModule(HMODULE module,const char* sha) noexcept {
        if(!module)return false;
        wchar_t path[32768]{};
        const DWORD n=GetModuleFileNameW(module,path,static_cast<DWORD>(std::size(path)));
        return n&&n<std::size(path)&&fileMatchesSha256(path,sha);
    }
    void closeStack() noexcept {
        if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
    }
    bool write(const char* row,DWORD length) noexcept {
        DWORD written=0;
        if(!WriteFile(file_,row,length,&written,nullptr)||written!=length){closeStack();return false;}
        return true;
    }
    static FC4TargetInfo describeTarget(ID3D11RenderTargetView* view) noexcept {
        if(!view)return {};
        D3D11_RENDER_TARGET_VIEW_DESC v{};view->GetDesc(&v);
        if(v.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2DMS&&
           (v.ViewDimension!=D3D11_RTV_DIMENSION_TEXTURE2D||v.Texture2D.MipSlice!=0))return {};
        Microsoft::WRL::ComPtr<ID3D11Resource> resource;view->GetResource(resource.GetAddressOf());
        Microsoft::WRL::ComPtr<ID3D11Texture2D> texture;
        if(!resource||FAILED(resource.As(&texture)))return {};
        D3D11_TEXTURE2D_DESC d{};texture->GetDesc(&d);
        if(d.ArraySize!=1||!d.SampleDesc.Count||
           (v.ViewDimension==D3D11_RTV_DIMENSION_TEXTURE2DMS?d.SampleDesc.Count<=1:d.SampleDesc.Count!=1))return {};
        return {d.Width,d.Height,d.SampleDesc.Count,static_cast<UINT>(v.Format)};
    }
    // Called only after a bounded stack sample is successfully serialized.
    // Descriptor metadata, no resource retention, GPU readback or pipeline mutation.
    void recordViews(ID3D11DeviceContext* c,unsigned mode,std::uint64_t ordinal,unsigned epoch) noexcept {
        if(views_==INVALID_HANDLE_VALUE||!c)return;
        ID3D11ShaderResourceView* raw[3]{};
        c->PSGetShaderResources(0,3,raw);
        std::array<FC4TargetInfo,4> desc{};
        for(unsigned i=0;i<3;++i){
            Microsoft::WRL::ComPtr<ID3D11ShaderResourceView> view;view.Attach(raw[i]);
            desc[i]=describeSampledView(view.Get());
        }
        Microsoft::WRL::ComPtr<ID3D11RenderTargetView> target;
        c->OMGetRenderTargets(1,target.GetAddressOf(),nullptr);
        desc[3]=describeTarget(target.Get());
        char row[512]{};
        int bytes=std::snprintf(row,sizeof(row),"%u,%u,%llu,%lu,%lu,%u",samples_,mode,
            static_cast<unsigned long long>(ordinal),GetCurrentProcessId(),GetCurrentThreadId(),epoch);
        for(const auto& q:desc){
            if(bytes<=0||bytes>=static_cast<int>(sizeof(row)))break;
            const int n=std::snprintf(row+bytes,sizeof(row)-bytes,",%u,%u,%u,%u",q.width,q.height,q.samples,q.format);
            if(n<=0){bytes=-1;break;}
            bytes+=n;
        }
        DWORD written=0;
        if(bytes>0&&bytes<static_cast<int>(sizeof(row))-1){
            row[bytes++]='\n';
            if(WriteFile(views_,row,static_cast<DWORD>(bytes),&written,nullptr)&&written==static_cast<DWORD>(bytes))return;
        }
        CloseHandle(views_);views_=INVALID_HANDLE_VALUE;
    }
public:
    static constexpr unsigned maxSamples=TxaaStackBudget::maxSamples,maxBinds=1000000;
    bool prepare() noexcept {
        stop();samples_=binds_=matched_=checked_=mismatches_=0;modeDraws_={};schedule_={};gameplay_={};stackBudget_={};
        wchar_t flag[2]{};
        if(GetEnvironmentVariableW(L"FC4_ENHANCED_TXAA_PROVENANCE",flag,2)!=1||flag[0]!=L'1')return false;
        engine_=GetModuleHandleW(L"FC64.dll");txaa_=GetModuleHandleW(L"GFSDK_TXAA.win64.dll");
        if(!exactModule(engine_,gameDllSha)||!exactModule(txaa_,"6294d6526860737890b1688eeadb428af0660e256ea76978f0e26a6bed2b83ee"))return false;
        wchar_t path[1024]{};
        const auto n=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
        constexpr wchar_t suffix[]=L".txaa-stack.csv";
        if(n<4||n>=1024||n+std::size(suffix)>1024||path[1]!=L':'||path[2]!=L'\\')return false;
        constexpr wchar_t markerSuffix[]=L".txaa-gameplay.start";
        if(n+std::size(markerSuffix)>1024)return false;
        std::wmemcpy(gameplayPath_,path,n);
        std::wmemcpy(gameplayPath_+n,markerSuffix,std::size(markerSuffix));
        // A pre-existing marker is not a fresh user gameplay request.
        if(GetFileAttributesW(gameplayPath_)!=INVALID_FILE_ATTRIBUTES)return false;
        std::wmemcpy(path+n,suffix,std::size(suffix));
        file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file_==INVALID_HANDLE_VALUE)return false;
        constexpr char header[]="sample,mode,ordinal,pid,tid,depth,module,return_rva\n";
        if(!write(header,sizeof(header)-1))return false;
        constexpr wchar_t coverageSuffix[]=L".txaa-coverage.csv";
        if(n+std::size(coverageSuffix)>1024){stop();return false;}
        std::wmemcpy(path+n,coverageSuffix,std::size(coverageSuffix));
        coverage_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(coverage_==INVALID_HANDLE_VALUE){stop();return false;}
        constexpr char columns[]="gameplay_chain_present,pid,tid,chain_changes,shader_creations,known_txaa_creations,registry_dropped,selected_binds,other_binds,selected_draws,other_draws,examined_binds,matched_binds,checked_draws,mismatched_draws,stack_attempts,bind_budget_exhausted,context_conflict,mode0_matched_draws,mode1_matched_draws,mode2_matched_draws,mode3_matched_draws,mode4_matched_draws,mode5_matched_draws,mode6_matched_draws,mode7_matched_draws,mode8_matched_draws,mode9_matched_draws,mode10_matched_draws,mode11_matched_draws\n";
        DWORD written=0;
        if(!WriteFile(coverage_,columns,sizeof(columns)-1,&written,nullptr)||written!=sizeof(columns)-1){stop();return false;}
        constexpr wchar_t viewsSuffix[]=L".txaa-views.csv";
        if(n+std::size(viewsSuffix)>1024){stop();return false;}
        std::wmemcpy(path+n,viewsSuffix,std::size(viewsSuffix));
        views_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(views_==INVALID_HANDLE_VALUE){stop();return false;}
        constexpr char viewColumns[]="sample,mode,ordinal,pid,tid,chain_changes,t0_width,t0_height,t0_samples,t0_format,t1_width,t1_height,t1_samples,t1_format,t2_width,t2_height,t2_samples,t2_format,rtv0_width,rtv0_height,rtv0_samples,rtv0_format\n";
        if(!WriteFile(views_,viewColumns,sizeof(viewColumns)-1,&written,nullptr)||written!=sizeof(viewColumns)-1){stop();return false;}
        return true;
    }
    bool coverageDue(unsigned epoch) noexcept {
        if(coverage_==INVALID_HANDLE_VALUE)return false;
        if(!gameplay_.armed()){
            if(!gameplay_.pollDue())return false;
            const DWORD attributes=GetFileAttributesW(gameplayPath_);
            if(attributes==INVALID_FILE_ATTRIBUTES||
               (attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))return false;
            gameplay_.arm();
            // First row is the baseline at the marker-observing Present.
        }
        return schedule_.tick(epoch);
    }
    void matchedBind() noexcept {++matched_;}
    void checkedDraw(unsigned mode,bool matches) noexcept {
        ++checked_;
        if(!matches||mode>=modeDraws_.size())++mismatches_;
        else ++modeDraws_[mode];
    }
    void coverage(unsigned chainChanges,unsigned created,std::uint64_t txaaCreated,unsigned dropped,
                  unsigned selectedBinds,unsigned otherBinds,unsigned selectedDraws,unsigned otherDraws,bool conflict) noexcept {
        if(coverage_==INVALID_HANDLE_VALUE)return;
        char row[640]{};
        int bytes=std::snprintf(row,sizeof(row),"%u,%lu,%lu,%u,%u,%llu,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u",
            schedule_.presents(),GetCurrentProcessId(),GetCurrentThreadId(),chainChanges,created,
            static_cast<unsigned long long>(txaaCreated),dropped,selectedBinds,otherBinds,selectedDraws,otherDraws,
            binds_,matched_,checked_,mismatches_,samples_,binds_>=maxBinds?1u:0u,conflict?1u:0u);
        // Same bounded checkpoint schedule; no additional GPU query or stack capture.
        for(const auto n:modeDraws_){
            if(bytes<=0||bytes>=static_cast<int>(sizeof(row))-1){bytes=-1;break;}
            const int added=std::snprintf(row+bytes,sizeof(row)-bytes,",%u",n);
            if(added<=0||added>=static_cast<int>(sizeof(row))-bytes){bytes=-1;break;}
            bytes+=added;
        }
        if(bytes>0&&bytes<static_cast<int>(sizeof(row))-1)row[bytes++]='\n';
        else bytes=-1;
        DWORD written=0;
        if(bytes<=0||bytes>=static_cast<int>(sizeof(row))||
           !WriteFile(coverage_,row,static_cast<DWORD>(bytes),&written,nullptr)||written!=static_cast<DWORD>(bytes)){
            CloseHandle(coverage_);coverage_=INVALID_HANDLE_VALUE;
        }
    }
    bool nextBind() noexcept {
        if(!gameplay_.armed()||file_==INVALID_HANDLE_VALUE||samples_>=maxSamples||binds_>=maxBinds)return false;
        ++binds_;return true;
    }
    void record(unsigned mode,std::uint64_t ordinal,ID3D11DeviceContext* c,unsigned epoch) noexcept {
        if(!gameplay_.armed()||file_==INVALID_HANDLE_VALUE||samples_>=maxSamples||mode>=12)return;
        if(!stackBudget_.take(mode))return;
        if(GetModuleHandleW(L"FC64.dll")!=engine_||GetModuleHandleW(L"GFSDK_TXAA.win64.dll")!=txaa_){closeStack();return;}
        void* frames[24]{};
        const auto n=CaptureStackBackTrace(0,static_cast<DWORD>(std::size(frames)),frames,nullptr);
        ++samples_;
        bool found=false;
        for(unsigned i=0;i<n;++i){
            auto rva=traceImageRva(txaa_,frames[i]);const char* module="txaa";
            if(!rva){rva=traceImageRva(engine_,frames[i]);module="fc64";}
            if(!rva)continue;
            found=true;char row[160]{};
            const int bytes=std::snprintf(row,sizeof(row),"%u,%u,%llu,%lu,%lu,%u,%s,%u\n",
                samples_,mode,static_cast<unsigned long long>(ordinal),GetCurrentProcessId(),GetCurrentThreadId(),i,module,rva);
            if(bytes<=0||bytes>=static_cast<int>(sizeof(row))||!write(row,static_cast<DWORD>(bytes)))return;
        }
        if(!found){
            char row[160]{};
            const int bytes=std::snprintf(row,sizeof(row),"%u,%u,%llu,%lu,%lu,0,unknown,0\n",
                samples_,mode,static_cast<unsigned long long>(ordinal),GetCurrentProcessId(),GetCurrentThreadId());
            if(bytes<=0||bytes>=static_cast<int>(sizeof(row))||!write(row,static_cast<DWORD>(bytes)))return;
        }
        recordViews(c,mode,ordinal,epoch);
    }
    void stop() noexcept {
        closeStack();
        if(views_!=INVALID_HANDLE_VALUE){CloseHandle(views_);views_=INVALID_HANDLE_VALUE;}
        if(coverage_!=INVALID_HANDLE_VALUE){CloseHandle(coverage_);coverage_=INVALID_HANDLE_VALUE;}
        engine_=txaa_=nullptr;gameplay_={};gameplayPath_[0]=L'\0';
    }
};
}
