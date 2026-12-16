#include "frame_gen.hpp"
#include <windows.h>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>

namespace fc4native {
namespace {
FrameGen::LogFn gLog{};
void logf(const char* fmt, ...) noexcept {
    if (!gLog) return;
    char line[512];
    va_list a; va_start(a, fmt);
    const int n = std::vsnprintf(line, sizeof(line), fmt, a);
    va_end(a);
    if (n > 0) gLog(line);
}
FrameGenStats gStats{};
}
void FrameGen::setLog(LogFn fn) noexcept { gLog = fn; }
FrameGenStats FrameGen::stats() const noexcept { return gStats; }
}

#ifndef FC4_FRAMEGEN
namespace fc4native {
bool FrameGen::load(const wchar_t*, IDXGIAdapter*) noexcept { gStats.state = "not_built"; return false; }
bool FrameGen::loaded() const noexcept { return false; }
bool FrameGen::wrap(ID3D12Device**, IDXGIFactory2**) noexcept { return false; }
bool FrameGen::start(IDXGISwapChain*, IDXGISwapChain**) noexcept { return false; }
bool FrameGen::ready() const noexcept { return false; }
int FrameGen::prepare(ID3D12GraphicsCommandList*, int, int, const FrameGenTags*, const FrameGenConstants*) noexcept { return 0; }
void FrameGen::beforePresent() noexcept {}
void FrameGen::afterPresent() noexcept {}
void FrameGen::beginFrame(int) noexcept {}
void FrameGen::pause() noexcept {}
}
#else
#include "sl.h"
#include "sl_consts.h"
#include "sl_dlss_g.h"
#include "sl_pcl.h"
#include "sl_reflex.h"
#include "sl_security.h" // NVIDIA's signature check (WinTrust, loaded at run time)
#include "MinHook.h"

