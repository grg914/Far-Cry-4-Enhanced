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
// Optional typed connection to the separately loaded FC4Streamline.dll.
// Exact signatures of FC4SlStartProjectDeferred, FC4SlBindDevice,
// FC4SlBindPresentation; the owner retains the handle and module lifetime.
struct FC4SlHandle;
struct FC4EarlyStartupApi {
    HRESULT (WINAPI *start)(FC4SlHandle*,UINT,BOOL,const char*,const char*,BOOL) noexcept;
    HRESULT (WINAPI *device)(FC4SlHandle*,ID3D11Device*) noexcept;
    HRESULT (WINAPI *presentation)(FC4SlHandle*,IDXGISwapChain**,BOOL) noexcept;
};
enum FC4EarlyPhase : UINT {FC4EarlyIdle,FC4EarlyArmed,FC4EarlyCreating,FC4EarlyDeviceBound,FC4EarlyPresentationBound,FC4EarlyFailed,FC4EarlyInitialized};
struct FC4EarlyStatus {UINT phase;HRESULT result;};
// Explicit host selects the next real graphics creation, not an arbitrary
// probe. Arm before any graphics creation; all calls on the same startup
// thread, no concurrent graphics work. No automatic SDK load or borrowed ID.
// Mutually exclusive with diagnostic bridge. Failure is one-shot, no retry.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeArmEarlyStartup(
    FC4SlHandle*,const FC4EarlyStartupApi*,UINT,BOOL,const char*,const char*) noexcept;
// Alternative explicit primary-device selection. Initialize the SDK now,
// before graphics; subsequent forwarded probe/secondary creations stay native.
// The host chooses the actual main device, then binds the owning swapchain
// before first use. Neither the first device nor first Present proves identity.
// Existing enum values and old automatic-next-creation ABI remain unchanged.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeStartSelectedStartup(
    FC4SlHandle*,const FC4EarlyStartupApi*,UINT,BOOL,const char*,const char*) noexcept;
// Real selected DLAA lifecycle, using the existing SDK ABI without loading
// vendor DLLs in this module. Caller supplies the actual FC4SlAttachNativeDlaa
// and FC4SlDetachNativeDlaa exports and the per-frame evidence provider.
// Start before graphics, bind the explicit device before scene shaders and
// transfer to the final render owner before the owning chain is bound. The
// pre-chain native hook transfer retains registered shaders. Then upgrade the
// actual owning swapchain before first use. Never select probe devices/chains.
struct FC4SlNativeDlaaFrame;
using FC4EarlyDlaaInstaller=decltype(&FC4SetNativeDlaaRouteWithInputs);
using FC4EarlyDlaaProvider=HRESULT (WINAPI*)(void*,ID3D11DeviceContext*,UINT,FC4SlNativeDlaaFrame*) noexcept;
struct FC4EarlyDlaaApi {
    HRESULT (WINAPI* attach)(FC4SlHandle*,IDXGISwapChain*,FC4EarlyDlaaInstaller,
        void*,FC4EarlyDlaaProvider,BOOL,UINT) noexcept;
    HRESULT (WINAPI* detach)(FC4SlHandle*,BOOL) noexcept;
    void* user;
    FC4EarlyDlaaProvider provider;
    BOOL linearNonPreExposedScene;
    UINT frameBase;
};
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeStartSelectedDlaa(
    FC4SlHandle*,const FC4EarlyStartupApi*,const FC4EarlyDlaaApi*,const char* project,const char* version) noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeStopSelectedDlaa(BOOL graphicsQuiescent) noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeBindSelectedDevice(ID3D11Device*,BOOL primaryVerified) noexcept;
using FC4EarlyTransferOwner=HRESULT (WINAPI *)(FC4SlHandle*,DWORD,BOOL) noexcept;
// Optional one-time host-synchronized transfer BEFORE the presentation bind.
// The target must wait for this call to complete; no concurrent graphics/SDK
// operations. After selected device bind, only a multithreaded device with
// paused observations and no adopted chain may transfer its native hooks.
// The callback is the exact FC4SlTransferStartupOwner export.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeTransferEarlyOwner(FC4EarlyTransferOwner,DWORD,BOOL quiescent) noexcept;
// For split creation only: call immediately on the factory's owning result,
// before its first use. Use the returned pointer even if upgrade fails.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeBindEarlyPresentation(IDXGISwapChain**,BOOL) noexcept;
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeReadEarlyStatus(FC4EarlyStatus*) noexcept;
// Host owns shutdown/close and release of upgraded interfaces. Explicitly
// attest completion and quiescence; this never calls SDK or frees the handle.
extern "C" FC4_BRIDGE_API HRESULT WINAPI FC4BridgeClearEarlyStartup(BOOL) noexcept;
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
