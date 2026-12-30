// d3d11.dll proxy for the direct DLAA route. Forwards device creation to the
// system d3d11.dll and, only when FC4_DIRECT_DLAA=1 and the exact FC4 build is
// verified, installs the direct runtime once on the first NVIDIA hardware
// device. Never changes the original HRESULT or output pointers.
// Rollback: delete this d3d11.dll from the game folder.
#include "direct_dlaa_backend.hpp"
#include "hybrid_launch_policy.hpp"
#ifdef FC4_DIRECT_HYBRID_EXPERIMENT
#include "hybrid_backend_factory.hpp"
#endif
#include "enhanced_menu.hpp"
#include "nr_hdr_guard_policy.hpp"
#include "nr_model_policy.hpp"
#include "../neural-rendering/nr_menu_selection.hpp"
#ifndef FC4_DIRECT_TEST_PROXY
#include "../native-runtime/game_build_guard.hpp"
#endif
#include <wrl/client.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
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
std::atomic<int> notes{0};

// One-shot activation notes: every reason the route does not install is
// written to the trial log, so an empty log can no longer hide the cause.
// Called from device creation only (never DllMain), at most 32 lines.
void proxyNote(const char* fmt, ...) noexcept {
    if (notes.fetch_add(1) >= 32) return;
    wchar_t path[260]{};
    const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", path, 260);
    if (!n || n >= 260 || path[1] != L':') return;
    char line[256];
    va_list args; va_start(args, fmt);
    const int len = std::vsnprintf(line, sizeof(line) - 2, fmt, args);
    va_end(args);
    if (len <= 0) return;
    const int used = len < int(sizeof(line)) - 2 ? len : int(sizeof(line)) - 3;
    line[used] = '\r'; line[used + 1] = '\n';
    HANDLE f = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD w = 0; WriteFile(f, line, DWORD(used + 2), &w, nullptr); CloseHandle(f);
}

// The launcher also writes its settings next to this DLL, because a game
// relaunched by its store launcher does not inherit the launcher's
// environment. Only allow-listed keys; the process environment wins.
void loadSidecarEnvironment() noexcept {
    static std::atomic<bool> done{false};
    if (done.exchange(true)) return;
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&loadSidecarEnvironment), &self)) return;
    wchar_t path[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (!slash || size_t(slash + 1 - path) + 22 >= MAX_PATH) return;
    wcscpy_s(slash + 1, MAX_PATH - size_t(slash + 1 - path), L"fc4-direct-dlaa.env");
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return;
    char text[8192]{};
    DWORD got = 0;
    const BOOL read = ReadFile(f, text, sizeof(text) - 1, &got, nullptr);
    CloseHandle(f);
    if (!read || !got) return;
    static const wchar_t* const allowed[] = {L"FC4_DIRECT_DLAA", L"FC4_DIRECT_DLAA_LOG", L"FC4_DIRECT_DLAA_STAGE", L"FC4_DIRECT_DLAA_PRESET", L"FC4_DIRECT_DLAA_FPS", L"FC4_ENHANCED_NGX_RUNTIME",
        L"FC4_ENHANCED_NGX_DATA", L"FC4_ENHANCED_NGX_PROJECT_GUID", L"FC4_DIRECT_DLAA_JITTER_SIGN_X", L"FC4_DIRECT_DLAA_JITTER_SIGN_Y", L"FC4_DIRECT_DLAA_JITTER", L"FC4_DIRECT_DLAA_JITTER_SCOPE", L"FC4_DIRECT_REFLEX", L"FC4_DIRECT_DLSS_MODE", L"FC4_DIRECT_DLSS_KEEP", L"FC4_DIRECT_AF16", L"FC4_DIRECT_DLSS_MIPBIAS",
        L"FC4_DIRECT_HYBRID", L"FC4_DIRECT_HYBRID_CONSENT", L"FC4_ENHANCED_NGX_HYBRID_RUNTIME", L"FC4_DIRECT_LATEWARP_CAPTURE", L"FC4_DIRECT_FRAMEGEN_DIR"};
    char* start = text;
    if (got >= 3 && (unsigned char)text[0] == 0xEF && (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) start += 3;
    for (char* line = start; line && *line;) {
        char* next = std::strpbrk(line, "\r\n");
        if (next) { *next++ = 0; while (*next == '\r' || *next == '\n') ++next; }
        if (char* eq = std::strchr(line, '=')) {
            *eq = 0;
            wchar_t key[64]{}, value[1024]{};
            if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, line, -1, key, 64) &&
                MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, eq + 1, -1, value, 1024)) {
                for (const wchar_t* k : allowed)
                    if (!std::wcscmp(key, k) && !GetEnvironmentVariableW(k, nullptr, 0)) SetEnvironmentVariableW(k, value);
            }
        }
        line = next;
    }
}

