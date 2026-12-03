#include "fps_menu_api.hpp"
#include "fps_menu_session.hpp"
#include "fps_config_api.hpp"
#include <mutex>
namespace {
using Session=fc4native::FpsMenuSession;
using R=Session::Result;
std::mutex menuMutex;
Session menu;
UINT64 lastToken{},activeToken{};
DWORD uiOwner{};
bool read(void*,Session::Snapshot& snap) noexcept {
    FC4FpsPreference state{};
    if(FC4ReadFpsPreference(&state)!=S_OK)return false;
    snap={state.revision,state.mode};return true;
}
R compare(void*,std::uint64_t revision,std::uint32_t mode,Session::Snapshot& snap) noexcept {
    FC4FpsPreference applied{};
    const auto hr=FC4CompareFpsPreference(revision,mode,&applied);
    if(hr==S_OK){snap={applied.revision,applied.mode};return R::ok;}
    if(hr==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH))return R::stale;
    return R::backendFailure;
}
HRESULT result(R r) noexcept {
    switch(r){
    case R::ok:return S_OK;
    case R::closed:return E_HANDLE;
    case R::busy:return HRESULT_FROM_WIN32(ERROR_BUSY);
    case R::invalid:return E_INVALIDARG;
    case R::unsupported:return HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED);
    case R::stale:return HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH);
    default:return E_FAIL;
    }
}
HRESULT authorize(UINT64 token) noexcept {
    if(!token||token!=activeToken)return E_HANDLE;
    if(uiOwner!=GetCurrentThreadId())return RPC_E_WRONG_THREAD;
    return S_OK;
}
}
extern "C" HRESULT WINAPI FC4FpsMenuOpen(UINT index,UINT offValue,UINT fpsValue,UINT64* token) noexcept {
    if(!token)return E_POINTER;
    std::lock_guard<std::mutex> lock(menuMutex);
    if(activeToken)return HRESULT_FROM_WIN32(ERROR_BUSY);
    if(lastToken==~UINT64{0})return HRESULT_FROM_WIN32(ERROR_ARITHMETIC_OVERFLOW);
    const auto hr=result(menu.open({index,offValue,fpsValue},{nullptr,read,compare}));
    if(hr!=S_OK)return hr;
    uiOwner=GetCurrentThreadId();activeToken=++lastToken;*token=activeToken;
    return S_OK;
}
extern "C" HRESULT WINAPI FC4FpsMenuRead(UINT64 token,FC4FpsMenuView* out) noexcept {
    if(!out)return E_POINTER;
    std::lock_guard<std::mutex> lock(menuMutex);
    const auto hr=authorize(token);if(hr!=S_OK)return hr;
    Session::View view{};
    const auto rc=result(menu.view(view));
    if(rc==S_OK)*out={view.index,view.value,view.dirty?TRUE:FALSE};
    return rc;
}
extern "C" HRESULT WINAPI FC4FpsMenuChange(UINT64 token,UINT index,UINT value) noexcept {
    std::lock_guard<std::mutex> lock(menuMutex);
    const auto hr=authorize(token);return hr==S_OK?result(menu.change(index,value)):hr;
}
extern "C" HRESULT WINAPI FC4FpsMenuReset(UINT64 token) noexcept {
    std::lock_guard<std::mutex> lock(menuMutex);
    const auto hr=authorize(token);return hr==S_OK?result(menu.resetToInitial()):hr;
}
extern "C" HRESULT WINAPI FC4FpsMenuApply(UINT64 token,const char* payload,UINT length) noexcept {
    if(!payload)return E_POINTER;
    if(!length||length>22)return E_INVALIDARG;
    std::lock_guard<std::mutex> lock(menuMutex);
    const auto hr=authorize(token);return hr==S_OK?result(menu.apply({payload,length})):hr;
}
extern "C" HRESULT WINAPI FC4FpsMenuApplyAndSave(UINT64 token,const char* payload,UINT length,
    const wchar_t* path,UINT expectedDiskMode,FC4FpsMenuCommitResult* out) noexcept {
    if(!payload||!path||!out)return E_POINTER;
    if(!length||length>22||expectedDiskMode>1)return E_INVALIDARG;
    Session::Snapshot accepted{};
    {
        std::lock_guard<std::mutex> lock(menuMutex);
        const auto hr=authorize(token);if(hr!=S_OK)return hr;
        const auto applied=result(menu.apply({payload,length},&accepted));
        if(applied!=S_OK)return applied;
    }
    // No menu mutex held across disk I/O; UI-thread ownership and the host
    // exclusion contract still apply. A stale revision fails Save rather
    // than selecting whichever unrelated preference happens to be current.
    const auto saved=FC4SaveFpsConfig(path,accepted.revision,expectedDiskMode);
    *out={{accepted.revision,accepted.mode},saved};
    return saved==S_OK?S_OK:S_FALSE;
}
extern "C" HRESULT WINAPI FC4FpsMenuClose(UINT64 token) noexcept {
    std::lock_guard<std::mutex> lock(menuMutex);
    const auto hr=authorize(token);if(hr!=S_OK)return hr;
    menu.close();activeToken=0;uiOwner=0;return S_OK;
}
