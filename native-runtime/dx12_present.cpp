#include "dx12_present.hpp"
#include <d3d11_4.h>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <d3dcompiler.h>
#include <dcomp.h>
#include <wrl/client.h>
#include <windows.h>
#include <atomic>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <new>
using Microsoft::WRL::ComPtr;

namespace fc4native {

// ---- HDR curve (same formulas as the pixel shader below)
float hdrCurve(float x) noexcept {
    if (!(x > 0.f)) return 0.f;
    const float t = x * (10.f * x + 1.3f) / ((9.78f * x + 4.8f) * x + 1.5f);
    return t > 1.f ? 1.f : t;
}
float hdrShoulder(float y, float knee, float maxRatio) noexcept {
    if (!(y > knee)) return hdrCurve(y);
    const float tk = hdrCurve(knee);
    const float slope = (hdrCurve(knee + 0.01f) - tk) / 0.01f;
    const float room = maxRatio - tk;
    if (!(room > 0.001f) || !(slope > 0.f)) return hdrCurve(y);
    return tk + room * (1.f - std::exp(-(y - knee) * slope / room));
}
float hdrGain(float y, float knee, float maxRatio) noexcept {
    const float t = hdrCurve(y);
    return t > 1e-4f ? hdrShoulder(y, knee, maxRatio) / t : 1.f;
}

namespace {
constexpr UINT kBuffers = 3;
// Pass 293: Streamline's stand-in and real swap chains (process lifetime).
std::atomic<const void*> gFgProxyChain{nullptr}, gFgNativeChain{nullptr};

// Pass 293: a window inside the game's window. Windows allows one flip swap
// chain per window; when the game's window refuses ours (E_ACCESSDENIED,
// "optimizations for windowed games"), frame generation presents into this
// child instead (DirectComposition cannot go through Streamline). Idea from
// FarCry4-DLSS 0.2.2 (MIT, inner_window.cpp); own code.
struct InnerWindow {
    HWND outer{};
    std::atomic<HWND> inner{nullptr};
    HANDLE created{};
    bool visibleRequested{}; // render-thread only
    static DWORD WINAPI run(void* p) {
        auto* w = static_cast<InnerWindow*>(p);
        RECT r{}; GetClientRect(w->outer, &r);
        // Disabled: mouse and keyboard go through to the game's window.
        // A failed/timed-out setup must never leave a blank child covering the game.
        HWND child = CreateWindowExW(WS_EX_NOPARENTNOTIFY, L"STATIC", L"", WS_CHILD | WS_DISABLED,
                                   0, 0, r.right, r.bottom, w->outer, nullptr, nullptr, nullptr);
        w->inner.store(child, std::memory_order_release);
        SetEvent(w->created);
        MSG m;
        while (child && GetMessageW(&m, nullptr, 0, 0) > 0) DispatchMessageW(&m);
        return 0;
    }
    HWND create(HWND game) noexcept {
        outer = game;
        created = CreateEventW(nullptr, TRUE, FALSE, nullptr);
        if (!created) return nullptr;
        HANDLE t = CreateThread(nullptr, 0, run, this, 0, nullptr);
        if (!t) return nullptr;
        CloseHandle(t);
        return WaitForSingleObject(created, 2000) == WAIT_OBJECT_0 ? inner.load(std::memory_order_acquire) : nullptr;
    }
    bool setVisible(bool show) noexcept {
        HWND child = inner.load(std::memory_order_acquire);
        if (!child) return !show;
        if (visibleRequested == show) return true;
        if (!ShowWindowAsync(child, show ? SW_SHOWNOACTIVATE : SW_HIDE)) return false;
        visibleRequested = show;
        return true;
    }
    void follow() const noexcept {
        HWND child = inner.load(std::memory_order_acquire);
        RECT o{}, i{};
        if (!child || !GetClientRect(outer, &o) || !GetClientRect(child, &i) || EqualRect(&o, &i) || IsRectEmpty(&o)) return;
        SetWindowPos(child, nullptr, 0, 0, o.right, o.bottom, SWP_NOZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS);
    }
};

constexpr char kVertex[] = R"(
float4 main(uint i : SV_VertexID) : SV_Position { float2 uv = float2((i << 1) & 2, i & 2); return float4(uv * float2(2, -2) + float2(-1, 1), 0, 1); }
)";
// Final: the game's back buffer (sRGB-encoded 8/10-bit). Sdr: compose output
// before the interface. Scene/Bloom: compose inputs (linear). Output: scRGB.
constexpr char kPixel[] = R"(
Texture2D<float4> Final : register(t0);
Texture2D<float4> Sdr : register(t1);
Texture2D<float4> Scene : register(t2);
Texture2D<float4> Bloom : register(t3);
SamplerState Lin : register(s0);
cbuffer P : register(b0) { float Scale, Knee, MaxRatio, HudTol; float2 InvSize; uint Expand, HasBloom; };
float3 toLinear(float3 c) { c = saturate(c); return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4); }
float T(float x) { x = max(x, 0); return saturate(x * (10 * x + 1.3) / ((9.78 * x + 4.8) * x + 1.5)); }
float H(float y) {
    if (y <= Knee) return T(y);
    float tk = T(Knee), slope = (T(Knee + 0.01) - tk) / 0.01, room = MaxRatio - tk;
    if (room <= 0.001 || slope <= 0) return T(y);
    return tk + room * (1 - exp(-(y - Knee) * slope / room));
}
float4 main(float4 pos : SV_Position) : SV_Target {
    int2 p = int2(pos.xy);
    float3 f = Final.Load(int3(p, 0)).rgb;
    float3 lin = toLinear(f);
    if (Expand) {
        float3 s = Sdr.Load(int3(p, 0)).rgb;
        float3 delta = abs(f - s);
        float distanceToScene = max(delta.r, max(delta.g, delta.b));
        if (distanceToScene < HudTol) {
            float2 uv = (float2(p) + 0.5) * InvSize;
            float3 sc = Scene.SampleLevel(Lin, uv, 0).rgb;
            if (HasBloom) sc += Bloom.SampleLevel(Lin, uv, 0).rgb;
            float y = max(dot(sc, float3(0.2126, 0.7152, 0.0722)), 0);
            float t = T(y);
            // Fade at antialiased UI boundaries instead of toggling the
            // entire highlight gain on a single UNORM step. Keep hue.
            if (all(isfinite(sc)) && y > Knee && t > 1e-4) {
                float weight = 1 - smoothstep(0.5 / 255.0, HudTol, distanceToScene);
                float upper = MaxRatio / max(max(lin.r, max(lin.g, lin.b)), 1e-4);
                lin *= lerp(1.0, clamp(H(y) / t, 1.0, upper), weight);
            }
        }
    }
    return float4(lin * Scale, 1);
}
)";

