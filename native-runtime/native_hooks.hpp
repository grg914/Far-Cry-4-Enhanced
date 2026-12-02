#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <dxgi.h>
#include <cstdint>
#ifdef FC4Enhanced_EXPORTS
#define FC4_API __declspec(dllexport)
#else
#define FC4_API __declspec(dllimport)
#endif
enum FC4MatchKind : UINT { FC4MatchUnknown=0, FC4MatchSignature=1, FC4MatchReflection=2 };
struct FC4TargetInfo { UINT width, height, samples, format; };
struct FC4Observation {
    UINT width[5], height[5], samples[5], format[5];
    UINT constantBytes;
    UINT matchKind;
    FC4TargetInfo output, depth;
    char shaderSha256[65];
};
struct FC4SwapInfo {
    UINT width,height,format,samples,bufferCount,swapEffect;
    BOOL windowed;
    BOOL hdrDisplay,float16Flip,scRgbPresent;
    float maxLuminance;
    HRESULT hdrQueryResult;
};
using FC4Sink = void (WINAPI*)(const FC4Observation*) noexcept;
// Explicit host only: call on the render thread, before creating shaders, while
// all D3D calls are quiescent. No automatic injection or loader-lock work.
extern "C" FC4_API BOOL WINAPI FC4Start(ID3D11Device*, ID3D11DeviceContext*, FC4Sink) noexcept;
// Same quiescent render thread; on failure retain module and retry. Do not unload.
extern "C" FC4_API BOOL WINAPI FC4Stop() noexcept;
extern "C" FC4_API UINT WINAPI FC4CreatedShaders() noexcept;
// Opt-in factory interception in an existing, quiescent owner-thread session.
// Captures the first successful legacy CreateSwapChain for the observed device.
// Retains the chain until FC4Stop; no retained backbuffer or view references.
extern "C" FC4_API BOOL WINAPI FC4WatchFactory(IDXGIFactory*) noexcept;
// Explicit owner-thread query; refreshes the actual backbuffer after a resize.
extern "C" FC4_API BOOL WINAPI FC4ReadSwapChain(FC4SwapInfo*) noexcept;
// Adopt an already-created chain only if it belongs to the observed device.
extern "C" FC4_API BOOL WINAPI FC4AdoptSwapChain(IDXGISwapChain*) noexcept;
// Lightweight bounded-sample query, without display/HDR discovery.
extern "C" FC4_API BOOL WINAPI FC4ReadBackBuffer(FC4TargetInfo*) noexcept;
#endif
