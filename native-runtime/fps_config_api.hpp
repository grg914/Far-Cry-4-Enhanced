#pragma once
#include "native_hooks.hpp"
// Explicit host operations, NOT automatic menu persistence. The host supplies
// a trusted existing absolute local Enhanced.cfg path and excludes other file
// and preference writers for the entire load/save. No game/profile writes.
// Load submits a revision-conditional preference change. Save requires the
// exact expected runtime revision and separately expected on-disk FPS mode.
// Disk and runtime are separate transactions; inspect each HRESULT.
extern "C" FC4_API HRESULT WINAPI FC4LoadFpsConfig(const wchar_t* path,UINT64 expectedRevision,FC4FpsPreference*) noexcept;
extern "C" FC4_API HRESULT WINAPI FC4SaveFpsConfig(const wchar_t* path,UINT64 expectedRevision,UINT expectedDiskMode) noexcept;
