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
}
#endif
