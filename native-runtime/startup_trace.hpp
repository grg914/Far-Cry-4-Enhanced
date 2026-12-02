#pragma once
#include <windows.h>
#include <cstdio>
#include <cwchar>
namespace fc4native {
// One process-lifetime file per instrumented DLL. No loader-lock work, no
// existing file opened for writing, at most 32 distinct event lines.
class StartupTrace {
    SRWLOCK lock_=SRWLOCK_INIT;
    HANDLE file_=INVALID_HANDLE_VALUE;
    bool tried_{};
    unsigned long seen_{};
public:
    void event(const wchar_t* suffix,unsigned id,const char* label,HRESULT value=S_OK) noexcept {
        if(id>=32)return;
        AcquireSRWLockExclusive(&lock_);
        const unsigned long bit=1ul<<id;
        if(!(seen_&bit)){
            seen_|=bit;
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
                char line[192]{};
                const int n=std::snprintf(line,sizeof(line),"%s pid=%lu tid=%lu value=0x%08lx\n",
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
