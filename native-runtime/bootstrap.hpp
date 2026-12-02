#pragma once
#include "native_hooks.hpp"
#ifdef _WIN32
#include <dxgi.h>
#ifdef FC4D3D11Bridge_EXPORTS
#define FC4_BRIDGE_API __declspec(dllexport)
#else
#define FC4_BRIDGE_API __declspec(dllimport)
#endif
enum FC4BridgeState : UINT { FC4Idle=0, FC4Armed=1, FC4Attached=2, FC4AttachFailed=3 };
// Explicitly controlled host only. All lifecycle calls, observations and rendering
// must occur on the same thread, with no simultaneous D3D work. Do not unload
// the module while attached or after a failed stop. Not a drop-in d3d11.dll.
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeArm() noexcept;
// Opt in before device creation. One new report after 32 observations and
// capture completion, or at deadline successful Presents. No automatic retry.
// Absolute path, never overwrite. File I/O occurs once on render thread.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeScheduleReport(const wchar_t* absolutePath,UINT deadline,BOOL captureConstants) noexcept;
// Optional manual trigger: configure a new absolute marker path while armed,
// after scheduling. No sample budget consumed before the marker is observed.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeWaitForMarker(const wchar_t* absolutePath) noexcept;
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeEnableRenderDiscovery() noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeReportResult() noexcept;
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgePresentWatching() noexcept;
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeStop() noexcept;
extern "C" FC4_BRIDGE_API UINT WINAPI FC4BridgeStatus() noexcept;
extern "C" FC4_BRIDGE_API UINT WINAPI FC4BridgeObservationCount() noexcept;
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeReadObservation(UINT index, FC4Observation* out) noexcept;
struct FC4FrameEvidence { FC4Observation temporal; FC4TargetInfo backBuffer; UINT presentationInterval; }; // 0 unknown; not engine frame ID
// Backbuffer descriptor sampled alongside the temporal observation, if available.
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeReadFrameEvidence(UINT index, FC4FrameEvidence* out) noexcept;
// Indicates whether the parent factory hook was installed; not game compatibility.
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeFactoryWatching() noexcept;
extern "C" FC4_BRIDGE_API BOOL WINAPI FC4BridgeReadSwapChain(FC4SwapInfo* out) noexcept;
// Optional one-shot constant capture and explicit report export, owner thread.
// Call outside draws. The report never overwrites an existing file.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeArmConstants() noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeWriteReport(const wchar_t* absolutePath) noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeCreateDevice(
    IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
    ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**) noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeCreateDeviceAndSwapChain(
    IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
    const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**, ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**) noexcept;
#endif