bool hdrSource(ID3D11Device* device, ID3D11ShaderResourceView* srv, UINT w=0, UINT h=0) noexcept {
    if (!srv) return false;
    ComPtr<ID3D11Device> owner; srv->GetDevice(owner.GetAddressOf());
    if (owner.Get()!=device) return false;
    D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; srv->GetDesc(&vd);
    if (vd.ViewDimension != D3D11_SRV_DIMENSION_TEXTURE2D || vd.Texture2D.MostDetailedMip != 0) return false;
    if (vd.Texture2D.MipLevels!=1) return false;
    if (w) {
        // Sdr.Load must read encoded values. An sRGB view decodes twice.
        if (vd.Format!=DXGI_FORMAT_R8G8B8A8_UNORM && vd.Format!=DXGI_FORMAT_B8G8R8A8_UNORM &&
            vd.Format!=DXGI_FORMAT_R10G10B10A2_UNORM) return false;
    } else if (vd.Format!=DXGI_FORMAT_R16G16B16A16_FLOAT && vd.Format!=DXGI_FORMAT_R11G11B10_FLOAT &&
               vd.Format!=DXGI_FORMAT_R32G32B32A32_FLOAT) return false;
    ComPtr<ID3D11Resource> resource; srv->GetResource(resource.GetAddressOf());
    ComPtr<ID3D11Texture2D> texture;
    if (!resource || FAILED(resource.As(&texture))) return false;
    D3D11_TEXTURE2D_DESC td{}; texture->GetDesc(&td);
    return (!w || (td.Width == w && td.Height == h)) && td.SampleDesc.Count == 1 &&
        td.ArraySize==1 && td.MipLevels==1;
}

struct SharedTexture {
    ComPtr<ID3D11Texture2D> d11;
    ComPtr<ID3D12Resource> d12;
    ComPtr<ID3D11RenderTargetView> rtv;
    UINT w{}, h{}; DXGI_FORMAT f{};
    void reset() noexcept { rtv.Reset(); d12.Reset(); d11.Reset(); w = h = 0; f = DXGI_FORMAT_UNKNOWN; }
};
struct SharedFence { ComPtr<ID3D12Fence> d12; ComPtr<ID3D11Fence> d11; };

// Windows "SDR content brightness" of the display named by the output (nits).
float windowsSdrWhite(const wchar_t* gdiName) noexcept {
    UINT32 np = 0, nm = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &np, &nm) != ERROR_SUCCESS || !np || np > 64 || nm > 128) return 0.f;
    DISPLAYCONFIG_PATH_INFO paths[64]; DISPLAYCONFIG_MODE_INFO modes[128];
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &np, paths, &nm, modes, nullptr) != ERROR_SUCCESS) return 0.f;
    for (UINT32 i = 0; i < np; ++i) {
        DISPLAYCONFIG_SOURCE_DEVICE_NAME src{};
        src.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME; src.header.size = sizeof(src);
        src.header.adapterId = paths[i].sourceInfo.adapterId; src.header.id = paths[i].sourceInfo.id;
        if (DisplayConfigGetDeviceInfo(&src.header) != ERROR_SUCCESS || std::wcscmp(src.viewGdiDeviceName, gdiName) != 0) continue;
        struct { DISPLAYCONFIG_DEVICE_INFO_HEADER header; ULONG level; } white{}; // DISPLAYCONFIG_SDR_WHITE_LEVEL
        white.header.type = static_cast<DISPLAYCONFIG_DEVICE_INFO_TYPE>(11);  // DISPLAYCONFIG_DEVICE_INFO_GET_SDR_WHITE_LEVEL
        white.header.size = sizeof(white);
        white.header.adapterId = paths[i].targetInfo.adapterId; white.header.id = paths[i].targetInfo.id;
        if (DisplayConfigGetDeviceInfo(&white.header) != ERROR_SUCCESS || !white.level) return 0.f;
        return float(white.level) / 1000.f * 80.f;
    }
    return 0.f;
}

bool convertibleSdr(DXGI_FORMAT f) noexcept {
    switch (f) {
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R10G10B10A2_UNORM: return true;
    default: return false;
    }
}
DXGI_FORMAT chainFormatFor(DXGI_FORMAT f) noexcept { // flip chains take no _SRGB formats
    if (f == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB) return DXGI_FORMAT_B8G8R8A8_UNORM;
    if (f == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) return DXGI_FORMAT_R8G8B8A8_UNORM;
    return f;
}
struct Restore {
    ID3D11DeviceContext1* ctx; ComPtr<ID3DDeviceContextState> old;
    Restore(ID3D11DeviceContext1* c, ID3DDeviceContextState* s) : ctx(c) { ctx->SwapDeviceContextState(s, old.GetAddressOf()); }
    ~Restore() { ctx->ClearState(); ctx->SwapDeviceContextState(old.Get(), nullptr); }
};
} // namespace

