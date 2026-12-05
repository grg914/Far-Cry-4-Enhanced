#pragma once
#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <iterator>
#include <cwchar>
#include <cstring>
#include <memory>
#include <new>

namespace fc4native {
// Same exact-build pins as audit/game_preflight.py. No loader-lock work.
inline constexpr char gameExeSha[]="e98d3077382b42a22f80d477e454b4f757e474ca56304b2c2e3d88fe7309fa2d";
inline constexpr char gameDllSha[]="0c5ddf37657cd82afbb46f418616d38fea5a8014fc61c40ee18cc8c9677d44c2";
enum class BuildCheck { verified, wrong_process, path_error, exe_rejected, dll_rejected, module_path_mismatch };

inline bool fileMatchesSha256(const wchar_t* path,const char* expected) noexcept {
    if(!path||!expected||std::strlen(expected)!=64)return false;
    HANDLE f=CreateFileW(path,GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                         FILE_FLAG_SEQUENTIAL_SCAN|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    struct File {HANDLE h;~File(){CloseHandle(h);}} file{f};
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER size{};
    if(GetFileType(f)!=FILE_TYPE_DISK||!GetFileInformationByHandle(f,&info)||
       (info.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))||
       !GetFileSizeEx(f,&size)||size.QuadPart<=0||size.QuadPart>256ll*1024*1024)return false;
    BCRYPT_ALG_HANDLE alg{};
    if(BCryptOpenAlgorithmProvider(&alg,BCRYPT_SHA256_ALGORITHM,nullptr,0)!=0)return false;
    struct Alg {BCRYPT_ALG_HANDLE h;~Alg(){BCryptCloseAlgorithmProvider(h,0);}} provider{alg};
    BCRYPT_HASH_HANDLE hash{};
    if(BCryptCreateHash(alg,&hash,nullptr,0,nullptr,0,0)!=0)return false;
    struct Hash {BCRYPT_HASH_HANDLE h;~Hash(){BCryptDestroyHash(h);}} context{hash};
    // Called on a game-owned thread: keep large scratch storage off its stack.
    constexpr DWORD blockBytes=65536;
    std::unique_ptr<unsigned char[]> block(new(std::nothrow) unsigned char[blockBytes]);
    if(!block)return false;
    LONGLONG remaining=size.QuadPart;
    while(remaining>0){
        const DWORD wanted=remaining>blockBytes?blockBytes:static_cast<DWORD>(remaining);
        DWORD got{};
        if(!ReadFile(f,block.get(),wanted,&got,nullptr)||got!=wanted||
           BCryptHashData(hash,block.get(),got,0)!=0)return false;
        remaining-=got;
    }
    DWORD extra{};
    if(!ReadFile(f,block.get(),1,&extra,nullptr)||extra!=0)return false;
    std::array<unsigned char,32> result{};
    if(BCryptFinishHash(hash,result.data(),static_cast<ULONG>(result.size()),0)!=0)return false;
    constexpr char hex[]="0123456789abcdef";
    for(size_t i=0;i<result.size();++i)
        if(expected[2*i]!=hex[result[i]>>4]||expected[2*i+1]!=hex[result[i]&15])return false;
    return true;
}

inline BuildCheck checkGameBuild() noexcept {
    constexpr DWORD capacity=32768;
    std::unique_ptr<wchar_t[]> path(new(std::nothrow) wchar_t[capacity]);
    if(!path)return BuildCheck::path_error;
    const DWORD n=GetModuleFileNameW(nullptr,path.get(),capacity);
    if(!n||n>=capacity)return BuildCheck::path_error;
    auto* name=std::wcsrchr(path.get(),L'\\');
    if(!name||_wcsicmp(name+1,L"FarCry4.exe")!=0)return BuildCheck::wrong_process;
    if(!fileMatchesSha256(path.get(),gameExeSha))return BuildCheck::exe_rejected;
    constexpr wchar_t dll[]=L"FC64.dll";
    if(static_cast<size_t>(name+1-path.get())+std::size(dll)>capacity)return BuildCheck::path_error;
    std::wmemcpy(name+1,dll,std::size(dll));
    // Verify the adjacent file; if already mapped, also reject a different
    // loaded module path. This is a build check, not in-memory attestation.
    if(auto module=GetModuleHandleW(dll)){
        std::unique_ptr<wchar_t[]> actual(new(std::nothrow) wchar_t[capacity]);
        if(!actual)return BuildCheck::path_error;
        const DWORD m=GetModuleFileNameW(module,actual.get(),capacity);
        if(!m||m>=capacity||_wcsicmp(path.get(),actual.get())!=0)return BuildCheck::module_path_mismatch;
    }
    return fileMatchesSha256(path.get(),gameDllSha)?BuildCheck::verified:BuildCheck::dll_rejected;
}
inline const char* buildCheckLabel(BuildCheck result) noexcept {
    switch(result){
    case BuildCheck::verified:return "game_build_verified";
    case BuildCheck::wrong_process:return "game_build_wrong_process";
    case BuildCheck::path_error:return "game_build_path_error";
    case BuildCheck::exe_rejected:return "game_build_exe_rejected";
    case BuildCheck::dll_rejected:return "game_build_dll_rejected";
    case BuildCheck::module_path_mismatch:return "game_build_module_path_mismatch";
    }
    return "game_build_unknown";
}
}