namespace fc4native {
namespace {
// Our own random project id (Streamline wants one for a custom engine).
constexpr char kProjectId[] = "3f6b2c84-91d7-4e0a-b5c2-7d1e9a4f0c63";
const sl::ViewportHandle kViewport(0);
constexpr int kFramesBeforeCleanup = 600; // generation off this long: give its VRAM back

struct Api {
    PFun_slInit* init{}; PFun_slShutdown* shutdown{}; PFun_slIsFeatureSupported* supported{};
    PFun_slGetFeatureFunction* function{}; PFun_slSetD3DDevice* setDevice{}; PFun_slUpgradeInterface* upgrade{};
    PFun_slGetNativeInterface* native{}; PFun_slGetNewFrameToken* token{}; PFun_slSetConstants* constants{};
    PFun_slSetTagForFrame* tag{}; PFun_slFreeResources* freeResources{};
    PFun_slDLSSGSetOptions* fgOptions{}; PFun_slDLSSGGetState* fgState{};
    PFun_slReflexSetOptions* reflexOptions{}; PFun_slReflexSleep* sleep{}; PFun_slPCLSetMarker* marker{};
} sl_;
bool gLoaded{}, gReady{}, gGenerating{}, gUsesMemory{}, gGeneratedLast{};
int gCurrent = -1, gReflexMode = -1, gScenes{}, gUnused{}, gStatusLogs{}, gSlLogs{};
sl::FrameToken* gToken{};
uint32_t gFrameIndex{};
wchar_t gFlag[MAX_PATH]{};

bool ok(sl::Result r, const char* step) noexcept {
    if (r == sl::Result::eOk) return true;
    static int logged = 0;
    if (logged++ < 40) logf("framegen_call_failed step=%s result=%d", step, int(r));
    return false;
}
void onSlMessage(sl::LogType type, const char* msg) noexcept {
    if (type == sl::LogType::eInfo || !msg || gSlLogs >= 60) return;
    ++gSlLogs;
    char line[400]; strncpy_s(line, msg, _TRUNCATE);
    line[std::strcspn(line, "\r\n")] = 0;
    logf("streamline %s", line);
}
template <class F> bool find(HMODULE m, const char* name, F*& f) noexcept { f = reinterpret_cast<F*>(GetProcAddress(m, name)); return f != nullptr; }
template <class F> bool feature(sl::Feature ft, const char* name, F*& f) noexcept {
    void* p = nullptr;
    if (!ok(sl_.function(ft, name, p), name)) return false;
    f = reinterpret_cast<F*>(p); return f != nullptr;
}

// Crash guard: a flag file exists while Streamline starts and during the
// first frames it generates. Still there at the next launch: skip it once.
void flagPath() noexcept {
    wchar_t base[MAX_PATH]{};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!n || n > MAX_PATH - 64) return;
    swprintf_s(gFlag, L"%s\\FarCry4Enhanced\\framegen-starting.flag", base);
}
void flagSet() noexcept {
    if (!gFlag[0]) return;
    HANDLE h = CreateFileW(gFlag, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
}
void flagClear() noexcept { if (gFlag[0]) DeleteFileW(gFlag); }

// Streamline must be shut down before the process ends (it crashes in its
// own threads otherwise, FarCry4-DLSS notes): ExitProcess is redirected.
using ExitFn = void (WINAPI*)(UINT);
ExitFn oExit{};
DWORD WINAPI shutdownThread(void*) { if (sl_.shutdown) sl_.shutdown(); return 0; }
void WINAPI hkExit(UINT code) {
    static LONG once = 0;
    if (gLoaded && !InterlockedExchange(&once, 1)) {
        gReady = false;
        HANDLE t = CreateThread(nullptr, 0, shutdownThread, nullptr, 0, nullptr);
        const bool done = t && WaitForSingleObject(t, 4000) == WAIT_OBJECT_0;
        if (t) CloseHandle(t);
        if (!done) TerminateProcess(GetCurrentProcess(), code);
    }
    oExit(code);
}
void hookExit() noexcept {
    MH_STATUS s = MH_Initialize();
    if (s != MH_OK && s != MH_ERROR_ALREADY_INITIALIZED) { logf("framegen_exit_hook status=%d", int(s)); return; }
    void* target = nullptr;
    s = MH_CreateHookApiEx(L"kernel32", "ExitProcess", reinterpret_cast<void*>(&hkExit), reinterpret_cast<void**>(&oExit), &target);
    if (s == MH_OK) s = MH_EnableHook(target);
    logf("framegen_exit_hook status=%d", int(s));
}

void setGenerated(int frames, unsigned rw, unsigned rh, unsigned ow, unsigned oh, DXGI_FORMAT color, DXGI_FORMAT hud) noexcept {
    if (frames == gCurrent) return;
    gCurrent = frames;
    sl::DLSSGOptions o{};
    o.mode = frames ? sl::DLSSGMode::eOn : sl::DLSSGMode::eOff;
    o.numFramesToGenerate = frames ? uint32_t(frames) : 1u;
    o.flags = sl::DLSSGFlags::eRetainResourcesWhenOff; // quick to turn on again
    o.numBackBuffers = 3;
    o.mvecDepthWidth = rw; o.mvecDepthHeight = rh; o.colorWidth = ow; o.colorHeight = oh;
    o.colorBufferFormat = uint32_t(color); o.mvecBufferFormat = uint32_t(DXGI_FORMAT_R16G16_FLOAT);
    o.depthBufferFormat = uint32_t(DXGI_FORMAT_R32_FLOAT); o.hudLessBufferFormat = uint32_t(hud);
    ok(sl_.fgOptions(kViewport, o), "dlssg_options");
    gGenerating = frames != 0;
    gStats.generating = frames;
    static int logged = 0;
    if (logged++ < 60) logf("framegen_%s x%d", frames ? "on" : "off", frames + 1);
    if (frames) gUsesMemory = true;
}
void setReflex(int level) noexcept {
    const int mode = level >= 2 ? 2 : level >= 1 ? 1 : 0;
    if (mode == gReflexMode) return;
    gReflexMode = mode;
    sl::ReflexOptions o{};
    o.mode = mode == 2 ? sl::ReflexMode::eLowLatencyWithBoost : mode == 1 ? sl::ReflexMode::eLowLatency : sl::ReflexMode::eOff;
    ok(sl_.reflexOptions(o), "reflex_options");
    logf("framegen_reflex mode=%d", mode);
}
bool newToken() noexcept {
    const uint32_t index = ++gFrameIndex;
    if (!ok(sl_.token(gToken, &index), "frame_token")) gToken = nullptr;
    return gToken != nullptr;
}
void mark(sl::PCLMarker m) noexcept { if (gToken && sl_.marker) sl_.marker(m, *gToken); }
sl::float4x4 rows(const fc4fw::Mat4& m) noexcept {
    sl::float4x4 r;
    for (int i = 0; i < 4; ++i) r[i] = {m[i * 4 + 0], m[i * 4 + 1], m[i * 4 + 2], m[i * 4 + 3]};
    return r;
}
void constants(const FrameGenConstants& k) noexcept {
    sl::Constants c{};
    c.cameraViewToClip = rows(k.camera.viewToClip); c.clipToCameraView = rows(k.camera.clipToView);
    c.clipToPrevClip = rows(k.camera.clipToPrevClip); c.prevClipToClip = rows(k.camera.prevClipToClip);
    fc4fw::Mat4 id{}; id[0] = id[5] = id[10] = id[15] = 1.f; c.clipToLensClip = rows(id);
    c.cameraPos = {k.camera.pos[0], k.camera.pos[1], k.camera.pos[2]};
    c.cameraUp = {k.camera.up[0], k.camera.up[1], k.camera.up[2]};
    c.cameraRight = {k.camera.right[0], k.camera.right[1], k.camera.right[2]};
    c.cameraFwd = {k.camera.fwd[0], k.camera.fwd[1], k.camera.fwd[2]};
    c.cameraPinholeOffset = {0.f, 0.f};
    c.cameraNear = k.camera.nearZ; c.cameraFar = k.camera.farZ; c.cameraFOV = k.camera.fov; c.cameraAspectRatio = k.camera.aspect;
    c.jitterOffset = {k.jitterX, k.jitterY};
    c.mvecScale = {1.f, 1.f}; // our motion is already in UV units (DLSS gets width/height to pixels)
    c.depthInverted = sl::Boolean::eTrue;
    c.cameraMotionIncluded = sl::Boolean::eTrue;
    c.motionVectors3D = sl::Boolean::eFalse;
    c.motionVectorsJittered = sl::Boolean::eFalse;
    c.reset = k.reset ? sl::Boolean::eTrue : sl::Boolean::eFalse;
    ok(sl_.constants(c, *gToken, kViewport), "constants");
}
void tags(ID3D12GraphicsCommandList* list, const FrameGenTags* t) noexcept {
    static bool before = false;
    if (!t && !before) return;
    before = t != nullptr;
    const uint32_t state = uint32_t(D3D12_RESOURCE_STATE_COMMON);
    const auto life = sl::ResourceLifecycle::eValidUntilPresent;
    sl::Resource depth(sl::ResourceType::eTex2d, t ? t->depth : nullptr, state);
    sl::Resource motion(sl::ResourceType::eTex2d, t ? t->motion : nullptr, state);
    sl::Resource hud(sl::ResourceType::eTex2d, t ? t->hudless : nullptr, state);
    sl::Extent render{0, 0, t ? t->renderWidth : 0u, t ? t->renderHeight : 0u};
    sl::Extent output{0, 0, t ? t->outputWidth : 0u, t ? t->outputHeight : 0u};
    const bool hasHud = t && t->hudless;
    const sl::ResourceTag list3[] = {
        sl::ResourceTag(t ? &depth : nullptr, sl::kBufferTypeDepth, life, t ? &render : nullptr),
        sl::ResourceTag(t ? &motion : nullptr, sl::kBufferTypeMotionVectors, life, t ? &render : nullptr),
        sl::ResourceTag(hasHud ? &hud : nullptr, sl::kBufferTypeHUDLessColor, life, hasHud ? &output : nullptr),
    };
    ok(sl_.tag(*gToken, kViewport, list3, 3, reinterpret_cast<sl::CommandBuffer*>(list)), "tags");
}
// The DLSS backend's project id (launcher, FC4_ENHANCED_NGX_PROJECT_GUID).
bool ngxProject(char (&out)[37]) noexcept {
    wchar_t w[64]{};
    if (GetEnvironmentVariableW(L"FC4_ENHANCED_NGX_PROJECT_GUID", w, 64) != 36) return false;
    for (int i = 0; i < 36; ++i) {
        const wchar_t c = w[i];
        const bool hyphen = i == 8 || i == 13 || i == 18 || i == 23;
        if (hyphen ? c != L'-' : !((c >= L'0' && c <= L'9') || (c >= L'a' && c <= L'f') || (c >= L'A' && c <= L'F'))) return false;
        out[i] = char(c);
    }
    out[36] = 0;
    return true;
}
} // namespace

bool FrameGen::loaded() const noexcept { return gLoaded; }
bool FrameGen::ready() const noexcept { return gReady; }

bool FrameGen::load(const wchar_t* dir, IDXGIAdapter* adapter) noexcept {
    gStats = {};
    gStats.state = "files_missing";
    if (!dir || !dir[0] || !adapter || std::wcslen(dir) > MAX_PATH - 32) return false;
    wchar_t dll[MAX_PATH]; swprintf_s(dll, L"%s\\sl.interposer.dll", dir);
    if (GetFileAttributesW(dll) == INVALID_FILE_ATTRIBUTES) { logf("framegen_off why=files_missing"); return false; }
    flagPath();
    if (gFlag[0] && GetFileAttributesW(gFlag) != INVALID_FILE_ATTRIBUTES) {
        flagClear(); // tried again at the next launch
        gStats.state = "crashed_last_time";
        logf("framegen_off why=crashed_last_time (the game closed while frame generation was starting)");
        return false;
    }
    if (!sl::security::verifyEmbeddedSignature(dll)) { gStats.state = "unsigned"; logf("framegen_off why=unsigned file=sl.interposer.dll"); return false; }
    flagSet();
    gStats.state = "load_failed";
    HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!m) { flagClear(); logf("framegen_off why=load error=%lu", GetLastError()); return false; }
    if (!find(m, "slInit", sl_.init) || !find(m, "slShutdown", sl_.shutdown) || !find(m, "slIsFeatureSupported", sl_.supported) ||
        !find(m, "slGetFeatureFunction", sl_.function) || !find(m, "slSetD3DDevice", sl_.setDevice) ||
        !find(m, "slUpgradeInterface", sl_.upgrade) || !find(m, "slGetNativeInterface", sl_.native) ||
        !find(m, "slGetNewFrameToken", sl_.token) || !find(m, "slSetConstants", sl_.constants) ||
        !find(m, "slSetTagForFrame", sl_.tag) || !find(m, "slFreeResources", sl_.freeResources)) {
        flagClear(); logf("framegen_off why=interposer_too_old"); return false;
    }
    static wchar_t folder[MAX_PATH]; wcscpy_s(folder, dir);
    static const wchar_t* folders[] = {folder};
    static const sl::Feature features[] = {sl::kFeatureDLSS_G, sl::kFeatureReflex, sl::kFeaturePCL};
    sl::Preferences p{};
    p.logLevel = sl::LogLevel::eDefault;
    p.logMessageCallback = onSlMessage;
    p.pathsToPlugins = folders; p.numPathsToPlugins = 1;
    p.featuresToLoad = features; p.numFeaturesToLoad = 3;
    // NGX is one per process: Streamline's DLSS-G must start it with the
    // same project id and engine as our DLSS backend, or that backend
    // cannot start after it.
    static char project[37]{};
    const bool shared = ngxProject(project);
    p.engine = sl::EngineType::eCustom; p.engineVersion = "FC4Enhanced-Direct";
    p.projectId = shared ? project : kProjectId;
    p.renderAPI = sl::RenderAPI::eD3D12;
    // No over-the-air downloads. A factory proxy object, never a patched
    // DXGI v-table that the game's own factory shares.
    p.flags = sl::PreferenceFlags::eDisableCLStateTracking | sl::PreferenceFlags::eUseManualHooking |
              sl::PreferenceFlags::eUseFrameBasedResourceTagging | sl::PreferenceFlags::eUseDXGIFactoryProxy;
    const sl::Result r = sl_.init(p, sl::kSDKVersion);
    gStats.initResult = int(r);
    if (!ok(r, "init")) { flagClear(); logf("framegen_off why=init result=%d", int(r)); return false; }
    gLoaded = true;
    DXGI_ADAPTER_DESC d{}; adapter->GetDesc(&d);
    sl::AdapterInfo info{}; info.deviceLUID = reinterpret_cast<uint8_t*>(&d.AdapterLuid); info.deviceLUIDSizeInBytes = sizeof(LUID);
    const sl::Result fg = sl_.supported(sl::kFeatureDLSS_G, info), rx = sl_.supported(sl::kFeatureReflex, info);
    if (fg != sl::Result::eOk || rx != sl::Result::eOk) {
        gStats.state = "unsupported";
        logf("framegen_off why=unsupported dlssg=%d reflex=%d", int(fg), int(rx));
        flagClear();
        return false; // loaded but unused; shut down at exit
    }
    hookExit();
    logf("framegen_loaded sdk=0x%016llx project=%s", (unsigned long long)sl::kSDKVersion, shared ? "dlss" : "own");
    return true;
}

