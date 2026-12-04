#pragma once
#include "game_build_guard.hpp"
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
    HANDLE file_=INVALID_HANDLE_VALUE;
    HMODULE engine_{},txaa_{};
    unsigned samples_{},binds_{};
    static bool exactModule(HMODULE module,const char* sha) noexcept {
        if(!module)return false;
        wchar_t path[32768]{};
        const DWORD n=GetModuleFileNameW(module,path,static_cast<DWORD>(std::size(path)));
        return n&&n<std::size(path)&&fileMatchesSha256(path,sha);
    }
    bool write(const char* row,DWORD length) noexcept {
        DWORD written=0;
        if(!WriteFile(file_,row,length,&written,nullptr)||written!=length){stop();return false;}
        return true;
    }
public:
    static constexpr unsigned maxSamples=8,maxBinds=1000000;
    bool prepare() noexcept {
        stop();samples_=binds_=0;
        wchar_t flag[2]{};
        if(GetEnvironmentVariableW(L"FC4_ENHANCED_TXAA_PROVENANCE",flag,2)!=1||flag[0]!=L'1')return false;
        engine_=GetModuleHandleW(L"FC64.dll");txaa_=GetModuleHandleW(L"GFSDK_TXAA.win64.dll");
        if(!exactModule(engine_,gameDllSha)||!exactModule(txaa_,"6294d6526860737890b1688eeadb428af0660e256ea76978f0e26a6bed2b83ee"))return false;
        wchar_t path[1024]{};
        const auto n=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",path,1024);
        constexpr wchar_t suffix[]=L".txaa-stack.csv";
        if(n<4||n>=1024||n+std::size(suffix)>1024||path[1]!=L':'||path[2]!=L'\\')return false;
        std::wmemcpy(path+n,suffix,std::size(suffix));
        file_=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file_==INVALID_HANDLE_VALUE)return false;
        constexpr char header[]="sample,mode,ordinal,pid,tid,depth,module,return_rva\n";
        return write(header,sizeof(header)-1);
    }
    bool nextBind() noexcept {
        if(file_==INVALID_HANDLE_VALUE||samples_>=maxSamples||binds_>=maxBinds)return false;
        ++binds_;return true;
    }
    void record(unsigned mode,std::uint64_t ordinal) noexcept {
        if(file_==INVALID_HANDLE_VALUE||samples_>=maxSamples||mode>=12)return;
        if(GetModuleHandleW(L"FC64.dll")!=engine_||GetModuleHandleW(L"GFSDK_TXAA.win64.dll")!=txaa_){stop();return;}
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
            if(bytes>0&&bytes<static_cast<int>(sizeof(row)))write(row,static_cast<DWORD>(bytes));
        }
    }
    void stop() noexcept {
        if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}
        engine_=txaa_=nullptr;
    }
};
}
