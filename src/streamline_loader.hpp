#pragma once
#ifdef _WIN32
#include <windows.h>
namespace fc4 {
// Opens a file read-only after checking its SHA-256. The open handle denies
// writes and deletion, so the checked bytes are the ones later loaded.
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
}
#endif
