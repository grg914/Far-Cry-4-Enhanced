#pragma once
#include "native_hooks.hpp"
// Controlled host only. Caller proves Enhanced panel ownership, maps its
// isolated FPS row and routes only matching events. No stock option IDs,
// automatic engine hooks, implicit persistence or interpretation of unrelated Send.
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
// Optional explicit Apply+Save operation. S_OK = both succeeded; S_FALSE =
// runtime preference accepted, persistence failed (inspect persistence).
// On FAILED(hr), no successful Apply and output untouched. Do not interpret
// SUCCEEDED(hr) as disk success. The caller owns the trusted existing absolute
// Enhanced.cfg path and excludes competing preference/file writers, as in
// FC4SaveFpsConfig. These are separate transactions, not a rollback guarantee.
// Retry using the same staged payload and current expected on-disk mode.
// Result reports the exact accepted snapshot, not a later preference read.
struct FC4FpsMenuCommitResult {FC4FpsPreference accepted;HRESULT persistence;};
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuApplyAndSave(UINT64 token,const char* payload,UINT length,
    const wchar_t* path,UINT expectedDiskMode,FC4FpsMenuCommitResult*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4FpsMenuClose(UINT64 token) noexcept;
