// Far Cry Enhanced rows in Options > Graphics (see enhanced_menu.hpp).
//
// FC64.dll facts used here (decoded from the owner's game memory dump of the
// guarded build, RVAs relative to FC64.dll):
//   0x1553550  Graphics page builder, vtable slot 0xC0 of the options page
//              (called by the OnRequestGraphicsOptions callback, then the rows
//              are published as "DataOptions").
//   0x13df890  add selector row (name, description, index, current value,
//              values array passed by value: the callee destroys it).
//   0x02e457d8 row count of the page being built.
//   0xfb9e10   SetOptions callback: args[1] = "index;value,index;value,...".
//   0xfe5830   onValueChanged callback: args[1] = index, args[2] = value.
//   0xfe5130   OnSelectorValueChange callback: args[1] = value, args[2] = index.
//   0x00c640   wide string assign (string, text, length).
//   0x06ec60   wide string copy (reference count +1).
//   0x56d9b0   array insert (array, position, count) -> first new slot.
//   0x023aa0   engine free (string block when its count reaches 0).
#include "enhanced_menu.hpp"
#include "direct_dlaa_runtime.hpp"
#include <MinHook.h>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace fc4menu {
namespace detail {

bool ourIndex(const wchar_t* text, int* row) noexcept {
    if (!text) return false;
    while (*text == L' ') ++text;
    if (*text < L'0' || *text > L'9') return false;
    wchar_t* end = nullptr;
    const unsigned long v = std::wcstoul(text, &end, 10);
    if (v < kFirstIndex || v >= kFirstIndex + kRows) return false;
    if (row) *row = int(v - kFirstIndex);
    return true;
}

int filterPayload(const wchar_t* payload, wchar_t* kept, size_t keptCap, int values[kRows]) noexcept {
    for (int i = 0; i < kRows; ++i) values[i] = -1;
    if (!kept || !keptCap) return -1;
    kept[0] = 0;
    if (!payload) return 0;
    size_t used = 0; int ours = 0;
    const wchar_t* p = payload;
    while (true) {
        const wchar_t* end = std::wcschr(p, L',');
        const size_t len = end ? size_t(end - p) : std::wcslen(p);
        int row = -1;
        if (len && ourIndex(p, &row)) {
            const wchar_t* semi = std::wmemchr(p, L';', len);
            if (semi) { values[row] = int(std::wcstol(semi + 1, nullptr, 10)); ++ours; }
        } else if (len) {
            if (used + len + 2 > keptCap) return -1;
            if (used) kept[used++] = L',';
            std::wmemcpy(kept + used, p, len); used += len; kept[used] = 0;
        }
        if (!end) break;
        p = end + 1;
    }
    return ours;
}

} // namespace detail

namespace {
using namespace detail;

// ------------------------------------------------------------- settings file
bool settingsPath(wchar_t* path, size_t cap) noexcept {
    HMODULE self{};
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&settingsPath), &self)) return false;
    const DWORD n = GetModuleFileNameW(self, path, DWORD(cap));
    if (!n || n >= cap) return false;
    wchar_t* slash = std::wcsrchr(path, L'\\');
    if (!slash || size_t(slash + 1 - path) + 24 >= cap) return false;
    wcscpy_s(slash + 1, cap - size_t(slash + 1 - path), L"fc4-enhanced-menu.ini");
    return true;
}