// Isolation stage "copy": every step of the route (jitter, motion/depth
// compute, copies, publication into the engine scene) except NGX, whose
// output is replaced by the jittered color. Separates a GPU hang caused by
// the runtime's own work from one caused by NGX evaluation.
class CopyBackend final : public fc4direct::Backend {
public:
    HRESULT prepare(ID3D11DeviceContext*, UINT w, UINT h, UINT, UINT) noexcept override { return w && h ? S_OK : E_INVALIDARG; }
    HRESULT evaluate(ID3D11DeviceContext* c, const fc4direct::BackendInputs& in) noexcept override {
        if (!c || !in.color || !in.output) return E_INVALIDARG;
        // DLSS Quality: the output is larger than the color; the copy goes to
        // its top-left corner (timing comparison only, the image is not upscaled).
        D3D11_TEXTURE2D_DESC cd{}, od{};
        in.color->GetDesc(&cd); in.output->GetDesc(&od);
        if (cd.Width != od.Width || cd.Height != od.Height) {
            const D3D11_BOX box{0, 0, 0, cd.Width < od.Width ? cd.Width : od.Width, cd.Height < od.Height ? cd.Height : od.Height, 1};
            c->CopySubresourceRegion(in.output, 0, 0, 0, 0, in.color, 0, &box);
            return S_OK;
        }
        c->CopyResource(in.output, in.color);
        return S_OK;
    }
    void release(ID3D11DeviceContext*) noexcept override {}
};
bool copyStage() noexcept {
    wchar_t v[8]{};
    return GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_STAGE", v, 8) == 4 && !_wcsicmp(v, L"copy");
}