struct Dx12Presenter::Impl {
    enum class State { undecided, running, off } state{State::undecided};
    const char* why{""};
    HRESULT failureHr{S_OK}, initialSwapHr{S_OK};
    HWND window{};
    ComPtr<ID3D11Device5> d11;
    ComPtr<ID3D11DeviceContext4> c11;
    ComPtr<IDXGIFactory5> factory;
    ComPtr<ID3D12Device> d12;
    ComPtr<ID3D12CommandQueue> queue;
    ComPtr<IDXGISwapChain4> chain;
    ComPtr<IDCompositionDevice> compDevice;
    ComPtr<IDCompositionTarget> compTarget;
    ComPtr<IDCompositionVisual> compVisual;
    bool composition{},compAttached{};
    HRESULT compositionHr{S_OK};
    struct Picture { ComPtr<ID3D12Resource> tex; ComPtr<ID3D12CommandAllocator> alloc; ComPtr<ID3D12GraphicsCommandList> list; UINT64 usedBy{}; } pics[kBuffers];
    SharedTexture shared;
    SharedFence d11Done, d12Done;
    // Pass 293: frame generation
    FrameGen fg;
    bool fgOn{};
    ComPtr<IDXGIFactory2> fgFactory;      // our own factory, its stand-in creates the chain
    ID3D12Device* fgDeviceProxy{};        // Streamline stand-ins (process lifetime)
    IDXGIFactory2* fgFactoryProxy{};
    InnerWindow* innerWindow{};
    SharedTexture fgDepth, fgMotion, fgHud;
    int fgFrames{};
    HANDLE event{};
    UINT64 frame{};
    UINT w{}, h{}; DXGI_FORMAT gameFormat{}, format{};
    bool tearing{};
    // HDR pass (D3D11)
    bool hdrAttempted{}, hdrFailed{};
    ComPtr<ID3DDeviceContextState> scratch;
    ComPtr<ID3D11VertexShader> vs; ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11Buffer> params; ComPtr<ID3D11RasterizerState> raster; ComPtr<ID3D11SamplerState> sampler;
    ComPtr<ID3D11Texture2D> copy; ComPtr<ID3D11ShaderResourceView> copySrv; D3D11_TEXTURE2D_DESC copyDesc{};
    // display
    bool displayHdr{}; float maxLum{}, sdrWhite{}; unsigned displayCheck{};
    PresenterStats st{};
    double copyAcc{}, waitAcc{}, swapAcc{}, maxMs{}; unsigned copyN{};
    bool untrackedSubmission{};
    LARGE_INTEGER qpf{};

    void detachComposition() noexcept {
        if(compTarget&&compDevice&&compAttached){
            compTarget->SetRoot(nullptr);compDevice->Commit();compAttached=false;
        }
    }
    void suspendOutput() noexcept {
        if (innerWindow) innerWindow->setVisible(false);
        detachComposition();
        if (fgOn) fg.pause();
    }
    bool fail(const char* reason, HRESULT hr = E_FAIL) noexcept {
        suspendOutput();why=reason;failureHr=hr;state=State::off;
        // Retire an ordinary HWND chain on permanent failure if its work has
        // completed. Never release a Streamline stand-in or untracked work.
        if (chain && !composition && !fgDeviceProxy && idle()) {
            for (auto& p : pics) p.tex.Reset();
            chain.Reset();
        }
        return false;
    }
    bool compositionGrid(UINT width,UINT height)const noexcept {
        RECT r{};DWORD pid=0;
        return window&&GetWindowThreadProcessId(window,&pid)&&pid==GetCurrentProcessId()&&
            GetClientRect(window,&r)&&r.right>r.left&&r.bottom>r.top&&
            UINT(r.right-r.left)==width&&UINT(r.bottom-r.top)==height;
    }
    HRESULT createComposition(DXGI_SWAP_CHAIN_DESC1 cd,IDXGISwapChain1** out) noexcept {
        if(!out||*out||!compositionGrid(cd.Width,cd.Height))return E_INVALIDARG;
        // Use the system DLL; keep the module loaded for COM object's lifetime.
        static HMODULE dll=LoadLibraryExW(L"dcomp.dll",nullptr,LOAD_LIBRARY_SEARCH_SYSTEM32);
        using Create=HRESULT(WINAPI*)(IDXGIDevice*,REFIID,void**);
        auto create=dll?reinterpret_cast<Create>(GetProcAddress(dll,"DCompositionCreateDevice")):nullptr;
        if(!create)return E_NOINTERFACE;
        ComPtr<IDXGIDevice> dx;HRESULT hr=d11.As(&dx);if(FAILED(hr))return hr;
        ComPtr<IDCompositionDevice> dev;ComPtr<IDCompositionTarget> target;ComPtr<IDCompositionVisual> visual;
        hr=create(dx.Get(),IID_PPV_ARGS(dev.GetAddressOf()));if(FAILED(hr))return hr;
        // Refuse an already occupied composition target; do not steal it.
        hr=dev->CreateTargetForHwnd(window,TRUE,target.GetAddressOf());if(FAILED(hr))return hr;
        hr=dev->CreateVisual(visual.GetAddressOf());if(FAILED(hr))return hr;
        cd.Flags=0;cd.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
        cd.Scaling=DXGI_SCALING_STRETCH;cd.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        ComPtr<IDXGISwapChain1> candidate;
        hr=factory->CreateSwapChainForComposition(queue.Get(),&cd,nullptr,candidate.GetAddressOf());
        if(FAILED(hr))return hr;
        if(!candidate)return E_UNEXPECTED;
        hr=visual->SetContent(candidate.Get());if(FAILED(hr))return hr;
        // Attach only after a successful first Present: no empty visual.
        compDevice=dev;compTarget=target;compVisual=visual;composition=true;tearing=false;
        *out=candidate.Detach();return S_OK;
    }
    bool attachComposition() noexcept {
        if(!composition||compAttached)return true;
        if(!compTarget||!compDevice||!compVisual)return false;
        HRESULT hr=compTarget->SetRoot(compVisual.Get());
        if(SUCCEEDED(hr)){compAttached=true;hr=compDevice->Commit();}
        if(FAILED(hr)){detachComposition();compositionHr=hr;return false;}
        return true;
    }

    bool waitFor(UINT64 value) noexcept {
        if (!value) return true;
        const auto done = d12Done.d12->GetCompletedValue();
        if (done == UINT64_MAX) return false; // device removal
        if (presenterFenceReached(done,value)) return true;
        return ResetEvent(event) && SUCCEEDED(d12Done.d12->SetEventOnCompletion(value,event)) &&
            WaitForSingleObject(event,2000)==WAIT_OBJECT_0 &&
            presenterFenceReached(d12Done.d12->GetCompletedValue(),value);
    }
    bool idle() noexcept { return !untrackedSubmission && waitFor(frame); }

