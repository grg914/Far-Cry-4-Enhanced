#pragma once
// Private synthetic NR evidence, never a vendor stdout/stderr stream.
// One process, one render thread, one newly created file per case.
// This sink is unused by the ordinary game backend.
#include <windows.h>
#include <filesystem>
#include <cstdio>
namespace fc4direct {
inline HANDLE nrTemporalTrace=INVALID_HANDLE_VALUE;
inline bool openNrTemporalTrace(const wchar_t* dir) noexcept {
    if(!dir||!*dir||nrTemporalTrace!=INVALID_HANDLE_VALUE)return false;
    try {
        const auto path=std::filesystem::path(dir)/L"fc4-nr-temporal-evidence.txt";
        nrTemporalTrace=CreateFileW(path.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,
                                    FILE_ATTRIBUTE_NORMAL,nullptr);
        return nrTemporalTrace!=INVALID_HANDLE_VALUE;
    } catch(...) { return false; }
}
template<class... Args> inline bool writeNrTemporalTrace(const char* format,Args... args) noexcept {
    if(nrTemporalTrace==INVALID_HANDLE_VALUE)return false;
    char line[512]{};
    const int n=std::snprintf(line,sizeof(line),format,args...);
    if(n<=0||n>=int(sizeof(line))||line[n-1]!='\n')return false;
    DWORD written=0;
    return WriteFile(nrTemporalTrace,line,DWORD(n),&written,nullptr)&&written==DWORD(n);
}
inline bool closeNrTemporalTrace() noexcept {
    if(nrTemporalTrace==INVALID_HANDLE_VALUE)return false;
    const bool flushed=FlushFileBuffers(nrTemporalTrace)!=FALSE;
    const bool closed=CloseHandle(nrTemporalTrace)!=FALSE;
    nrTemporalTrace=INVALID_HANDLE_VALUE;
    return flushed&&closed;
}
}
