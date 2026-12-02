#pragma once
#ifdef _WIN32
#include "session.hpp"
#include <windows.h>
#include <string>
namespace fc4 {
// Internal controlled-host loader. A file handle denies writes/deletion while
// loaded. The caller must trust the entire directory and installed OS/driver.
class VerifiedFile {
    HANDLE file_{INVALID_HANDLE_VALUE};
public:
    VerifiedFile()=default;
    ~VerifiedFile(){close();}
    VerifiedFile(const VerifiedFile&)=delete;
    VerifiedFile& operator=(const VerifiedFile&)=delete;
    void close() noexcept;
    HRESULT open(const wchar_t* absolutePath,const char* expectedSha256) noexcept;
};
HRESULT sha256File(const wchar_t* path,char (&hex)[65]) noexcept;
class RuntimeLibrary {
    HMODULE module_{};
    VerifiedFile file_;
    SessionApi api_{};
public:
    RuntimeLibrary()=default;
    RuntimeLibrary(const RuntimeLibrary&)=delete;
    RuntimeLibrary& operator=(const RuntimeLibrary&)=delete;
    ~RuntimeLibrary(){close();} // host must have completed slShutdown first
    HRESULT load(const wchar_t* absolutePath,const char* expectedSha256) noexcept;
    void close() noexcept;
    const SessionApi& api() const noexcept{return api_;}
    bool loaded() const noexcept{return module_!=nullptr;}
};
}
#endif
