#include "streamline_loader.hpp"
#ifdef _WIN32
#include <bcrypt.h>
#include <array>
#include <cstring>
#include <cwchar>
namespace fc4 {
namespace {
HRESULT hash(HANDLE f,char (&hex)[65]) noexcept {
    hex[0]=0;
    BCRYPT_ALG_HANDLE alg{};BCRYPT_HASH_HANDLE h{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)return E_FAIL;
    HRESULT result=E_FAIL;
    if(BCryptCreateHash(alg,&h,nullptr,0,nullptr,0,0)>=0){
        std::array<UCHAR,65536> buf{};std::array<UCHAR,32> digest{};
        DWORD n=0;bool ok=true;
        do{
            if(!ReadFile(f,buf.data(),static_cast<DWORD>(buf.size()),&n,nullptr)){ok=false;break;}
            if(n&&BCryptHashData(h,buf.data(),n,0)<0){ok=false;break;}
        }while(n);
        if(ok&&BCryptFinishHash(h,digest.data(),static_cast<ULONG>(digest.size()),0)>=0){
            constexpr char digits[]="0123456789abcdef";
            for(size_t i=0;i<digest.size();++i){hex[2*i]=digits[digest[i]>>4];hex[2*i+1]=digits[digest[i]&15];}
            hex[64]=0;result=S_OK;
        }
        BCryptDestroyHash(h);
    }
    BCryptCloseAlgorithmProvider(alg,0);return result;
}
bool absolute(const wchar_t* p) noexcept {
    return p&&std::wcslen(p)>3&&((p[0]>=L'A'&&p[0]<=L'Z')||(p[0]>=L'a'&&p[0]<=L'z'))&&p[1]==L':'&&(p[2]==L'\\'||p[2]==L'/');
}
template<class T> bool resolve(HMODULE h,T*& fn,const char* name) noexcept {
    fn=reinterpret_cast<T*>(GetProcAddress(h,name));return fn!=nullptr;
}
}
HRESULT sha256File(const wchar_t* path,char (&hex)[65]) noexcept {
    if(!absolute(path))return E_INVALIDARG;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(f==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
    const auto hr=hash(f,hex);CloseHandle(f);return hr;
}
void VerifiedFile::close() noexcept {if(file_!=INVALID_HANDLE_VALUE){CloseHandle(file_);file_=INVALID_HANDLE_VALUE;}}
HRESULT VerifiedFile::open(const wchar_t* path,const char* expected) noexcept {
    if(file_!=INVALID_HANDLE_VALUE||!absolute(path)||!expected||std::strlen(expected)!=64)return E_INVALIDARG;
    file_=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
    if(file_==INVALID_HANDLE_VALUE)return HRESULT_FROM_WIN32(GetLastError());
    LARGE_INTEGER bytes{};
    if(!GetFileSizeEx(file_,&bytes)||bytes.QuadPart<=0||bytes.QuadPart>256ll*1024*1024){close();return E_INVALIDARG;}
    char actual[65]{};const auto hr=hash(file_,actual);
    if(FAILED(hr)||std::strcmp(actual,expected)!=0){close();return FAILED(hr)?hr:HRESULT_FROM_WIN32(ERROR_CRC);}
    return S_OK;
}
HRESULT RuntimeLibrary::load(const wchar_t* path,const char* digest) noexcept {
    if(module_||!absolute(path))return E_INVALIDARG;
    wchar_t normalized[32768]{};
    auto n=GetFullPathNameW(path,static_cast<DWORD>(std::size(normalized)),normalized,nullptr);
    if(!n||n>=std::size(normalized))return E_INVALIDARG;
    for(DWORD i=0;i<n;++i)if(normalized[i]==L'/')normalized[i]=L'\\';
    auto hr=file_.open(normalized,digest);if(FAILED(hr))return hr;
    HMODULE h=LoadLibraryExW(normalized,nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!h){hr=HRESULT_FROM_WIN32(GetLastError());file_.close();return hr;}
    wchar_t actual[32768]{};
    auto len=GetModuleFileNameW(h,actual,static_cast<DWORD>(std::size(actual)));
    if(!len||len>=std::size(actual)||_wcsicmp(normalized,actual)!=0){FreeLibrary(h);file_.close();return E_FAIL;}
    SessionApi a{};
    if(!resolve(h,a.core.init,"slInit")||!resolve(h,a.core.shutdown,"slShutdown")||
       !resolve(h,a.core.device,"slSetD3DDevice")||!resolve(h,a.core.supported,"slIsFeatureSupported")||
       !resolve(h,a.core.upgrade,"slUpgradeInterface")||!resolve(h,a.core.token,"slGetNewFrameToken")||
       !resolve(h,a.core.constants,"slSetConstants")||!resolve(h,a.core.tag,"slSetTagForFrame")||
       !resolve(h,a.core.evaluate,"slEvaluateFeature")||!resolve(h,a.core.freeResources,"slFreeResources")||
       !resolve(h,a.feature,"slGetFeatureFunction")){
        FreeLibrary(h);file_.close();return HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND);
    }
    module_=h;api_=a;return S_OK;
}
void RuntimeLibrary::close() noexcept {
    api_={};if(module_){FreeLibrary(module_);module_=nullptr;}file_.close();
}
}
#endif