    bool makeShared(UINT tw, UINT th, DXGI_FORMAT f) noexcept { return makeSharedTexture(shared, tw, th, f); }
    bool makeSharedTexture(SharedTexture& shared, UINT tw, UINT th, DXGI_FORMAT f) noexcept {
        if (shared.d11 && shared.w == tw && shared.h == th && shared.f == f) return true;
        shared.reset();
        D3D11_TEXTURE2D_DESC td{}; td.Width = tw; td.Height = th; td.MipLevels = td.ArraySize = td.SampleDesc.Count = 1;
        td.Format = f; td.Usage = D3D11_USAGE_DEFAULT; td.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        td.MiscFlags = D3D11_RESOURCE_MISC_SHARED_NTHANDLE | D3D11_RESOURCE_MISC_SHARED;
        if (FAILED(d11->CreateTexture2D(&td, nullptr, shared.d11.GetAddressOf()))) return false;
        ComPtr<IDXGIResource1> res; HANDLE handle{};
        if (FAILED(shared.d11.As(&res)) || FAILED(res->CreateSharedHandle(nullptr, GENERIC_ALL, nullptr, &handle))) { shared.reset(); return false; }
        const HRESULT hr = d12->OpenSharedHandle(handle, IID_PPV_ARGS(shared.d12.GetAddressOf()));
        CloseHandle(handle);
        if (FAILED(hr) || FAILED(d11->CreateRenderTargetView(shared.d11.Get(), nullptr, shared.rtv.GetAddressOf()))) { shared.reset(); return false; }
        shared.w = tw; shared.h = th; shared.f = f;
        return true;
    }
    bool makeFence(SharedFence& sf) noexcept {
        HANDLE handle{};
        if (FAILED(d12->CreateFence(0, D3D12_FENCE_FLAG_SHARED, IID_PPV_ARGS(sf.d12.GetAddressOf()))) ||
            FAILED(d12->CreateSharedHandle(sf.d12.Get(), nullptr, GENERIC_ALL, nullptr, &handle))) return false;
        const HRESULT hr = d11->OpenSharedFence(handle, IID_PPV_ARGS(sf.d11.GetAddressOf()));
        CloseHandle(handle);
        return SUCCEEDED(hr);
    }
    bool takeBuffers() noexcept {
        for (UINT i = 0; i < kBuffers; ++i) if (FAILED(chain->GetBuffer(i, IID_PPV_ARGS(pics[i].tex.ReleaseAndGetAddressOf())))) return false;
        return true;
    }
    bool setColorSpace() noexcept {
        const DXGI_COLOR_SPACE_TYPE cs = format == DXGI_FORMAT_R16G16B16A16_FLOAT ? DXGI_COLOR_SPACE_RGB_FULL_G10_NONE_P709 : DXGI_COLOR_SPACE_RGB_FULL_G22_NONE_P709;
        UINT support = 0;
        return SUCCEEDED(chain->CheckColorSpaceSupport(cs,&support))&&(support&DXGI_SWAP_CHAIN_COLOR_SPACE_SUPPORT_FLAG_PRESENT)&&SUCCEEDED(chain->SetColorSpace1(cs));
    }
    // Same size as the game's back buffer; format FP16 for HDR, the game's otherwise.
    bool reshape(UINT nw, UINT nh, DXGI_FORMAT nf) noexcept {
        fg.pause();
        if (!idle()) return false;
        for (auto& p : pics) { p.tex.Reset(); p.usedBy = frame; }
        if (FAILED(chain->ResizeBuffers(kBuffers, nw, nh, nf, tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0))) return false;
        w = nw; h = nh; format = nf;
        // After an HDR -> SDR transition the prior color space cannot be
        // assumed to have changed with the buffer format.
        if(!setColorSpace())return false;
        return takeBuffers();
    }

    bool start(IDXGISwapChain* game, ID3D11Device* device, ID3D11DeviceContext* context, const DisplayOptions& o) noexcept {
        DXGI_SWAP_CHAIN_DESC gd{};
        if (FAILED(game->GetDesc(&gd))) return fail("desc");
        BOOL full = FALSE; if(FAILED(game->GetFullscreenState(&full,nullptr)))return fail("fullscreen_unknown");
        if (full) return fail("exclusive_fullscreen");
        if (gd.SwapEffect == DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL || gd.SwapEffect == DXGI_SWAP_EFFECT_FLIP_DISCARD) return fail("game_chain_flip");
        if (gd.SampleDesc.Count != 1) return fail("game_chain_msaa");
        if (!convertibleSdr(gd.BufferDesc.Format)) return fail("game_chain_format");
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(d11.GetAddressOf()))) || FAILED(context->QueryInterface(IID_PPV_ARGS(c11.GetAddressOf()))))
            return fail("no_d3d11_4");
        ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter;
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(dx.GetAddressOf()))) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) ||
            FAILED(adapter->GetParent(IID_PPV_ARGS(factory.GetAddressOf())))) return fail("no_factory5");
        HMODULE lib = LoadLibraryExW(L"d3d12.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
        auto create = lib ? reinterpret_cast<PFN_D3D12_CREATE_DEVICE>(GetProcAddress(lib, "D3D12CreateDevice")) : nullptr;
        if (!create) return fail("no_d3d12");
        // Pass 293: Streamline has to be loaded before the device exists.
        fgOn = o.frameGenDir && o.frameGenDir[0] && fg.load(o.frameGenDir, adapter.Get());
        if (FAILED(create(adapter.Get(), fgOn ? D3D_FEATURE_LEVEL_12_0 : D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(d12.GetAddressOf())))) return fail("no_d3d12");
        if (fgOn) {
            // Our own factory (not the game's): its Streamline stand-in creates the chain.
            using CreateFactory = HRESULT(WINAPI*)(UINT, REFIID, void**);
            HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");
            auto cf = dxgi ? reinterpret_cast<CreateFactory>(GetProcAddress(dxgi, "CreateDXGIFactory2")) : nullptr;
            ID3D12Device* pd = d12.Get(); IDXGIFactory2* pf = nullptr;
            if (cf && SUCCEEDED(cf(0, IID_PPV_ARGS(fgFactory.GetAddressOf()))) && (pf = fgFactory.Get()) && fg.wrap(&pd, &pf)) {
                fgDeviceProxy = pd; fgFactoryProxy = pf;
            } else fgOn = false;
        }
        D3D12_COMMAND_QUEUE_DESC qd{}; qd.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        // With frame generation the queue comes from the stand-in device.
        if (FAILED((fgOn ? fgDeviceProxy : d12.Get())->CreateCommandQueue(&qd, IID_PPV_ARGS(queue.GetAddressOf())))) return fail("queue");
        event = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (!event || !makeFence(d11Done) || !makeFence(d12Done)) return fail("shared_fence");
        for (auto& p : pics) {
            if (FAILED(d12->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(p.alloc.GetAddressOf()))) ||
                FAILED(d12->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, p.alloc.Get(), nullptr, IID_PPV_ARGS(p.list.GetAddressOf())))) return fail("command_list");
            if (FAILED(p.list->Close())) return fail("command_close");
        }
        BOOL allow = FALSE;
        tearing = SUCCEEDED(factory->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING, &allow, sizeof(allow))) && allow;
        window = gd.OutputWindow; w = gd.BufferDesc.Width; h = gd.BufferDesc.Height;
        gameFormat = gd.BufferDesc.Format; format = chainFormatFor(gameFormat);
        if (!makeShared(w, h, format)) return fail("shared_texture");
        DXGI_SWAP_CHAIN_DESC1 cd{}; cd.Width = w; cd.Height = h; cd.Format = format; cd.SampleDesc.Count = 1;
        cd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT; cd.BufferCount = kBuffers; cd.Scaling = DXGI_SCALING_STRETCH;
        cd.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD; cd.AlphaMode = DXGI_ALPHA_MODE_UNSPECIFIED;
        cd.Flags = tearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        // From here on the window shows Direct3D 12 pictures.
        ComPtr<IDXGISwapChain1> c1;