bool FrameGen::wrap(ID3D12Device** device, IDXGIFactory2** factory) noexcept {
    if (!gLoaded || !device || !*device || !factory || !*factory) return false;
    if (!ok(sl_.setDevice(*device), "set_device")) { gStats.state = "wrap_failed"; return false; }
    ID3D12Device* d = *device; IDXGIFactory2* f = *factory;
    d->AddRef(); f->AddRef(); // the stand-ins replace these references
    void* pd = d; void* pf = f;
    if (!ok(sl_.upgrade(&pd), "device_stand_in") || !ok(sl_.upgrade(&pf), "factory_stand_in")) {
        gStats.state = "wrap_failed";
        if (pd == d) d->Release();
        if (pf == f) f->Release();
        return false;
    }
    *device = static_cast<ID3D12Device*>(pd); *factory = static_cast<IDXGIFactory2*>(pf);
    return true;
}

bool FrameGen::start(IDXGISwapChain* proxyChain, IDXGISwapChain** nativeChain) noexcept {
    if (!gLoaded || !proxyChain) return false;
    void* real = nullptr;
    if (!ok(sl_.native(proxyChain, &real), "native_chain") || !real) { gStats.state = "start_failed"; return false; }
    if (nativeChain) *nativeChain = static_cast<IDXGISwapChain*>(real);
    if (!feature(sl::kFeatureDLSS_G, "slDLSSGSetOptions", sl_.fgOptions) || !feature(sl::kFeatureDLSS_G, "slDLSSGGetState", sl_.fgState) ||
        !feature(sl::kFeatureReflex, "slReflexSetOptions", sl_.reflexOptions) || !feature(sl::kFeatureReflex, "slReflexSleep", sl_.sleep) ||
        !feature(sl::kFeaturePCL, "slPCLSetMarker", sl_.marker)) { gStats.state = "start_failed"; flagClear(); return false; }
    sl::DLSSGState s{};
    if (ok(sl_.fgState(kViewport, s, nullptr), "state")) gStats.maxGenerated = int(s.numFramesToGenerateMax ? s.numFramesToGenerateMax : 1);
    gReady = true;
    gStats.state = "ready";
    setGenerated(0, 0, 0, 0, 0, DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_UNKNOWN);
    newToken();
    logf("framegen_ready max=x%d", gStats.maxGenerated + 1);
    return true;
}