void logLine(const char* fmt, ...) noexcept {
    static std::atomic<int> lines{0};
    if (lines.fetch_add(1) >= 200) return;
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

// ------------------------------------------------------------- engine ABI
struct WStr { void* block{}; };
struct GArray { void* data{}; uint32_t count{}, capacity{}; };
using AssignFn = void* (__fastcall*)(WStr*, const wchar_t*, uint64_t);
using CopyFn = void* (__fastcall*)(WStr*, const WStr*);
using InsertFn = void* (__fastcall*)(GArray*, void*, uint64_t);
using FreeFn = void (__fastcall*)(void*);
using AddRowFn = void (__fastcall*)(WStr*, WStr*, uint64_t, uint32_t, GArray*);
using BuildFn = uint64_t (__fastcall*)(void*, uint64_t);
using EventFn = uint64_t (__fastcall*)(void*, void*, uint64_t, const wchar_t**);

struct Expect { uint32_t rva; unsigned char bytes[16]; uint32_t size; };
constexpr uint32_t kImageSize = 0x71b0000;
constexpr uint32_t kRvaBuild = 0x1553550, kRvaSetOptions = 0xfb9e10, kRvaValueChanged = 0xfe5830, kRvaSelector = 0xfe5130,
    kRvaAddRow = 0x13df890, kRvaAssign = 0xc640, kRvaCopy = 0x6ec60, kRvaInsert = 0x56d9b0, kRvaFree = 0x23aa0, kRvaRowCount = 0x2e457d8;
const Expect kExpect[] = {
    {kRvaBuild, {0x88, 0x54, 0x24, 0x10, 0x55, 0x53, 0x41, 0x56, 0x48, 0x8d, 0xac, 0x24, 0x90, 0xfc, 0xff, 0xff}, 16},
    {kRvaSetOptions, {0x66, 0x41, 0x83, 0xf8, 0x02, 0x0f, 0x85, 0x81, 0x01, 0x00, 0x00, 0x56, 0x48, 0x83, 0xec, 0x40}, 16},
    {kRvaValueChanged, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x55, 0x57, 0x41, 0x54, 0x41, 0x55}, 16},
    {kRvaSelector, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}, 16},
    {kRvaAddRow, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}, 16},
    {kRvaAssign, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20, 0x49}, 16},
    {kRvaCopy, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x02, 0x48, 0x8b, 0xfa}, 16},
    {kRvaInsert, {0x40, 0x53, 0x48, 0x83, 0xec, 0x50, 0x44, 0x8b, 0x49, 0x08, 0x48, 0x8b, 0x01, 0x49, 0x8b, 0xd8}, 16},
    {kRvaFree, {0x48, 0x83, 0xec, 0x28, 0x8b, 0x15, 0xea, 0x06, 0x2d, 0x03, 0x65, 0x48, 0x8b, 0x04, 0x25, 0x58}, 16},
    // mov r9d, [rip+...] reading the row count inside the row commit (0x13de100).
    {0x13de111, {0x44, 0x8b, 0x0d, 0xc0, 0x76, 0xa6, 0x01}, 7},
};

unsigned char* gBase{};
AssignFn gAssign{}; CopyFn gCopy{}; InsertFn gInsert{}; FreeFn gFree{}; AddRowFn gAddRow{};
BuildFn oBuild{}; EventFn oSetOptions{}, oValueChanged{}, oSelector{};
Settings gShown{};          // values shown in the rows and saved
std::atomic<bool> gBroken{false};

void release(WStr& s) noexcept {
    if (s.block && InterlockedDecrement(reinterpret_cast<volatile LONG*>(s.block)) == 0) gFree(s.block);
    s.block = nullptr;
}
void assign(WStr& s, const wchar_t* text) noexcept { gAssign(&s, text, std::wcslen(text)); }

void addSelector(uint32_t index, const wchar_t* name, const wchar_t* desc, const wchar_t* const* values, int count, int current) noexcept {
    WStr n, d; assign(n, name); assign(d, desc);
    GArray list{};
    for (int i = 0; i < count; ++i) {
        WStr v; assign(v, values[i]);
        void* slot = gInsert(&list, static_cast<char*>(list.data) + size_t(list.count) * sizeof(void*), 1);
        gCopy(static_cast<WStr*>(slot), &v);
        release(v);
    }
    gAddRow(&n, &d, index, uint32_t(current < 0 || current >= count ? 0 : current), &list); // destroys `list`
    release(n); release(d);
}

const wchar_t* const kModes[] = {L"DLAA", L"Qualité", L"Équilibré", L"Performance", L"Ultra Performance"};
const wchar_t* const kPresets[] = {L"Auto (K, L en Ultra Perf.)", L"K", L"L", L"M"};
const wchar_t* const kReflex[] = {L"Désactivé", L"Activé", L"Activé + Boost"};
const wchar_t* const kCounter[] = {L"Désactivé", L"FPS seul", L"Latence seule", L"FPS + latence"};

void addRows() noexcept {
    addSelector(kFirstIndex + 0, L"Enhanced : mode DLSS",
        L"Far Cry Enhanced. DLAA ou DLSS Super Resolution. Pris en compte au prochain lancement du jeu.", kModes, 5, gShown.mode);
    addSelector(kFirstIndex + 1, L"Enhanced : preset DLSS",
        L"Far Cry Enhanced. Modèle DLSS. Appliqué tout de suite.", kPresets, 4, gShown.preset);
    addSelector(kFirstIndex + 2, L"Enhanced : NVIDIA Reflex",
        L"Far Cry Enhanced. Réduit la latence. Appliqué tout de suite.", kReflex, 3, gShown.reflex);
    addSelector(kFirstIndex + 3, L"Enhanced : compteur",
        L"Far Cry Enhanced. Compteur en haut à gauche. Appliqué tout de suite.", kCounter, 4, gShown.counter);
}