#if defined(FC4_TEST_HWND_DENIED)
        // Only the dedicated WARP test injects the historical HWND refusal.
        HRESULT hr = E_ACCESSDENIED;
#else
        IDXGIFactory2* maker = fgOn ? fgFactoryProxy : static_cast<IDXGIFactory2*>(factory.Get());
        HRESULT hr = maker->CreateSwapChainForHwnd(queue.Get(), window, &cd, nullptr, nullptr, c1.GetAddressOf());
        if (fgOn && dx12CompositionFallback(hr, bool(c1))) {
            // The game's window refuses a second flip chain: a child window.
            innerWindow = new (std::nothrow) InnerWindow();
            HWND inner = innerWindow ? innerWindow->create(window) : nullptr;
            if (inner) hr = maker->CreateSwapChainForHwnd(queue.Get(), inner, &cd, nullptr, nullptr, c1.GetAddressOf());
            if (FAILED(hr) || !c1) { initialSwapHr = hr; return fail("framegen_window", FAILED(hr) ? hr : E_UNEXPECTED); }
        }
#endif
        initialSwapHr = hr;
        // The tearing flag is optional. The upstream engine-method presenter
        // creates its flip chain without it. Retry only an unsupported/invalid
        // descriptor failure, with no chain returned, on the same window.
        if (FAILED(hr) && !c1 && tearing &&
            (hr == DXGI_ERROR_INVALID_CALL || hr == E_INVALIDARG || hr == DXGI_ERROR_UNSUPPORTED)) {
            cd.Flags = 0;
            tearing = false;
            hr = (fgOn ? fgFactoryProxy : static_cast<IDXGIFactory2*>(factory.Get()))->CreateSwapChainForHwnd(queue.Get(), window, &cd, nullptr, nullptr, c1.GetAddressOf());
        }
        if(!fgOn&&dx12CompositionFallback(hr,bool(c1))){
            compositionHr=createComposition(cd,c1.GetAddressOf());hr=compositionHr;
            if(FAILED(hr)||!c1)return fail("composition_chain",FAILED(hr)?hr:E_UNEXPECTED);
        }
        if (FAILED(hr) || !c1) return fail("swap_chain", FAILED(hr) ? hr : E_UNEXPECTED);
        hr = c1.As(&chain);
        if (FAILED(hr)) return fail("swap_chain", hr);
        if (fgOn) {
            IDXGISwapChain* real = nullptr;
            gFgProxyChain = c1.Get();
            if (fg.start(c1.Get(), &real) && real) gFgNativeChain = real;
            else fgOn = false; // the stand-in chain still presents, without generated frames
        }
        if(!composition)factory->MakeWindowAssociation(window, DXGI_MWA_NO_ALT_ENTER | DXGI_MWA_NO_WINDOW_CHANGES);
        if(!setColorSpace())return fail("color_space");
        if (!takeBuffers()) return fail("buffers");
        QueryPerformanceFrequency(&qpf);
        state = State::running; why = "";
        return true;
    }

    void checkDisplay(IDXGISwapChain* game) noexcept {
        if (displayCheck++ % 240) return;
        ComPtr<IDXGIOutput> out; ComPtr<IDXGIOutput6> out6; DXGI_OUTPUT_DESC1 od{};
        // Composition chains have no associated HWND output. Use the
        // original game's chain solely for monitor information in that route.
        if (FAILED((composition?game:static_cast<IDXGISwapChain*>(chain.Get()))->GetContainingOutput(out.GetAddressOf())) || FAILED(out.As(&out6)) || FAILED(out6->GetDesc1(&od))) { displayHdr = false; return; }
        displayHdr = od.ColorSpace == DXGI_COLOR_SPACE_RGB_FULL_G2084_NONE_P2020;
        maxLum = od.MaxLuminance;
        sdrWhite = windowsSdrWhite(od.DeviceName);
    }

    bool hdrInit() noexcept {
        if (hdrAttempted) return !hdrFailed;
        hdrAttempted = hdrFailed = true;
        auto level = d11->GetFeatureLevel();
        if (FAILED(d11->CreateDeviceContextState(0, &level, 1, D3D11_SDK_VERSION, __uuidof(ID3D11Device), nullptr, scratch.GetAddressOf()))) return false;
        ComPtr<ID3DBlob> v, p;
        if (FAILED(D3DCompile(kVertex, sizeof(kVertex) - 1, "fc4_hdr_vs", nullptr, nullptr, "main", "vs_5_0", 0, 0, v.GetAddressOf(), nullptr)) ||
            FAILED(D3DCompile(kPixel, sizeof(kPixel) - 1, "fc4_hdr_ps", nullptr, nullptr, "main", "ps_5_0", D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, p.GetAddressOf(), nullptr)) ||
            FAILED(d11->CreateVertexShader(v->GetBufferPointer(), v->GetBufferSize(), nullptr, vs.GetAddressOf())) ||
            FAILED(d11->CreatePixelShader(p->GetBufferPointer(), p->GetBufferSize(), nullptr, ps.GetAddressOf()))) return false;
        D3D11_BUFFER_DESC bd{}; bd.ByteWidth = 32; bd.Usage = D3D11_USAGE_DEFAULT; bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_RASTERIZER_DESC rd{}; rd.FillMode = D3D11_FILL_SOLID; rd.CullMode = D3D11_CULL_NONE; rd.DepthClipEnable = TRUE;
        D3D11_SAMPLER_DESC sd{}; sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR; sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP; sd.MaxLOD = D3D11_FLOAT32_MAX;
        if (FAILED(d11->CreateBuffer(&bd, nullptr, params.GetAddressOf())) || FAILED(d11->CreateRasterizerState(&rd, raster.GetAddressOf())) ||
            FAILED(d11->CreateSamplerState(&sd, sampler.GetAddressOf()))) return false;
        hdrFailed = false; return true;
    }
    // Game back buffer -> FP16 scRGB shared texture.
    bool hdrPass(ID3D11Texture2D* back, const DisplayOptions& o, const HdrSources* s, float paper, float peak) noexcept {
        if (!hdrInit()) return false;
        D3D11_TEXTURE2D_DESC td{}; back->GetDesc(&td);
        if (!copy || copyDesc.Width != td.Width || copyDesc.Height != td.Height || copyDesc.Format != td.Format) {
            copySrv.Reset(); copy.Reset();
            D3D11_TEXTURE2D_DESC cd{}; cd.Width = td.Width; cd.Height = td.Height; cd.MipLevels = cd.ArraySize = cd.SampleDesc.Count = 1;
            cd.Format = td.Format; cd.Usage = D3D11_USAGE_DEFAULT; cd.BindFlags = D3D11_BIND_SHADER_RESOURCE;
            D3D11_SHADER_RESOURCE_VIEW_DESC vd{}; vd.Format = chainFormatFor(td.Format); // read encoded values, decode in the shader
            vd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D; vd.Texture2D.MipLevels = 1;
            if (FAILED(d11->CreateTexture2D(&cd, nullptr, copy.GetAddressOf())) || FAILED(d11->CreateShaderResourceView(copy.Get(), &vd, copySrv.GetAddressOf()))) {
                copy.Reset(); return false;
            }
            copyDesc = td;
        }
        (void)o;
        // Sdr.Load uses output pixel coordinates. A smaller reference is not
        // a HUD mask; keep paper-white conversion without highlight expansion.
        const bool expand = s && peak > paper * 1.05f && hdrSource(d11.Get(),s->sdr,td.Width,td.Height) &&
            hdrSource(d11.Get(),s->scene) && (!s->bloom || hdrSource(d11.Get(),s->bloom));
        struct alignas(16) Params { float scale, knee, maxRatio, hudTol; float invW, invH; UINT expand, hasBloom; } p{
            paper / 80.f, 1.0f, peak / paper, 3.5f / 255.f, 1.f / float(td.Width), 1.f / float(td.Height), expand ? 1u : 0u, expand && s->bloom ? 1u : 0u};
        ComPtr<ID3D11DeviceContext1> ctx; if (FAILED(c11.As(&ctx))) return false;
        Restore restore(ctx.Get(), scratch.Get()); ctx->ClearState();
        ctx->CopyResource(copy.Get(), back);
        ctx->UpdateSubresource(params.Get(), 0, nullptr, &p, 0, 0);
        D3D11_VIEWPORT vp{0, 0, float(shared.w), float(shared.h), 0, 1};
        ctx->RSSetViewports(1, &vp); ctx->RSSetState(raster.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->VSSetShader(vs.Get(), nullptr, 0); ctx->PSSetShader(ps.Get(), nullptr, 0);
        ID3D11ShaderResourceView* srv[4]{copySrv.Get(), expand ? s->sdr : nullptr, expand ? s->scene : nullptr, expand ? s->bloom : nullptr};
        ctx->PSSetShaderResources(0, 4, srv);
        ID3D11Buffer* cb = params.Get(); ctx->PSSetConstantBuffers(0, 1, &cb);
        ID3D11SamplerState* smp = sampler.Get(); ctx->PSSetSamplers(0, 1, &smp);
        ID3D11RenderTargetView* rtv = shared.rtv.Get(); ctx->OMSetRenderTargets(1, &rtv, nullptr);
        ctx->Draw(3, 0);
        ++st.hdrFrames; if (expand) ++st.expandedFrames;
        return true;
    }

    // Pass 293: this frame's frame generation inputs, copied into textures
    // shared with Direct3D 12 (after the wait for the previous copy).
    bool copyFrameGen(const FrameGenSource* src, FrameGenTags& t) noexcept {
        if (!src || !src->depth || !src->motion || !src->renderWidth || !src->renderHeight) return false;
        D3D11_TEXTURE2D_DESC dd{}, md{}; src->depth->GetDesc(&dd); src->motion->GetDesc(&md);
        if (dd.Format != DXGI_FORMAT_R32_FLOAT || md.Format != DXGI_FORMAT_R16G16_FLOAT || dd.Width != src->renderWidth ||
            dd.Height != src->renderHeight || md.Width != dd.Width || md.Height != dd.Height) return false;
        if (!makeSharedTexture(fgDepth, dd.Width, dd.Height, DXGI_FORMAT_R32_FLOAT) ||
            !makeSharedTexture(fgMotion, md.Width, md.Height, DXGI_FORMAT_R16G16_FLOAT)) return false;
        c11->CopyResource(fgDepth.d11.Get(), src->depth);
        c11->CopyResource(fgMotion.d11.Get(), src->motion);
        t = {};
        t.depth = fgDepth.d12.Get(); t.motion = fgMotion.d12.Get();
        t.renderWidth = dd.Width; t.renderHeight = dd.Height; t.outputWidth = w; t.outputHeight = h;
        t.colorFormat = format;
        if (src->hudless) {
            D3D11_TEXTURE2D_DESC hd{}; src->hudless->GetDesc(&hd);
            const bool sameFamily = (format == DXGI_FORMAT_B8G8R8A8_UNORM && (hd.Format == DXGI_FORMAT_B8G8R8A8_TYPELESS || hd.Format == DXGI_FORMAT_B8G8R8A8_UNORM || hd.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB)) ||
                (format == DXGI_FORMAT_R8G8B8A8_UNORM && (hd.Format == DXGI_FORMAT_R8G8B8A8_TYPELESS || hd.Format == DXGI_FORMAT_R8G8B8A8_UNORM || hd.Format == DXGI_FORMAT_R8G8B8A8_UNORM_SRGB));
            if (sameFamily && hd.Width == w && hd.Height == h && hd.SampleDesc.Count == 1 && makeSharedTexture(fgHud, w, h, format)) {
                c11->CopyResource(fgHud.d11.Get(), src->hudless);
                t.hudless = fgHud.d12.Get(); t.hudlessFormat = format;
            }
        }
        return true;
    }

    HRESULT show(IDXGISwapChain* game, UINT sync, const DisplayOptions& o, const HdrSources* s, const FrameGenSource* fgSource) noexcept {
        if (innerWindow) innerWindow->follow();
        LARGE_INTEGER t0; QueryPerformanceCounter(&t0);
        DXGI_SWAP_CHAIN_DESC gd{};
        if (FAILED(game->GetDesc(&gd)) || gd.OutputWindow != window) {detachComposition();return S_FALSE;}
        if(gd.SampleDesc.Count!=1 || !convertibleSdr(gd.BufferDesc.Format))return S_FALSE;
        // Fullscreen can change after startup. No alternate swapchain
        // owns the game's exclusive surface.
        if(!gd.Windowed)return S_FALSE;
        if(composition&&!compositionGrid(gd.BufferDesc.Width,gd.BufferDesc.Height))return S_FALSE;
        checkDisplay(game);
        const bool hdr = o.hdr && (displayHdr || o.assumeHdrDisplay);
        const DXGI_FORMAT want = hdr ? DXGI_FORMAT_R16G16B16A16_FLOAT : chainFormatFor(gd.BufferDesc.Format);
        if (gd.BufferDesc.Width != w || gd.BufferDesc.Height != h || want != format) {
            if (!gd.BufferDesc.Width || !gd.BufferDesc.Height) return S_FALSE;
            if (!reshape(gd.BufferDesc.Width, gd.BufferDesc.Height, want)) { fail("resize"); return S_FALSE; }
        }
        if (!makeShared(w, h, format)) { fail("shared_texture"); return S_FALSE; }
        ComPtr<ID3D11Texture2D> back;
        if (FAILED(game->GetBuffer(0, IID_PPV_ARGS(back.GetAddressOf())))) return S_FALSE;
        // The GPU, not the CPU, waits until Direct3D 12 has copied the previous picture.
        HRESULT step = S_OK;
        if (frame >= UINT64_MAX-1 || (frame && FAILED(step=c11->Wait(d12Done.d11.Get(), frame)))) {
            fail("previous_copy",FAILED(step)?step:E_FAIL); return S_FALSE;
        }
        const float requestedPaper = o.paperNits > 0.f ? o.paperNits : sdrWhite > 0.f ? sdrWhite : 200.f;
        const float peak = o.peakNits > 0.f ? o.peakNits : maxLum >= 200.f ? maxLum : 400.f;
        const float paper = requestedPaper < peak ? requestedPaper : peak;
        if (hdr) { if (!hdrPass(back.Get(), o, s, paper, peak)) { fail("hdr_pass"); return S_FALSE; } }
        else c11->CopyResource(shared.d11.Get(), back.Get());
        // Pass 293: SDR only for now (the scene without interface is 8-bit).
        FrameGenTags fgTags{};
        const bool fgScene = fgOn && fg.ready() && !hdr && o.frameGen > 0 && copyFrameGen(fgSource, fgTags);
        const UINT64 n = frame+1;
        if (FAILED(step=c11->Signal(d11Done.d11.Get(),n))) {fail("producer_signal",step);return S_FALSE;}
        c11->Flush();
        const auto index=chain->GetCurrentBackBufferIndex();
        if(index>=kBuffers){fail("buffer_index");return S_FALSE;}
        Picture& pic = pics[index];
        // One monotonic fence covers allocator reuse AND the two-frame limit.
        const UINT64 limit=n>2?n-2:0;
        LARGE_INTEGER beforeWait{},afterWait{},beforeSwap{},afterSwap{};
        QueryPerformanceCounter(&beforeWait);
        if (!waitFor(pic.usedBy>limit?pic.usedBy:limit)) {fail("copy_retirement");return S_FALSE;}
        QueryPerformanceCounter(&afterWait);
        if (FAILED(step=pic.alloc->Reset()) || FAILED(step=pic.list->Reset(pic.alloc.Get(),nullptr))) {
            fail("command_reset",step);return S_FALSE;
        }
        D3D12_RESOURCE_BARRIER b{}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; b.Transition.pResource = pic.tex.Get();
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_DEST;
        pic.list->ResourceBarrier(1, &b);
        pic.list->CopyResource(pic.tex.Get(), shared.d12.Get());
        b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_DEST; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
        pic.list->ResourceBarrier(1, &b);
        fgFrames = fgOn && fg.ready() ? fg.prepare(pic.list.Get(), hdr ? 0 : o.frameGen, o.reflexLevel,
            fgScene ? &fgTags : nullptr, fgScene ? &fgSource->constants : nullptr) : 0;
        if (FAILED(step=pic.list->Close()) || FAILED(step=queue->Wait(d11Done.d12.Get(),n))) {
            fail("copy_submit",step);return S_FALSE;
        }
        ID3D12CommandList* lists[]{pic.list.Get()};
        queue->ExecuteCommandLists(1, lists);
        QueryPerformanceCounter(&beforeSwap);
        // Pass 293: Streamline paces its generated frames itself; waiting
        // for the display would disturb it.
        const UINT presentSync = fgFrames ? 0u : sync;
        // Reveal the child only after the picture was submitted; a failed
        // Present immediately hides it again before the native fallback.
        const bool childReady = !innerWindow || innerWindow->setVisible(true);
        if (fgOn) fg.beforePresent();
        const HRESULT hr = chain->Present(presentSync, presentSync == 0 && tearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
        if (fgOn) fg.afterPresent();
        QueryPerformanceCounter(&afterSwap);
        if (FAILED(step=queue->Signal(d12Done.d12.Get(),n))) {
            // Executed work with no fence: never recycle the allocator or resources.
            untrackedSubmission=true;fail("copy_signal",step);
            return composition || innerWindow || hr != S_OK ? S_FALSE : hr; // avoid double Present on HWND
        }
        pic.usedBy = frame = n;
        if(FAILED(hr)){fail("present",hr);return S_FALSE;}
        if(!childReady){fail("child_visibility");return S_FALSE;}
        if(!dx12FramePresented(hr)){suspendOutput();return S_FALSE;}
        if(composition && !attachComposition()){fail("composition_attach",compositionHr);return S_FALSE;}
        if (fgOn) fg.beginFrame(o.reflexLevel); // only after successful presentation
        ++st.frames;
        LARGE_INTEGER t1; QueryPerformanceCounter(&t1);
        if (qpf.QuadPart && hr==S_OK) {
            const double ms=1000.0/double(qpf.QuadPart);
            const double total=double(t1.QuadPart-t0.QuadPart)*ms;
            waitAcc+=double(afterWait.QuadPart-beforeWait.QuadPart)*ms;
            swapAcc+=double(afterSwap.QuadPart-beforeSwap.QuadPart)*ms;
            if(total>maxMs)maxMs=total;
            copyAcc+=total; ++copyN;
        }
        st.width = w; st.height = h; st.format = int(format); st.tearing = tearing; st.displayHdr = displayHdr;st.composition=composition;
        st.paperNits = paper; st.peakNits = peak; st.maxLuminance = maxLum;
        return hr;
    }
};

Dx12Presenter::~Dx12Presenter() {
    if (!impl_) return;
    impl_->suspendOutput();
    if (!impl_->idle()) return; // quarantine until process exit
    if (impl_->event) CloseHandle(impl_->event);
    delete impl_;
}
void Dx12Presenter::suspend() noexcept {if(impl_)impl_->suspendOutput();}
bool Dx12Presenter::hdrActive() const noexcept {
    return running() && impl_->format==DXGI_FORMAT_R16G16B16A16_FLOAT;
}
bool Dx12Presenter::running() const noexcept { return impl_ && impl_->state == Impl::State::running; }
bool Dx12Presenter::gaveUp() const noexcept { return impl_ && impl_->state == Impl::State::off; }
const char* Dx12Presenter::reason() const noexcept { return impl_ ? impl_->why : ""; }
HRESULT Dx12Presenter::failureResult() const noexcept { return impl_ ? impl_->failureHr : S_OK; }
HRESULT Dx12Presenter::initialSwapChainResult() const noexcept { return impl_ ? impl_->initialSwapHr : S_OK; }
PresenterStats Dx12Presenter::stats() noexcept {
    if (!impl_) return {};
    PresenterStats s = impl_->st;
    s.copyMs = impl_->copyN ? impl_->copyAcc / impl_->copyN : 0.0;
    s.samples=impl_->copyN;
    s.waitMs=s.samples?impl_->waitAcc/s.samples:0.;
    s.swapMs=s.samples?impl_->swapAcc/s.samples:0.;
    s.maxMs=impl_->maxMs;
    impl_->maxMs=impl_->waitAcc=impl_->swapAcc=impl_->copyAcc=0.;
    impl_->copyN=0;
    return s;
}
#ifdef FC4_TEST_HWND_DENIED
// WARP test only. Never read back shared textures in the production presenter.
bool Dx12Presenter::readHdrSample(float& red) noexcept {
    auto* p=impl_;
    if(!p||!p->frame||p->shared.f!=DXGI_FORMAT_R16G16B16A16_FLOAT||
       FAILED(p->c11->Wait(p->d12Done.d11.Get(),p->frame)))return false;
    D3D11_TEXTURE2D_DESC td{};p->shared.d11->GetDesc(&td);
    td.BindFlags=td.MiscFlags=0;td.Usage=D3D11_USAGE_STAGING;td.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    ComPtr<ID3D11Texture2D> stage;
    if(FAILED(p->d11->CreateTexture2D(&td,nullptr,stage.GetAddressOf())))return false;
    p->c11->CopyResource(stage.Get(),p->shared.d11.Get());
    D3D11_MAPPED_SUBRESOURCE map{};
    if(FAILED(p->c11->Map(stage.Get(),0,D3D11_MAP_READ,0,&map)))return false;
    const auto bits=*static_cast<const unsigned short*>(map.pData);
    p->c11->Unmap(stage.Get(),0);
    if(bits<1024||bits>=0x7c00)return false;
    red=std::ldexp(float(1024+(bits&1023)),int(bits>>10)-25);
    return true;
}
#endif
bool Dx12Presenter::ownsChain(const void* chain) noexcept {
    return chain && (chain == gFgProxyChain.load(std::memory_order_relaxed) || chain == gFgNativeChain.load(std::memory_order_relaxed));
}
bool Dx12Presenter::frameGenReady() const noexcept { return impl_ && impl_->fgOn && impl_->fg.ready(); }
FrameGenStats Dx12Presenter::frameGenStats() const noexcept { return impl_ ? impl_->fg.stats() : FrameGenStats{}; }
HRESULT Dx12Presenter::present(IDXGISwapChain* game, ID3D11Device* device, ID3D11DeviceContext* context, UINT sync, UINT flags,
                               const DisplayOptions& options, const HdrSources* sources, const FrameGenSource* frameGen) noexcept {
    if (!game || !device || !context || (flags & DXGI_PRESENT_TEST)) return S_FALSE;
    // Non-blocking or sequencing requests cannot be emulated by the
    // alternate chain. Do not enter a fence wait or swallow those flags.
    if(flags & ~UINT(DXGI_PRESENT_ALLOW_TEARING)){suspend();return S_FALSE;}
    if (!impl_) { impl_ = new (std::nothrow) Impl(); if (!impl_) return S_FALSE; }
    Impl& m = *impl_;
    if (m.state == Impl::State::off) return S_FALSE;
    if (m.state == Impl::State::undecided && !m.start(game, device, context, options)) return S_FALSE;
    ComPtr<ID3D11Device> owner; context->GetDevice(owner.GetAddressOf());
    if (owner.Get()!=device || static_cast<ID3D11Device*>(m.d11.Get())!=device ||
        static_cast<ID3D11DeviceContext*>(m.c11.Get())!=context) {m.suspendOutput();return S_FALSE;}
    const HRESULT hr = m.show(game, sync, options, sources, frameGen);
    if(hr==S_FALSE)m.suspendOutput();
    if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET) m.why = "device_removed";
    return hr;
}

} // namespace fc4native
