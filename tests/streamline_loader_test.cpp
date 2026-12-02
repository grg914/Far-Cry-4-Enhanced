#include "streamline_loader.hpp"
#include "streamline_runtime_api.hpp"
#include <cstring>
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return 1;
    char good[65]{},incomplete[65]{};
    if(FAILED(fc4::sha256File(argv[1],good))||FAILED(fc4::sha256File(argv[2],incomplete)))return 2;
    fc4::RuntimeLibrary lib;
    char wrong[65]{};std::memcpy(wrong,good,65);wrong[0]=wrong[0]=='0'?'1':'0';
    if(lib.load(argv[1],wrong)!=HRESULT_FROM_WIN32(ERROR_CRC)||lib.loaded())return 3;
    if(lib.load(argv[2],incomplete)!=HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND)||lib.loaded())return 4;
    if(FAILED(lib.load(argv[1],good))||!lib.loaded())return 5;
    if(SUCCEEDED(lib.load(argv[1],good)))return 6;
    fc4::Session session(lib.api(),{3840,2160,false,true});
    const wchar_t* paths[]{L"C:\\fixture"};
    if(session.start(paths,1,1,nullptr,true).outcome!=fc4::Outcome::ready)return 7;
    uint8_t luid[8]{};sl::AdapterInfo info{};info.deviceLUID=luid;info.deviceLUIDSizeInBytes=8;
    int fake=0;if(session.bindDevice(&fake,info).outcome!=fc4::Outcome::ready)return 8;
    if(session.shutdown().outcome!=fc4::Outcome::ready)return 9;
    lib.close();if(lib.loaded()||lib.api().core.init)return 10;
    FC4SlHandle* h=nullptr;
    if(SUCCEEDED(FC4SlOpen(L".",&h))||h)return 11;
    // The fixture directory is intentionally not the audited NVIDIA runtime.
    wchar_t folder[32768]{};wchar_t* basename=nullptr;
    if(!GetFullPathNameW(argv[1],32768,folder,&basename)||!basename)return 12;
    *basename=0;
    if(SUCCEEDED(FC4SlOpen(folder,&h))||h)return 13;
    if(SUCCEEDED(FC4SlClose(nullptr)))return 14;
    return 0;
}