void tryInstall(HRESULT hr, D3D_DRIVER_TYPE driver, UINT flags, ID3D11Device** d, ID3D11DeviceContext** c, IDXGISwapChain** chain) noexcept {
    if (attempted.load()) return;
    loadSidecarEnvironment();
    if (!flag(L"FC4_DIRECT_DLAA")) return;
    proxyNote("proxy_create_device hr=0x%08lx driver=%d flags=0x%x chain=%d stage=%s", (unsigned long)hr, int(driver), flags,
        chain && *chain ? 1 : 0, copyStage() ? "copy" : "ngx");
    if (FAILED(hr)) return;
    ComPtr<ID3D11Device> device;
    if (d && *d) device = *d;
    else if (c && *c) (*c)->GetDevice(device.GetAddressOf());
    else if (chain && *chain) (*chain)->GetDevice(IID_PPV_ARGS(device.GetAddressOf()));
    if (!device || device->GetFeatureLevel() < D3D_FEATURE_LEVEL_11_0) { proxyNote("proxy_device_skipped no_device_or_fl<11"); return; }
#ifndef FC4_DIRECT_TEST_PROXY
    if (driver != D3D_DRIVER_TYPE_HARDWARE && driver != D3D_DRIVER_TYPE_UNKNOWN) { proxyNote("proxy_device_skipped driver=%d", int(driver)); return; }
    ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> adapter; DXGI_ADAPTER_DESC desc{};
    if (FAILED(device.As(&dx)) || FAILED(dx->GetAdapter(adapter.GetAddressOf())) || FAILED(adapter->GetDesc(&desc)) || desc.VendorId != 0x10de) {
        proxyNote("proxy_device_skipped vendor=0x%04x", unsigned(desc.VendorId)); return;
    }
#else
    (void)driver;
#endif
    bool expected = false;
    if (!attempted.compare_exchange_strong(expected, true)) return;
#ifndef FC4_DIRECT_TEST_PROXY
    // Read-only detection: do not unload or reconfigure another application's hooks.
    if (GetModuleHandleW(L"RTSSHooks64.dll") || GetModuleHandleW(L"RTSSHooks.dll"))
        proxyNote("proxy_overlay_rtss_detected: if stuttering or 1fps, set RTSS Application Detection Level=None for FarCry4.exe and restart");
    const auto build = fc4native::checkGameBuild();
    proxyNote("proxy_%s", fc4native::buildCheckLabel(build));
    if (build != fc4native::BuildCheck::verified) {
        proxyNote("proxy_native_passthrough: unqualified game build; Enhanced menu and DLSS disabled");
        OutputDebugStringA("fc4_direct_dlaa_build_rejected"); return;
    }
#endif
    fc4direct::RuntimeConfig cfg{};
    cfg.jitterSignX = sign(L"FC4_DIRECT_DLAA_JITTER_SIGN_X");
    cfg.jitterSignY = sign(L"FC4_DIRECT_DLAA_JITTER_SIGN_Y");
    { wchar_t v[2]{}; cfg.jitter = !(GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_JITTER", v, 2) == 1 && v[0] == L'0'); }
    { wchar_t v[2]{}; if (GetEnvironmentVariableW(L"FC4_DIRECT_REFLEX", v, 2) == 1 && v[0] >= L'1' && v[0] <= L'2') cfg.reflex = v[0] - L'0'; }
    // DLSS upscaling: jitter phases = 8 x (1/scale)^2 (DLSS guide).
    {
        wchar_t v[16]{}; const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLSS_MODE", v, 16);
        if (n && n < 16) {
            if (!_wcsicmp(v, L"qualite")) { cfg.quality = true; cfg.scale = 2.f / 3.f; cfg.controller.phases = 18; proxyNote("proxy_mode_quality scale=2/3 phases=18"); }
            else if (!_wcsicmp(v, L"equilibre")) { cfg.quality = true; cfg.scale = 0.58f; cfg.controller.phases = 24; proxyNote("proxy_mode_balanced scale=0.58 phases=24"); }
            // Pass 235: Performance at 0.52, not 1/2: a 1920x1080 render size
            // equals the game's half-size targets, whose size tests then
            // misfire (black vertical lines in the 238d259 trial).
            else if (!_wcsicmp(v, L"performance")) { cfg.quality = true; cfg.scale = 0.52f; cfg.controller.phases = 32; proxyNote("proxy_mode_performance scale=0.52 phases=32"); }
            else if (!_wcsicmp(v, L"ultraperf")) { cfg.quality = true; cfg.scale = 1.f / 3.f; cfg.controller.phases = 72; proxyNote("proxy_mode_ultra_performance scale=1/3 phases=72"); }
        }
    }
    {
        // Pass 230: hex mask of shrink candidates kept at full size (bisection).
        wchar_t v[20]{}; const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLSS_KEEP", v, 20);
        if (n && n <= 16) { cfg.keepMask = std::wcstoull(v, nullptr, 16); proxyNote("proxy_keep_mask=%016llx", (unsigned long long)cfg.keepMask); }
    }
    if (cfg.reflex) proxyNote("proxy_reflex_requested=%d", cfg.reflex);
    if (!cfg.jitter) proxyNote("proxy_jitter_off");
    { wchar_t v[8]{}; cfg.jitterScene = !(GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_JITTER_SCOPE", v, 8) == 5 && !std::wcscmp(v, L"depth")); }
    proxyNote("proxy_jitter_scope_%s", cfg.jitterScene ? "scene" : "depth");
    { wchar_t v[2]{}; cfg.mipBias = !(GetEnvironmentVariableW(L"FC4_DIRECT_DLSS_MIPBIAS", v, 2) == 1 && v[0] == L'0'); }
    if (!cfg.mipBias) proxyNote("proxy_mip_bias_off");
    { wchar_t v[2]{}; cfg.af16 = GetEnvironmentVariableW(L"FC4_DIRECT_AF16", v, 2) == 1 && v[0] == L'1'; }
    { wchar_t v[2]{}; cfg.fpsOverlay = !(GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_FPS", v, 2) == 1 && v[0] == L'0'); }
    // Far Cry Enhanced menu (Options > Graphics): its saved choices replace the launcher's.
    fc4menu::Settings menu{};
    menu.mode = !cfg.quality ? 0 : cfg.scale > 0.62f ? 1 : cfg.scale > 0.55f ? 2 : cfg.scale > 0.4f ? 3 : 4;
    { wchar_t v[4]{}; if (GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_PRESET", v, 4) == 1) { const wchar_t c = wchar_t(v[0] & ~0x20); menu.preset = c == L'K' ? 1 : c == L'L' ? 2 : c == L'M' ? 3 : 0; } }
    menu.reflex = cfg.reflex; menu.counter = cfg.fpsOverlay ? 3 : 0; menu.af = cfg.af16 ? 1 : 0;
    if (fc4menu::loadSaved(menu)) {
        // No qualified NR backend is linked. The empty evidence is deliberate;
        // only a future verified live adapter can supply it, never the INI.
        const auto nr = fc4nr::selectMenu(menu.mode, menu.route, copyStage() || cfg.keepMask != 0,
            {menu.nrEnhanced, menu.nrMotor, menu.nrHybrid});
        proxyNote("proxy_nr method=%d requested=%d effective=%d reason=%d enhanced=%d motor=%d",
            int(nr.method), int(nr.requested), int(nr.effective), int(nr.reason), menu.nrEnhanced, menu.nrMotor);
        const bool latewarp = fc4nr::latewarpRequested(menu.mode, menu.route, copyStage() || cfg.keepMask != 0,
            {menu.latewarpEnhanced, menu.latewarpMotor, menu.latewarpHybrid});
        // The launcher's capture-only consent is NOT a request to warp.
        // Do not require saved Frame Warp On to collect read-only evidence.
        // Pass 309: the capture-only diagnostic is off for play builds (no
        // switch turns it on any more); its code stays unreachable.
        cfg.latewarpCapture=false;
        proxyNote("proxy_latewarp_capture explicit=%d effective=%d menu_requested=%d",
            int(flag(L"FC4_DIRECT_LATEWARP_CAPTURE")),int(cfg.latewarpCapture),int(latewarp));
        // Pass 289: live Frame Warp on the Enhanced method (D3D11 NGX backend, SDR, no NR).
        // The runtime checks the rest (camera, hudless image, input lag) every frame.
        // Pass 293: DLSS Frame Generation (row 63): Streamline from the launcher's
        // folder of the owner's NVIDIA files, loaded by the DX12 presenter.
        const bool frameGen = fc4menu::detail::frameGenActive(menu) && menu.mode != 5 && !cfg.keepMask && !copyStage() && !cfg.latewarpCapture;
        {
            wchar_t dir[MAX_PATH]{};
            const DWORD dn = GetEnvironmentVariableW(L"FC4_DIRECT_FRAMEGEN_DIR", dir, MAX_PATH);
            const bool haveDir = dn > 0 && dn < MAX_PATH;
            if (frameGen && haveDir) { fc4direct::setFrameGenLaunch(dir); fc4direct::setFrameGen(menu.frameGen); }
            proxyNote("proxy_framegen requested=%d active=%d folder=%d generated=%d", menu.frameGen, int(frameGen), int(haveDir), frameGen && haveDir ? menu.frameGen : 0);
        }
        const bool warpLive = latewarp && nr.method == fc4nr::Method::enhanced && nr.requested == fc4nr::Request::off &&
            !(menu.dx12 && menu.hdr) && menu.mode != 5 && !cfg.latewarpCapture && !frameGen;
        fc4direct::setFrameWarp(warpLive);
        proxyNote("proxy_latewarp method=%d requested=%d live=%d enhanced=%d motor=%d hdr=%d",
            int(nr.method), int(latewarp), int(warpLive), menu.latewarpEnhanced, menu.latewarpMotor, int(menu.dx12 && menu.hdr));
        static const float scales[] = {1.f, 2.f / 3.f, 0.58f, 0.52f, 1.f / 3.f};
        static const unsigned phases[] = {8, 18, 24, 32, 72};
#ifdef FC4_DIRECT_HYBRID_EXPERIMENT
        fc4menu::setNrBuild(true); // Pass 282: NR rows usable in the NR build
#endif
        if (menu.mode == 5 && !cfg.keepMask) {
            // Native pixels without NGX. Classic Reflex and the meter only need Present.
            fc4direct::setReflexLevel(fc4nr::reflexLevel(menu.mode, menu.route, copyStage(), menu.reflex, {}));
            fc4direct::setCounterMode(menu.counter);
            proxyNote("proxy_menu_off preset=%d reflex=%d counter=%d sharpen=%d vibrance=%d", menu.preset, menu.reflex, menu.counter, menu.sharpen, menu.vibrance);
            // Pass 262: our sharpening / vibrance stay available, on the final image (Present only).
            proxyNote("proxy_final_only hr=0x%08lx", (unsigned long)fc4direct::installFinalOnly(device.Get(), chain ? *chain : nullptr));
            proxyNote("proxy_menu hr=0x%08lx", (unsigned long)fc4menu::install(menu));
            return;
        }
        const int mode = menu.mode > 4 ? 0 : menu.mode;
        if (!cfg.keepMask) {
            cfg.quality = mode != 0; cfg.scale = mode ? scales[mode] : 2.f / 3.f;
            cfg.controller.phases = phases[mode];
            // Pass 271: the engine's SubResolution instead of render-scale textures.
            if (menu.route == 1 && mode != 0) { cfg.subres = true; cfg.quality = false; proxyNote("proxy_subres scale=%.3f phases=%u", double(cfg.scale), phases[mode]); }
        }
        cfg.reflex = fc4nr::reflexLevel(menu.mode, menu.route, copyStage() || cfg.keepMask != 0,
            menu.reflex, {menu.latewarpEnhanced, menu.latewarpMotor, menu.latewarpHybrid});
        proxyNote("proxy_reflex_classic requested=%d effective=%d", menu.reflex, cfg.reflex);
        cfg.fpsOverlay = menu.counter != 0; cfg.counter = menu.counter ? menu.counter : 3;
        cfg.af16 = menu.af == 1;
        fc4menu::applyPresetEnvironment(menu.preset);
        fc4menu::applyExposureEnvironment(menu.dlssExposure);
        proxyNote("proxy_menu_settings mode=%d preset=%d reflex=%d counter=%d af=%d stream=%d mip0=%d detail=%d sharp=%d lod=%d vegetation=%d shadows=%d sharpen=%d vibrance=%d fov=%d a2c=%d dof=%d post_final=%d density=%d world=%d blood=%d",
            menu.mode, menu.preset, menu.reflex, menu.counter, menu.af, menu.stream, menu.mip0, menu.detail, menu.sharp, menu.lod, menu.vegetation,
            menu.shadows, menu.sharpen, menu.vibrance, menu.fov, menu.a2c, menu.dof, menu.postFinal, menu.density, menu.world, menu.blood);
    }
    if (cfg.af16) proxyNote("proxy_af16");
    const DWORD n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", cfg.logPath, 260);
    if (!n || n >= 260 || cfg.logPath[1] != L':') cfg.logPath[0] = 0;
    static CopyBackend copy;
    using namespace fc4direct;
    HybridRequest request=HybridRequest::off;
    wchar_t hv[16]{};
    const DWORD hn=GetEnvironmentVariableW(L"FC4_DIRECT_HYBRID",hv,16);
    if(hn==4&&!_wcsicmp(hv,L"menu"))
        request=menuHybridRequest(menu.mode,menu.route,fc4nr::methodPreference(menu.mode,menu.route,{menu.nrEnhanced,menu.nrMotor,menu.nrHybrid}));
    else if(hn)request=hn<16&&!_wcsicmp(hv,L"off")?HybridRequest::off:
        hn<16&&!_wcsicmp(hv,L"pre")?HybridRequest::pre:
        hn<16&&!_wcsicmp(hv,L"post")?HybridRequest::post:HybridRequest::invalid;
#ifdef FC4_DIRECT_HYBRID_EXPERIMENT
    constexpr bool hybridCompiled=true;
#else
    constexpr bool hybridCompiled=false;
#endif
    const auto choice=admitHybrid(request,hybridCompiled,flag(L"FC4_DIRECT_HYBRID_CONSENT"),
        menu.mode>=0&&menu.mode<=4,cfg.jitter,copyStage()||cfg.keepMask!=0);
    setNrGuardPreferences(menu.nrStrength,menu.nrLimit,menu.nrHighlights);
    setNrModelPreferences(menu.nrModelIntensity,menu.nrModelStructure,menu.nrModelTone,menu.nrModelSkin);
    setNrPhotoPreferences(menu.nrWhitePoint,menu.nrDetailTransfer,menu.nrColorTransfer);
    cfg.hybrid=choice;
    Backend* backend=nullptr;
#ifdef FC4_DIRECT_HYBRID_EXPERIMENT
    const bool photo=nrPhotometricAllowed(menu.nrPhotometric,cfg.subres);
    if(choice==HybridAdmission::pre||choice==HybridAdmission::post)
        proxyNote("proxy_nr_photometric requested=%d effective=%d ldr=%d experimental=1",menu.nrPhotometric,int(photo),int(cfg.subres));
    const unsigned modelPreset=nrModelPresetValue(menu.nrModelPreset,photo);
    const unsigned passes=nrPassCount(menu.nrPasses,photo);
    if(choice==HybridAdmission::pre)backend=createHybridPreBackend(cfg.subres,photo,modelPreset,nrDeferredPreAllowed(menu.nrDeferredPre,photo,false),passes);
    else if(choice==HybridAdmission::post){
        const bool reduced=nrReducedPostAllowed(menu.nrResolution,photo,true);
        proxyNote("proxy_nr_work_extent requested=%d render_extent=%d experimental=1",menu.nrResolution,int(reduced));
        backend=createHybridPostBackend(cfg.subres,photo,reduced,modelPreset,passes);
    }
    else if(choice==HybridAdmission::srOnly)backend=createHybridSrBackend(cfg.subres);
    if(choice==HybridAdmission::pre||choice==HybridAdmission::post||choice==HybridAdmission::srOnly) {
        // Immutable backend for this process. Never instantiate native NGX
        // after experimental selection, including on allocation/failure.
        proxyNote("proxy_hybrid_candidate placement=%s scene=%s",
            choice==HybridAdmission::pre?"pre":choice==HybridAdmission::post?"post":"sr_only",cfg.subres?"ldr":"hdr");
    } else
#endif
    {
        if(choice==HybridAdmission::refused||(menu.mode>=0&&menu.mode<=4&&menu.route==2))
            proxyNote("proxy_hybrid_refused compiled=%d dlss_mode=%d jitter=%d diagnostic=%d; native route retained",
                int(hybridCompiled),menu.mode,int(cfg.jitter),int(copyStage()||cfg.keepMask!=0));
        backend=copyStage()?static_cast<Backend*>(&copy):createBackend(cfg.subres);
    }
    if (!backend) { proxyNote("proxy_backend_alloc_failed"); return; }
    const HRESULT installed = fc4direct::install(device.Get(), chain ? *chain : nullptr, backend, cfg);
    proxyNote("proxy_install hr=0x%08lx", (unsigned long)installed);
    if (SUCCEEDED(installed)) proxyNote("proxy_menu hr=0x%08lx", (unsigned long)fc4menu::install(menu, copyStage() || cfg.keepMask != 0));
    OutputDebugStringA(SUCCEEDED(installed) ? "fc4_direct_dlaa_installed" : "fc4_direct_dlaa_install_failed");
}
} // namespace

extern "C" HRESULT WINAPI DirectCreateDevice(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE sw, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, ID3D11Device** d, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** c) {
    const auto& r = real();
    if (!r.create) return E_FAIL;
    const HRESULT hr = r.create(a, t, sw, flags, levels, count, sdk, d, level, c);
    tryInstall(hr, t, flags, d, c, nullptr);
    return hr;
}

extern "C" HRESULT WINAPI DirectCreateDeviceAndSwapChain(IDXGIAdapter* a, D3D_DRIVER_TYPE t, HMODULE sw, UINT flags,
    const D3D_FEATURE_LEVEL* levels, UINT count, UINT sdk, const DXGI_SWAP_CHAIN_DESC* desc, IDXGISwapChain** chain,
    ID3D11Device** d, D3D_FEATURE_LEVEL* level, ID3D11DeviceContext** c) {
    const auto& r = real();
    if (!r.createWithChain) return E_FAIL;
    const HRESULT hr = r.createWithChain(a, t, sw, flags, levels, count, sdk, desc, chain, d, level, c);
    tryInstall(hr, t, flags, d, c, chain);
    return hr;
}

extern "C" __declspec(dllexport) BOOL WINAPI FC4DirectDlaaStats(fc4direct::RuntimeStats* out) {
    if (!out) return FALSE;
    *out = fc4direct::stats();
    return TRUE;
}
