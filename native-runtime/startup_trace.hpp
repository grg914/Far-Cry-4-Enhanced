#pragma once
#include <windows.h>
#include <cstdio>
#include <cwchar>
#include <atomic>
namespace fc4native {
// One process-lifetime file per instrumented DLL. No loader-lock work, no
// existing file opened for writing, at most 32 distinct event lines.
class StartupTrace {
    SRWLOCK lock_=SRWLOCK_INIT;
    HANDLE file_=INVALID_HANDLE_VALUE;
    bool tried_{};
    std::atomic<unsigned long> seen_{0};
public:
    void event(const wchar_t* suffix,unsigned id,const char* label,HRESULT value=S_OK,bool withProcessIdentity=false) noexcept {
        if(id>=32)return;
        const unsigned long bit=1ul<<id;
        // Once reserved, no subsequent caller takes the file lock.
        if(seen_.load(std::memory_order_relaxed)&bit)return;
        AcquireSRWLockExclusive(&lock_);
        if(!(seen_.load(std::memory_order_relaxed)&bit)){
            seen_.fetch_or(bit,std::memory_order_relaxed);
            if(!tried_){
                tried_=true;
                wchar_t base[1024]{};
                const DWORD n=GetEnvironmentVariableW(L"FC4_ENHANCED_TRACE",base,1024);
                const auto tail=std::wcslen(suffix);
                if(n>=4&&n<1024&&n+tail<1024&&base[1]==L':'&&base[2]==L'\\'){
                    std::wmemcpy(base+n,suffix,tail+1);
                    file_=CreateFileW(base,GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
                }
            }
            if(file_!=INVALID_HANDLE_VALUE){
                // Up to two full SHA-256 identities plus event metadata.
                // 32 events * 256 bytes <= the report's 8192-byte limit.
                char line[256]{};
                FILETIME created{},exited{},kernel{},user{};
                const bool identified=withProcessIdentity&&GetProcessTimes(GetCurrentProcess(),&created,&exited,&kernel,&user);
                const auto ticks=(static_cast<unsigned long long>(created.dwHighDateTime)<<32)|created.dwLowDateTime;
                const int n=identified?
                    std::snprintf(line,sizeof(line),"%s pid=%lu tid=%lu value=0x%08lx created=0x%016llx\n",
                        label,GetCurrentProcessId(),GetCurrentThreadId(),static_cast<unsigned long>(value),ticks):
                    std::snprintf(line,sizeof(line),"%s pid=%lu tid=%lu value=0x%08lx\n",
                        label,GetCurrentProcessId(),GetCurrentThreadId(),static_cast<unsigned long>(value));
                if(n>0&&n<static_cast<int>(sizeof(line))){
                    DWORD written=0;WriteFile(file_,line,static_cast<DWORD>(n),&written,nullptr);
                }
            }
        }
        ReleaseSRWLockExclusive(&lock_);
    }
};
}
