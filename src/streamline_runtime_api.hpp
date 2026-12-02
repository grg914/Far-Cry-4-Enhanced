#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>
#ifdef FC4Streamline_EXPORTS
#define FC4_SL_API __declspec(dllexport)
#else
#define FC4_SL_API __declspec(dllimport)
#endif
struct FC4SlHandle;
// Single explicit controlled-host session, before the first graphics hooks.
// Directory must be trusted, local and contain the four exact audited binaries.
// Opening resolves exports only; no SDK initialization, rendering or OTA.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlOpen(const wchar_t* directory,FC4SlHandle**) noexcept;
// Caller must supply its legitimately assigned NVIDIA identity, not a guessed ID.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlStart(FC4SlHandle*,UINT width,UINT height,
    BOOL experimentalM,UINT appId,const char* projectId,BOOL beforeGraphics) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlBindDevice(FC4SlHandle*,ID3D11Device*) noexcept;
struct FC4SlRenderSize {
    UINT optimalWidth,optimalHeight,minWidth,minHeight,maxWidth,maxHeight;
};
extern "C" FC4_SL_API HRESULT WINAPI FC4SlQueryOptimal(FC4SlHandle*,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// Upgrade the caller's owning swapchain reference in place immediately after creation.
// Caller must use the returned pointer, even on error, and never keep an obsolete copy.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlBindPresentation(FC4SlHandle*,IDXGISwapChain**,BOOL beforeFirstUse) noexcept;
extern "C" FC4_SL_API HRESULT WINAPI FC4SlPrepare(FC4SlHandle*,BOOL hdr,BOOL autoExposure,float preExposure,FC4SlRenderSize*) noexcept;
// Stop SDK first, then release all upgraded interfaces before closing/unloading the host.
// Caller explicitly attests release by calling FC4SlClose after this sequence.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlShutdown(FC4SlHandle*) noexcept;
// Raw last sl::Result numeric value for diagnostics. HRESULT reports wrapper errors.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlLastResult(FC4SlHandle*,std::int32_t*) noexcept;
// Stop before destroying graphics objects; retain the handle if shutdown fails.
extern "C" FC4_SL_API HRESULT WINAPI FC4SlClose(FC4SlHandle*) noexcept;
#endif
