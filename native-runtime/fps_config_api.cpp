#include "fps_config_api.hpp"
#include "fps_config.hpp"
#include <string>
#include <new>
#include <cwchar>
namespace {
using namespace fc4native;
HRESULT error(DWORD code) noexcept {return code?HRESULT_FROM_WIN32(code):E_FAIL;}
HRESULT lastError() noexcept {return error(GetLastError());}
HRESULT status(FpsConfigResult r) noexcept {
    return r==FpsConfigResult::ok?S_OK:r==FpsConfigResult::unsupported?HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED):HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
}
struct File {
    HANDLE h{INVALID_HANDLE_VALUE};
    ~File(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}
    bool close() noexcept {if(h==INVALID_HANDLE_VALUE)return true;const auto x=h;h=INVALID_HANDLE_VALUE;return CloseHandle(x)!=FALSE;}
};
bool validPath(const wchar_t* p) noexcept {
    if(!p)return false;
    const std::wstring_view s(p);
    if(s.size()<16||s.size()>240||s[1]!=L':'||s[2]!=L'\\'||
       !((s[0]>=L'A'&&s[0]<=L'Z')||(s[0]>=L'a'&&s[0]<=L'z'))||
       s.find(L':',2)!=s.npos||s.find(L'/')!=s.npos)return false;
    const auto last=s.find_last_of(L'\\');
    if(last==s.npos||s.substr(last+1)!=L"Enhanced.cfg")return false;
    for(std::size_t pos=3;pos<last;){
        auto end=s.find(L'\\',pos);
        auto part=s.substr(pos,end-pos);
        if(part.empty()||part==L"."||part==L".."||part.back()==L'.'||part.back()==L' ')return false;
        pos=end+1;
    }
    return true;
}
HRESULT readConfig(const wchar_t* path,std::string& bytes) {
    File f;
    f.h=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f.h==INVALID_HANDLE_VALUE)return lastError();
    BY_HANDLE_FILE_INFORMATION info{};
    if(!GetFileInformationByHandle(f.h,&info))return lastError();
    if(info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)||
       info.nNumberOfLinks!=1||info.nFileSizeHigh||info.nFileSizeLow>maxFpsConfig||
       GetFileType(f.h)!=FILE_TYPE_DISK)return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    char data[maxFpsConfig+1];DWORD got{};
    if(!ReadFile(f.h,data,sizeof(data),&got,nullptr))return lastError();
    if(got!=info.nFileSizeLow)return HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    bytes.assign(data,got);return S_OK;
}
// Same-directory new file; no overwrite of another temporary file. The
// trusted directory and exclusion of external writers are host prerequisites.
HRESULT replaceConfig(const wchar_t* path,const std::string& oldBytes,const std::string& next) {
    if(oldBytes==next)return S_OK;
    std::wstring temp=std::wstring(path)+L".fc4-tmp-"+std::to_wstring(GetCurrentProcessId())+
                      L"-"+std::to_wstring(GetCurrentThreadId())+L"-"+std::to_wstring(GetTickCount64());
    File file;
    file.h=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file.h==INVALID_HANDLE_VALUE)return lastError();
    struct TempCleanup {const wchar_t* path;File& file;bool committed{};~TempCleanup(){file.close();if(!committed)DeleteFileW(path);}} cleanup{temp.c_str(),file};
    DWORD written{};
    if(!WriteFile(file.h,next.data(),static_cast<DWORD>(next.size()),&written,nullptr))return lastError();
    if(written!=next.size())return HRESULT_FROM_WIN32(ERROR_WRITE_FAULT);
    if(!FlushFileBuffers(file.h)||!file.close())return lastError();
    std::string now;
    auto hr=readConfig(path,now);
    if(hr!=S_OK)return hr;
    if(now!=oldBytes)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    if(!MoveFileExW(temp.c_str(),path,MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))return lastError();
    cleanup.committed=true;return S_OK;
}
}
extern "C" HRESULT WINAPI FC4LoadFpsConfig(const wchar_t* path,UINT64 revision,FC4FpsPreference* out) noexcept {
    if(!path||!out)return E_POINTER;
    if(!validPath(path)||!revision)return E_INVALIDARG;
    try{
        std::string raw;auto hr=readConfig(path,raw);if(hr!=S_OK)return hr;
        FpsConfigField f{};hr=status(findFpsConfigField(raw,f));if(hr!=S_OK)return hr;
        return FC4CompareFpsPreference(revision,f.mode,out);
    }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
extern "C" HRESULT WINAPI FC4SaveFpsConfig(const wchar_t* path,UINT64 revision,UINT diskMode) noexcept {
    if(!path)return E_POINTER;
    if(!validPath(path)||!revision||diskMode>1)return E_INVALIDARG;
    try{
        FC4FpsPreference pref{};
        auto hr=FC4ReadFpsPreference(&pref);if(hr!=S_OK)return hr;
        if(pref.revision!=revision)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        if(pref.mode>1)return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
        std::string raw,next;hr=readConfig(path,raw);if(hr!=S_OK)return hr;
        FpsConfigField f{};hr=status(findFpsConfigField(raw,f));if(hr!=S_OK)return hr;
        if(f.mode!=diskMode)return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
        hr=status(editFpsConfig(raw,pref.mode,next));if(hr!=S_OK)return hr;
        return replaceConfig(path,raw,next);
    }catch(const std::bad_alloc&){return E_OUTOFMEMORY;}catch(...){return E_FAIL;}
}