int FrameGen::prepare(ID3D12GraphicsCommandList* list, int wanted, int reflexLevel,
                      const FrameGenTags* t, const FrameGenConstants* k) noexcept {
    if (!gReady || (!gToken && !newToken())) return 0;
    int frames = fc4fg::generatedFrames(wanted, gStats.maxGenerated);
    // Generation needs Reflex: at least "on" while it is wanted.
    setReflex(frames > 0 && reflexLevel < 1 ? 1 : reflexLevel);
    if (frames > 0 || !gUsesMemory) gUnused = 0;
    else if (++gUnused > kFramesBeforeCleanup) {
        gUnused = 0; gUsesMemory = false;
        sl_.freeResources(sl::kFeatureDLSS_G, kViewport);
        logf("framegen_memory_released");
    }
    const bool scene = t && k && t->depth && t->motion;
    gScenes = scene ? gScenes + 1 : 0;
    if (gScenes < fc4fg::kScenesBeforeStart) frames = 0;
    if (scene) {
        FrameGenConstants c = *k;
        if (frames > 0 && !gGeneratedLast) c.reset = true;
        constants(c);
    }
    gGeneratedLast = frames > 0;
    if (t) setGenerated(frames, t->renderWidth, t->renderHeight, t->outputWidth, t->outputHeight, t->colorFormat, t->hudlessFormat);
    else if (frames == 0) setGenerated(0, 0, 0, 0, 0, DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_UNKNOWN);
    tags(list, frames > 0 ? t : nullptr);
    return frames;
}
void FrameGen::beforePresent() noexcept {
    if (!gReady) return;
    mark(sl::PCLMarker::eRenderSubmitEnd);
    mark(sl::PCLMarker::ePresentStart);
}
void FrameGen::afterPresent() noexcept {
    if (!gReady) return;
    mark(sl::PCLMarker::ePresentEnd);
    gToken = nullptr;
    ++gStats.realFrames;
    sl::DLSSGState s{};
    if (sl_.fgState(kViewport, s, nullptr) != sl::Result::eOk) return;
    gStats.lastStatus = unsigned(s.status);
    gStats.vramEstimate = s.estimatedVRAMUsageInBytes;
    if (gGenerating) { ++gStats.generatedRealFrames; gStats.shownFrames += s.numFramesActuallyPresented; }
    else gStats.shownFrames += 1;
    if (gStats.realFrames == 300) flagClear(); // started and ran: no crash at start
    if (s.status != sl::DLSSGStatus::eOk && gGenerating && gStatusLogs < 10) { ++gStatusLogs; logf("framegen_status bits=0x%x", unsigned(s.status)); }
}
void FrameGen::beginFrame(int reflexLevel) noexcept {
    if (!gReady || !newToken()) return;
    if (gReflexMode > 0 || (gGenerating && reflexLevel >= 0)) ok(sl_.sleep(*gToken), "reflex_sleep");
    mark(sl::PCLMarker::eSimulationStart);
    mark(sl::PCLMarker::eSimulationEnd);
    mark(sl::PCLMarker::eRenderSubmitStart);
}
void FrameGen::pause() noexcept {
    if (!gReady) return;
    setGenerated(0, 0, 0, 0, 0, DXGI_FORMAT_UNKNOWN, DXGI_FORMAT_UNKNOWN);
    gScenes = 0;
}
} // namespace fc4native
#endif
