#pragma once
#include <d3d11.h>
#include <dxgi.h>
#ifdef FC4Enhanced_EXPORTS
#define FC4_HDR_API __declspec(dllexport)
#else
#define FC4_HDR_API __declspec(dllimport)
#endif
struct FC4HdrHandle;
// Explicit controlled host, same quiescent immediate-context thread for every call.
// The caller is responsible for proving linear pre-tonemap input, calibrated white,
// separate straight-alpha UI and the correct engine render boundary.
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrCreate(ID3D11DeviceContext*, FC4HdrHandle**) noexcept;
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrRender(FC4HdrHandle*, ID3D11ShaderResourceView* scene,
    ID3D11ShaderResourceView* ui, ID3D11RenderTargetView* output, float peak, float paperWhite, float uiWhite) noexcept;
// Extended controlled-host API. Per-frame relative exposure and near-black
// cutoff affect scene only. Caller must not apply native exposure twice.
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrRenderCalibrated(FC4HdrHandle*, ID3D11ShaderResourceView* scene,
    ID3D11ShaderResourceView* ui, ID3D11RenderTargetView* output, float peak, float paperWhite, float uiWhite,
    float exposureEv, float blackClipNits) noexcept;
// Query-guarded controlled-host variant. Requires FC4Start on the same
// immediate context with FC4_ENHANCED_HDR_QUERY_GUARD=1 set before startup.
// Start before the first application Begin/End query on that context.
// Refuses active/unknown queries, opaque command-list history, wrong thread,
// context, or hook lifecycle; the observer lock is held for the full pass.
// This does not prove the scene/UI color contract or a valid Dunia draw boundary.
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrRenderGuarded(FC4HdrHandle*, ID3D11ShaderResourceView* scene,
    ID3D11ShaderResourceView* ui, ID3D11RenderTargetView* output, float peak, float paperWhite, float uiWhite,
    float exposureEv, float blackClipNits) noexcept;
// Explicit opt-in; only an existing single-sampled FP16 flip chain on a verified
// HDR output. Does not resize, present, bind, or restore the host's color space.
// Caller owns the swapchain and must revalidate after output/format changes.
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrConfigureOutput(FC4HdrHandle*, IDXGISwapChain*) noexcept;
extern "C" FC4_HDR_API HRESULT WINAPI FC4HdrDestroy(FC4HdrHandle*) noexcept;
