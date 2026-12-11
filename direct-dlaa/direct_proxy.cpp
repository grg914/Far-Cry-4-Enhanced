// d3d11.dll proxy for the direct DLAA route. Forwards device creation to the
// system d3d11.dll and, only when FC4_DIRECT_DLAA=1 and the exact FC4 build is
// verified, installs the direct runtime once on the first NVIDIA hardware
// device. Never changes the original HRESULT or output pointers.
// Rollback: delete this d3d11.dll from the game folder.
#include "direct_dlaa_backend.hpp"
#ifndef FC4_DIRECT_TEST_PROXY
#include "../native-runtime/game_build_guard.hpp"
#endif
#include <wrl/client.h>
#include <atomic>
#include <cwchar>

namespace {
using Microsoft::WRL::ComPtr;
using PFN_CreateDevice = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*, UINT, UINT,
    ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);
using PFN_CreateDeviceAndSwapChain = HRESULT(WINAPI*)(IDXGIAdapter*, D3D_DRIVER_TYPE, HMODULE, UINT, const D3D_FEATURE_LEVEL*,
    UINT, UINT, const DXGI_SWAP_CHAIN_DESC*, IDXGISwapChain**, ID3D11Device**, D3D_FEATURE_LEVEL*, ID3D11DeviceContext**);

struct Real { HMODULE module{}; PFN_CreateDevice create{}; PFN_CreateDeviceAndSwapChain createWithChain{}; };
const Real& real() noexcept {
    // Full system path: a bare "d3d11.dll" would resolve to this proxy.
    static const Real r = [] {
        Real x{};
        wchar_t path[MAX_PATH]{};
        const UINT n = GetSystemDirectoryW(path, MAX_PATH);
        if (!n || n + 11 >= MAX_PATH) return x;
        wcscat_s(path, L"\\d3d11.dll");
        x.module = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (x.module) {
            x.create = reinterpret_cast<PFN_CreateDevice>(GetProcAddress(x.module, "D3D11CreateDevice"));
            x.createWithChain = reinterpret_cast<PFN_CreateDeviceAndSwapChain>(GetProcAddress(x.module, "D3D11CreateDeviceAndSwapChain"));
        }
        return x;
    }();
    return r;
}

bool flag(const wchar_t* name) noexcept { wchar_t v[2]{}; return GetEnvironmentVariableW(name, v, 2) == 1 && v[0] == L'1'; }
float sign(const wchar_t* name) noexcept { wchar_t v[4]{}; return GetEnvironmentVariableW(name, v, 4) == 2 && v[0] == L'-' && v[1] == L'1' ? -1.f : 1.f; }

std::atomic<bool> attempted{false};

void tryInstall(HRESULT hr, D3D_DRIVER_TYPE driver, ID3D11Device** d, ID3D11DeviceContext** c, IDXGISwapChain** chain) noexcept {
    if (FAILED(hr) || attempted.load() || !flag(L"FC4_DIRECT_DLAA")) return;
    ComPtr<ID3D11Device> device;
    if (d && *d) device = *d;
    else if (c && *c) (*c)->GetDevice(device.GetAddressOf());
    else if (chain && *chain) (*chain)->GetDevice(IID_PPV_ARGS(device.GetAddressOf()));
    if (!device || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) return;
#ifndef FC4_DIRECT_TEST_PROXY
    if (driver != D3D_DRIVER_TYPE_HARDWARE && driver != D3D_DRIVER_TYPE_UNKNOWN) return;
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter; DXGI_ADAPTER_DESC desc{};
    if (FAILED(device.As(&dx)) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) || FAILED(adapter->GetDesc(&desc)) || desc.VendorId != 0x10de) return;
#else
    (void)driver;
#endif
    bool expected = false;
    if (!attempted.compare_exchange_strong(expected, true)) return;
#ifndef FC4_DIRECT_TEST_PROXY
    if (fc4native::checkGameBuild() != fc4native::BuildCheck::verified) { OutputDebugStringA("fc4_direct_dlaa_build_rejected"); return; }
#endif
    fc4direct::RuntimeConfig cfg{};
    cfg.jitterSignX = sign(L"FC4_DIRECT_DLAA_JITTER_SIGN_X");
    cfg.jitterSignY = sign(L"FC4_DIRECT_DLAA_JITTER_SIGN_Y");
    const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", cfg.logPath, 260);
    if (!n || n >= 260 || cfg.logPath[1] != L':') cfg.logPath[0] = 0;
    auto* backend = fc4direct::createBackend();
    if (!backend) return;
    const HRESULT installed = fc4direct::install(device.Get(), chain ? *chain : nullptr, backend, cfg);
    OutputDebugStringA(SUCCEEDED(installed) ? "fc4_direct_dlaa_installed" : "fc4_direct_dlaa_install_failed");
}
} // namespace

extern "C" HRESULT WINAPI DirectCreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE sw, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, ID3D11Device** d, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** c) {
    const auto& r = real();
    if (!r.create) return E_FAIL;
    const HRESULT hr = r.create(a, t, sw, flags, levels, count, sdk, d, level, c);
    tryInstall(hr, t, d, c, nullptr);
    return hr;
}

extern "C" HRESULT WINAPI DirectCreateDeviceAndSwapChain(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE sw, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, const DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** chain,
    ID3D11Device** d, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** c) {
    const auto& r = real();
    if (!r.createWithChain) return E_FAIL;
    const HRESULT hr = r.createWithChain(a, t, sw, flags, levels, count, sdk, desc, chain, d, level, c);
    tryInstall(hr, t, d, c, chain);
    return hr;
}

extern "C" __declspec(dllexport) BOOL WINAPI FC4DirectDlaaStats(fc4direct::RuntimeStats* out) {
    if (!out) return FALSE;
    *out = fc4direct::stats();
    return TRUE;
}