// A wrong address must end the menu, never the game.
bool guardedAddRows() noexcept {
#ifdef _MSC_VER
    __try { addRows(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
    addRows(); return true;
#endif
}

uint64_t __fastcall hkBuild(void* self, uint64_t flag) {
    const auto* count = reinterpret_cast<const volatile uint32_t*>(gBase + kRvaRowCount);
    const uint32_t before = *count;
    const uint64_t r = oBuild(self, flag);
    const uint32_t after = *count;
    if (!gBroken.load() && after > before) {
        if (guardedAddRows()) logLine("menu_rows_added game_rows=%u total=%u", after - before, *count);
        else { gBroken = true; logLine("menu_rows_failed exception"); }
    }
    return r;
}

void apply(const int values[kRows]) noexcept {
    Settings next = gShown;
    if (values[0] >= 0 && values[0] <= 4) next.mode = values[0];
    if (values[1] >= 0 && values[1] <= 3) next.preset = values[1];
    if (values[2] >= 0 && values[2] <= 2) next.reflex = values[2];
    if (values[3] >= 0 && values[3] <= 3) next.counter = values[3];
    if (next.reflex != gShown.reflex) fc4direct::setReflexLevel(next.reflex);
    if (next.counter != gShown.counter) fc4direct::setCounterMode(next.counter);
    if (next.preset != gShown.preset) { applyPresetEnvironment(next.preset); fc4direct::requestFeatureRecreate(); }
    const bool changed = std::memcmp(&next, &gShown, sizeof(next)) != 0;
    gShown = next;
    if (changed) {
        const bool saved = save(next);
        logLine("menu_apply mode=%d preset=%d reflex=%d counter=%d saved=%d", next.mode, next.preset, next.reflex, next.counter, saved ? 1 : 0);
    }
}

uint64_t __fastcall hkSetOptions(void* self, void* ctx, uint64_t argc, const wchar_t** args) {
    if (gBroken.load() || uint16_t(argc) != 2 || !args || !args[1]) return oSetOptions(self, ctx, argc, args);
    static wchar_t kept[8192];
    int values[kRows];
    const int ours = filterPayload(args[1], kept, sizeof(kept) / sizeof(kept[0]), values);
    if (ours <= 0) return oSetOptions(self, ctx, argc, args);
    const wchar_t* filtered[2] = {args[0], kept};
    const uint64_t r = oSetOptions(self, ctx, argc, filtered);
    apply(values);
    return r;
}

// Live selector changes of our rows stay in the page until Apply.
uint64_t __fastcall hkValueChanged(void* self, void* ctx, uint64_t argc, const wchar_t** args) {
    if (uint16_t(argc) >= 2 && args && ourIndex(args[1], nullptr)) return 0;
    return oValueChanged(self, ctx, argc, args);
}
uint64_t __fastcall hkSelector(void* self, void* ctx, uint64_t argc, const wchar_t** args) {
    if (uint16_t(argc) >= 3 && args && ourIndex(args[2], nullptr)) return 0;
    return oSelector(self, ctx, argc, args);
}

int clampInt(const char* text, int lo, int hi, int fallback) noexcept {
    if (!text || *text < '0' || *text > '9') return fallback;
    const int v = std::atoi(text);
    return v < lo || v > hi ? fallback : v;
}

} // namespace

bool loadSaved(Settings& s) noexcept {
    wchar_t path[MAX_PATH]{};
    if (!settingsPath(path, MAX_PATH)) return false;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    char text[1024]{}; DWORD got = 0;
    const BOOL ok = ReadFile(f, text, sizeof(text) - 1, &got, nullptr);
    CloseHandle(f);
    if (!ok || !got) return false;
    bool any = false;
    for (char* line = text; line && *line;) {
        char* next = std::strpbrk(line, "\r\n");
        if (next) { *next++ = 0; while (*next == '\r' || *next == '\n') ++next; }
        if (char* eq = std::strchr(line, '=')) {
            *eq = 0; const char* v = eq + 1;
            if (!std::strcmp(line, "dlss_mode")) { s.mode = clampInt(v, 0, 4, s.mode); any = true; }
            else if (!std::strcmp(line, "dlss_preset")) { s.preset = clampInt(v, 0, 3, s.preset); any = true; }
            else if (!std::strcmp(line, "reflex")) { s.reflex = clampInt(v, 0, 2, s.reflex); any = true; }
            else if (!std::strcmp(line, "counter")) { s.counter = clampInt(v, 0, 3, s.counter); any = true; }
        }
        line = next;
    }
    return any;
}

bool save(const Settings& s) noexcept {
    wchar_t path[MAX_PATH]{}, temp[MAX_PATH]{};
    if (!settingsPath(path, MAX_PATH) || swprintf_s(temp, L"%s.tmp", path) < 0) return false;
    char text[200];
    const int n = std::snprintf(text, sizeof(text),
        "; Far Cry Enhanced, written by the in-game menu (Options > Graphics)\r\n"
        "; dlss_mode 0 DLAA 1 Qualite 2 Equilibre 3 Performance 4 Ultra Perf; dlss_preset 0 Auto 1 K 2 L 3 M\r\n"
        "dlss_mode=%d\r\ndlss_preset=%d\r\nreflex=%d\r\ncounter=%d\r\n", s.mode, s.preset, s.reflex, s.counter);
    if (n <= 0 || n >= int(sizeof(text))) return false;
    HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) return false;
    DWORD w = 0;
    const BOOL ok = WriteFile(f, text, DWORD(n), &w, nullptr) && w == DWORD(n) && FlushFileBuffers(f);
    CloseHandle(f);
    return ok && MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

void applyPresetEnvironment(int preset) noexcept {
    static const wchar_t* const names[] = {nullptr, L"K", L"L", L"M"};
    SetEnvironmentVariableW(L"FC4_DIRECT_DLAA_PRESET", preset >= 1 && preset <= 3 ? names[preset] : nullptr);
}

HRESULT install(const Settings& active) noexcept {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) return S_FALSE;
    gShown = active;
    HMODULE fc64 = GetModuleHandleW(L"FC64.dll");
    if (!fc64) { logLine("menu_skipped no_fc64"); return S_FALSE; }
    gBase = reinterpret_cast<unsigned char*>(fc64);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(gBase);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(gBase + dos->e_lfanew);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.SizeOfImage != kImageSize) {
        logLine("menu_skipped image_size=0x%x", unsigned(nt->OptionalHeader.SizeOfImage)); return S_FALSE;
    }
    for (const auto& e : kExpect)
        if (std::memcmp(gBase + e.rva, e.bytes, e.size) != 0) { logLine("menu_skipped bytes_differ rva=0x%x", e.rva); return S_FALSE; }
    gAssign = reinterpret_cast<AssignFn>(gBase + kRvaAssign);
    gCopy = reinterpret_cast<CopyFn>(gBase + kRvaCopy);
    gInsert = reinterpret_cast<InsertFn>(gBase + kRvaInsert);
    gFree = reinterpret_cast<FreeFn>(gBase + kRvaFree);
    gAddRow = reinterpret_cast<AddRowFn>(gBase + kRvaAddRow);
    const MH_STATUS init = MH_Initialize();
    if (init != MH_OK && init != MH_ERROR_ALREADY_INITIALIZED) { logLine("menu_skipped minhook=%d", int(init)); return E_FAIL; }
    struct H { uint32_t rva; void* detour; void** original; };
    const H hooks[] = {
        {kRvaBuild, reinterpret_cast<void*>(&hkBuild), reinterpret_cast<void**>(&oBuild)},
        {kRvaSetOptions, reinterpret_cast<void*>(&hkSetOptions), reinterpret_cast<void**>(&oSetOptions)},
        {kRvaValueChanged, reinterpret_cast<void*>(&hkValueChanged), reinterpret_cast<void**>(&oValueChanged)},
        {kRvaSelector, reinterpret_cast<void*>(&hkSelector), reinterpret_cast<void**>(&oSelector)},
    };
    int created = 0;
    for (const auto& h : hooks) {
        if (MH_CreateHook(gBase + h.rva, h.detour, h.original) != MH_OK) {
            for (int i = 0; i < created; ++i) MH_RemoveHook(gBase + hooks[i].rva);
            logLine("menu_skipped create_hook rva=0x%x", h.rva); return E_FAIL;
        }
        ++created;
    }
    for (const auto& h : hooks) MH_QueueEnableHook(gBase + h.rva);
    if (MH_ApplyQueued() != MH_OK) {
        for (const auto& h : hooks) MH_RemoveHook(gBase + h.rva);
        logLine("menu_skipped enable"); return E_FAIL;
    }
    logLine("menu_installed mode=%d preset=%d reflex=%d counter=%d", active.mode, active.preset, active.reflex, active.counter);
    return S_OK;
}

} // namespace fc4menu
