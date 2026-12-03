#pragma once
#include "native_hooks.hpp"
// Controlled host only. Caller proves Enhanced panel ownership, maps its
// isolated FPS row and routes only matching events. No stock option IDs,
// automatic engine hooks, persistence or interpretation of unrelated Send.
// All calls on the opening UI thread; close before host/module destruction.
// Token is not a pointer and is never reused within one loaded DLL lifetime.
struct FC4FpsMenuView {UINT index,value;BOOL dirty;};
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuOpen(UINT index,UINT offValue,UINT fpsValue,UINT64* token) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuRead(UINT64 token,FC4FpsMenuView*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuChange(UINT64 token,UINT index,UINT value) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuReset(UINT64 token) noexcept;
// Exact bounded ASCII payload, explicit length (no NUL terminator required).
// S_OK means preference accepted; not display visibility or disk persistence.
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuApply(UINT64 token,const char* payload,UINT length) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuClose(UINT64 token) noexcept;
