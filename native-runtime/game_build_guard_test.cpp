#include "game_build_guard.hpp"
#include <cstdio>
int main(){
    wchar_t dir[MAX_PATH]{},path[MAX_PATH]{};
    const DWORD n=GetTempPathW(MAX_PATH,dir);
    if(!n||n>=MAX_PATH||!GetTempFileNameW(dir,L"FC4",0,path))return 1;
    struct Temp {const wchar_t* p;~Temp(){DeleteFileW(p);}} tmp{path};
    HANDLE f=CreateFileW(path,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 2;
    DWORD written{};
    const BOOL ok=WriteFile(f,"abc",3,&written,nullptr);CloseHandle(f);
    if(!ok||written!=3)return 3;
    constexpr char correct[]="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    constexpr char wrong[]="aa7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    if(!fc4native::fileMatchesSha256(path,correct)||fc4native::fileMatchesSha256(path,wrong))return 4;
    if(fc4native::fileMatchesSha256(nullptr,correct)||fc4native::fileMatchesSha256(path,"bad"))return 5;
    if(fc4native::checkGameBuild()!=fc4native::BuildCheck::wrong_process)return 6;
    f=CreateFileW(path,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 7;
    CloseHandle(f);
    if(fc4native::fileMatchesSha256(path,correct))return 8;
    // Preserve all original guard fixture coverage as well.
    if(fc4native::fileMatchesSha256(dir,correct))return 9;
    if(!DeleteFileW(path)||fc4native::fileMatchesSha256(path,correct))return 10;
    return 0;
}
