// Far Cry Enhanced rows in Options > Graphics (see enhanced_menu.hpp).
//
// FC64.dll code cannot be patched: the game's protection refuses to make its
// pages writable (Pass 241 trial: MinHook enable failed). Everything here is
// data only. The options page objects get a private copy of their vtable with
// two slots replaced; FC64.dll itself is never written.
//
// FC64.dll facts used here (decoded from the owner's game memory dump of the
// guarded build, RVAs relative to FC64.dll):
//   0x28b4ea0  options page vtable (42 slots), secondary vtable 0x28b4e98 at
//              object + 0x128 (both written by the page constructors).
//   slot 0xC0  0x1553550 Graphics page builder (OnRequestGraphicsOptions calls
//              it, then publishes the rows as "DataOptions").
//   slot 0x100 0x1540ba0 apply one Graphics entry (this, index, value,
//              settings) -> "changed" flag; called for every "index;value" of
//              the page's SetOptions payload.
//   0x13df890  add selector row (name, description, index, current value,
//              values array passed by value: the callee destroys it).
//   0x02e457d8 row count of the page being built.
//   0x00c640   wide string assign (string, text, length).
//   0x06ec60   wide string copy (reference count +1).
//   0x56d9b0   array insert (array, position, count) -> first new slot.
//   0x023aa0   engine free (string block when its count reaches 0).
#include "enhanced_menu.hpp"
#include "direct_dlaa_runtime.hpp"
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>

namespace fc4menu {
namespace detail {

bool ourRow(uint32_t index, int* row) noexcept {
    if (index < kFirstIndex || index >= kFirstIndex + kRows) return false;
    if (row) *row = int(index - kFirstIndex);
    return true;
}

Settings withValue(Settings s, int row, int value) noexcept {
    static const int maxima[kRows] = {5, 3, 2, 3};
    if (row < 0 || row >= kRows || value < 0 || value > maxima[row]) return s;
    (row == 0 ? s.mode : row == 1 ? s.preset : row == 2 ? s.reflex : s.counter) = value;
    return s;
}

} // namespace detail

namespace {
using namespace detail;

// ------------------------------------------------------------- settings file
// <LocalAppData>\FarCry4Enhanced\fc4-enhanced-menu.ini. The game folder may not
// be writable (6d46da6 trial) and the game, started by Ubisoft Connect, may
// not see LOCALAPPDATA (c526289 trial: saved=0, no file error), so the folder
// is also taken from USERPROFILE or from the log path (inside FarCry4Enhanced).
void logLine(const char* fmt, ...) noexcept;
bool workFolder(wchar_t* path, size_t cap, const char** from) noexcept {
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", path, DWORD(cap));
    if (n && n + 48 < cap && path[1] == L':') { wcscat_s(path, cap, L"\\FarCry4Enhanced"); *from = "localappdata"; return true; }
    n = GetEnvironmentVariableW(L"USERPROFILE", path, DWORD(cap));
    if (n && n + 64 < cap && path[1] == L':') { wcscat_s(path, cap, L"\\AppData\\Local\\FarCry4Enhanced"); *from = "userprofile"; return true; }
    n = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", path, DWORD(cap));
    if (n && n < cap && path[1] == L':') {
        static const wchar_t kName[] = L"\\FarCry4Enhanced\\";
        for (wchar_t* at = path; *at; ++at)
            if (!_wcsnicmp(at, kName, 17)) { at[16] = 0; *from = "log"; return true; }
    }
    return false;
}
bool settingsPath(wchar_t* path, size_t cap) noexcept {
    const char* from = "none";
    if (!workFolder(path, cap, &from) || std::wcslen(path) + 24 >= cap) return false;
    CreateDirectoryW(path, nullptr);  // usually exists (work folder)
    wcscat_s(path, cap, L"\\fc4-enhanced-menu.ini");
    static std::atomic<bool> logged{false};
    if (!logged.exchange(true)) {
        char narrow[MAX_PATH * 2]{};
        WideCharToMultiByte(CP_UTF8, 0, path, -1, narrow, int(sizeof(narrow)), nullptr, nullptr);
        logLine("menu_settings_path from=%s path=%s", from, narrow);
    }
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

struct Expect { uint32_t rva; unsigned char bytes[16]; uint32_t size; };
constexpr uint32_t kImageSize = 0x71b0000;
constexpr uint32_t kRvaVtable = 0x28b4ea0, kRvaVtable2 = 0x28b4e98, kVtableSlots = 42, kSlotBuild = 0xC0 / 8, kSlotApply = 0x100 / 8;
constexpr uint32_t kRvaBuild = 0x1553550, kRvaApply = 0x1540ba0,
    kRvaAddRow = 0x13df890, kRvaAssign = 0xc640, kRvaCopy = 0x6ec60, kRvaInsert = 0x56d9b0, kRvaFree = 0x23aa0, kRvaRowCount = 0x2e457d8;
const Expect kExpect[] = {
    {kRvaBuild, {0x88, 0x54, 0x24, 0x10, 0x55, 0x53, 0x41, 0x56, 0x48, 0x8d, 0xac, 0x24, 0x90, 0xfc, 0xff, 0xff}, 16},
    {kRvaAddRow, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}, 16},
    {kRvaAssign, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20, 0x49}, 16},
    {kRvaCopy, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x02, 0x48, 0x8b, 0xfa}, 16},
    {kRvaInsert, {0x40, 0x53, 0x48, 0x83, 0xec, 0x50, 0x44, 0x8b, 0x49, 0x08, 0x48, 0x8b, 0x01, 0x49, 0x8b, 0xd8}, 16},
    {kRvaFree, {0x48, 0x83, 0xec, 0x28, 0x8b, 0x15, 0xea, 0x06, 0x2d, 0x03, 0x65, 0x48, 0x8b, 0x04, 0x25, 0x58}, 16},
    // mov r9d, [rip+...] reading the row count inside the row commit (0x13de100).
    {0x13de111, {0x44, 0x8b, 0x0d, 0xc0, 0x76, 0xa6, 0x01}, 7},
    // Graphics page builder sets the page mode 4 (mov dword [rcx+0x80], 4).
    {0x155356a, {0xc7, 0x81, 0x80, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00}, 10},
};

