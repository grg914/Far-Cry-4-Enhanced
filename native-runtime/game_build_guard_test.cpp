#include "game_build_guard.hpp"
int main(){
    wchar_t folder[MAX_PATH]{},path[MAX_PATH]{};
    const auto n=GetTempPathW(MAX_PATH,folder);
    if(!n||n>=MAX_PATH||!GetTempFileNameW(folder,L"fc4",0,path))return 1;
    struct Cleanup {const wchar_t* p;~Cleanup(){DeleteFileW(p);}} cleanup{path};
    auto f=CreateFileW(path,GENERIC_WRITE,0,nullptr,TRUNCATE_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 2;
    DWORD written{};
    const bool ok=WriteFile(f,"abc",3,&written,nullptr)&&written==3;
    CloseHandle(f);
    if(!ok)return 3;
    constexpr char sha[]="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    if(!fc4native::fileMatchesSha256(path,sha))return 4;
    if(fc4native::fileMatchesSha256(path,fc4native::gameExeSha))return 5;
    if(fc4native::fileMatchesSha256(folder,sha))return 6;
    if(!DeleteFileW(path)||fc4native::fileMatchesSha256(path,sha))return 7;
    if(fc4native::checkGameBuild()!=fc4native::BuildCheck::wrong_process)return 8;
    return 0;
}
