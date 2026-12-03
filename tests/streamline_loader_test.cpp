#include "streamline_loader.hpp"
#include "streamline_runtime_api.hpp"
#include "../native-runtime/bootstrap.hpp"
#include <type_traits>
// ABI compatibility across the independently built DLLs, including noexcept/calling convention.
static_assert(std::is_same_v<decltype(FC4EarlyStartupApi::start),decltype(&FC4SlStartProjectDeferred)>);
static_assert(std::is_same_v<decltype(FC4EarlyStartupApi::device),decltype(&FC4SlBindDevice)>);
static_assert(std::is_same_v<decltype(FC4EarlyStartupApi::presentation),decltype(&FC4SlBindPresentation)>);
#include <cstring>
#include <cstdio>
static int fail(int n,HRESULT hr=E_FAIL){std::fprintf(stderr,"loader test step %d HRESULT=0x%08lx\n",n,static_cast<unsigned long>(hr));return n;}
int wmain(int argc,wchar_t** argv){
    if(argc!=3)return fail(1);
    char good[65]{},incomplete[65]{};
    auto hr=fc4::sha256File(argv[1],good);if(FAILED(hr))return fail(2,hr);
    hr=fc4::sha256File(argv[2],incomplete);if(FAILED(hr))return fail(2,hr);
    fc4::RuntimeLibrary lib;
    char wrong[65]{};std::memcpy(wrong,good,65);wrong[0]=wrong[0]=='0'?'1':'0';
    hr=lib.load(argv[1],wrong);if(hr!=HRESULT_FROM_WIN32(ERROR_CRC)||lib.loaded())return fail(3,hr);
    hr=lib.load(argv[2],incomplete);if(hr!=HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND)||lib.loaded())return fail(4,hr);
    hr=lib.load(argv[1],good);if(FAILED(hr)||!lib.loaded())return fail(5,hr);
    if(SUCCEEDED(lib.load(argv[1],good)))return fail(6);
    fc4::Session session(lib.api(),{3840,2160,false,true});
    const wchar_t* paths[]{L"C:\\fixture"};
    if(session.start(paths,1,1,nullptr,true).outcome!=fc4::Outcome::ready)return fail(7);
    uint8_t luid[8]{};sl::AdapterInfo info{};info.deviceLUID=luid;info.deviceLUIDSizeInBytes=8;
    int fake=0;if(session.bindDevice(&fake,info).outcome!=fc4::Outcome::ready)return fail(8);
    sl::DLSSOptimalSettings settings{};
    if(session.queryOptimal(false,true,1,settings).outcome!=fc4::Outcome::ready||settings.optimalRenderWidth!=2560||settings.optimalRenderHeight!=1440||settings.renderWidthMin!=2304)return fail(15);
    if(session.phase()!=fc4::Phase::device_bound)return fail(16);
    fc4::Presentation presentation{&fake};
    if(session.bindPresentation(presentation,true).outcome!=fc4::Outcome::ready||!presentation.upgraded||presentation.nativeInterface!=&fake)return fail(17);
    if(session.prepare(false,true,1).outcome!=fc4::Outcome::ready||!session.preparedSettings(settings)||settings.optimalRenderWidth!=2560)return fail(18);
    if(session.shutdown().outcome!=fc4::Outcome::ready)return fail(9);
    lib.close();if(lib.loaded()||lib.api().core.init)return fail(10);
    FC4SlHandle* h=nullptr;
    if(SUCCEEDED(FC4SlOpen(L".",&h))||h)return fail(11);
    // The fixture directory is intentionally not the audited NVIDIA runtime.
    wchar_t folder[32768]{};wchar_t* basename=nullptr;
    if(!GetFullPathNameW(argv[1],32768,folder,&basename)||!basename)return fail(12);
    *basename=0;
    if(SUCCEEDED(FC4SlOpen(folder,&h))||h)return fail(13);
    if(SUCCEEDED(FC4SlClose(nullptr)))return fail(14);
    // Link all new DLL exports; reject invalid calls without loading the SDK.
    if(FC4SlStageHandoff(nullptr,nullptr,nullptr,nullptr)!=E_INVALIDARG||
       FC4SlStageDuniaHandoff(nullptr,nullptr,nullptr,nullptr,nullptr)!=E_INVALIDARG||
       FC4SlPublishHandoff(nullptr,nullptr,0,TRUE,TRUE)!=E_INVALIDARG||
       FC4SlCancelHandoff(nullptr)!=E_INVALIDARG||
       FC4SlCreateNormalizedMotion(nullptr,nullptr)!=E_INVALIDARG||
       FC4SlNormalizeMotion(nullptr,nullptr,nullptr,nullptr,nullptr)!=E_INVALIDARG||
       FC4SlCreateProjectiveDepth(nullptr,nullptr)!=E_INVALIDARG||
       FC4SlProjectDepth(nullptr,nullptr,nullptr,nullptr,nullptr)!=E_INVALIDARG||
       FC4SlOpenWithReflex(nullptr,nullptr)!=E_INVALIDARG||
       FC4SlReflexMode(nullptr,0)!=E_INVALIDARG||
       FC4SlReflexBegin(nullptr,0,TRUE)!=E_INVALIDARG||
       FC4SlReflexMarker(nullptr,0,0,TRUE)!=E_INVALIDARG||
       FC4SlTransferStartupOwner(nullptr,GetCurrentThreadId(),TRUE)!=E_INVALIDARG||
       FC4SlStartProjectDeferred(nullptr,0,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","FC4Enhanced-Smoke/1.0",TRUE)!=E_INVALIDARG||
       FC4SlEvaluateDuniaSnapshot(nullptr,nullptr,nullptr,nullptr,nullptr)!=E_INVALIDARG||
       FC4SlStartProject(nullptr,1920,1080,0,FALSE,"e86ff07d-5c71-4016-9195-54c21d097336","FC4Enhanced-Smoke/1.0",TRUE)!=E_INVALIDARG)return fail(19);
    return 0;
}