using ApplyFn = uint64_t (__fastcall*)(void*, uint32_t, uint32_t, void*);
unsigned char* gBase{};
AssignFn gAssign{}; CopyFn gCopy{}; InsertFn gInsert{}; FreeFn gFree{}; AddRowFn gAddRow{};
BuildFn oBuild{}; ApplyFn oApply{};
void* gTable[kVtableSlots]{};  // the pages' new vtable (never freed)
Settings gShown{};            // values shown in the rows and saved
std::atomic<bool> gBroken{false};
std::atomic<unsigned> gPages{0};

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

const wchar_t* const kModes[] = {L"DLAA", L"Qualit\u00e9", L"\u00c9quilibr\u00e9", L"Performance", L"Ultra Performance", L"D\u00e9sactiv\u00e9 (jeu d'origine)"};
const wchar_t* const kPresets[] = {L"Auto (K, L en Ultra Perf.)", L"K", L"L", L"M"};
const wchar_t* const kReflex[] = {L"D\u00e9sactiv\u00e9", L"Activ\u00e9", L"Activ\u00e9 + Boost"};
const wchar_t* const kCounter[] = {L"D\u00e9sactiv\u00e9", L"FPS seul", L"Latence seule", L"FPS + latence"};

void addRows() noexcept {
    addSelector(kFirstIndex + 0, L"Enhanced : mode DLSS",
        L"Far Cry Enhanced. DLAA, DLSS Super Resolution ou D\u00e9sactiv\u00e9 (rendu d'origine, sans compteur ni Reflex). Pris en compte au prochain lancement du jeu.", kModes, 6, gShown.mode);
    addSelector(kFirstIndex + 1, L"Enhanced : preset DLSS",
        L"Far Cry Enhanced. Mod\u00e8le DLSS. Appliqu\u00e9 tout de suite.", kPresets, 4, gShown.preset);
    addSelector(kFirstIndex + 2, L"Enhanced : NVIDIA Reflex",
        L"Far Cry Enhanced. R\u00e9duit la latence. Appliqu\u00e9 tout de suite.", kReflex, 3, gShown.reflex);
    addSelector(kFirstIndex + 3, L"Enhanced : compteur",
        L"Far Cry Enhanced. Compteur en haut \u00e0 gauche. Appliqu\u00e9 tout de suite.", kCounter, 4, gShown.counter);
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

// Graphics entries of the page's SetOptions payload, one by one; ours never reach the game.
uint64_t __fastcall hkApply(void* self, uint32_t index, uint32_t value, void* settings) {
    int row = -1;
    if (!ourRow(index, &row)) return oApply(self, index, value, settings);
    const Settings next = withValue(gShown, row, int(value));
    if (std::memcmp(&next, &gShown, sizeof(next)) == 0) return 0;
    if (next.reflex != gShown.reflex) fc4direct::setReflexLevel(next.reflex);
    if (next.counter != gShown.counter) fc4direct::setCounterMode(next.counter);
    if (next.preset != gShown.preset) { applyPresetEnvironment(next.preset); fc4direct::requestFeatureRecreate(); }
    gShown = next;
    const bool saved = save(next);
    logLine("menu_apply mode=%d preset=%d reflex=%d counter=%d saved=%d", next.mode, next.preset, next.reflex, next.counter, saved ? 1 : 0);
    return 0;
}

// Gives every options page object found the new vtable. Data only: an
// object whose first word is still the original vtable and whose secondary
// vtable matches is switched with one atomic exchange.
bool readable(DWORD protect) noexcept {
    return (protect & (PAGE_READWRITE | PAGE_WRITECOPY)) && !(protect & (PAGE_GUARD | PAGE_NOACCESS));
}
unsigned scanRegion(uintptr_t* p, size_t n, uintptr_t vtable, uintptr_t vtable2, uintptr_t mine) noexcept {
    unsigned hits = 0;
    const size_t limit = n > 0x128 / 8 ? n - 0x128 / 8 : 0;
    for (size_t i = 0; i < limit; ++i) {
        if (p[i] != vtable || p[i + 0x128 / 8] != vtable2) continue;
        if (InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(p + i), LONG64(mine), LONG64(vtable)) == LONG64(vtable)) {
            ++hits; logLine("menu_page at=%p region=%p size=0x%zx", static_cast<void*>(p + i), static_cast<void*>(p), n * sizeof(uintptr_t));
        }
    }
    return hits;
}
unsigned guardedScan(uintptr_t* p, size_t n, uintptr_t vtable, uintptr_t vtable2, uintptr_t mine) noexcept {
#ifdef _MSC_VER
    __try { return scanRegion(p, n, vtable, vtable2, mine); } __except (EXCEPTION_EXECUTE_HANDLER) { return 0; }
#else
    return scanRegion(p, n, vtable, vtable2, mine);
#endif
}
// The game creates a new options page object each time the menu opens, in a
// fresh small private region (64-192 KB in the c526289 trial), so regions up
// to 1 MB are scanned every 250 ms and every region every 15 s.
constexpr size_t kSmallRegion = 0x100000;
size_t gLastScanned = 0;
unsigned scanOnce(bool smallOnly) noexcept {
    const uintptr_t vtable = uintptr_t(gBase + kRvaVtable), vtable2 = uintptr_t(gBase + kRvaVtable2), mine = uintptr_t(&gTable[0]);
    unsigned hits = 0;
    size_t scanned = 0;
    MEMORY_BASIC_INFORMATION m{};
    for (uintptr_t at = 0x10000; at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m)) == sizeof(m);
         at = uintptr_t(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || !readable(m.Protect) || m.RegionSize < 0x200) continue;
        if (smallOnly && m.RegionSize > kSmallRegion) continue;
        scanned += m.RegionSize;
        hits += guardedScan(static_cast<uintptr_t*>(m.BaseAddress), m.RegionSize / sizeof(uintptr_t), vtable, vtable2, mine);
    }
    gLastScanned = scanned;
    return hits;
}
DWORD WINAPI scanThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
    Sleep(5000);
    unsigned logged = 0;
    for (unsigned round = 0;; ++round) {
        const bool full = round % 60 == 0;
        LARGE_INTEGER a{}, b{}, f{}; QueryPerformanceCounter(&a);
        const unsigned hits = scanOnce(!full);
        QueryPerformanceCounter(&b); QueryPerformanceFrequency(&f);
        if (hits) gPages += hits;
        if ((hits || round < 3 || (full && round < 180)) && logged < 120) {
            ++logged;
            logLine("menu_scan round=%u full=%d new_pages=%u pages=%u mb=%zu ms=%.1f", round, full ? 1 : 0, hits, gPages.load(),
                gLastScanned >> 20, double(b.QuadPart - a.QuadPart) * 1000.0 / double(f.QuadPart));
        }
        Sleep(250);
    }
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
            if (!std::strcmp(line, "dlss_mode")) { s.mode = clampInt(v, 0, 5, s.mode); any = true; }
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
    if (!settingsPath(path, MAX_PATH) || swprintf_s(temp, L"%s.tmp", path) < 0) { logLine("menu_save_failed no_folder"); return false; }
    char text[512];  // 200 was too small for the header: save() failed silently (saved=0)
    const int n = std::snprintf(text, sizeof(text),
        "; Far Cry Enhanced, written by the in-game menu (Options > Graphics)\r\n"
        "; dlss_mode 0 DLAA 1 Qualite 2 Equilibre 3 Performance 4 Ultra Perf 5 Desactive; dlss_preset 0 Auto 1 K 2 L 3 M\r\n"
        "dlss_mode=%d\r\ndlss_preset=%d\r\nreflex=%d\r\ncounter=%d\r\n", s.mode, s.preset, s.reflex, s.counter);
    if (n <= 0 || n >= int(sizeof(text))) { logLine("menu_save_failed format n=%d", n); return false; }
    HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { logLine("menu_save_failed create err=%lu", GetLastError()); return false; }
    DWORD w = 0;
    const BOOL ok = WriteFile(f, text, DWORD(n), &w, nullptr) && w == DWORD(n) && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) { logLine("menu_save_failed write err=%lu", GetLastError()); DeleteFileW(temp); return false; }
    if (!MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { logLine("menu_save_failed move err=%lu", GetLastError()); return false; }
    return true;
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
    const auto* table = reinterpret_cast<void* const*>(gBase + kRvaVtable);
    const auto* table2 = reinterpret_cast<void* const*>(gBase + kRvaVtable2);
    if (table[kSlotBuild] != gBase + kRvaBuild || table[kSlotApply] != gBase + kRvaApply || table2[0] != gBase + 0x154ae20) {
        logLine("menu_skipped vtable_differs"); return S_FALSE;
    }
    gAssign = reinterpret_cast<AssignFn>(gBase + kRvaAssign);
    gCopy = reinterpret_cast<CopyFn>(gBase + kRvaCopy);
    gInsert = reinterpret_cast<InsertFn>(gBase + kRvaInsert);
    gFree = reinterpret_cast<FreeFn>(gBase + kRvaFree);
    gAddRow = reinterpret_cast<AddRowFn>(gBase + kRvaAddRow);
    oBuild = reinterpret_cast<BuildFn>(gBase + kRvaBuild);
    oApply = reinterpret_cast<ApplyFn>(gBase + kRvaApply);
    for (uint32_t i = 0; i < kVtableSlots; ++i) gTable[i] = table[i];
    gTable[kSlotBuild] = reinterpret_cast<void*>(&hkBuild);
    gTable[kSlotApply] = reinterpret_cast<void*>(&hkApply);
    HANDLE t = CreateThread(nullptr, 0, &scanThread, nullptr, 0, nullptr);
    if (!t) { logLine("menu_skipped thread"); return E_FAIL; }
    CloseHandle(t);
    logLine("menu_installed mode=%d preset=%d reflex=%d counter=%d", active.mode, active.preset, active.reflex, active.counter);
    return S_OK;
}

} // namespace fc4menu
