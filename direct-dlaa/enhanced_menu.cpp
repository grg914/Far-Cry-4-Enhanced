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
//   0x26d0190  render config vtable (CRenderBaseConfig, the <RenderProfile> of
//              GamerProfile.xml plus the selected quality groups). Field
//              offsets come from its descriptors (0xd03e0: id >> 6):
//              +0x1b8 VirtualTextureRenderingTimeThreshold (float seconds,
//              game 0.002), read every frame by the virtual texture update
//              (0x41db63: movss xmm6, [cfg+0x1b8]; stops painting pages once
//              over budget and 6 pages done, at most 128 pages a frame).
//              +0x670 embedded CRenderTextureResolutionConfig (vtable
//              0x26cfb00): +0x10 SkipMips, +0x14 AlwaysMip0Loading.
//              Two such objects in the dump (both written here).
#include "enhanced_menu.hpp"
#include "enhanced_menu_text.hpp"
#include "karma_meter_policy.hpp"
#include "nr_hdr_guard_policy.hpp"
#include "nr_model_policy.hpp"
#ifdef _WIN32
#include "direct_dlaa_runtime.hpp"
#include <shlobj.h>
#endif
#include "../neural-rendering/nr_menu_selection.hpp"
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <mutex>

namespace fc4menu {
namespace detail {

bool ourRow(uint32_t index, int* row) noexcept {
    if (index < kFirstIndex || index >= kFirstIndex + kRows) return false;
    if (row) *row = int(index - kFirstIndex);
    return true;
}

namespace {
struct SettingField { const char* key; int Settings::* member; int maximum; };
constexpr SettingField kFields[] = {
    {"dlss_mode", &Settings::mode, 5},
    {"dlss_preset", &Settings::preset, 3},
    {"reflex", &Settings::reflex, 2},
    {"counter", &Settings::counter, 3},
    {"af16", &Settings::af, 1},
    {"stream", &Settings::stream, 2},
    {"mip0", &Settings::mip0, 1},
    {"detail", &Settings::detail, 2},
    {"sharp", &Settings::sharp, 2},
    {"lod", &Settings::lod, 2},
    {"vegetation", &Settings::vegetation, 2},
    {"shadows", &Settings::shadows, 2},
    {"sharpen", &Settings::sharpen, 2},
    {"vibrance", &Settings::vibrance, 2},
    {"fov", &Settings::fov, 4},
    {"a2c", &Settings::a2c, 1},
    {"dof", &Settings::dof, 1},
    {"post_final", &Settings::postFinal, 1},
    {"density", &Settings::density, 2},
    {"world", &Settings::world, 2},
    {"blood", &Settings::blood, 2},
    {"hd_textures", &Settings::hdTextures, 1},
    {"weapon_fov", &Settings::weaponFov, 5},
    {"ads_sens", &Settings::adsSens, 5},
    {"ads_zoom", &Settings::adsZoom, 3},
    {"water", &Settings::water, 1},
    {"dx12", &Settings::dx12, 1},
    {"hdr", &Settings::hdr, 1},
    {"hdr_white", &Settings::hdrWhite, 6},
    {"dlss_route", &Settings::route, 2},
    {"contrast", &Settings::contrast, 3},
    {"saturation", &Settings::saturation, 3},
    {"exposure", &Settings::exposure, 4},
    {"vignette", &Settings::vignette, 1},
    {"lighting", &Settings::lighting, 1},
    {"water_color", &Settings::waterColor, 1},
    {"nr_enhanced", &Settings::nrEnhanced, 2},
    {"nr_motor", &Settings::nrMotor, 2},
    {"latewarp_enhanced", &Settings::latewarpEnhanced, 1},
    {"latewarp_motor", &Settings::latewarpMotor, 1},
    {"nr_hybrid", &Settings::nrHybrid, 2},
    {"latewarp_hybrid", &Settings::latewarpHybrid, 1},
    {"nr_strength", &Settings::nrStrength, 4},
    {"nr_limit", &Settings::nrLimit, 6},
    {"nr_highlights", &Settings::nrHighlights, 3},
    {"nr_photometric", &Settings::nrPhotometric, 1},
    {"nr_model_intensity", &Settings::nrModelIntensity, 4},
    {"nr_model_structure", &Settings::nrModelStructure, 4},
    {"nr_model_tone", &Settings::nrModelTone, 4},
    {"nr_model_skin", &Settings::nrModelSkin, 5},
    {"nr_white_point", &Settings::nrWhitePoint, 4},
    {"nr_detail_transfer", &Settings::nrDetailTransfer, 4},
    {"nr_color_transfer", &Settings::nrColorTransfer, 4},
    {"nr_resolution", &Settings::nrResolution, 1},
    {"nr_model_preset", &Settings::nrModelPreset, 2},
    {"nr_deferred_pre", &Settings::nrDeferredPre, 1},
    {"nr_passes", &Settings::nrPasses, 1},
    {"aim_dot", &Settings::aimDot, 2},
    {"dlss_exposure", &Settings::dlssExposure, 1},
    {"sparks", &Settings::sparks, 1},
    {"mouse_fix", &Settings::mouseFix, 1},
    {"no_intro", &Settings::noIntro, 1},
    {"sharp_sights", &Settings::sharpSights, 1},
    {"frame_gen", &Settings::frameGen, 3}
};
static_assert(sizeof(kFields)/sizeof(kFields[0]) == kRows, "every menu row must persist");
}
Settings withValue(Settings s, int row, int value) noexcept {
    if (row >= 0 && row < kRows && value >= 0 && value <= kFields[row].maximum)
        s.*(kFields[row].member) = value;
    return s;
}
bool sameSettings(const Settings& a, const Settings& b) noexcept {
    for (const auto& f : kFields) if (a.*(f.member) != b.*(f.member)) return false;
    return true;
}
// Bounded ASCII keys/decimal values; accept BOM, CRLF/LF, whitespace,
// and old partial files. Invalid values never override launcher defaults.
unsigned parseSettings(const char* data, size_t length, Settings& out) noexcept {
    if (!data || !length || length > 16384 || std::memchr(data, 0, length)) return 0;
    Settings next = out;
    unsigned recognized = 0;
    uint64_t seen = 0;
    size_t pos = length >= 3 && static_cast<unsigned char>(data[0]) == 0xef &&
        static_cast<unsigned char>(data[1]) == 0xbb && static_cast<unsigned char>(data[2]) == 0xbf ? 3 : 0;
    const auto space = [](char c) { return c == ' ' || c == '\t'; };
    while (pos < length) {
        size_t a = pos;
        while (pos < length && data[pos] != '\r' && data[pos] != '\n') ++pos;
        size_t b = pos;
        while (pos < length && (data[pos] == '\r' || data[pos] == '\n')) ++pos;
        while (a < b && space(data[a])) ++a;
        while (b > a && space(data[b-1])) --b;
        if (a == b || data[a] == ';' || data[a] == '#' || data[a] == '[') continue;
        size_t eq = a;
        while (eq < b && data[eq] != '=') ++eq;
        if (eq == b) continue;
        size_t keyEnd = eq;
        while (keyEnd > a && space(data[keyEnd-1])) --keyEnd;
        size_t v = eq + 1;
        while (v < b && space(data[v])) ++v;
        for (unsigned i = 0; i < kRows; ++i) {
            const auto& f = kFields[i];
            if (keyEnd-a != std::strlen(f.key) || std::memcmp(data+a, f.key, keyEnd-a)) continue;
            int value = 0; bool valid = v < b;
            for (size_t j = v; valid && j < b; ++j) {
                if (data[j] < '0' || data[j] > '9') { valid = false; break; }
                value = value * 10 + (data[j]-'0');
                if (value > f.maximum) valid = false;
            }
            if (valid) {
                next.*(f.member) = value;
                if (!(seen & (uint64_t(1) << i))) { seen |= uint64_t(1) << i; ++recognized; }
            }
            break;
        }
    }
    out = next;
    return recognized;
}
size_t formatSettings(const Settings& s, char* text, size_t capacity) noexcept {
    if (!text || !capacity) return 0;
    size_t used = 0;
    for (const auto& f : kFields) {
        const int value = s.*(f.member);
        if (value < 0 || value > f.maximum) return 0;
        const int n = std::snprintf(text+used, capacity-used, "%s=%d\r\n", f.key, value);
        if (n <= 0 || size_t(n) >= capacity-used) return 0;
        used += size_t(n);
    }
    return used;
}

float streamBudget(int stream) noexcept { return stream == 1 ? 0.006f : stream == 2 ? 0.012f : 0.f; }
int detailScale(int detail) noexcept { return detail == 1 ? 2 : detail == 2 ? 3 : 1; }
float sharpBias(int sharp) noexcept { return sharp == 1 ? -1.f : sharp == 2 ? -2.f : 0.f; }
// Our own values. LOD and vegetation fields are scales of the engine's
// detail thresholds (lower keeps detail farther); shadow fields are cascade
// distances in metres (field 0 = nearest cascade, kept sharp; 1 middle,
// 2 farthest, 3 night range).
float horizontalFovDegrees(int fov) noexcept { return fov >= 1 && fov <= 4 ? 80.f + 10.f * float(fov) : 0.f; }
float verticalFromHorizontal(float horizontal, float aspect) noexcept {
    const float rad = 3.14159265f / 180.f;
    return 2.f * std::atan(std::tan(horizontal * 0.5f * rad) / aspect) / rad;
}
float densityFactor(int density) noexcept { return density == 1 ? 1.5f : density == 2 ? 2.f : 1.f; }
float worldFactor(int world) noexcept { return world == 1 ? 1.5f : world == 2 ? 2.f : 1.f; }
float bloodSize(int blood) noexcept { return blood == 1 ? 1.5f : blood == 2 ? 2.f : 1.f; }
float bloodLife(int blood) noexcept { return blood == 1 ? 2.f : blood == 2 ? 3.f : 1.f; }
float weaponFovDegrees(int weaponFov) noexcept { return weaponFov >= 1 && weaponFov <= 5 ? 60.f + 10.f * float(weaponFov) : 0.f; }
float adsSensFactor(int adsSens) noexcept {
    static const float f[6] = {1.f, 0.5f, 0.75f, 1.25f, 1.5f, 2.f};
    return adsSens >= 0 && adsSens <= 5 ? f[adsSens] : 1.f;
}
float adsZoomFactor(int adsZoom) noexcept { return adsZoom == 1 ? 1.25f : adsZoom == 2 ? 1.5f : adsZoom == 3 ? 2.f : 1.f; }
float zoomedFov(float gameDegrees, float zoom) noexcept {
    if (!(zoom > 1.f) || !(gameDegrees > 0.f && gameDegrees < 179.f)) return gameDegrees;
    const float rad = 3.14159265f / 180.f;
    return 2.f * std::atan(std::tan(gameDegrees * 0.5f * rad) / zoom) / rad;
}
int waterScale(int water) noexcept { return water == 1 ? 2 : 1; }
// 6 = 400 nits (owner's Odyssey G70B, HDR400): white as bright as the screen's peak.
float hdrPaperNits(int hdrWhite) noexcept { return hdrWhite >= 1 && hdrWhite <= 5 ? 50.f + 50.f * float(hdrWhite) : hdrWhite == 6 ? 400.f : 0.f; }
float sharpenAmount(int sharpen) noexcept { return sharpen == 1 ? 0.35f : sharpen == 2 ? 0.7f : 0.f; }
float vibranceAmount(int vibrance) noexcept { return vibrance == 1 ? 0.15f : vibrance == 2 ? 0.3f : 0.f; }
float contrastAmount(int contrast) noexcept { return contrast == 1 ? 0.1f : contrast == 2 ? 0.2f : contrast == 3 ? -0.1f : 0.f; }
float saturationAmount(int saturation) noexcept { return saturation == 1 ? 0.15f : saturation == 2 ? 0.3f : saturation == 3 ? -0.2f : 0.f; }
float exposureEv(int exposure) noexcept { static const float ev[] = {0.f, -0.5f, -0.25f, 0.25f, 0.5f}; return exposure >= 0 && exposure <= 4 ? ev[exposure] : 0.f; }
float groupFactor(Group g, int value, int field) noexcept {
    if (value < 1 || value > 2) return 1.f;
    switch (g) {
    // Pass 259: pushed further after the d6c3e95 trial (all at max cost only 2-3 FPS in DLAA).
    // Pass 274: 0.6/0.35 made trees and rocks in front of the player vanish
    // with the view angle (owner, 2026-12-13, with FOV 120): back to the
    // range the d6c3e95 trial had shown clean, and KillLodScale (field 1)
    // stays the game's, so nothing is culled earlier than in the game.
    case Group::Lod: return field == 1 ? 1.f : value == 1 ? 0.7f : 0.5f;
    case Group::Vegetation: return value == 1 ? 0.6f : 0.3f;
    case Group::Shadows:
        if (field == 0) return 1.f;
        if (field == 2) return value == 1 ? 3.f : 5.f;
        return value == 1 ? 2.f : 3.f;
    }
    return 1.f;
}
// Pass 279 (owner, 2026-12-15): rows that cannot work with the other current
// settings are shown locked (the game's selector keeps their value and hides
// its arrows) with the reason first in their description.
const wchar_t* lockReason(const Settings& s, int row, bool nrBuild) noexcept {
    const bool off = s.mode == 5;
    const wchar_t* kOff = L"mode DLSS D\u00e9sactiv\u00e9 (jeu d'origine)";
    switch (row) {
    case 1: case 16: case 33: return off ? kOff : nullptr;
    // Pass 283: exposure is only for the HDR scene of Enhanced and DLAA.
    case 59: return off ? kOff : s.mode >= 1 && s.mode <= 4 && s.route == 1 ? L"Moteur : image d\u00e9j\u00e0 en SDR" : nullptr;
    case 58: return off ? kOff : s.mode >= 1 && s.mode <= 4 && s.route == 1 ? L"Moteur : image d\u00e9j\u00e0 en SDR, sans exposition" :
        s.mode >= 1 && s.mode <= 4 && s.route == 2 ? L"Hybride : exposition automatique de DLSS" : nullptr;
    case 17: return off ? L"sans DLSS ni DLAA, toujours sur l'image finale" : nullptr;
    case 29: return off ? kOff : s.mode == 0 ? L"en DLAA, la m\u00e9thode ne change rien" : nullptr;
    case 27: return s.dx12 ? nullptr : L"activez d'abord l'affichage DX12";
    case 28: return !s.dx12 ? L"activez d'abord l'affichage DX12" : !s.hdr ? L"activez d'abord le HDR" : nullptr;
    // Pass 293: DLSS Frame Generation on the DX12 presenter, Enhanced method or DLAA, SDR, without NR.
    case 63: return off ? kOff : s.mode >= 1 && s.mode <= 4 && s.route != 0 ? L"r\u00e9glage de la m\u00e9thode Enhanced et du DLAA" :
        !s.dx12 ? L"activez d'abord l'affichage DX12" : s.hdr ? L"G\u00e9n\u00e9ration d'images : sans HDR pour l'instant" :
        s.nrEnhanced == 1 || s.nrEnhanced == 2 ? L"G\u00e9n\u00e9ration d'images : sans DLSS NR pour l'instant" : nullptr;
    // Pass 289: Frame Warp runs live on the Enhanced method only (D3D11 NGX, SDR).
    case 38: if (!off && frameGenActive(s)) return L"Frame Warp : pas avec la g\u00e9n\u00e9ration d'images pour l'instant";
        return off ? kOff : s.mode >= 1 && s.mode <= 4 && s.route != 0 ? L"r\u00e9glage de la m\u00e9thode Enhanced et du DLAA" :
        s.dx12 && s.hdr ? L"Frame Warp : sans HDR pour l'instant" :
        s.nrEnhanced == 1 || s.nrEnhanced == 2 ? L"Frame Warp : sans DLSS NR pour l'instant" : nullptr;
    case 39: case 41: return L"Frame Warp : m\u00e9thode Enhanced seulement pour l'instant";
    default: break;
    }
    if (row != 36 && row != 37 && row != 40 && (row < 42 || row > 56)) return nullptr;
    if (!nrBuild) return L"demande la version NR du mod (build Hybride)";
    if (off) return kOff;
    const int method = s.mode == 0 || s.route == 0 ? 0 : s.route == 1 ? 1 : 2;
    if (row == 36) return method == 0 ? nullptr : L"r\u00e9glage de la m\u00e9thode Enhanced et du DLAA";
    if (row == 37) return method == 1 ? nullptr : L"r\u00e9glage de la m\u00e9thode Moteur";
    if (row == 40) return method == 2 ? nullptr : L"r\u00e9glage de la m\u00e9thode Hybride";
    const int nr = fc4nr::methodPreference(s.mode, s.route, {s.nrEnhanced, s.nrMotor, s.nrHybrid});
    if (nr < 1 || nr > 2) return L"NR d\u00e9sactiv\u00e9 pour la m\u00e9thode actuelle";
    if (row <= 44) return nullptr;
    // Pass 281: model tuning and preset apply to every NR method.
    if ((row >= 46 && row <= 49) || row == 54) return nullptr;
    if (method == 1) return L"Moteur : image d\u00e9j\u00e0 en SDR, rendu NR Classique";
    if (row == 45) return nullptr;
    if (s.nrPhotometric) return L"demande la m\u00e9thode de rendu NR Auto (photom\u00e9trique)";
    if (row == 53) return nr == 2 ? nullptr : L"Post-SR seulement";
    if (row == 55) return nr == 1 ? nullptr : L"Pre-SR seulement";
    return nullptr;
}
bool frameGenActive(const Settings& s) noexcept { return s.frameGen > 0 && !lockReason(s, 63, false); }
// Pass 300: a row locked or unlocked by another row's change (HDR on: HDR
// brightness unlocked). The game keeps the arrows of a row as built, so the
// Enhanced page is built again (see hkUpdate).
bool locksChanged(const Settings& a, const Settings& b, bool nrBuild) noexcept {
    for (int row = 0; row < kRows; ++row)
        if (lockReason(a, row, nrBuild) != lockReason(b, row, nrBuild)) return true;
    return false;
}
unsigned aimDotSize(int aimDot, unsigned height) noexcept {
    if (aimDot < 1 || aimDot > 2 || height < 480) return 0;
    return aimDot == 1 ? 3u : 5u;
}

} // namespace detail

#ifdef _WIN32

namespace {
using namespace detail;

// ------------------------------------------------------------- settings file
// <LocalAppData>\FarCry4Enhanced\fc4-enhanced-menu.ini. The game folder may not
// be writable (6d46da6 trial) and the game, started by Ubisoft Connect, may
// not see LOCALAPPDATA (c526289 trial: saved=0, no file error), so the folder
// is also taken from USERPROFILE or from the log path (inside FarCry4Enhanced).
void logLine(const char* fmt, ...) noexcept;
bool workFolder(wchar_t* path, size_t cap, const char** from) noexcept {
    // Use the Windows known folder, including redirected profiles. Ubisoft
    // can relaunch without the environment inherited from the launcher.
    wchar_t local[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, local))) return false;
    const size_t n = std::wcslen(local);
    if (n < 3 || n + 48 >= cap || local[1] != L':') return false;
    wcscpy_s(path, cap, local);
    wcscat_s(path, cap, L"\\FarCry4Enhanced");
    *from = "knownfolder";
    return true;
}
bool settingsPath(wchar_t* path, size_t cap) noexcept {
    const char* from = "none";
    if (!workFolder(path, cap, &from) || std::wcslen(path) + 24 >= cap) return false;
    if (!CreateDirectoryW(path, nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return false;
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
    char line[768]; // Pass 272: menu_installed outgrew 256 (Pass 273: 512 too, near the limit)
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
// Pass 279: the row builder's field calls (narrow key string; key and value are released by the setter).
struct AStr { void* block{}; };
using AssignAFn = void* (__fastcall*)(AStr*, const char*, uint64_t);
using SetFieldFn = void (__fastcall*)(AStr*, WStr*);
using BuildFn = uint64_t (__fastcall*)(void*, uint64_t);

struct Expect { uint32_t rva; unsigned char bytes[16]; uint32_t size; };
constexpr uint32_t kImageSize = 0x71b0000;
constexpr uint32_t kRvaVtable = 0x28b4ea0, kRvaVtable2 = 0x28b4e98, kVtableSlots = 42, kSlotBuild = 0xC0 / 8, kSlotApply = 0x100 / 8;
constexpr uint32_t kRvaBuild = 0x1553550, kRvaApply = 0x1540ba0,
    kRvaAddRow = 0x13df890, kRvaAssignA = 0xdc10, kRvaSetField = 0x13d8700, kRvaAssign = 0xc640, kRvaCopy = 0x6ec60, kRvaInsert = 0x56d9b0, kRvaFree = 0x23aa0, kRvaRowCount = 0x2e457d8;
const Expect kExpect[] = {
    {kRvaBuild, {0x88, 0x54, 0x24, 0x10, 0x55, 0x53, 0x41, 0x56, 0x48, 0x8d, 0xac, 0x24, 0x90, 0xfc, 0xff, 0xff}, 16},
    {kRvaAddRow, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x55, 0x56, 0x57, 0x41, 0x54, 0x41, 0x55, 0x41, 0x56, 0x41, 0x57}, 16},
    // Pass 279: add-row calls these for every field (0x13df96b, 0x13df978) before its commit.
    {kRvaAssignA, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20, 0x49}, 16},
    {kRvaSetField, {0x4c, 0x8b, 0xdc, 0x49, 0x89, 0x5b, 0x18, 0x49, 0x89, 0x6b, 0x20, 0x56, 0x57, 0x41, 0x54, 0x48}, 16},
    {0x13df970, {0x48, 0x8d, 0x55, 0xbf, 0x48, 0x8d, 0x4d, 0x5f, 0xe8}, 9},
    {kRvaAssign, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x48, 0x89, 0x6c, 0x24, 0x20, 0x57, 0x48, 0x83, 0xec, 0x20, 0x49}, 16},
    {kRvaCopy, {0x48, 0x89, 0x5c, 0x24, 0x18, 0x57, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0x02, 0x48, 0x8b, 0xfa}, 16},
    {kRvaInsert, {0x40, 0x53, 0x48, 0x83, 0xec, 0x50, 0x44, 0x8b, 0x49, 0x08, 0x48, 0x8b, 0x01, 0x49, 0x8b, 0xd8}, 16},
    {kRvaFree, {0x48, 0x83, 0xec, 0x28, 0x8b, 0x15, 0xea, 0x06, 0x2d, 0x03, 0x65, 0x48, 0x8b, 0x04, 0x25, 0x58}, 16},
    // mov r9d, [rip+...] reading the row count inside the row commit (0x13de100).
    {0x13de111, {0x44, 0x8b, 0x0d, 0xc0, 0x76, 0xa6, 0x01}, 7},
    // Enhanced tile: handlers, registration, the user options page (mode 3).
    {0xf9a770, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x48, 0x8b, 0xd9, 0x48, 0x8d, 0x0d}, 12},
    {0xfc6490, {0x40, 0x53, 0x55, 0x56, 0x57, 0x41, 0x54, 0x48, 0x83, 0xec, 0x30, 0x44}, 12},
    {0xf87db0, {0x83, 0xea, 0x64, 0x74, 0x15, 0xff, 0xca, 0x75, 0x21, 0x49, 0x8b, 0x81}, 12},
    {0x761ef0, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89}, 12},
    {0x759fd0, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x48, 0x89, 0x74, 0x24, 0x18, 0x48, 0x89}, 12},
    {0xfc58a0, {0x40, 0x55, 0x56, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec, 0x68, 0x48, 0x8b}, 12},
    {0x1541120, {0x40, 0x53, 0x48, 0x83, 0xec, 0x20, 0x80, 0xb9, 0x69, 0x01, 0x00, 0x00}, 12},
    {0x154d2a0, {0x48, 0x89, 0x5c, 0x24, 0x10, 0x55, 0x48, 0x8b, 0xec, 0x48, 0x83, 0xec}, 12},
    // mov rax, [rip+registry] in the menu definition copy (0x1360e0d).
    {0x1360e0d, {0x48, 0x8b, 0x05, 0x9c, 0x3e, 0xae, 0x01}, 7},
    // Graphics page builder sets the page mode 4 (mov dword [rcx+0x80], 4).
    {0x155356a, {0xc7, 0x81, 0x80, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00}, 10},
    // Virtual texture update reads the budget: mov rax, [r12+0xc8]; movss xmm6, [rax+0x1b8].
    {0x41db5b, {0x49, 0x8b, 0x84, 0x24, 0xc8, 0x00, 0x00, 0x00, 0xf3, 0x0f, 0x10, 0xb0, 0xb8, 0x01, 0x00, 0x00}, 16},
};

using ApplyFn = uint64_t (__fastcall*)(void*, uint32_t, uint32_t, void*);
unsigned char* gBase{};
AssignFn gAssign{}; CopyFn gCopy{}; InsertFn gInsert{}; FreeFn gFree{}; AddRowFn gAddRow{};
AssignAFn gAssignA{}; SetFieldFn gSetField{};
BuildFn oBuild{}; ApplyFn oApply{};
void* gTable[kVtableSlots]{};  // the pages' new vtable (never freed)
Settings gShown{}; // owned by the menu thread after installation
// Snapshot once per scan. Never hold this lock during engine calls, IO or SEH.
std::mutex gScanLock;
Settings gPublished{}, gScanSettings{};
void publishScanSettings(const Settings& settings) noexcept {
    std::lock_guard<std::mutex> lock(gScanLock);
    gPublished = settings;
}
std::atomic<bool> gSettingsDirty{false}; // UI writes; restart worker checks before relaunch
bool gRestartPending{};       // UI thread, process the whole Apply batch before offering restart
bool gRelockPending{};        // Pass 300: UI thread, a lock changed in the last Apply batch
ULONGLONG gNextSaveRetry{};    // bounded retry on UI update
int gLaunchMode = 0;          // DLSS mode this launch runs with
int gLaunchAf = 0;            // anisotropic filtering this launch runs with
int gLaunchMip0 = 0;          // AlwaysMip0Loading this launch started with
int gLaunchHd = 0;            // HD textures (patch_hd) this launch started with
int gLaunchDx12 = 0;          // Pass 269: Direct3D 12 presentation this launch started with
int gLaunchLighting = 0;      // Pass 273: Golden Path lighting / water packages (patch_hd) this launch started with
int gLaunchWaterColor = 0;
int gLaunchMouseFix = 0;      // Pass 285: Golden Path Mouse Fix (patch_hd) this launch started with
int gLaunchNoIntro = 0, gLaunchSharpSights = 0; // Pass 287: Golden Path startup videos / sights (patch_hd)
bool gLaunchFrameGen = false; // Pass 293: Streamline loaded this launch (row 63 on and the launcher's folder)
bool gLaunchDiagnostic = false;
int gLaunchNr = 0, gLaunchNrPhotometric = 0, gLaunchNrResolution = 0;
int gLaunchNrModelPreset=0,gLaunchNrDeferred=0,gLaunchNrPasses=0;
std::uint32_t gLaunchModelTuning=36u;
bool gLaunchMenuHybrid = false;
int gLaunchRoute = 0;         // Pass 271: DLSS method this launch runs with
// Pass 278: NR can be switched OFF without a restart. The hybrid backend
// stays (D3D12 SR), NR inference is suspended by a zero mix, which skips
// NR and its extra passes. Switching NR ON, or Pre <-> Post, still needs a
// restart: the NR feature is created at launch only.
int nrPreference(const Settings& s) noexcept {
    return fc4nr::methodPreference(gLaunchMode,gLaunchRoute,{s.nrEnhanced,s.nrMotor,s.nrHybrid});
}
// Pass 289: live Frame Warp follows the launch method (Enhanced or DLAA).
bool frameWarpWanted(const Settings& s) noexcept {
    return !gLaunchDiagnostic && gLaunchMode >= 0 && gLaunchMode <= 4 && (gLaunchMode == 0 || gLaunchRoute == 0) &&
        s.latewarpEnhanced == 1 && !(gLaunchDx12 && s.hdr) && nrPreference(s) == 0 && !frameGenActive(s);
}
// Pass 293: generated frames sent to the runtime (live once Streamline is loaded).
int frameGenLive(const Settings& s) noexcept { return gLaunchFrameGen && gLaunchDx12 && frameGenActive(s) ? s.frameGen : 0; }
int liveNrStrength(const Settings& s) noexcept {
    return gLaunchMenuHybrid&&gLaunchNr!=0&&nrPreference(s)==0?0:s.nrStrength;
}
bool nrNeedsRestart(const Settings& s) noexcept {
    const int wanted=nrPreference(s);
    return wanted!=gLaunchNr&&!(wanted==0&&gLaunchNr!=0);
}
std::atomic<bool> gBroken{false};
std::atomic<unsigned> gPages{0};

void release(WStr& s) noexcept {
    if (s.block && InterlockedDecrement(reinterpret_cast<volatile LONG*>(s.block)) == 0) gFree(s.block);
    s.block = nullptr;
}
void assign(WStr& s, const wchar_t* text) noexcept { gAssign(&s, text, std::wcslen(text)); }

// Pass 282: set by the proxy. This file is built into the runtime library,
// which never sees the proxy's FC4_DIRECT_HYBRID_EXPERIMENT: the constant was
// always false and every NR row was locked in the NR build (2026-12-15 trial).
bool gNrBuild = false;
// Pass 279: a field of the row being built. The add-row function keeps the
// fields set before it (global field arrays, committed by its 0x13de270), so
// bIsLocked goes into the same row. The options selector (C_Selector) reads
// it into m_bIsLocked: no arrows, no change.
void setRowField(const char* key, const wchar_t* value) noexcept {
    AStr k; gAssignA(&k, key, std::strlen(key));
    WStr v; assign(v, value);
    gSetField(&k, &v); // releases both
}
// Pass 292 (owner, 2026-12-15): the menu follows the game's language, French
// when the game is in French, English for every other language. Ubisoft
// Connect gives the game its language; Windows' display language otherwise.
bool gEnglish = false;
bool gLanguageKnown = false;
using UplayLanguageFn = const char* (__cdecl*)();
bool readUplayLanguage(UplayLanguageFn fn, char* out, size_t cap) noexcept {
#ifdef _MSC_VER
    __try {
#endif
        const char* tag = fn();
        if (!tag) return false;
        size_t i = 0;
        for (; i + 1 < cap && tag[i] && tag[i] >= 0x20 && tag[i] < 0x7f; ++i) out[i] = tag[i];
        out[i] = 0;
        return i >= 2;
#ifdef _MSC_VER
    } __except (EXCEPTION_EXECUTE_HANDLER) { out[0] = 0; return false; }
#endif
}
void detectLanguage() noexcept {
    if (gLanguageKnown) return;
    gLanguageKnown = true;
    char tag[32]{};
    const char* source = "windows";
    const wchar_t* const kUplay[] = {L"uplay_r1_loader64.dll", L"uplay_r164.dll"};
    for (const wchar_t* dll : kUplay) {
        const HMODULE m = GetModuleHandleW(dll);
        const auto fn = m ? reinterpret_cast<UplayLanguageFn>(GetProcAddress(m, "UPLAY_INSTALLER_GetLanguageUtf8")) : nullptr;
        if (fn && readUplayLanguage(fn, tag, sizeof tag)) { source = "uplay"; break; }
    }
    if (!tag[0]) {
        const LANGID id = GetUserDefaultUILanguage();
        std::snprintf(tag, sizeof tag, "%s-0x%04x", PRIMARYLANGID(id) == LANG_FRENCH ? "fr" : "xx", unsigned(id));
    }
    gEnglish = englishFor(tag);
    logLine("menu_language source=%s value=%s english=%d", source, tag, gEnglish ? 1 : 0);
}
const wchar_t* tr(const wchar_t* fr) noexcept { return translate(fr, gEnglish); }

void addSelector(uint32_t index, const wchar_t* name, const wchar_t* desc, const wchar_t* const* values, int count, int current) noexcept {
    detectLanguage();
    name = tr(name); desc = tr(desc);
    int row = -1;
    const wchar_t* locked = ourRow(index, &row) ? lockReason(gShown, row, gNrBuild) : nullptr;
    wchar_t text[1024];
    if (locked) {
        _snwprintf_s(text, _countof(text), _TRUNCATE, gEnglish ? L"Unavailable: %ls. %ls" : L"Indisponible : %ls. %ls", tr(locked), desc);
        desc = text;
        setRowField("bIsLocked", L"1");
    }
    // Pass 282: the game draws a locked row like any other (owner, 2026-12-15):
    // mark it in its name. Pass 300 (owner): a locked row cannot be selected,
    // so its description never shows: the reason goes in the name too.
    wchar_t title[512];
    if (locked) { _snwprintf_s(title, _countof(title), _TRUNCATE, gEnglish ? L"[UNAVAILABLE: %ls] %ls" : L"[INDISPONIBLE : %ls] %ls", tr(locked), name); name = title; }
    WStr n, d; assign(n, name); assign(d, desc);
    GArray list{};
    for (int i = 0; i < count; ++i) {
        WStr v; assign(v, tr(values[i]));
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
const wchar_t* const kAf[] = {L"Jeu d'origine", L"16x"};
const wchar_t* const kStream[] = {L"Jeu d'origine", L"Rapide", L"Tr\u00e8s rapide"};
const wchar_t* const kMip0[] = {L"Jeu d'origine", L"Toujours"};
const wchar_t* const kDetail[] = {L"Jeu d'origine (200 m)", L"400 m", L"600 m"};
const wchar_t* const kSharp[] = {L"Jeu d'origine", L"Nette", L"Tr\u00e8s nette"};
const wchar_t* const kLod[] = {L"Jeu d'origine", L"\u00c9lev\u00e9e", L"\u00c9tendue"};
const wchar_t* const kVegetation[] = {L"Jeu d'origine", L"\u00c9lev\u00e9e", L"Ultra"};
const wchar_t* const kShadows[] = {L"Jeu d'origine", L"\u00c9lev\u00e9e", L"\u00c9tendue"};
const wchar_t* const kFov[] = {L"Jeu d'origine", L"90\u00b0", L"100\u00b0", L"110\u00b0", L"120\u00b0"};
const wchar_t* const kA2c[] = {L"Jeu d'origine", L"Niveau 2"};
const wchar_t* const kPostLevels[] = {L"D\u00e9sactiv\u00e9e", L"L\u00e9g\u00e8re", L"Forte"};
const wchar_t* const kDensity[] = {L"Jeu d'origine", L"Dense (x1,5)", L"Tr\u00e8s dense (x2)"};
const wchar_t* const kWorld[] = {L"Jeu d'origine", L"\u00c9tendue (x1,5)", L"Tr\u00e8s \u00e9tendue (x2)"};
const wchar_t* const kBlood[] = {L"Jeu d'origine", L"Plus grandes (x1,5)", L"Tr\u00e8s grandes (x2)"};
const wchar_t* const kWeaponFov[] = {L"Jeu d'origine", L"70\u00b0", L"80\u00b0", L"90\u00b0", L"100\u00b0", L"110\u00b0"};
const wchar_t* const kAdsSens[] = {L"Jeu d'origine", L"x0,5", L"x0,75", L"x1,25", L"x1,5", L"x2"};
const wchar_t* const kAdsZoom[] = {L"Jeu d'origine", L"x1,25", L"x1,5", L"x2"};
const wchar_t* const kWater[] = {L"Jeu d'origine", L"Haute (x2)"};
const wchar_t* const kHd[] = {L"Jeu d'origine", L"Activ\u00e9"};
const wchar_t* const kOnOff[] = {L"D\u00e9sactiv\u00e9", L"Activ\u00e9"};
const wchar_t* const kHdrWhite[] = {L"Comme Windows", L"100 nits", L"150 nits", L"200 nits", L"250 nits", L"300 nits", L"400 nits"};
const wchar_t* const kRoute[] = {L"Enhanced (qualit\u00e9 maxi)", L"Moteur (plus rapide)", L"Hybride (exp\u00e9rimental)"};
// Preferences only, deliberately not advertised as available inference.
const wchar_t* const kNrRequest[] = {L"D\u00e9sactiv\u00e9", L"Pre-SR (exp\u00e9rimental)", L"Post-SR (exp\u00e9rimental)"};
const wchar_t* const kDlssExposure[] = {L"Jeu (recommand\u00e9)", L"Auto DLSS (ancien)"};
const wchar_t* const kNrStrength[]={L"0 %",L"25 %",L"50 %",L"75 %",L"100 %"};
const wchar_t* const kNrLimit[]={L"5 %",L"10 %",L"20 %",L"40 %",L"60 %",L"80 %",L"100 %"};
const wchar_t* const kNrHighlights[]={L"Forte",L"Standard",L"L\u00e9g\u00e8re",L"Aucune"};
const wchar_t* const kNrMethod[]={L"Auto (photom\u00e9trique en HDR)",L"Classique (ancien)"};
const wchar_t* const kNrSkin[]={L"Auto",L"0 %",L"25 %",L"50 %",L"75 %",L"100 %"};
const wchar_t* const kNrDeferred[]={L"Direct",L"Diff\u00e9r\u00e9 (exp\u00e9rimental)"};
const wchar_t* const kNrPasses[]={L"1 passe",L"2 passes (exp\u00e9rimental)"};
const wchar_t* const kNrModelPreset[]={L"Auto",L"Original",L"Optimized FP8 (exp\u00e9rimental)"};
const wchar_t* const kNrResolution[]={L"Native (Pre/Post)",L"R\u00e9solution du rendu (Post-SR)"};
const wchar_t* const kNrWhite[]={L"Fixe (1,0)",L"Auto (exp\u00e9rimental)",L"Fixe (0,5)",L"Fixe (2,0)",L"Fixe (4,0)"};
const wchar_t* const kLatewarpRequest[] = {L"D\u00e9sactiv\u00e9", L"Activ\u00e9 (en attente)"};
// Pass 289: Frame Warp runs live on the Enhanced method (D3D11 NGX backend).
const wchar_t* const kLatewarpLive[] = {L"D\u00e9sactiv\u00e9", L"Activ\u00e9"};
const wchar_t* const kDof[] = {L"Jeu d'origine", L"D\u00e9sactiv\u00e9"};
const wchar_t* const kGrade[] = {L"Jeu d'origine", L"L\u00e9ger", L"Fort", L"R\u00e9duit"};
const wchar_t* const kExposure[] = {L"Jeu d'origine", L"-0,5 IL", L"-0,25 IL", L"+0,25 IL", L"+0,5 IL"};
const wchar_t* const kAimDot[] = {L"D\u00e9sactiv\u00e9", L"Point fin", L"Point moyen"};
const wchar_t* const kFrameGen[] = {L"D\u00e9sactiv\u00e9", L"x2", L"x3", L"x4"};
const wchar_t* const kPostTarget[] = {L"Image du jeu (apr\u00e8s DLSS)", L"Image finale (avec l'interface)"};

void addRows() noexcept {
    addSelector(kFirstIndex + 0, L"Enhanced : mode DLSS",
        L"Far Cry Enhanced. DLAA, DLSS Super Resolution ou D\u00e9sactiv\u00e9 (rendu d'origine, Reflex classique et compteur ind\u00e9pendants). Pris en compte au prochain lancement du jeu.", kModes, 6, gShown.mode);
    // Pass 271: second DLSS method, the engine's own lower resolution (idea from FarCry4-DLSS, MIT).
    addSelector(kFirstIndex + 29, L"Enhanced : m\u00e9thode DLSS",
        L"Far Cry Enhanced. Enhanced : effets du jeu en pleine r\u00e9solution, qualit\u00e9 maximale. Moteur : le jeu dessine lui-m\u00eame en plus petit, effets compris ; plus rapide, interface nette. Hybride : backend D3D12 sur le rendu Enhanced, tous les modes DLSS et DLAA, lanceur Hybrid Menu requis. Pris en compte au prochain lancement du jeu.", kRoute, 3, gShown.route);
    addSelector(kFirstIndex + 1, L"Enhanced : preset DLSS",
        L"Far Cry Enhanced. Mod\u00e8le DLSS. Appliqu\u00e9 tout de suite.", kPresets, 4, gShown.preset);
    addSelector(kFirstIndex + 2, L"Enhanced : NVIDIA Reflex",
        L"Far Cry Enhanced. R\u00e9duit la latence. Appliqu\u00e9 tout de suite.", kReflex, 3, gShown.reflex);
    addSelector(kFirstIndex + 3, L"Enhanced : compteur",
        L"Far Cry Enhanced. Compteur en haut \u00e0 gauche. Appliqu\u00e9 tout de suite.", kCounter, 4, gShown.counter);
    addSelector(kFirstIndex + 4, L"Enhanced : filtrage anisotrope",
        L"Far Cry Enhanced. Textures nettes de loin et en biais (16x sur les textures du d\u00e9cor). Pris en compte au prochain lancement du jeu.", kAf, 2, gShown.af);
    addSelector(kFirstIndex + 5, L"Enhanced : affichage du sol et des routes",
        L"Far Cry Enhanced. Temps donn\u00e9 au moteur pour peindre le sol et les routes (2, 6 ou 12 ms par image) : moins d'apparitions tardives en v\u00e9hicule rapide. Appliqu\u00e9 tout de suite.", kStream, 3, gShown.stream);
    addSelector(kFirstIndex + 6, L"Enhanced : textures pleine r\u00e9solution",
        L"Far Cry Enhanced. Charge toujours les textures les plus d\u00e9taill\u00e9es (AlwaysMip0Loading), plus de m\u00e9moire vid\u00e9o. Pris en compte au prochain lancement du jeu.", kMip0, 2, gShown.mip0);
    addSelector(kFirstIndex + 7, L"Enhanced : d\u00e9tails du sol au loin",
        L"Far Cry Enhanced. Distance jusqu'\u00e0 laquelle le sol et les routes gardent leur texture d\u00e9taill\u00e9e (gravier, terre) au lieu de la version lointaine lisse. Appliqu\u00e9 tout de suite.", kDetail, 3, gShown.detail);
    addSelector(kFirstIndex + 8, L"Enhanced : nettet\u00e9 du sol et des routes",
        L"Far Cry Enhanced. Le moteur peint le sol et les routes plus finement au loin (texture virtuelle 2x ou 4x plus d\u00e9taill\u00e9e). Plus de travail pour le moteur. Appliqu\u00e9 tout de suite.", kSharp, 3, gShown.sharp);
    addSelector(kFirstIndex + 9, L"Enhanced : distance des d\u00e9tails",
        L"Far Cry Enhanced. Les objets et b\u00e2timents gardent leur version d\u00e9taill\u00e9e plus loin (moins de changements visibles en approchant). Co\u00fbte des FPS. Appliqu\u00e9 tout de suite.", kLod, 3, gShown.lod);
    addSelector(kFirstIndex + 10, L"Enhanced : distance de la v\u00e9g\u00e9tation",
        L"Far Cry Enhanced. Les arbres, buissons et feuillages gardent leur version d\u00e9taill\u00e9e plus loin. Co\u00fbte des FPS. Appliqu\u00e9 tout de suite.", kVegetation, 3, gShown.vegetation);
    addSelector(kFirstIndex + 11, L"Enhanced : distance des ombres",
        L"Far Cry Enhanced. Les ombres du soleil s'affichent trois ou cinq fois plus loin. Les ombres lointaines sont un peu moins fines. Appliqu\u00e9 tout de suite.", kShadows, 3, gShown.shadows);
    addSelector(kFirstIndex + 12, L"Enhanced : nettet\u00e9 de l'image",
        L"Far Cry Enhanced. Rend l'image plus nette (voir \u00ab nettet\u00e9 et vibrance sur \u00bb). Appliqu\u00e9 tout de suite.", kPostLevels, 3, gShown.sharpen);
    addSelector(kFirstIndex + 13, L"Enhanced : vibrance des couleurs",
        L"Far Cry Enhanced. Ravive les couleurs ternes sans saturer celles d\u00e9j\u00e0 vives ni la peau. Appliqu\u00e9 tout de suite.", kPostLevels, 3, gShown.vibrance);
    addSelector(kFirstIndex + 14, L"Enhanced : champ de vision",
        L"Far Cry Enhanced. Champ de vision horizontal, au-del\u00e0 du curseur du jeu (environ 100\u00b0 au maximum). La vis\u00e9e garde son zoom. Appliqu\u00e9 tout de suite.", kFov, 5, gShown.fov);
    addSelector(kFirstIndex + 15, L"Enhanced : alpha to coverage",
        L"Far Cry Enhanced. Bords plus lisses du feuillage et des grillages (niveau 2, le maximum du moteur). Peut demander de recharger la zone ou de relancer le jeu.", kA2c, 2, gShown.a2c);
    addSelector(kFirstIndex + 16, L"Enhanced : flou de profondeur",
        L"Far Cry Enhanced. Supprime le flou du d\u00e9cor (lointain, vis\u00e9e, cin\u00e9matiques). Modes DLAA et DLSS. Appliqu\u00e9 tout de suite.", kDof, 2, gShown.dof);
    addSelector(kFirstIndex + 17, L"Enhanced : nettet\u00e9 et vibrance sur",
        L"Far Cry Enhanced. Image du jeu : avant l'interface, sur la sortie du DLSS/DLAA. Image finale : interface comprise. En HDR avec DLSS ou DLAA, traitement avant composition pour conserver la r\u00e9f\u00e9rence HDR. Sans DLSS ni DLAA, image finale.", kPostTarget, 2, gShown.postFinal);
    addSelector(kFirstIndex + 18, L"Enhanced : densit\u00e9 de la v\u00e9g\u00e9tation",
        L"Far Cry Enhanced. Plus d'herbe, de buissons et de plantes dans chaque type de zone. S'applique aux zones charg\u00e9es ensuite (d\u00e9placez-vous ou rechargez). Co\u00fbte des FPS.", kDensity, 3, gShown.density);
    addSelector(kFirstIndex + 19, L"Enhanced : distance de chargement du monde",
        L"Far Cry Enhanced. Personnages, rep\u00e8res lointains et terrain charg\u00e9s plus loin autour du joueur. Plus de m\u00e9moire et de travail pour le moteur. Appliqu\u00e9 tout de suite.", kWorld, 3, gShown.world);
    addSelector(kFirstIndex + 20, L"Enhanced : taches de sang",
        L"Far Cry Enhanced. Taches de sang plus grandes sur le d\u00e9cor quand un ennemi est touch\u00e9, et qui restent plus longtemps (x2 ou x3). Pour les prochaines taches.", kBlood, 3, gShown.blood);
    // Pass 267: files of the owner's own Improved Graphics download (Nexus Mods 115), never in this repository.
    addSelector(kFirstIndex + 21, L"Enhanced : textures et arbres HD",
        L"Far Cry Enhanced. Textures HD et mod\u00e8les d'arbres du mod Improved Graphics (Nexus Mods 115), pris dans votre propre zip du mod. Sans ses fichiers de r\u00e9glages. Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.hdTextures);
    // Pass 268: ideas from the FOV / scope / reflection packages of FC4 Golden Path (inspiration only, our values).
    addSelector(kFirstIndex + 22, L"Enhanced : FOV de l'arme",
        L"Far Cry Enhanced. Champ de vision de l'arme en main : plus grand, l'arme para\u00eet plus loin et plus petite. La vis\u00e9e garde ses r\u00e9glages. Appliqu\u00e9 tout de suite.", kWeaponFov, 6, gShown.weaponFov);
    addSelector(kFirstIndex + 23, L"Enhanced : sensibilit\u00e9 en vis\u00e9e (souris)",
        L"Far Cry Enhanced. Vitesse de la souris quand vous visez (clic droit), sans changer la sensibilit\u00e9 normale. Appliqu\u00e9 tout de suite.", kAdsSens, 6, gShown.adsSens);
    addSelector(kFirstIndex + 24, L"Enhanced : zoom en vis\u00e9e",
        L"Far Cry Enhanced. Grossissement en vis\u00e9e (organes de vis\u00e9e et lunettes), multipli\u00e9 par rapport au jeu. Appliqu\u00e9 tout de suite.", kAdsZoom, 4, gShown.adsZoom);
    addSelector(kFirstIndex + 25, L"Enhanced : reflets de l'eau",
        L"Far Cry Enhanced. Reflets de l'eau en r\u00e9solution double (qualit\u00e9 de l'eau Ultra). Pris en compte quand le jeu recr\u00e9e ses reflets : changez la qualit\u00e9 de l'eau ou relancez.", kWater, 2, gShown.water);
    // Pass 269: presentation through Direct3D 12 (idea of the FarCry4-DLSS mod, MIT), HDR on it.
    addSelector(kFirstIndex + 26, L"Enhanced : affichage DX12",
        L"Far Cry Enhanced. L'image du jeu est affich\u00e9e par Direct3D 12 (n\u00e9cessaire au HDR et plus tard \u00e0 la g\u00e9n\u00e9ration d'images). Mode fen\u00eatr\u00e9 ou plein \u00e9cran fen\u00eatr\u00e9. Pris en compte au prochain lancement du jeu.", kOnOff, 2, gShown.dx12);
    addSelector(kFirstIndex + 27, L"Enhanced : HDR",
        L"Far Cry Enhanced. Sortie HDR : lumi\u00e8res et ciel plus intenses jusqu'au maximum de l'\u00e9cran. Demande l'affichage DX12 et le HDR activ\u00e9 dans Windows. Appliqu\u00e9 tout de suite.", kOnOff, 2, gShown.hdr);
    addSelector(kFirstIndex + 28, L"Enhanced : luminosit\u00e9 HDR",
        L"Far Cry Enhanced. Luminosit\u00e9 des blancs et de l'interface en HDR. Les lumi\u00e8res montent toujours jusqu'au maximum de l'\u00e9cran (lu dans Windows). Comme Windows : r\u00e9glage \u00ab luminosit\u00e9 du contenu SDR \u00bb de Windows. Appliqu\u00e9 tout de suite.", kHdrWhite, 7, gShown.hdrWhite);
    // Pass 272: our grade (ideas from SweetFX Ultra Realism and Golden Path; our own shader and values).
    addSelector(kFirstIndex + 30, L"Enhanced : contraste",
        L"Far Cry Enhanced. Contraste de l'image (voir \u00ab nettet\u00e9 et vibrance sur \u00bb). Tous les modes. Appliqu\u00e9 tout de suite.", kGrade, 4, gShown.contrast);
    addSelector(kFirstIndex + 31, L"Enhanced : saturation",
        L"Far Cry Enhanced. Intensit\u00e9 de toutes les couleurs, en plus de la vibrance. Tous les modes. Appliqu\u00e9 tout de suite.", kGrade, 4, gShown.saturation);
    addSelector(kFirstIndex + 32, L"Enhanced : exposition",
        L"Far Cry Enhanced. Image plus sombre ou plus claire, en indices de lumination (IL). Tous les modes. Appliqu\u00e9 tout de suite.", kExposure, 5, gShown.exposure);
    addSelector(kFirstIndex + 33, L"Enhanced : vignettage",
        L"Far Cry Enhanced. Coins de l'image assombris par le jeu. Modes DLAA et DLSS. Appliqu\u00e9 tout de suite.", kDof, 2, gShown.vignette);
    // Pass 273: packages of the owner's own FC4 Golden Path file (never in this repository), merged into patch_hd at launch.
    addSelector(kFirstIndex + 34, L"Enhanced : \u00e9clairage E3 2014",
        L"Far Cry Enhanced. \u00c9clairage, nuages, ciel, brouillard et rayons de soleil du salon E3 2014 (paquet de votre fichier Golden Path). Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.lighting);
    addSelector(kFirstIndex + 35, L"Enhanced : eau \u00e9meraude",
        L"Far Cry Enhanced. Eau des rivi\u00e8res et des lacs plus verte et plus vive (paquet de votre fichier Golden Path). Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.waterColor);
    // New graphics options follow every Claude row, retaining all original IDs.
    addSelector(kFirstIndex + 36, L"DLSS NR - Enhanced",
        L"Pre-SR ou Post-SR, exp\u00e9rimental, tous les modes DLSS et DLAA (en DLAA ce r\u00e9glage vaut pour toutes les m\u00e9thodes), lanceur Hybrid Menu requis. D\u00e9sactiv\u00e9 conserve SR D3D11. Activer ou changer : relance. D\u00e9sactiver : imm\u00e9diat.", kNrRequest, 3, gShown.nrEnhanced);
    addSelector(kFirstIndex + 37, L"DLSS NR - Moteur",
        L"Pre-SR ou Post-SR, exp\u00e9rimental, tous les modes DLSS, lanceur Hybrid Menu requis. D\u00e9sactiv\u00e9 conserve SR D3D11. Activer ou changer : relance. D\u00e9sactiver : imm\u00e9diat.", kNrRequest, 3, gShown.nrMotor);
    addSelector(kFirstIndex + 40, L"DLSS NR - Hybride",
        L"Ind\u00e9pendant : d\u00e9sactiv\u00e9 conserve SR D3D12, Pre-SR ou Post-SR ajoute NR. Tous les modes DLSS, lanceur Hybrid Menu requis. Activer ou changer : relance. D\u00e9sactiver : imm\u00e9diat.", kNrRequest, 3, gShown.nrHybrid);
    addSelector(kFirstIndex + 42,L"DLSS NR - intensit\u00e9",
        L"M\u00e9lange du r\u00e9sultat NR avec l'image de r\u00e9f\u00e9rence. 0 % suspend l'inf\u00e9rence NR sans relancer le jeu. Commun aux trois m\u00e9thodes si NR actif.",kNrStrength,5,gShown.nrStrength);
    addSelector(kFirstIndex + 43,L"DLSS NR - limite de variation",
        L"Borne maximale de correction RGB, r\u00e9duite ensemble pour limiter les changements de teinte. 100 % recommand\u00e9 (effet complet du mod\u00e8le). La protection lumineuse reste ind\u00e9pendante.",kNrLimit,7,gShown.nrLimit);
    addSelector(kFirstIndex + 44,L"DLSS NR - protection lumineuse",
        L"Att\u00e9nue les corrections pr\u00e8s des hautes lumi\u00e8res natives et des hautes lumi\u00e8res produites par NR. Ne change pas la limite de variation. Aucune : pas de protection.",kNrHighlights,4,gShown.nrHighlights);
    addSelector(kFirstIndex + 45,L"DLSS NR - m\u00e9thode de rendu",
        L"Auto : la sc\u00e8ne HDR est convertie en image affichable (sRGB) pour le mod\u00e8le, puis le r\u00e9sultat est remis en HDR. Classique : ancienne entr\u00e9e HDR brute, effet presque invisible. Relance requise.",kNrMethod,2,gShown.nrPhotometric);
    addSelector(kFirstIndex + 46,L"DLSS NR - intensit\u00e9 du mod\u00e8le",
        L"Intensit\u00e9 interne du r\u00e9seau. Distincte du m\u00e9lange final. 100 % recommand\u00e9. Relance requise.",kNrStrength,5,gShown.nrModelIntensity);
    addSelector(kFirstIndex + 47,L"DLSS NR - structure locale",
        L"D\u00e9tails fins : occlusion, reflets, diffusion sous la peau. 50 % recommand\u00e9. Relance requise.",kNrStrength,5,gShown.nrModelStructure);
    addSelector(kFirstIndex + 48,L"DLSS NR - tonalit\u00e9 locale",
        L"\u00c9clairage et couleurs (visages, mati\u00e8res). 0 % garde les couleurs du jeu : presque aucun effet visible. 75 % recommand\u00e9. Relance requise.",kNrStrength,5,gShown.nrModelTone);
    addSelector(kFirstIndex + 49,L"DLSS NR - d\u00e9tails de la peau",
        L"Structure de la peau et des visages, Auto ou intensit\u00e9 explicite. Relance requise.",kNrSkin,6,gShown.nrModelSkin);
    addSelector(kFirstIndex + 50,L"DLSS NR - exposition du mod\u00e8le",
        L"Point blanc du proxy photom\u00e9trique. Auto mesure la luminance sur GPU, sans modifier l'exposition du jeu. Auto exp\u00e9rimental, en direct.",kNrWhite,5,gShown.nrWhitePoint);
    addSelector(kFirstIndex + 51,L"DLSS NR - transfert de d\u00e9tails",
        L"Part de la correction de luminance du mod\u00e8le dans le rendu photom\u00e9trique. En direct.",kNrStrength,5,gShown.nrDetailTransfer);
    addSelector(kFirstIndex + 52,L"DLSS NR - transfert de couleurs",
        L"Part de la correction chromatique. 0 % conserve la teinte du jeu, ind\u00e9pendamment des d\u00e9tails. En direct.",kNrStrength,5,gShown.nrColorTransfer);
    addSelector(kFirstIndex + 53,L"DLSS NR - r\u00e9solution du mod\u00e8le",
        L"Post-SR photom\u00e9trique : calcule le NR \u00e0 la r\u00e9solution du rendu, conserve la sortie DLSS et agrandit seulement sa correction. Pre-SR conserve sa taille native. Relance requise.",kNrResolution,2,gShown.nrResolution);
    addSelector(kFirstIndex + 54,L"DLSS NR - mod\u00e8le neuronal",
        L"Demande de preset NGX Auto / Original / Optimized FP8. Relance requise.",kNrModelPreset,3,gShown.nrModelPreset);
    addSelector(kFirstIndex + 55,L"DLSS NR - application Pre-SR",
        L"Diff\u00e9r\u00e9 : le DLSS re\u00e7oit la sc\u00e8ne originale; seul le r\u00e9sidu NR est appliqu\u00e9 ensuite. Photom\u00e9trique Pre-SR. Relance requise.",kNrDeferred,2,gShown.nrDeferredPre);
    addSelector(kFirstIndex + 56,L"DLSS NR - nombre de passes",
        L"Une ou deux inf\u00e9rences successives, instances NGX distinctes. Deux passes augmentent le co\u00fbt GPU. Photom\u00e9trique. Relance requise.",kNrPasses,2,gShown.nrPasses);
    addSelector(kFirstIndex + 38, L"Reflex 2 - Enhanced (Frame Warp)",
        L"Exp\u00e9rimental, coup\u00e9 par d\u00e9faut : l'arme peut sauter. Frame Warp NVIDIA : juste avant l'affichage, l'image est tourn\u00e9e selon les derniers mouvements de souris, en vis\u00e9e (clic droit), le HUD reste fixe. M\u00e9thode Enhanced, DLAA et DLSS, sans HDR ni NR. Demande nvngx_latewarp.dll. Garder Reflex classique activ\u00e9. Appliqu\u00e9 tout de suite.", kLatewarpLive, 2, gShown.latewarpEnhanced);
    addSelector(kFirstIndex + 39, L"Reflex 2 - Moteur (pr\u00e9f\u00e9rence)",
        L"Frame Warp pour la m\u00e9thode Moteur. Ne modifie pas le r\u00e9glage Reflex classique. Backend Latewarp en attente : pas de Frame Warp effectif.", kLatewarpRequest, 2, gShown.latewarpMotor);
    addSelector(kFirstIndex + 41, L"Reflex 2 - Hybride (pr\u00e9f\u00e9rence)",
        L"Ind\u00e9pendant de NR. Ne modifie pas le r\u00e9glage Reflex classique. Frame Warp en attente du raccordement cam\u00e9ra et HUD.", kLatewarpRequest, 2, gShown.latewarpHybrid);
    // Pass 279: our own aim dot (the game's crosshair stays in the game's options).
    addSelector(kFirstIndex + 57, L"Enhanced : point de vis\u00e9e",
        L"Far Cry Enhanced. Petit point blanc cercl\u00e9 de noir au centre de l'\u00e9cran, en jeu seulement (pas dans les menus ni en vis\u00e9e au clic droit). \u00c0 utiliser avec le viseur du jeu d\u00e9sactiv\u00e9 dans Options > Interface. Tous les modes. Appliqu\u00e9 tout de suite.", kAimDot, 3, gShown.aimDot);
    // Pass 283 (idea from a DLSS mod for another game): give DLSS the game's exposure.
    addSelector(kFirstIndex + 58, L"Enhanced : exposition DLSS",
        L"Far Cry Enhanced. Jeu : DLSS re\u00e7oit l'exposition r\u00e9elle du jeu (1,0 : l'image est d\u00e9j\u00e0 expos\u00e9e pour sa courbe de tons), image plus stable lors des passages sombre/clair. Auto : DLSS l'estime lui-m\u00eame (ancien r\u00e9glage). Enhanced et DLAA. Appliqu\u00e9 tout de suite.", kDlssExposure, 2, gShown.dlssExposure);
    addSelector(kFirstIndex + 59, L"Enhanced : \u00e9tincelles vives",
        L"Far Cry Enhanced. Les petites particules lumineuses (\u00e9tincelles, braises, flammes) que DLSS ternit retrouvent leur \u00e9clat d'avant DLSS. Enhanced et DLAA. Appliqu\u00e9 tout de suite.", kOnOff, 2, gShown.sparks);
    // Pass 285: Mouse Fix package of the owner's Golden Path file (never in this repository), merged into patch_hd at launch.
    addSelector(kFirstIndex + 60, L"Enhanced : souris corrig\u00e9e",
        L"Far Cry Enhanced. R\u00e9glages souris de Far Cry 3 (paquet Mouse Fix de votre fichier Golden Path) : vis\u00e9e plus directe. Vos touches personnalis\u00e9es sont gard\u00e9es. Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.mouseFix);
    // Pass 287: two more packages of the owner's Golden Path file, merged the same way.
    addSelector(kFirstIndex + 61, L"Enhanced : sans vid\u00e9os de d\u00e9marrage",
        L"Far Cry Enhanced. Les vid\u00e9os des logos au lancement sont saut\u00e9es (paquet No Startup Videos de votre fichier Golden Path). Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.noIntro);
    addSelector(kFirstIndex + 62, L"Enhanced : viseurs plus nets",
        L"Far Cry Enhanced. R\u00e9ticules plus nets pour les viseurs des pistolets, fusils et de l'arc ; lunettes de pr\u00e9cision inchang\u00e9es (paquet Ceano's Sharper Vanilla Sights de votre fichier Golden Path). Pris en compte au prochain lancement du jeu.", kHd, 2, gShown.sharpSights);
    // Pass 293: DLSS Frame Generation (Streamline DLSS-G) on the DX12 presenter.
    addSelector(kFirstIndex + 63, L"Enhanced : g\u00e9n\u00e9ration d'images DLSS",
        L"Far Cry Enhanced. DLSS Frame Generation : NVIDIA calcule des images entre les vraies (x2 : une image ajout\u00e9e par image du jeu). M\u00e9thode Enhanced et DLAA, affichage DX12 sans HDR. Reflex reste actif. Demande les fichiers Streamline de NVIDIA. Activer : au prochain lancement du jeu ; ensuite changer ou d\u00e9sactiver : tout de suite.", kFrameGen, 4, gShown.frameGen);
}

// A wrong address must end the menu, never the game.
bool guardedAddRows() noexcept {
#ifdef _MSC_VER
    __try { addRows(); return true; } __except (EXCEPTION_EXECUTE_HANDLER) { return false; }
#else
    addRows(); return true;
#endif
}

void ensureTileRegistered(void* self);
uint64_t __fastcall hkBuild(void* self, uint64_t flag) {
    const auto* count = reinterpret_cast<const volatile uint32_t*>(gBase + kRvaRowCount);
    const uint32_t before = *count;
    const uint64_t r = oBuild(self, flag);
    ensureTileRegistered(self); // dispatcher now initialized, before first update
    const uint32_t after = *count;
    if (!gBroken.load() && after > before) {
        if (guardedAddRows()) logLine("menu_rows_added game_rows=%u total=%u", after - before, *count);
        else { gBroken = true; logLine("menu_rows_failed exception"); }
    }
    return r;
}

// A DLSS mode takes effect at the next launch: offer to restart the game.
// "Oui" starts FarCry4.exe again once this process has ended (Ubisoft Connect
// then relaunches it, as at the first start), then ends the game. The game
// runs in Ubisoft Connect's job, which killed a plain child process with it
// (4678e8c trial), so a first hidden PowerShell asks WMI (Win32_Process
// Create, outside the job) to start the one that waits and relaunches.
void base64Utf16(const wchar_t* text, wchar_t* out, size_t cap) noexcept {
    static const char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const auto* bytes = reinterpret_cast<const unsigned char*>(text);
    const size_t n = std::wcslen(text) * 2;
    size_t o = 0;
    for (size_t i = 0; i < n && o + 5 < cap; i += 3) {
        const unsigned v = (unsigned(bytes[i]) << 16) | (i + 1 < n ? unsigned(bytes[i + 1]) << 8 : 0u) | (i + 2 < n ? bytes[i + 2] : 0u);
        out[o++] = wchar_t(kDigits[(v >> 18) & 63]); out[o++] = wchar_t(kDigits[(v >> 12) & 63]);
        out[o++] = i + 1 < n ? wchar_t(kDigits[(v >> 6) & 63]) : L'=';
        out[o++] = i + 2 < n ? wchar_t(kDigits[v & 63]) : L'=';
    }
    out[o] = 0;
}
std::atomic<bool> gAsking{false};
DWORD WINAPI restartThread(void*) {
    const int answer = MessageBoxW(nullptr,
        tr(L"Ce r\u00e9glage sera appliqu\u00e9 au prochain lancement du jeu.\n\nRelancer Far Cry 4 maintenant ?"),
        L"Far Cry Enhanced", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST | MB_SETFOREGROUND);
    if (answer != IDYES) { logLine("menu_restart declined"); gAsking = false; return 0; }
    if (gSettingsDirty.load()) { logLine("menu_restart refused_unsaved"); gAsking = false; return 0; }
    wchar_t exe[MAX_PATH]{};
    const DWORD n = GetModuleFileNameW(nullptr, exe, MAX_PATH);
    if (!n || n >= MAX_PATH || std::wcschr(exe, L'\'')) { logLine("menu_restart failed path"); gAsking = false; return 0; }
    wchar_t dir[MAX_PATH]{};
    wcscpy_s(dir, exe);
    if (wchar_t* slash = std::wcsrchr(dir, L'\\')) *slash = 0;
    static wchar_t waiter[3200], waiter64[8600], starter[8800], starter64[23600], command[23800];
    // The helper notes its steps in the trial log (menu_restart_helper lines).
    wchar_t log[MAX_PATH]{};
    const DWORD logLen = GetEnvironmentVariableW(L"FC4_DIRECT_DLAA_LOG", log, MAX_PATH);
    if (!logLen || logLen >= MAX_PATH || std::wcschr(log, L'\'')) wcscpy_s(log, L"NUL");
    // Pass 267: the HD textures row is merged into data_win32\patch_hd by
    // <work>\mods\fc4e_mods.ps1 (copied there by run_direct_dlaa.ps1) once
    // the game has ended, before it starts again.
    wchar_t mods[MAX_PATH]{};
    const char* from = "none";
    if (!workFolder(mods, MAX_PATH, &from) || std::wcslen(mods) + 24 >= MAX_PATH || std::wcschr(mods, L'\'')) mods[0] = 0;
    else wcscat_s(mods, L"\\mods\\fc4e_mods.ps1");
    swprintf_s(waiter, L"$l = '%s'; Add-Content -Path $l -Value 'menu_restart_helper waiting'; Wait-Process -Id %lu -ErrorAction SilentlyContinue; "
        L"Start-Sleep -Seconds 8; $s = '%s'; if ($s -and (Test-Path -LiteralPath $s)) { & powershell.exe -NoProfile -NonInteractive -ExecutionPolicy Bypass "
        L"-File $s -Apply -GameBin '%s' -Log $l; Add-Content -Path $l -Value ('menu_restart_helper mods exit=' + $LASTEXITCODE) } "
        // Pass 312: Ubisoft Connect can drop a start that comes while it still
        // sees the game running (installed trial: "launched" but no game), so
        // the helper checks that the game stays up 10 s (the first exe hands over
        // to Ubisoft Connect and ends) and tries again (3 tries).
        L"$e = '%s'; $n = [IO.Path]::GetFileNameWithoutExtension($e); for ($i = 1; $i -le 3; $i++) { "
        L"try { Start-Process -FilePath $e -WorkingDirectory '%s'; Add-Content -Path $l -Value ('menu_restart_helper launched try=' + $i) } "
        L"catch { Add-Content -Path $l -Value ('menu_restart_helper failed ' + $_.Exception.Message) }; "
        L"$u = 0; for ($t = 0; $t -lt 60; $t++) { Start-Sleep -Seconds 1; if (Get-Process -Name $n -ErrorAction SilentlyContinue) { $u++ } else { $u = 0 }; "
        L"if ($u -ge 10) { Add-Content -Path $l -Value 'menu_restart_helper running'; return } } "
        L"Add-Content -Path $l -Value ('menu_restart_helper not_running try=' + $i) }", log, GetCurrentProcessId(), mods, dir, exe, dir);
    base64Utf16(waiter, waiter64, 8600);
    swprintf_s(starter, L"$r = Invoke-CimMethod -ClassName Win32_Process -MethodName Create -Arguments @{CommandLine='powershell.exe -NoProfile "
        L"-NonInteractive -WindowStyle Hidden -EncodedCommand %s'}; exit [int]$r.ReturnValue", waiter64);
    base64Utf16(starter, starter64, 23600);
    swprintf_s(command, L"powershell.exe -NoProfile -NonInteractive -WindowStyle Hidden -EncodedCommand %s", starter64);
    STARTUPINFOW si{}; si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(nullptr, command, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, dir, &si, &pi)) {
        logLine("menu_restart failed err=%lu", GetLastError()); gAsking = false; return 0;
    }
    CloseHandle(pi.hThread);
    const DWORD waited = WaitForSingleObject(pi.hProcess, 30000);
    DWORD code = 0xffffffff;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    if (waited != WAIT_OBJECT_0 || code != 0) { logLine("menu_restart failed wmi wait=%lu code=%lu", waited, code); gAsking = false; return 0; }
    logLine("menu_restart now");
    TerminateProcess(GetCurrentProcess(), 0);
    return 0;
}
void offerRestart() noexcept {
    if (gAsking.exchange(true)) return;
    HANDLE t = CreateThread(nullptr, 0, &restartThread, nullptr, 0, nullptr);
    if (t) CloseHandle(t); else gAsking = false;
}

void applyOurs(int row, uint32_t value) noexcept {
    // Pass 279: a locked row keeps its value (its selector should not move).
    if (lockReason(gShown, row, gNrBuild)) {
        if (!sameSettings(withValue(gShown, row, int(value)), gShown)) logLine("menu_locked_ignored row=%d value=%u", row, value);
        return;
    }
    const Settings next = withValue(gShown, row, int(value));
    if (sameSettings(next, gShown)) {
        if (gSettingsDirty) gSettingsDirty = !save(gShown);
        return;
    }
    // Use the actual launch route, not a method change pending restart.
    const auto reflexFor = [](const Settings& s) {
        return fc4nr::reflexLevel(gLaunchMode, gLaunchRoute, gLaunchDiagnostic, s.reflex,
            {s.latewarpEnhanced, s.latewarpMotor, s.latewarpHybrid});
    };
    if (reflexFor(next) != reflexFor(gShown)) {
        fc4direct::setReflexLevel(reflexFor(next));
        logLine("menu_reflex_classic requested=%d effective=%d launch_route=%d", next.reflex, reflexFor(next), gLaunchRoute);
    }
    if (next.counter != gShown.counter) fc4direct::setCounterMode(next.counter);
    if (next.preset != gShown.preset) { applyPresetEnvironment(next.preset); fc4direct::requestFeatureRecreate(); }
    if (next.dlssExposure != gShown.dlssExposure) { applyExposureEnvironment(next.dlssExposure); fc4direct::requestFeatureRecreate(); }
    if (next.sharp != gShown.sharp) fc4direct::setTerrainMipBias(sharpBias(next.sharp));
    if (next.dof != gShown.dof) fc4direct::setDepthOfFieldOff(next.dof != 0);
    if (next.postFinal != gShown.postFinal) fc4direct::setPostTargetFinal(next.postFinal != 0);
    if (next.sharpen != gShown.sharpen || next.vibrance != gShown.vibrance)
        fc4direct::setPostEffects(sharpenAmount(next.sharpen), vibranceAmount(next.vibrance));
    if (next.hdr != gShown.hdr || next.hdrWhite != gShown.hdrWhite) fc4direct::setDisplay(gLaunchDx12 != 0, next.hdr != 0, hdrPaperNits(next.hdrWhite));
    if (next.contrast != gShown.contrast || next.saturation != gShown.saturation || next.exposure != gShown.exposure)
        fc4direct::setImageGrade(contrastAmount(next.contrast), saturationAmount(next.saturation), exposureEv(next.exposure));
    if (next.vignette != gShown.vignette) fc4direct::setVignetteOff(next.vignette != 0);
    if (next.aimDot != gShown.aimDot) fc4direct::setAimDot(aimDotSize(next.aimDot, 2160));
    if (frameWarpWanted(next) != frameWarpWanted(gShown)) fc4direct::setFrameWarp(frameWarpWanted(next));
    if (frameGenLive(next) != frameGenLive(gShown)) fc4direct::setFrameGen(frameGenLive(next));
    if (next.sparks != gShown.sparks) fc4direct::setSparks(next.sparks ? 1.f : 0.f);
    if(next.nrStrength!=gShown.nrStrength||next.nrLimit!=gShown.nrLimit||next.nrHighlights!=gShown.nrHighlights||
       liveNrStrength(next)!=liveNrStrength(gShown))
        fc4direct::setNrGuardPreferences(liveNrStrength(next),next.nrLimit,next.nrHighlights);
    if(next.nrModelIntensity!=gShown.nrModelIntensity||next.nrModelStructure!=gShown.nrModelStructure||
       next.nrModelTone!=gShown.nrModelTone||next.nrModelSkin!=gShown.nrModelSkin)
        fc4direct::setNrModelPreferences(next.nrModelIntensity,next.nrModelStructure,next.nrModelTone,next.nrModelSkin);
    if(next.nrWhitePoint!=gShown.nrWhitePoint||next.nrDetailTransfer!=gShown.nrDetailTransfer||next.nrColorTransfer!=gShown.nrColorTransfer)
        fc4direct::setNrPhotoPreferences(next.nrWhitePoint,next.nrDetailTransfer,next.nrColorTransfer);
    if (locksChanged(gShown, next, gNrBuild)) gRelockPending = true;
    gShown = next;
    publishScanSettings(next);
    const bool saved = save(next);
    gSettingsDirty = !saved;
    if (!saved) logLine("menu_settings_pending retry_on_apply");
    logLine("menu_apply mode=%d preset=%d reflex=%d counter=%d af=%d stream=%d mip0=%d saved=%d", next.mode, next.preset, next.reflex, next.counter,
        next.af, next.stream, next.mip0, saved ? 1 : 0);
    if (row == 7) logLine("menu_apply_detail detail=%d", next.detail);
    if (row == 8) logLine("menu_apply_sharp sharp=%d bias=%.0f", next.sharp, double(sharpBias(next.sharp)));
    if (row == 14) { logLine("menu_apply_fov fov=%d", next.fov); fc4direct::stopFovTracking(); }
    else if (row == 15) logLine("menu_apply_a2c a2c=%d", next.a2c);
    else if (row == 16) logLine("menu_apply_dof dof=%d", next.dof);
    else if (row == 17) logLine("menu_apply_post_target final=%d", next.postFinal);
    else if (row == 38 || row == 39 || row == 41) logLine("menu_latewarp_preferences enhanced=%d motor=%d hybrid=%d live=%d", next.latewarpEnhanced, next.latewarpMotor, next.latewarpHybrid, int(frameWarpWanted(next)));
    else if (row == 36 || row == 37 || row == 40) logLine("menu_nr_preferences enhanced=%d motor=%d hybrid=%d pending_restart=%d", next.nrEnhanced, next.nrMotor, next.nrHybrid, int(gLaunchMenuHybrid));
    else if (row == 60) logLine("menu_apply_golden mouse_fix=%d launch=%d", next.mouseFix, gLaunchMouseFix);
    else if (row == 61) logLine("menu_apply_golden no_intro=%d launch=%d", next.noIntro, gLaunchNoIntro);
    else if (row == 62) logLine("menu_apply_golden sharp_sights=%d launch=%d", next.sharpSights, gLaunchSharpSights);
    else if (row == 63) logLine("menu_apply_framegen frame_gen=%d active=%d live=%d loaded=%d", next.frameGen, int(frameGenActive(next)), frameGenLive(next), int(gLaunchFrameGen));
    else if (row == 59) logLine("menu_apply_sparks sparks=%d", next.sparks);
    else if (row == 58) logLine("menu_apply_dlss_exposure exposure=%s", next.dlssExposure ? "auto" : "game");
    else if (row == 57) logLine("menu_apply_aim_dot dot=%d", next.aimDot);
    else if (row >= 55) logLine("menu_nr_execution deferred=%d passes=%d",next.nrDeferredPre,next.nrPasses+1);
    else if (row == 54) logLine("menu_nr_model_preset requested=%d",next.nrModelPreset);
    else if (row == 53) logLine("menu_nr_resolution mode=%d",next.nrResolution);
    else if (row >= 50) logLine("menu_nr_photo white=%d detail=%d color=%d",next.nrWhitePoint,next.nrDetailTransfer,next.nrColorTransfer);
    else if (row >= 45) logLine("menu_nr_model method=%d intensity=%d structure=%d tone=%d skin=%d",next.nrPhotometric,next.nrModelIntensity,next.nrModelStructure,next.nrModelTone,next.nrModelSkin);
    else if (row >= 42) logLine("menu_nr_guard strength=%d limit=%d highlights=%d", next.nrStrength, next.nrLimit, next.nrHighlights);
    else if (row >= 34) logLine("menu_apply_golden lighting=%d water_color=%d launch=%d/%d", next.lighting, next.waterColor, gLaunchLighting, gLaunchWaterColor);
    else if (row >= 30) logLine("menu_apply_grade contrast=%d saturation=%d exposure=%d vignette=%d", next.contrast, next.saturation, next.exposure, next.vignette);
    else if (row == 29) logLine("menu_apply_route route=%d launch=%d", next.route, gLaunchRoute);
    else if (row >= 26) logLine("menu_apply_display dx12=%d launch=%d hdr=%d hdr_white=%d", next.dx12, gLaunchDx12, next.hdr, next.hdrWhite);
    else if (row >= 22) logLine("menu_apply_weapon weapon_fov=%d ads_sens=%d ads_zoom=%d water=%d", next.weaponFov, next.adsSens, next.adsZoom, next.water);
    else if (row == 21) logLine("menu_apply_hd_textures hd=%d launch=%d", next.hdTextures, gLaunchHd);
    else if (row == 20) logLine("menu_apply_blood blood=%d", next.blood);
    else if (row >= 18) logLine("menu_apply_world density=%d world=%d", next.density, next.world);
    else if (row >= 12) logLine("menu_apply_post sharpen=%d vibrance=%d", next.sharpen, next.vibrance);
    else if (row >= 9) logLine("menu_apply_distances lod=%d vegetation=%d shadows=%d", next.lod, next.vegetation, next.shadows);
    if ((row == 0 && next.mode != gLaunchMode) || (row == 4 && next.af != gLaunchAf) || (row == 6 && next.mip0 != gLaunchMip0) ||
        (row == 21 && next.hdTextures != gLaunchHd) || (row == 26 && next.dx12 != gLaunchDx12) ||
        (row == 29 && gLaunchMode >= 1 && gLaunchMode <= 4 && next.route != gLaunchRoute) || (row == 34 && next.lighting != gLaunchLighting) ||
        (row == 35 && next.waterColor != gLaunchWaterColor) || (row == 60 && next.mouseFix != gLaunchMouseFix) ||
        (row == 61 && next.noIntro != gLaunchNoIntro) || (row == 62 && next.sharpSights != gLaunchSharpSights) ||
        (row == 63 && frameGenActive(next) && !gLaunchFrameGen) ||
        (gLaunchMenuHybrid && ((row==45 && next.nrPhotometric!=gLaunchNrPhotometric)||(row==53&&next.nrResolution!=gLaunchNrResolution)||
          (row>=46&&row<=49&&fc4direct::nrModelPack(next.nrModelIntensity,next.nrModelStructure,next.nrModelTone,next.nrModelSkin)!=gLaunchModelTuning)||
          (row==54&&next.nrModelPreset!=gLaunchNrModelPreset)||(row==55&&next.nrDeferredPre!=gLaunchNrDeferred)||(row==56&&next.nrPasses!=gLaunchNrPasses))) ||
        (gLaunchMenuHybrid && (row == 36 || row == 37 || row == 40) && nrNeedsRestart(next))) gRestartPending = true;
}

// Graphics entries of the page's SetOptions payload, one by one; ours never reach the game.
uint64_t __fastcall hkApply(void* self, uint32_t index, uint32_t value, void* settings) {
    int row = -1;
    if (!ourRow(index, &row)) return oApply(self, index, value, settings);
    applyOurs(row, value);
    return 0;
}

// ------------------------------------------------------------- Enhanced tile
// A tile next to "Credits" (main menu PROFIL page, pause menus) opening a page
// with only the Enhanced rows. Pieces, all data only:
//  * the tile: one item appended in place (capacity allows it) to the menu
//    definitions the game keeps in memory (registry at 0x2e44cb0). Its type 0
//    ("GameplayOption") fires L"OnRequestGameplayOptions", which the game
//    never handles on PC.
//  * on the UI thread (page slot 0x28, its update), that event is registered
//    on the page's dispatcher with 0x761ef0 (removed with 0x759fd0 in slot
//    0x20, the page's own unregister) and calls hkTile.
//  * hkTile flags the request and runs the game's "user options" handler
//    0xf9a770 (clears the rows, calls slot 0xB0, publishes them); slot 0xB0
//    then builds our rows in page mode 3, whose entries are applied by slot
//    0xF8. Without the flag, slots 0xB0 and 0xF8 run the game's code.
struct Delegate { void* object; void* method; };
using RegisterFn = void (__fastcall*)(void*, const wchar_t*, Delegate*);
using PageFn = void (__fastcall*)(void*);
using HandlerFn = void (__fastcall*)(void*, void*, void*, void*);
using Apply3Fn = void (__fastcall*)(void*, uint32_t, uint32_t, void*);
constexpr uint32_t kSlotUnregister = 0x20 / 8, kSlotUpdate = 0x28 / 8, kSlotUser = 0xB0 / 8, kSlotApply3 = 0xF8 / 8;
constexpr uint32_t kRvaUnregisterPage = 0x154d2a0, kRvaUpdate = 0x1541120, kRvaUser = 0xfc6490, kRvaApply3 = 0xf87db0,
    kRvaUserHandler = 0xf9a770, kRvaSaveAction = 0xfc58a0, kRvaRegister = 0x761ef0, kRvaUnregister = 0x759fd0, kRvaRegistry = 0x2e44cb0;
constexpr uint32_t kTileType = 0, kTileLabel = 0x541b2;  // label: the game's "advanced settings" text
const wchar_t kTileEvent[] = L"OnRequestGameplayOptions";
RegisterFn gRegister{}, gUnregister{};
PageFn oUnregisterPage{}, oUpdate{}, gSaveAction{};
BuildFn oUser{};
HandlerFn gUserHandler{};
Apply3Fn oApply3{};
// Both callbacks execute on the UI thread. A different page must not
// consume the pending request during native nested event dispatch.
void* gTileRequestPage{};
void* gEnhancedPage{};      // Pass 300: the page showing the Enhanced rows (tile), UI thread only
struct Registered { void* page; void* dispatcher; };
Registered gRegistered[16]{};  // UI thread only

void __fastcall hkTile(void* page, void* a, void* b, void* c) {
    if (!page || *static_cast<void**>(page) != &gTable[0] || gTileRequestPage) return;
    logLine("menu_tile_opened");
    gTileRequestPage=page;
    gUserHandler(page, a, b, c);
    if(gTileRequestPage==page)logLine("menu_tile_unconsumed native_handler_did_not_build");
    gTileRequestPage=nullptr;
}
uint64_t __fastcall hkUser(void* self, uint64_t flag) {
    if (gTileRequestPage!=self) { if (gEnhancedPage == self) gEnhancedPage = nullptr; return oUser(self, flag); }
    gTileRequestPage=nullptr;
    gEnhancedPage = self;
    gSaveAction(self);
    // Mode 4 (Graphics), not 3: in mode 3 the Apply key did nothing (4678e8c
    // trial); mode 4 entries go to slot 0x100, where hkApply takes ours.
    *reinterpret_cast<uint32_t*>(static_cast<char*>(self) + 0x80) = 4;
    if (!gBroken.load()) {
        if (guardedAddRows()) logLine("menu_tile_rows");
        else { gBroken = true; logLine("menu_rows_failed exception"); }
    }
    return 0;
}
void __fastcall hkApply3(void* self, uint32_t index, uint32_t value, void* settings) {
    int row = -1;
    if (ourRow(index, &row)) applyOurs(row, value);
    else oApply3(self, index, value, settings);
}
void ensureTileRegistered(void* self) {
    if (!self || *static_cast<void**>(self)!=&gTable[0] || gBroken.load())return;
    void* dispatcher = *reinterpret_cast<void**>(static_cast<char*>(self) + 8);
    if (!dispatcher) return;
    Registered* free = nullptr;Registered* old=nullptr;
    for (auto& r : gRegistered) {
        if (r.page == self && r.dispatcher == dispatcher) return;
        if (r.page==self&&!old)old=&r;
        if (!r.page&&!free)free=&r;
    }
    if(old)free=old; // replace stale dispatcher record, never call a destroyed dispatcher
    if (!free) {
        static unsigned refused=0;
        if(refused<4){++refused;logLine("menu_tile_registration_refused capacity");}
        return;
    }
    Delegate d{self, reinterpret_cast<void*>(&hkTile)};
    gRegister(dispatcher, kTileEvent, &d);
    *free = {self, dispatcher};
    logLine("menu_tile_registered page=%p", self);
}
void __fastcall hkUpdate(void* self) {
    // Register before the native update dispatches input; check again
    // afterwards in case it constructed/replaced the dispatcher.
    ensureTileRegistered(self);
    oUpdate(self);
    // Pass 300: rows whose lock changed with the last applied values: the
    // game's own handler (only reads the page: 0xf9a770) clears and builds
    // the page again, as a click on the tile does.
    if (gRelockPending && self == gEnhancedPage && !gBroken.load()) {
        gRelockPending = false;
        logLine("menu_relock rebuild");
        gTileRequestPage = self;
        gUserHandler(self, nullptr, nullptr, nullptr);
        gTileRequestPage = nullptr;
    }
    // The original update has finished dispatching Apply entries. Do not
    // terminate the process from the first changed row in a multi-row payload.
    if (gSettingsDirty.load() && GetTickCount64() >= gNextSaveRetry) {
        gNextSaveRetry = GetTickCount64() + 1000;
        gSettingsDirty = !save(gShown);
    }
    if (gRestartPending && !gSettingsDirty.load()) {
        gRestartPending = false;
        if (gShown.mode != gLaunchMode || gShown.af != gLaunchAf || gShown.mip0 != gLaunchMip0 ||
            gShown.hdTextures != gLaunchHd || gShown.dx12 != gLaunchDx12 || (gLaunchMode >= 1 && gLaunchMode <= 4 && gShown.route != gLaunchRoute) ||
            gShown.lighting != gLaunchLighting || gShown.waterColor != gLaunchWaterColor || gShown.mouseFix != gLaunchMouseFix ||
            gShown.noIntro != gLaunchNoIntro || gShown.sharpSights != gLaunchSharpSights || (frameGenActive(gShown) && !gLaunchFrameGen) ||
            (gLaunchMenuHybrid && (gShown.nrPhotometric!=gLaunchNrPhotometric ||gShown.nrResolution!=gLaunchNrResolution||
             gShown.nrModelPreset!=gLaunchNrModelPreset||gShown.nrDeferredPre!=gLaunchNrDeferred||gShown.nrPasses!=gLaunchNrPasses||fc4direct::nrModelPack(gShown.nrModelIntensity,gShown.nrModelStructure,gShown.nrModelTone,gShown.nrModelSkin)!=gLaunchModelTuning||
             nrNeedsRestart(gShown)))) offerRestart();
    }
    ensureTileRegistered(self);
}
void __fastcall hkUnregisterPage(void* self) {
    if(gTileRequestPage==self)gTileRequestPage=nullptr;
    if(gEnhancedPage==self){gEnhancedPage=nullptr;gRelockPending=false;}
    for (auto& r : gRegistered) {
        if (r.page != self) continue;
        void* dispatcher = *reinterpret_cast<void**>(static_cast<char*>(self) + 8);
        if (dispatcher == r.dispatcher) { Delegate d{self, reinterpret_cast<void*>(&hkTile)}; gUnregister(dispatcher, kTileEvent, &d); }
        r = {};
    }
    oUnregisterPage(self);
}

// Menu definitions: registry -> pages (0x28 bytes: +8 id, +0x18 sections,
// +0x20 count) -> sections (0x38: +0x28 items, +0x30 count, +0x34 encoded
// capacity) -> items (0x20: vtable, +8 type, +0xc order, +0x10 text id,
// +0x18 icon name string).
struct Item { void* vtable; uint32_t type, order, text, pad; void* icon; };
static_assert(sizeof(Item) == 0x20, "menu item");
bool insertTile(uint32_t pageId, const char* name) noexcept {
    const auto* registry = *reinterpret_cast<unsigned char* const*>(gBase + kRvaRegistry);
    if (!registry) return false;
    const auto* pages = *reinterpret_cast<unsigned char* const*>(registry + 0x28);
    const uint32_t pageCount = *reinterpret_cast<const uint32_t*>(registry + 0x30);
    if (!pages || !pageCount || pageCount > 256) return false;
    for (uint32_t p = 0; p < pageCount; ++p) {
        const unsigned char* page = pages + size_t(p) * 0x28;
        if (*reinterpret_cast<const uint32_t*>(page + 8) != pageId) continue;
        unsigned char* sections = *reinterpret_cast<unsigned char* const*>(page + 0x18);
        const uint32_t sectionCount = *reinterpret_cast<const uint32_t*>(page + 0x20);
        if (!sections || sectionCount > 16) return false;
        void* icon = nullptr;  // the "Video" tile's icon, from the same page
        for (uint32_t i = 0; i < sectionCount && !icon; ++i) {
            const auto* items = *reinterpret_cast<Item* const*>(sections + size_t(i) * 0x38 + 0x28);
            const uint32_t n = *reinterpret_cast<const uint32_t*>(sections + size_t(i) * 0x38 + 0x30);
            for (uint32_t k = 0; items && k < n && k < 32; ++k) if (items[k].type == 3 && items[k].icon) { icon = items[k].icon; break; }
        }
        for (uint32_t i = 0; i < sectionCount; ++i) {
            unsigned char* section = sections + size_t(i) * 0x38;
            auto* items = *reinterpret_cast<Item**>(section + 0x28);
            auto* count = reinterpret_cast<volatile LONG*>(section + 0x30);
            const uint32_t n = uint32_t(*count), enc = *reinterpret_cast<const uint32_t*>(section + 0x34);
            const uint32_t capacity = (enc >> 6) << ((enc >> 1) & 31);
            bool target = false, present = false;
            uint32_t order = 0;
            for (uint32_t k = 0; items && k < n && k < 32; ++k) {
                target |= items[k].type == 5 || items[k].type == 0x13;  // Credits, Quit to desktop
                present |= items[k].type == kTileType;
                if (items[k].order > order) order = items[k].order;
            }
            if (!target) continue;
            if (present) return true;
            if (n >= capacity || n >= 32) { logLine("menu_tile_skipped page=%s full=%u/%u", name, n, capacity); return true; }
            Item tile{items[n - 1].vtable, kTileType, order + 1, kTileLabel, 0, icon ? icon : items[n - 1].icon};
            if (tile.icon) InterlockedIncrement(static_cast<volatile LONG*>(tile.icon));
            items[n] = tile;
            MemoryBarrier();
            InterlockedIncrement(count);
            logLine("menu_tile_added page=%s items=%u", name, n + 1);
            return true;
        }
        return false;
    }
    return false;
}
bool guardedInsertTile(uint32_t pageId, const char* name) noexcept {
#ifdef _MSC_VER
    __try { return insertTile(pageId, name); } __except (EXCEPTION_EXECUTE_HANDLER) { logLine("menu_tile_failed page=%s", name); return true; }
#else
    return insertTile(pageId, name);
#endif
}

// Gives every options page object found the new vtable. Data only: an
// object whose first word is still the original vtable and whose secondary
// vtable matches is switched with one atomic exchange.
bool readable(DWORD protect) noexcept {
    return (protect & (PAGE_READWRITE | PAGE_WRITECOPY)) && !(protect & (PAGE_GUARD | PAGE_NOACCESS));
}
// ------------------------------------------------------------- streaming
// Render config objects (see the facts at the top): found by the same scans,
// identified by their vtable and the embedded texture resolution config's.
// The rows' values are written into every one found, the game's own values
// kept to put them back. Plain aligned 4-byte stores: the engine reads the
// budget every frame and the mip0 flag when it loads textures.
constexpr uint32_t kRvaConfigVtable = 0x26d0190, kRvaTexResVtable = 0x26cfb00, kRvaTerrainVtable = 0x26d0070;
constexpr size_t kCfgTexRes = 0x670, kCfgBudget = 0x1b8, kCfgMip0 = kCfgTexRes + 0x14, kCfgTerrain = 0x7b0;
// Terrain config (embedded at +0x7b0): detail texture distance, detail blend
// distance, terrain-to-vista transition start (metres; game 200, 200, 165).
constexpr size_t kTerrainFields[3] = {kCfgTerrain + 0x24, kCfgTerrain + 0x28, kCfgTerrain + 0x7c};
// Pass 258: geometry config (embedded at +0x868) and the two sun shadow
// configs (+0xa98, +0xb68, same class). Offsets = descriptor id >> 6 in the
// field registrations (0x12a8d7.., 0x12b7f4..); the renderer reads them from
// the config each frame (0x322b2f LodScale x RealTreesLodScale, 0x360309
// SunShadowRange2). Game values in the 2026-12-13 dump: LodScale 0.5,
// KillLodScale 0.5, RealTreesLodScale 1, ClustersLodScale 1, leaf min sizes
// 0.02/0.015, sun shadow ranges 3/20/80 m, night 20 m.
constexpr uint32_t kRvaGeometryVtable = 0x26d0128, kRvaShadowVtable = 0x26d0020;
constexpr size_t kCfgGeometry = 0x868, kCfgShadow[2] = {0xa98, 0xb68};
struct Tweak { size_t offset; Group group; int field; };
constexpr Tweak kTweaks[] = {
    {kCfgGeometry + 0x74, Group::Lod, 0},          // LodScale
    {kCfgGeometry + 0x78, Group::Lod, 1},          // KillLodScale (Pass 274: kept at the game's value)
    {kCfgGeometry + 0x54, Group::Vegetation, 0},   // RealTreesLodScale
    {kCfgGeometry + 0x6c, Group::Vegetation, 0},   // ClustersLodScale
    {kCfgGeometry + 0x9c, Group::Vegetation, 0},   // RealTreeLeafMinSize
    {kCfgGeometry + 0xa0, Group::Vegetation, 0},   // RealTreeHLeafMinSize
    {kCfgShadow[0] + 0x30, Group::Shadows, 0}, {kCfgShadow[0] + 0x34, Group::Shadows, 1},
    {kCfgShadow[0] + 0x38, Group::Shadows, 2}, {kCfgShadow[0] + 0x3c, Group::Shadows, 3},
    {kCfgShadow[1] + 0x30, Group::Shadows, 0}, {kCfgShadow[1] + 0x34, Group::Shadows, 1},
    {kCfgShadow[1] + 0x38, Group::Shadows, 2}, {kCfgShadow[1] + 0x3c, Group::Shadows, 3},
};
// Pass 260/262: FOVScaleFactor ("Set a scale factor for FOV", descriptor 0x14ed74, id >> 6 = 0x54;
// 1.5 in the owner's dump, the game's own FOV slider writes it: 0.75..1.5).
constexpr size_t kCfgFov = 0x54;
constexpr int kTweakCount = int(sizeof(kTweaks) / sizeof(kTweaks[0]));
// Pass 260: AlphaToCoverage ("Set alpha to coverage level (0,1,2).", descriptor 0x14ea02, id >> 6 = 0xcf0; 1 in the owner's dump).
constexpr size_t kCfgA2c = 0xcf0;
constexpr size_t kCfgEnd = kCfgA2c + 8;  // last field read, past kCfgMip0 and the terrain fields
struct StreamConfig {
    unsigned char* at;
    float gameBudget; uint32_t gameMip0; float gameTerrain[3];
    float budget; uint32_t mip0; float terrain[3];  // last written
    bool tweaksOk; float gameTweak[kTweakCount]; float tweak[kTweakCount];
    int32_t gameA2c, a2c; // Pass 260: AlphaToCoverage level (+0xcf0, int 0..2), game's and last written
    float gameFov, fov;   // Pass 262: FOVScaleFactor, game's and last written
};
StreamConfig gConfigs[8]{};
std::atomic<unsigned> gConfigCount{0};  // written by the scan thread only
bool gStreamOk = false;                 // the three vtables as in the dump (install)
unsigned gStreamLogs = 0, gDistanceLogs = 0;

float* field(unsigned char* at, size_t offset) noexcept { return reinterpret_cast<float*>(at + offset); }
bool plausibleDistance(float v) noexcept { return v > 1.f && v < 100000.f; }
bool tweakVtables(const unsigned char* at) noexcept {
    const uintptr_t geometry = uintptr_t(gBase + kRvaGeometryVtable), shadow = uintptr_t(gBase + kRvaShadowVtable);
    return *reinterpret_cast<const uintptr_t*>(at + kCfgGeometry) == geometry && *reinterpret_cast<const uintptr_t*>(at + kCfgShadow[0]) == shadow &&
        *reinterpret_cast<const uintptr_t*>(at + kCfgShadow[1]) == shadow;
}
// Pass 262/263: FOVScaleFactor giving the row's horizontal angle. The game's
// 1.0 is taken as 75 degrees across at 16:9 (a vertical angle of 46.83 per
// unit), converted with the display's width / height. Pass 263: the angle the
// runtime read from the GPU (_CameraDirection_FOVDeg) stayed at 90 whatever
// the factor (another camera's buffer, trial 12:29 local), and learning from it
// drifted the factor every few seconds: it is no longer used.
float gFovWritten = 0.f;
unsigned gFovLogs = 0;
float fovScaleFor(float gameScale) noexcept {
    const float targetH = horizontalFovDegrees(gScanSettings.fov);
    if (targetH <= 0.f) return gameScale;
    float aspect = fc4direct::displayAspect();
    if (!(aspect > 0.5f && aspect < 5.f)) aspect = 16.f / 9.f;
    float scale = verticalFromHorizontal(targetH, aspect) / 46.83f;
    scale = scale < 0.5f ? 0.5f : scale > 3.f ? 3.f : scale;
    if (gFovLogs < 12 && std::fabs(scale - gFovWritten) > 0.01f) {
        ++gFovLogs;
        logLine("fov_apply target_h=%.0f aspect=%.3f scale=%.3f", double(targetH), double(aspect), double(scale));
    }
    gFovWritten = scale;
    return scale;
}
int groupValue(Group g) noexcept {
    return g == Group::Lod ? gScanSettings.lod : g == Group::Vegetation ? gScanSettings.vegetation : gScanSettings.shadows;
}
// Our distances for one config: the game's own values times our factors.
bool applyTweaks(StreamConfig& c) noexcept {
    if (!c.tweaksOk) return false;
    if (!tweakVtables(c.at)) { c.tweaksOk = false; logLine("distance_config_gone at=%p", static_cast<void*>(c.at)); return false; }
    bool changed = false;
    if (c.gameA2c >= 0 && c.gameA2c <= 2) {
        auto* a = reinterpret_cast<volatile int32_t*>(c.at + kCfgA2c);
        const int32_t now = *a;
        if (now != c.a2c && now >= 0 && now <= 2) c.gameA2c = now; // set in the game's own settings since
        const int32_t t = gScanSettings.a2c ? 2 : c.gameA2c;
        if (now != t) { *a = t; changed = true; }
        c.a2c = t;
    }
    {   // Pass 262: field of view in degrees
        auto* f = reinterpret_cast<volatile float*>(c.at + kCfgFov);
        const float now = *f;
        if (now != c.fov && now > 0.1f && now < 10.f) c.gameFov = now; // the game's slider moved
        const float t = gScanSettings.fov ? fovScaleFor(c.gameFov) : c.gameFov;
        if (now != t) { *f = t; changed = true; }
        c.fov = t;
    }
    for (int k = 0; k < kTweakCount; ++k) {
        auto* v = reinterpret_cast<volatile float*>(c.at + kTweaks[k].offset);
        const float now = *v;
        // A value the game wrote since (quality changed in its menu) becomes the game's own.
        if (now != c.tweak[k] && now > 0.f && now < 100000.f) c.gameTweak[k] = now;
        const float t = c.gameTweak[k] * groupFactor(kTweaks[k].group, groupValue(kTweaks[k].group), kTweaks[k].field);
        if (now != t) { *v = t; changed = true; }
        c.tweak[k] = t;
    }
    return changed;
}

void noteConfig(uintptr_t* p) noexcept {
    auto* at = reinterpret_cast<unsigned char*>(p);
    const unsigned n = gConfigCount.load();
    for (unsigned i = 0; i < n; ++i) if (gConfigs[i].at == at) return;
    const float budget = *field(at, kCfgBudget);
    const uint32_t mip0 = *reinterpret_cast<const uint32_t*>(at + kCfgMip0);
    float terrain[3];
    for (int k = 0; k < 3; ++k) terrain[k] = *field(at, kTerrainFields[k]);
    if (!(budget > 0.f && budget < 0.1f) || mip0 > 1 || n >= 8) return;
    for (float v : terrain) if (!plausibleDistance(v)) return;
    StreamConfig c{at, budget, mip0, {terrain[0], terrain[1], terrain[2]}, budget, mip0, {terrain[0], terrain[1], terrain[2]}, false, {}, {}, 0, 0, 0.f, 0.f};
    c.gameFov = c.fov = *field(at, kCfgFov);
    c.gameA2c = c.a2c = *reinterpret_cast<const int32_t*>(at + kCfgA2c);
    c.tweaksOk = tweakVtables(at);
    for (int k = 0; c.tweaksOk && k < kTweakCount; ++k) {
        c.gameTweak[k] = c.tweak[k] = *field(at, kTweaks[k].offset);
        if (!(c.gameTweak[k] > 0.f && c.gameTweak[k] < 100000.f)) c.tweaksOk = false;
    }
    if (!(c.gameFov > 0.1f && c.gameFov < 10.f)) c.tweaksOk = false;
    gConfigs[n] = c;
    gConfigCount = n + 1;
    if (c.tweaksOk)
        logLine("distance_config at=%p lod=%.3f kill=%.3f trees=%.3f clusters=%.3f leaf=%.3f shadow_m=%.0f/%.0f/%.0f night_m=%.0f fov=%.3f a2c=%d", static_cast<void*>(at),
            double(c.gameTweak[0]), double(c.gameTweak[1]), double(c.gameTweak[2]), double(c.gameTweak[3]), double(c.gameTweak[4]),
            double(c.gameTweak[6]), double(c.gameTweak[7]), double(c.gameTweak[8]), double(c.gameTweak[9]), double(c.gameFov), int(c.gameA2c));
    else logLine("distance_skipped at=%p", static_cast<void*>(at));
    logLine("stream_config at=%p game_budget_ms=%.2f game_mip0=%u detail_m=%.0f blend_m=%.0f vista_m=%.0f", static_cast<void*>(at),
        double(budget) * 1000.0, mip0, double(terrain[0]), double(terrain[1]), double(terrain[2]));
}
void applyStream() noexcept {
    const uintptr_t vtable = uintptr_t(gBase + kRvaConfigVtable), texRes = uintptr_t(gBase + kRvaTexResVtable),
        terrainVt = uintptr_t(gBase + kRvaTerrainVtable);
    const float wanted = streamBudget(gScanSettings.stream), scale = float(detailScale(gScanSettings.detail));
    for (unsigned i = 0, n = gConfigCount.load(); i < n; ++i) {
        StreamConfig& c = gConfigs[i];
        if (!c.at) continue;
        if (*reinterpret_cast<const uintptr_t*>(c.at) != vtable || *reinterpret_cast<const uintptr_t*>(c.at + kCfgTexRes) != texRes ||
            *reinterpret_cast<const uintptr_t*>(c.at + kCfgTerrain) != terrainVt) {
            logLine("stream_config_gone at=%p", static_cast<void*>(c.at)); c.at = nullptr; continue;
        }
        auto* budget = reinterpret_cast<volatile float*>(c.at + kCfgBudget);
        auto* mip0 = reinterpret_cast<volatile uint32_t*>(c.at + kCfgMip0);
        // A value the game wrote since (profile reloaded) becomes the game's own.
        if (*budget != c.budget) c.gameBudget = *budget;
        if (*mip0 != c.mip0 && *mip0 <= 1) c.gameMip0 = *mip0;
        bool changed = false;
        const float b = wanted > 0.f ? wanted : c.gameBudget;
        const uint32_t m = gScanSettings.mip0 ? 1u : c.gameMip0;
        if (*budget != b) { *budget = b; changed = true; }
        if (*mip0 != m) { *mip0 = m; changed = true; }
        c.budget = b; c.mip0 = m;
        for (int k = 0; k < 3; ++k) {
            auto* v = reinterpret_cast<volatile float*>(c.at + kTerrainFields[k]);
            const float now = *v;
            if (now != c.terrain[k] && plausibleDistance(now)) c.gameTerrain[k] = now;
            const float t = c.gameTerrain[k] * scale;
            if (now != t) { *v = t; changed = true; }
            c.terrain[k] = t;
        }
        if (applyTweaks(c) && gDistanceLogs < 24) {
            ++gDistanceLogs;
            logLine("distance_apply at=%p lod=%.3f kill=%.3f trees=%.3f leaf=%.3f shadow_m=%.0f/%.0f/%.0f fov=%.3f a2c=%d", static_cast<void*>(c.at), double(c.tweak[0]), double(c.tweak[1]),
                double(c.tweak[2]), double(c.tweak[4]), double(c.tweak[6]), double(c.tweak[7]), double(c.tweak[8]), double(c.fov), int(c.a2c));
        }
        if (changed && gStreamLogs < 12) {
            ++gStreamLogs;
            logLine("stream_apply at=%p budget_ms=%.2f mip0=%u detail_m=%.0f vista_m=%.0f", static_cast<void*>(c.at), double(b) * 1000.0, m,
                double(c.terrain[0]), double(c.terrain[2]));
        }
    }
}
// Pass 266: engine config (the <Profile> of DefaultEngineConfig.xml, vtable
// 0x278e1d0, one object in the 2026-12-13 dump, next to the render config).
// Registrations 0x861fc0 (sub-objects: PhysicConfig +0x8, WorldConfig +0x80,
// ZoneConfig +0x100), 0x862140 (WorldConfig: RingData +0x8, RingLod +0x18,
// arrays {int* data, u32 count, u32 capacity}), 0x85b8e0 (ZoneConfig:
// Density[4] +0x8 clear/light/medium/dense, DensityKill[4] +0x18). Game
// values in the dump: density 0.5/1/1.5/2, RingData 4/4/10/20/1 (entities,
// landmarkNear, landmarkFar, terrain in 25 m steps, then the preload flag).
// The idea (denser vegetation, wider rings) comes from the Improved Graphics
// mod; the factors here are ours.
constexpr uint32_t kRvaEngineVtable = 0x278e1d0, kRvaWorldVtable = 0x278d618, kRvaZoneVtable = 0x278c700;
constexpr size_t kEngWorld = 0x80, kEngZone = 0x100, kEngEnd = 0x128;
struct EngineConfig {
    unsigned char* at;
    float gameDensity[4], density[4];
    int32_t gameRing[4], ring[4];
};
EngineConfig gEngines[4]{};
std::atomic<unsigned> gEngineCount{0};
unsigned gEngineLogs = 0;
int32_t* engineRings(unsigned char* at) noexcept {
    auto* data = *reinterpret_cast<int32_t* const*>(at + kEngWorld + 8);
    const uint32_t count = *reinterpret_cast<const uint32_t*>(at + kEngWorld + 0x10);
    return data && count == 5 ? data : nullptr;
}
void noteEngine(uintptr_t* p) noexcept {
    auto* at = reinterpret_cast<unsigned char*>(p);
    const unsigned n = gEngineCount.load();
    for (unsigned i = 0; i < n; ++i) if (gEngines[i].at == at) return;
    if (n >= 4) return;
    EngineConfig e{at, {}, {}, {}, {}};
    for (int k = 0; k < 4; ++k) {
        e.gameDensity[k] = e.density[k] = *field(at, kEngZone + 8 + 4 * k);
        if (!(e.gameDensity[k] > 0.f && e.gameDensity[k] < 100.f)) { logLine("engine_config_skipped at=%p density", static_cast<void*>(at)); return; }
    }
    const int32_t* rings = engineRings(at);
    if (!rings) { logLine("engine_config_skipped at=%p rings", static_cast<void*>(at)); return; }
    for (int k = 0; k < 4; ++k) {
        e.gameRing[k] = e.ring[k] = rings[k];
        if (rings[k] < 1 || rings[k] > 400) { logLine("engine_config_skipped at=%p ring=%d", static_cast<void*>(at), rings[k]); return; }
    }
    gEngines[n] = e;
    gEngineCount = n + 1;
    logLine("engine_config at=%p density=%.2f/%.2f/%.2f/%.2f rings=%d/%d/%d/%d preload=%d", static_cast<void*>(at), double(e.gameDensity[0]),
        double(e.gameDensity[1]), double(e.gameDensity[2]), double(e.gameDensity[3]), rings[0], rings[1], rings[2], rings[3], rings[4]);
}
void applyEngine() noexcept {
    const uintptr_t vt = uintptr_t(gBase + kRvaEngineVtable), worldVt = uintptr_t(gBase + kRvaWorldVtable), zoneVt = uintptr_t(gBase + kRvaZoneVtable);
    const float df = densityFactor(gScanSettings.density), wf = worldFactor(gScanSettings.world);
    for (unsigned i = 0, n = gEngineCount.load(); i < n; ++i) {
        EngineConfig& e = gEngines[i];
        if (!e.at) continue;
        if (*reinterpret_cast<const uintptr_t*>(e.at) != vt || *reinterpret_cast<const uintptr_t*>(e.at + kEngWorld) != worldVt ||
            *reinterpret_cast<const uintptr_t*>(e.at + kEngZone) != zoneVt) {
            logLine("engine_config_gone at=%p", static_cast<void*>(e.at)); e.at = nullptr; continue;
        }
        bool changed = false;
        for (int k = 0; k < 4; ++k) {
            auto* v = reinterpret_cast<volatile float*>(e.at + kEngZone + 8 + 4 * k);
            const float now = *v;
            if (now != e.density[k] && now > 0.f && now < 100.f) e.gameDensity[k] = now; // reloaded by the game
            const float t = e.gameDensity[k] * df;
            if (now != t) { *v = t; changed = true; }
            e.density[k] = t;
        }
        if (int32_t* rings = engineRings(e.at)) {
            for (int k = 0; k < 4; ++k) {
                auto* v = reinterpret_cast<volatile int32_t*>(rings + k);
                const int32_t now = *v;
                if (now != e.ring[k] && now >= 1 && now <= 400) e.gameRing[k] = now;
                const int32_t t = int32_t(std::lround(double(e.gameRing[k]) * double(wf)));
                if (now != t) { *v = t; changed = true; }
                e.ring[k] = t;
            }
        }
        if (changed && gEngineLogs < 16) {
            ++gEngineLogs;
            logLine("engine_apply at=%p density=%.2f/%.2f/%.2f/%.2f rings=%d/%d/%d/%d", static_cast<void*>(e.at), double(e.density[0]), double(e.density[1]),
                double(e.density[2]), double(e.density[3]), e.ring[0], e.ring[1], e.ring[2], e.ring[3]);
        }
    }
}
// Pass 266: the blood decal of the impact decal library (decal.ndb record
// "Bdec_Medium/Bdec_Blood_splatter", hidKey 1058545779 at +0x20), one object of
// the decal class (vtable 0x275d070, fields registered at 0x6060a0: fLifeTime
// +0x4c, bUniformSize +0x60, fSizeX +0x64, fSizeXVariance +0x68, fSizeY +0x6c,
// fSizeYVariance +0x70). Game values in the dump: 40 s, 1.1 +- 0.3 m. Read
// when a decal is spawned, so new decals follow the row. Idea from Blood Size
// Splatter (inspiration only); factors are ours.
constexpr uint32_t kRvaDecalVtable = 0x275d070, kBloodKey = 1058545779u;
constexpr size_t kDecalKey = 0x20, kDecalLife = 0x4c, kDecalSize[4] = {0x64, 0x68, 0x6c, 0x70}, kDecalEnd = 0x78;
struct BloodDecal { unsigned char* at; float gameLife, life; float gameSize[4], size[4]; };
BloodDecal gBlood[4]{};
std::atomic<unsigned> gBloodCount{0};
unsigned gBloodLogs = 0;
void noteBlood(uintptr_t* p) noexcept {
    auto* at = reinterpret_cast<unsigned char*>(p);
    const unsigned n = gBloodCount.load();
    for (unsigned i = 0; i < n; ++i) if (gBlood[i].at == at) return;
    if (n >= 4) return;
    BloodDecal b{at, *field(at, kDecalLife), 0.f, {}, {}};
    b.life = b.gameLife;
    if (!(b.gameLife > 0.f && b.gameLife < 10000.f)) return;
    for (int k = 0; k < 4; ++k) {
        b.gameSize[k] = b.size[k] = *field(at, kDecalSize[k]);
        if (!(b.gameSize[k] >= 0.f && b.gameSize[k] < 50.f)) return;
    }
    gBlood[n] = b;
    gBloodCount = n + 1;
    logLine("blood_decal at=%p life_s=%.1f size_m=%.2f+-%.2f/%.2f+-%.2f", static_cast<void*>(at), double(b.gameLife), double(b.gameSize[0]), double(b.gameSize[1]),
        double(b.gameSize[2]), double(b.gameSize[3]));
}
void applyBlood() noexcept {
    const uintptr_t vt = uintptr_t(gBase + kRvaDecalVtable);
    const float sf = bloodSize(gScanSettings.blood), lf = bloodLife(gScanSettings.blood);
    for (unsigned i = 0, n = gBloodCount.load(); i < n; ++i) {
        BloodDecal& b = gBlood[i];
        if (!b.at) continue;
        if (*reinterpret_cast<const uintptr_t*>(b.at) != vt || *reinterpret_cast<const uint32_t*>(b.at + kDecalKey) != kBloodKey) {
            logLine("blood_decal_gone at=%p", static_cast<void*>(b.at)); b.at = nullptr; continue;
        }
        bool changed = false;
        auto* life = reinterpret_cast<volatile float*>(b.at + kDecalLife);
        if (*life != b.life && *life > 0.f && *life < 10000.f) b.gameLife = *life;
        const float lt = b.gameLife * lf;
        if (*life != lt) { *life = lt; changed = true; }
        b.life = lt;
        for (int k = 0; k < 4; ++k) {
            auto* v = reinterpret_cast<volatile float*>(b.at + kDecalSize[k]);
            const float now = *v;
            if (now != b.size[k] && now >= 0.f && now < 50.f) b.gameSize[k] = now;
            const float t = b.gameSize[k] * sf;
            if (now != t) { *v = t; changed = true; }
            b.size[k] = t;
        }
        if (changed && gBloodLogs < 8) {
            ++gBloodLogs;
            logLine("blood_apply at=%p life_s=%.1f size_m=%.2f/%.2f", static_cast<void*>(b.at), double(b.life), double(b.size[0]), double(b.size[2]));
        }
    }
}
// Pass 268: weapon properties (class CWeaponProperties, vtable 0x2804280,
// constructor 0xdb0c30, 0x14d0 bytes; one per weapon archetype). Fields
// registered at 0xdc4c50 / 0xdc6124 / 0xdc6194 (descriptor id >> 6):
// IronSight fLookSensitivityFactorMouse 0x378, fIronsightFOVDegrees 0x3a8,
// fIronsightNearFOVDegrees 0x3ac, fIronsightTransitionTime 0x3b4, Marksman /
// CommonProperties fNearFovDegrees 0x454, fDriveAndShootNearFOVDegrees 0x45c.
// No instance in the menu dump, so whether the offsets start at the object or
// at its +0x20 block is checked on every object found (plausible values) and
// logged. Ideas from FC4 Golden Path's viewmodel FOV and scope zoom packages
// and the owner's request (sensitivity while aiming); values are ours.
constexpr uint32_t kRvaWeaponVtable = 0x2804280;
constexpr size_t kWeaponSize = 0x14d0, kWpnAdsMouse = 0x378, kWpnAdsFov = 0x3a8, kWpnAdsNear = 0x3ac, kWpnAdsTime = 0x3b4,
    kWpnNear = 0x454, kWpnDnsNear = 0x45c;
struct WeaponProps {
    unsigned char* at; unsigned char* f;  // object, base of the descriptor offsets
    float gameNear, gameDns, gameSens, gameAds;
    float near_, dns, sens, ads;           // last written
};
constexpr unsigned kMaxWeapons = 512;
WeaponProps gWeapons[kMaxWeapons]{};
std::atomic<unsigned> gWeaponCount{0};
unsigned gWeaponLogs = 0, gWeaponSkips = 0;
bool weaponFieldsOk(const unsigned char* f) noexcept {
    const float near_ = *reinterpret_cast<const float*>(f + kWpnNear), ads = *reinterpret_cast<const float*>(f + kWpnAdsFov),
        adsNear = *reinterpret_cast<const float*>(f + kWpnAdsNear), sens = *reinterpret_cast<const float*>(f + kWpnAdsMouse),
        t = *reinterpret_cast<const float*>(f + kWpnAdsTime);
    return near_ > 20.f && near_ < 130.f && ads > 0.5f && ads < 130.f && adsNear > 0.5f && adsNear < 130.f && sens > 0.f && sens <= 10.f && t >= 0.f && t < 10.f;
}
void noteWeapon(uintptr_t* p) noexcept {
    auto* at = reinterpret_cast<unsigned char*>(p);
    const unsigned n = gWeaponCount.load();
    for (unsigned i = 0; i < n; ++i) if (gWeapons[i].at == at) return;
    if (n >= kMaxWeapons) return;
    unsigned char* f = weaponFieldsOk(at) ? at : weaponFieldsOk(at + 0x20) ? at + 0x20 : nullptr;
    if (!f) {
        if (gWeaponSkips < 6) {
            ++gWeaponSkips;
            logLine("weapon_skipped at=%p near=%.2f/%.2f ads=%.2f/%.2f sens=%.3f/%.3f", static_cast<void*>(at), double(*field(at, kWpnNear)),
                double(*field(at, 0x20 + kWpnNear)), double(*field(at, kWpnAdsFov)), double(*field(at, 0x20 + kWpnAdsFov)), double(*field(at, kWpnAdsMouse)),
                double(*field(at, 0x20 + kWpnAdsMouse)));
        }
        return;
    }
    WeaponProps w{at, f, *field(f, kWpnNear), *field(f, kWpnDnsNear), *field(f, kWpnAdsMouse), *field(f, kWpnAdsFov), 0.f, 0.f, 0.f, 0.f};
    w.near_ = w.gameNear; w.dns = w.gameDns; w.sens = w.gameSens; w.ads = w.gameAds;
    gWeapons[n] = w;
    gWeaponCount = n + 1;
    if (n < 12 || n % 50 == 0)
        logLine("weapon_props n=%u at=%p base=+0x%x near=%.1f dns_near=%.1f ads_fov=%.1f ads_near=%.1f ads_mouse=%.3f", n + 1, static_cast<void*>(at),
            unsigned(f - at), double(w.gameNear), double(w.gameDns), double(w.gameAds), double(*field(f, kWpnAdsNear)), double(w.gameSens));
}
// The game's value, or the one it wrote since our last write (archetype reloaded).
float follow(volatile float* v, float& game, float last, float lo, float hi) noexcept {
    const float now = *v;
    if (now != last && now > lo && now < hi) game = now;
    return now;
}
void applyWeapons() noexcept {
    const uintptr_t vt = uintptr_t(gBase + kRvaWeaponVtable);
    const float fovDeg = weaponFovDegrees(gScanSettings.weaponFov), sensF = adsSensFactor(gScanSettings.adsSens), zoom = adsZoomFactor(gScanSettings.adsZoom);
    unsigned changedCount = 0;
    for (unsigned i = 0, n = gWeaponCount.load(); i < n; ++i) {
        WeaponProps& w = gWeapons[i];
        if (!w.at) continue;
        if (*reinterpret_cast<const uintptr_t*>(w.at) != vt) { w.at = nullptr; continue; }
        bool changed = false;
        auto* nearV = reinterpret_cast<volatile float*>(w.f + kWpnNear);
        auto* dnsV = reinterpret_cast<volatile float*>(w.f + kWpnDnsNear);
        auto* sensV = reinterpret_cast<volatile float*>(w.f + kWpnAdsMouse);
        auto* adsV = reinterpret_cast<volatile float*>(w.f + kWpnAdsFov);
        float now = follow(nearV, w.gameNear, w.near_, 20.f, 130.f);
        float t = fovDeg > 0.f ? fovDeg : w.gameNear;
        if (now != t) { *nearV = t; changed = true; }
        w.near_ = t;
        now = follow(dnsV, w.gameDns, w.dns, 20.f, 130.f);
        t = fovDeg > 0.f && w.gameDns > 20.f && w.gameDns < 130.f ? fovDeg : w.gameDns;
        if (now != t) { *dnsV = t; changed = true; }
        w.dns = t;
        now = follow(sensV, w.gameSens, w.sens, 0.f, 10.f);
        t = w.gameSens * sensF;
        if (now != t) { *sensV = t; changed = true; }
        w.sens = t;
        now = follow(adsV, w.gameAds, w.ads, 0.5f, 130.f);
        t = zoomedFov(w.gameAds, zoom);
        if (now != t) { *adsV = t; changed = true; }
        w.ads = t;
        if (changed) ++changedCount;
    }
    if (changedCount && gWeaponLogs < 16) {
        ++gWeaponLogs;
        logLine("weapon_apply changed=%u of=%u near=%.0f sens_x=%.2f zoom_x=%.2f", changedCount, gWeaponCount.load(), double(fovDeg), double(sensF), double(zoom));
    }
}
// Pass 268: water sub-config of the render config (+0x6c0, vtable 0x26cff30,
// fields at 0x12c9f5..: WaterReflectionQuality +0x28, NumWaterReflectionPlanes
// +0x4c, ReflectionTextureSizeX/Y +0x34/+0x38; 1024 x 1024 in the dump).
// Idea from Better Reflections (FC4 Golden Path, inspiration only).
constexpr uint32_t kRvaWaterVtable = 0x26cff30;
constexpr size_t kCfgWater = 0x6c0, kWaterSize[2] = {kCfgWater + 0x34, kCfgWater + 0x38};
struct WaterConfig { unsigned char* at; int32_t game[2], last[2]; };
WaterConfig gWaters[8]{};
std::atomic<unsigned> gWaterCount{0};
unsigned gWaterLogs = 0;
void noteWater(unsigned char* at) noexcept {
    const unsigned n = gWaterCount.load();
    for (unsigned i = 0; i < n; ++i) if (gWaters[i].at == at) return;
    if (n >= 8 || *reinterpret_cast<const uintptr_t*>(at + kCfgWater) != uintptr_t(gBase + kRvaWaterVtable)) return;
    WaterConfig w{at, {}, {}};
    for (int k = 0; k < 2; ++k) {
        w.game[k] = w.last[k] = *reinterpret_cast<const int32_t*>(at + kWaterSize[k]);
        if (w.game[k] < 16 || w.game[k] > 8192) { logLine("water_skipped at=%p size=%d", static_cast<void*>(at), w.game[k]); return; }
    }
    gWaters[n] = w;
    gWaterCount = n + 1;
    logLine("water_config at=%p reflection=%dx%d", static_cast<void*>(at), w.game[0], w.game[1]);
}
void applyWater() noexcept {
    const uintptr_t vt = uintptr_t(gBase + kRvaWaterVtable);
    const int scale = waterScale(gScanSettings.water);
    for (unsigned i = 0, n = gWaterCount.load(); i < n; ++i) {
        WaterConfig& w = gWaters[i];
        if (!w.at) continue;
        if (*reinterpret_cast<const uintptr_t*>(w.at + kCfgWater) != vt) { w.at = nullptr; continue; }
        bool changed = false;
        for (int k = 0; k < 2; ++k) {
            auto* v = reinterpret_cast<volatile int32_t*>(w.at + kWaterSize[k]);
            const int32_t now = *v;
            if (now != w.last[k] && now >= 16 && now <= 8192) w.game[k] = now;
            const int32_t t = w.game[k] * scale;
            if (now != t) { *v = t; changed = true; }
            w.last[k] = t;
        }
        if (changed && gWaterLogs < 8) { ++gWaterLogs; logLine("water_apply at=%p reflection=%dx%d", static_cast<void*>(w.at), w.last[0], w.last[1]); }
    }
}
void guardedApplyStream() noexcept {
#ifdef _MSC_VER
    __try { applyStream(); } __except (EXCEPTION_EXECUTE_HANDLER) { gConfigCount = 0; logLine("stream_failed exception"); }
    __try { applyEngine(); } __except (EXCEPTION_EXECUTE_HANDLER) { gEngineCount = 0; logLine("engine_failed exception"); }
    __try { applyBlood(); } __except (EXCEPTION_EXECUTE_HANDLER) { gBloodCount = 0; logLine("blood_failed exception"); }
    __try { applyWeapons(); } __except (EXCEPTION_EXECUTE_HANDLER) { gWeaponCount = 0; logLine("weapon_failed exception"); }
    __try { applyWater(); } __except (EXCEPTION_EXECUTE_HANDLER) { gWaterCount = 0; logLine("water_failed exception"); }
#else
    applyStream();
    applyEngine();
    applyBlood();
    applyWeapons();
    applyWater();
#endif
}

// Pass 286: guard against the game's own freeze of the 19:49 trial. The HUD
// karma meter (object at HUD +0x878, vtables 0x287ff50 / base 0x287ff00,
// constructors 0x12c8030 / 0x12c7e00) adds the karma change to the points
// of its current rank (+0x144, unsigned) and then, in FC64 0x12c2b10, moves
// up a rank while the points cover the next rank's step (0x144ced0, 0 past
// the 8th rank). A loss (-50 for hitting a friendly with the machete in the
// owner's dump) larger than the points made them "negative" (0xfffe88ce),
// so the loop never ended (rank 0x531b7951 at the dump) and the main thread
// waited for it forever. FC64 code cannot be patched (Pass 242), so a light
// watchdog thread reads each meter every 50 ms and, when the points went
// negative or the rank ran away, puts the points to 0 and the rank back
// just below the last sane one, which ends the loop on its next step (the
// karma itself lives elsewhere; only the meter's display state is touched).
// Pass 288: the fix itself (the watchdog above stays as a last resort). The
// meter's slot 9 (FC64 0x12e7240, same in both vtables) shows the karma popup
// and returns false when the player turned the karma indicator off
// (GamerProfile KarmaIndicatorEnabled="0": the known freeze that the "turn
// the karma indicator on" workaround avoids); 0x12c2b10 then adds the change
// and runs the rank loop at once. Each meter found by the scans gets a copy
// of its vtable (data only, as for the options pages) whose slot 9 calls the
// game's, then, only when it returned false, looks up the rank table the same
// way 0x12c2b10 does next (0xdfadc0 type, 0x724220 lookup, record +0x30:
// cumulative ranks +0xa8, count +0xb0) and sets the meter's points so that
// the game's own add lands in [0, steps left - 1] (fc4karma::decide): a loss
// shows an empty bar, a gain past the last rank a full one, and the loop
// always ends. The real karma score and its progression are not touched;
// the popup path (indicator on) is unchanged.
constexpr uint32_t kRvaKarmaVtable = 0x287ff50, kRvaKarmaVtableBase = 0x287ff00;
constexpr uint32_t kRvaKarmaShow = 0x12e7240, kRvaKarmaType = 0xdfadc0, kRvaKarmaLookup = 0x724220;
constexpr uint32_t kKarmaSlotShow = 0x48 / 8, kKarmaBaseSlots = 10, kKarmaMaxSlots = 64;
constexpr size_t kKarmaPoints = 0x144, kKarmaRank = 0x154, kKarmaEnd = 0x1a8;
using KarmaShowFn = uint8_t (__fastcall*)(void*, void*, int32_t, int32_t, uint32_t, uint8_t);
using KarmaTypeFn = void* (__fastcall*)();
using KarmaLookupFn = void* (__fastcall*)(void*, const void*);
KarmaShowFn oKarmaShow{};
KarmaTypeFn gKarmaType{};
KarmaLookupFn gKarmaLookup{};
// [0] is the word before the game's vtable; objects point at [1].
void* gKarmaTables[2][kKarmaMaxSlots + 1]{};
bool gKarmaHook = false;
std::atomic<unsigned> gKarmaGuards{0}, gKarmaCalls{0};
struct KarmaMeter { unsigned char* at; uintptr_t vt; uintptr_t mine; uint32_t lastRank; };
constexpr unsigned kMaxMeters = 8;
KarmaMeter gMeters[kMaxMeters]{};
std::atomic<unsigned> gMeterCount{0};
std::atomic<unsigned> gKarmaRepairs{0};
void karmaGuard(void* meter, void* ctx, int32_t delta) noexcept {
    auto* m = static_cast<unsigned char*>(meter);
    auto* c = static_cast<unsigned char*>(ctx);
    if (!m || !c) return;
    auto* a = *reinterpret_cast<unsigned char* const*>(c + 8);
    if (!a) return;
    void* container = *reinterpret_cast<void* const*>(a + 0x10);
    auto* type = static_cast<unsigned char*>(gKarmaType());
    if (!type || !container) return;
    auto* record = static_cast<unsigned char*>(gKarmaLookup(container, type + 0x18));
    if (!record) return;
    auto* table = *reinterpret_cast<unsigned char* const*>(record + 0x30);
    if (!table) return;
    const uint32_t count = *reinterpret_cast<const uint32_t*>(table + 0xb0);
    const auto* ranks = *reinterpret_cast<const int32_t* const*>(table + 0xa8);
    auto* points = reinterpret_cast<volatile uint32_t*>(m + kKarmaPoints);
    auto* rank = reinterpret_cast<volatile uint32_t*>(m + kKarmaRank);
    const uint32_t p = *points, r = *rank;
    const fc4karma::Decision d = fc4karma::decide(p, delta, r, ranks, count);
    if (d.action == fc4karma::Action::none) return;
    if (d.action == fc4karma::Action::setPoints) *points = d.points;
    else *rank = count;  // no step left at all: the game's own check (rank >= count) skips the loop
    const unsigned k = gKarmaGuards.fetch_add(1) + 1;
    if (k <= 30) logLine("karma_guard n=%u change=%d points=%u rank=%u ranks=%u shown=%lld action=%s", k, delta, p, r, count,
        static_cast<long long>(d.target), d.action == fc4karma::Action::setPoints ? "points" : "skip");
}
uint8_t __fastcall hkKarmaShow(void* meter, void* ctx, int32_t delta, int32_t a4, uint32_t a5, uint8_t a6) {
    const uint8_t shown = oKarmaShow(meter, ctx, delta, a4, a5, a6);
    const unsigned n = gKarmaCalls.fetch_add(1) + 1;
    if (n <= 12) logLine("karma_change n=%u change=%d popup=%d", n, delta, int(shown));
    if (!shown) {
#ifdef _MSC_VER
        __try { karmaGuard(meter, ctx, delta); } __except (EXCEPTION_EXECUTE_HANDLER) { logLine("karma_guard_failed exception"); }
#else
        karmaGuard(meter, ctx, delta);
#endif
    }
    return shown;
}
// Copies a game vtable (its slots up to the first word that is not code in
// FC64, at most kKarmaMaxSlots) with slot 9 replaced.
bool buildKarmaTable(void** out, const void* const* game, uint32_t maxSlots) noexcept {
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(gBase + reinterpret_cast<const IMAGE_DOS_HEADER*>(gBase)->e_lfanew);
    const auto* sec = IMAGE_FIRST_SECTION(nt);
    const unsigned char* codeLo = nullptr; const unsigned char* codeHi = nullptr;
    for (unsigned i = 0; i < nt->FileHeader.NumberOfSections; ++i)
        if (sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) {
            const unsigned char* lo = gBase + sec[i].VirtualAddress, *hi = lo + sec[i].Misc.VirtualSize;
            if (!codeLo || lo < codeLo) codeLo = lo;
            if (!codeHi || hi > codeHi) codeHi = hi;
        }
    if (!codeLo) return false;
    out[0] = const_cast<void*>(game[-1]);
    uint32_t n = 0;
    for (; n < maxSlots; ++n) {
        const auto* f = static_cast<const unsigned char*>(game[n]);
        if (f < codeLo || f >= codeHi) break;
        out[1 + n] = const_cast<void*>(game[n]);
    }
    if (n <= kKarmaSlotShow || game[kKarmaSlotShow] != gBase + kRvaKarmaShow) return false;
    out[1 + kKarmaSlotShow] = reinterpret_cast<void*>(&hkKarmaShow);
    return true;
}
void noteMeter(uintptr_t* p) noexcept {
    auto* at = reinterpret_cast<unsigned char*>(p);
    const unsigned n = gMeterCount.load();
    for (unsigned i = 0; i < n; ++i) if (gMeters[i].at == at) return;
    const uint32_t rank = *reinterpret_cast<const uint32_t*>(at + kKarmaRank);
    if (n >= kMaxMeters || rank > 64) return;
    const uintptr_t vt = *p;
    uintptr_t mine = 0;
    if (gKarmaHook) {
        void** table = vt == uintptr_t(gBase + kRvaKarmaVtable) ? gKarmaTables[0] : gKarmaTables[1];
        if (InterlockedCompareExchange64(reinterpret_cast<volatile LONG64*>(p), LONG64(uintptr_t(&table[1])), LONG64(vt)) == LONG64(vt))
            mine = uintptr_t(&table[1]);
    }
    gMeters[n] = {at, vt, mine, rank};
    gMeterCount = n + 1;
    logLine("karma_meter n=%u at=%p rank=%u points=%u guarded=%d", n + 1, static_cast<void*>(at), rank,
        *reinterpret_cast<const uint32_t*>(at + kKarmaPoints), mine ? 1 : 0);
}
void watchMeters() noexcept {
    for (unsigned i = 0, n = gMeterCount.load(); i < n; ++i) {
        KarmaMeter& m = gMeters[i];
        if (!m.at) continue;
        const uintptr_t now = *reinterpret_cast<const volatile uintptr_t*>(m.at);
        if (now != m.vt && (!m.mine || now != m.mine)) { m.at = nullptr; continue; }
        auto* points = reinterpret_cast<volatile uint32_t*>(m.at + kKarmaPoints);
        auto* rank = reinterpret_cast<volatile uint32_t*>(m.at + kKarmaRank);
        const uint32_t p = *points, r = *rank;
        if (p < 0x80000000u && r <= 64) { m.lastRank = r; continue; }
        *points = 0;
        *rank = m.lastRank - 1;  // the loop's next step adds 1 back (0 - 1 wraps to the rank 0 step)
        const unsigned k = gKarmaRepairs.fetch_add(1) + 1;
        if (k <= 20) logLine("karma_meter_repair n=%u at=%p points=0x%x rank=%u back_to=%u", k, static_cast<void*>(m.at), p, r, m.lastRank);
    }
}
std::atomic<bool> gWatchRun{true};
DWORD WINAPI watchThread(void*) {
    while (gWatchRun.load(std::memory_order_relaxed)) {
#ifdef _MSC_VER
        __try { watchMeters(); } __except (EXCEPTION_EXECUTE_HANDLER) { gMeterCount = 0; logLine("karma_meter_failed exception"); }
#else
        watchMeters();
#endif
        Sleep(50);
    }
    return 0;
}

unsigned scanRegion(uintptr_t* p, size_t n, uintptr_t vtable, uintptr_t vtable2, uintptr_t mine) noexcept {
    const uintptr_t cfgVtable = gStreamOk ? uintptr_t(gBase + kRvaConfigVtable) : 0, texRes = uintptr_t(gBase + kRvaTexResVtable);
    const uintptr_t engVtable = gStreamOk ? uintptr_t(gBase + kRvaEngineVtable) : 0, worldVt = uintptr_t(gBase + kRvaWorldVtable),
        zoneVt = uintptr_t(gBase + kRvaZoneVtable), decalVt = gStreamOk ? uintptr_t(gBase + kRvaDecalVtable) : 0,
        weaponVt = gStreamOk ? uintptr_t(gBase + kRvaWeaponVtable) : 0;
    const uintptr_t karmaVt = gStreamOk ? uintptr_t(gBase + kRvaKarmaVtable) : 0, karmaBase = gStreamOk ? uintptr_t(gBase + kRvaKarmaVtableBase) : 0;
    unsigned hits = 0;
    for (size_t i = 0; i < n; ++i) {
        const uintptr_t v = p[i];
        if (v == cfgVtable && i + kCfgEnd / 8 < n && p[i + kCfgTexRes / 8] == texRes) { noteConfig(p + i); noteWater(reinterpret_cast<unsigned char*>(p + i)); continue; }
        if (v == weaponVt && i + kWeaponSize / 8 < n) { noteWeapon(p + i); continue; }
        if ((v == karmaVt || v == karmaBase) && v && i + kKarmaEnd / 8 < n) { noteMeter(p + i); continue; }
        if (v == engVtable && i + kEngEnd / 8 < n && p[i + kEngWorld / 8] == worldVt && p[i + kEngZone / 8] == zoneVt) { noteEngine(p + i); continue; }
        if (v == decalVt && i + kDecalEnd / 8 < n && *reinterpret_cast<const uint32_t*>(p + i + kDecalKey / 8) == kBloodKey) { noteBlood(p + i); continue; }
        if (v != vtable || i + 0x128 / 8 >= n || p[i + 0x128 / 8] != vtable2) continue;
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
// Pass 286: small regions already read are remembered (base, size,
// protection), so a slow sweep only reads the new ones: options page objects
// are created in fresh small regions. A full sweep still reads them all.
constexpr size_t kSeenSlots = 1u << 16;
uint64_t gSeen[kSeenSlots]{};
size_t gSeenCount = 0;
bool seenBefore(uint64_t key) noexcept {
    if (!key) key = 1;
    if (gSeenCount > kSeenSlots / 2) { std::memset(gSeen, 0, sizeof(gSeen)); gSeenCount = 0; }
    for (size_t i = size_t(key * 0x9E3779B97F4A7C15ull >> 48);; i = (i + 1) & (kSeenSlots - 1)) {
        if (gSeen[i] == key) return true;
        if (!gSeen[i]) { gSeen[i] = key; ++gSeenCount; return false; }
    }
}
unsigned scanSmall(bool onlyNew) noexcept {
    const uintptr_t vtable = uintptr_t(gBase + kRvaVtable), vtable2 = uintptr_t(gBase + kRvaVtable2), mine = uintptr_t(&gTable[0]);
    unsigned hits = 0;
    size_t scanned = 0;
    MEMORY_BASIC_INFORMATION m{};
    for (uintptr_t at = 0x10000; at < 0x7FFFFFFF0000ull && VirtualQuery(reinterpret_cast<void*>(at), &m, sizeof(m)) == sizeof(m);
         at = uintptr_t(m.BaseAddress) + m.RegionSize) {
        if (m.State != MEM_COMMIT || m.Type != MEM_PRIVATE || !readable(m.Protect) || m.RegionSize < 0x200) continue;
        if (m.RegionSize > kSmallRegion) continue;
        const uint64_t key = uint64_t(uintptr_t(m.BaseAddress)) ^ (uint64_t(m.RegionSize) << 40) ^ (uint64_t(m.Protect) << 32);
        if (seenBefore(key) && onlyNew) continue;
        scanned += m.RegionSize;
        hits += guardedScan(static_cast<uintptr_t*>(m.BaseAddress), m.RegionSize / sizeof(uintptr_t), vtable, vtable2, mine);
    }
    gLastScanned = scanned;
    return hits;
}
// The former full pass blocked discovery of new small page objects
// for 10-20 seconds in the owner's T106 log. Keep that discovery fast,
// and scan larger allocations in bounded slices with a forward overlap
// for signatures/objects crossing the chunk boundary.
constexpr size_t kLargeChunk=16ull*1024*1024,kLargeBudget=64ull*1024*1024,kLargeOverlap=64ull*1024;
static_assert(kCfgEnd<kLargeOverlap&&kWeaponSize<kLargeOverlap&&kEngEnd<kLargeOverlap&&kDecalEnd<kLargeOverlap);
uintptr_t gLargeCursor=0x10000;
unsigned scanLargeSlice(bool& wrapped,size_t budget) noexcept {
    uintptr_t& cursor=gLargeCursor;
    constexpr uintptr_t end=0x7FFFFFFF0000ull;
    const uintptr_t vtable=uintptr_t(gBase+kRvaVtable),vtable2=uintptr_t(gBase+kRvaVtable2),mine=uintptr_t(&gTable[0]);
    unsigned hits=0;
    wrapped=false;
    for(unsigned queries=0;queries<4096&&budget;){
        if(cursor>=end){cursor=0x10000;wrapped=true;break;}
        MEMORY_BASIC_INFORMATION m{};
        ++queries;
        if(VirtualQuery(reinterpret_cast<void*>(cursor),&m,sizeof(m))!=sizeof(m)){cursor=0x10000;wrapped=true;break;}
        const uintptr_t base=uintptr_t(m.BaseAddress),limit=base+m.RegionSize;
        if(limit<=cursor||base>cursor){cursor=0x10000;wrapped=true;break;}
        if(m.State!=MEM_COMMIT||m.Type!=MEM_PRIVATE||!readable(m.Protect)||m.RegionSize<=kSmallRegion){
            cursor=limit;continue;
        }
        const size_t remain=size_t(limit-cursor);
        size_t core=remain<kLargeChunk?remain:kLargeChunk;
        if(core>budget)core=budget;
        const size_t tail=remain-core<kLargeOverlap?remain-core:kLargeOverlap;
        hits+=guardedScan(reinterpret_cast<uintptr_t*>(cursor),(core+tail)/sizeof(uintptr_t),vtable,vtable2,mine);
        gLastScanned+=core+tail;
        cursor+=core;budget-=core;
    }
    return hits;
}
// Pass 286 (trial 2026-12-15 19:49): this thread used ~4 min of CPU in a
// 25 min session (150-280 MB read every 250 ms). Owner: it must cost nothing.
// FC64.dll memory cannot be written (Pass 242), so the options page objects
// still have to be found by reading memory, but only when it can matter:
// - fast (as before: small regions every 250 ms, large ones 64 MB a time):
//   the first seconds, while no DLSS/DLAA frame is published (loading screens,
//   menus without a 3D picture) and for 10 s after the game's options rows
//   change (an options page was just built);
// - catch-up: once play resumes after >= 3 s without a published frame
//   (a load), one full pass over the large regions, for the config objects
//   and weapon properties the load created;
// - otherwise (play, and mode Desactive which publishes no frame): every 2 s
//   only the small regions not read before (all of them every 30 s), and a
//   16 MB/s trickle over the large regions only when a weapon row is set
//   (weapon properties also appear in play) or in mode Desactive.
// Logs `menu_scan_state` (first 60 changes) and every ~5 min
// `menu_scan_cost ms= fast= slow= idle= catchups=`.
DWORD WINAPI scanThread(void*) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_IDLE);
    Sleep(5000);
    const auto* rowCount = reinterpret_cast<const volatile uint32_t*>(gBase + kRvaRowCount);
    uint32_t lastRows = *rowCount;
    unsigned logged = 0, stateLogs = 0, fastRounds = 0, slowRounds = 0, idleRounds = 0, catchups = 0;
    ULONGLONG menuUntil = 0, lastPlay = 0, lastCost = GetTickCount64();
    bool catchUp = true, catchWrapped = false, wasPlay = false;  // startup: one full pass
    uintptr_t catchStart = gLargeCursor;
    int lastState = -1;
    double costMs = 0.;
    bool tiles[3]{};
    static const uint32_t kTilePages[3] = {0x0, 0xb, 0x1d};  // main menu PROFIL, pause, Valley of the Yetis pause
    static const char* const kTileNames[3] = {"profile", "pause", "pause_dlc"};
    for (unsigned round = 0;; ++round) {
        if (round < 3 || round % 8 == 0)
            for (int i = 0; i < 3; ++i) if (!tiles[i]) tiles[i] = guardedInsertTile(kTilePages[i], kTileNames[i]);
        const ULONGLONG now = GetTickCount64();
        const uint32_t rows = *rowCount;
        if (rows != lastRows) { lastRows = rows; menuUntil = now + 10000; }
        const bool lite = gLaunchMode == 5;
        const bool play = !lite && fc4direct::inPlay(1500);
        if (play && !wasPlay && lastPlay && now - lastPlay >= 3000 && !catchUp) {
            catchUp = true; catchWrapped = false; catchStart = gLargeCursor; ++catchups;
        }
        if (play) lastPlay = now;
        wasPlay = play;
        const bool weapons = gScanSettings.weaponFov != 0 || gScanSettings.adsSens != 0 || gScanSettings.adsZoom != 0;
        const bool fast = round < 3 || now < menuUntil || (!lite && !play);
        const bool sweep = round % 8 == 0;
        // 0 fast, 1 catch-up, 2 slow sweep, 3 idle
        const int state = fast ? 0 : catchUp ? 1 : sweep ? 2 : 3;
        const int cls = state < 2 ? state : 2;
        if (cls != lastState) {
            lastState = cls;
            if (stateLogs < 60) {
                ++stateLogs;
                logLine("menu_scan_state %s round=%u play=%d lite=%d camera=%d", cls == 0 ? "fast" : cls == 1 ? "catch_up" : "slow", round, play ? 1 : 0, lite ? 1 : 0,
                    fc4direct::cameraEverSeen() ? 1 : 0);
            }
        }
        bool full = false;
        LARGE_INTEGER a{}, b{}, f{}; QueryPerformanceCounter(&a);
        unsigned hits = 0;
        if (state == 0 || state == 1) {
            ++fastRounds;
            hits = scanSmall(state == 1);
            hits += scanLargeSlice(full, kLargeBudget);
        } else if (state == 2) {
            ++slowRounds;
            hits = scanSmall(round % 120 != 0);
            if (weapons || lite) hits += scanLargeSlice(full, 2 * kLargeChunk);
        } else ++idleRounds;
        if (catchUp && (state <= 2)) {
            if (full) catchWrapped = true;
            if (catchWrapped && gLargeCursor >= catchStart) { catchUp = false; if (stateLogs < 60) { ++stateLogs; logLine("menu_scan_catch_up_done round=%u", round); } }
        }
        QueryPerformanceCounter(&b); QueryPerformanceFrequency(&f);
        const double ms = double(b.QuadPart - a.QuadPart) * 1000.0 / double(f.QuadPart);
        costMs += ms;
        if (now - lastCost >= 300000 && logged < 200) {
            ++logged; lastCost = now;
            logLine("menu_scan_cost ms=%.0f fast=%u slow=%u idle=%u catchups=%u", costMs, fastRounds, slowRounds, idleRounds, catchups);
            costMs = 0.; fastRounds = slowRounds = idleRounds = 0;
        }
        if (hits) gPages += hits;
        {
            std::lock_guard<std::mutex> lock(gScanLock);
            gScanSettings = gPublished;
        }
        guardedApplyStream();
        if (state != 3 && (hits || round < 3 || (full && round < 180)) && logged < 120) {
            ++logged;
            logLine("menu_scan round=%u full=%d new_pages=%u pages=%u mb=%zu ms=%.1f", round, full ? 1 : 0, hits, gPages.load(),
                gLastScanned >> 20, ms);
        }
        Sleep(250);
    }
}


} // namespace

bool workFolderPath(wchar_t* path, size_t cap) noexcept {
    const char* from = "none";
    if (!workFolder(path, cap, &from)) return false;
    CreateDirectoryW(path, nullptr);
    return true;
}

namespace {
bool readSettingsBytes(const wchar_t* path, char* text, DWORD capacity, DWORD& got) noexcept {
    got = 0;
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { logLine("menu_read_failed open err=%lu", GetLastError()); return false; }
    LARGE_INTEGER size{};
    const bool ok = GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= capacity &&
        ReadFile(f, text, DWORD(size.QuadPart), &got, nullptr) && got == DWORD(size.QuadPart);
    CloseHandle(f);
    if (!ok) logLine("menu_read_failed incomplete_or_oversized");
    return ok;
}
void logPersisted(const char* phase, unsigned count, const Settings& s) noexcept {
    logLine("menu_%s keys=%u/%d density=%d world=%d blood=%d contrast=%d saturation=%d hdr=%d nr_enhanced=%d nr_motor=%d latewarp_enhanced=%d latewarp_motor=%d nr_hybrid=%d latewarp_hybrid=%d",
        phase, count, detail::kRows, s.density, s.world, s.blood, s.contrast, s.saturation, s.hdr,
        s.nrEnhanced, s.nrMotor, s.latewarpEnhanced, s.latewarpMotor, s.nrHybrid, s.latewarpHybrid);
}
}
bool loadSaved(Settings& s) noexcept {
    wchar_t path[MAX_PATH]{};
    if (!settingsPath(path, MAX_PATH)) { logLine("menu_load_failed no_folder"); return false; }
    char text[16384]; DWORD got = 0;
    if (!readSettingsBytes(path, text, DWORD(sizeof(text)), got)) return false;
    const unsigned count = detail::parseSettings(text, got, s);
    logPersisted("loaded", count, s);
    return count != 0;
}

bool save(const Settings& s) noexcept {
    static std::mutex lock;
    const std::lock_guard<std::mutex> guard(lock);
    wchar_t path[MAX_PATH]{}, temp[MAX_PATH]{};
    if (!settingsPath(path, MAX_PATH) ||
        swprintf_s(temp, L"%s.%lu.tmp", path, GetCurrentProcessId()) < 0) {
        logLine("menu_save_failed no_folder"); return false;
    }
    char text[4096];
    const size_t n = detail::formatSettings(s, text, sizeof(text));
    if (!n) { logLine("menu_save_failed format"); return false; }
    HANDLE f = CreateFileW(temp, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) { logLine("menu_save_failed create err=%lu", GetLastError()); return false; }
    DWORD w = 0;
    const BOOL ok = WriteFile(f, text, DWORD(n), &w, nullptr) && w == DWORD(n) && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) { logLine("menu_save_failed write"); DeleteFileW(temp); return false; }
    if (!MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        logLine("menu_save_failed move err=%lu", GetLastError()); DeleteFileW(temp); return false;
    }
    // A successful rename alone is not evidence that the next launch reads
    // the intended values. Reopen the real file and verify every field.
    char verify[4096]; DWORD got = 0; Settings readback{};
    if (!readSettingsBytes(path, verify, DWORD(sizeof(verify)), got) || got != n ||
        std::memcmp(text, verify, n) != 0 || detail::parseSettings(verify, got, readback) != detail::kRows ||
        !detail::sameSettings(s, readback)) {
        logLine("menu_save_failed readback"); return false;
    }
    logPersisted("saved_verified", detail::kRows, readback);
    return true;
}

void applyPresetEnvironment(int preset) noexcept {
    static const wchar_t* const names[] = {nullptr, L"K", L"L", L"M"};
    SetEnvironmentVariableW(L"FC4_DIRECT_DLAA_PRESET", preset >= 1 && preset <= 3 ? names[preset] : nullptr);
}
void applyExposureEnvironment(int exposure) noexcept {
    SetEnvironmentVariableW(L"FC4_DIRECT_DLSS_EXPOSURE", exposure == 1 ? L"auto" : nullptr);
}

// Pass 267: the HD textures choice and what fc4e_mods.ps1 last put in
// data_win32 (<work>\mods\applied.txt, first line).
void logMods(const Settings& s) noexcept {
    char applied[200] = "none";
    wchar_t path[MAX_PATH]{};
    const char* from = "none";
    if (workFolder(path, MAX_PATH, &from) && std::wcslen(path) + 24 < MAX_PATH) {
        wcscat_s(path, L"\\mods\\applied.txt");
        HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (f != INVALID_HANDLE_VALUE) {
            DWORD got = 0;
            if (ReadFile(f, applied, sizeof(applied) - 1, &got, nullptr)) {
                applied[got] = 0;
                if (char* end = std::strpbrk(applied, "\r\n")) *end = 0;
                if (!applied[0]) strcpy_s(applied, "empty");
            }
            CloseHandle(f);
        }
    }
    logLine("mods_menu hd_textures=%d lighting=%d water_color=%d mouse_fix=%d no_intro=%d sharp_sights=%d applied=%s", s.hdTextures, s.lighting, s.waterColor, s.mouseFix, s.noIntro, s.sharpSights, applied);
}

void setNrBuild(bool nr) noexcept { gNrBuild = nr; }
HRESULT install(const Settings& active, bool diagnostic) noexcept {
    static std::atomic<bool> once{false};
    if (once.exchange(true)) return S_FALSE;
    gShown = active;
    publishScanSettings(active);
    fc4direct::setNrGuardPreferences(active.nrStrength,active.nrLimit,active.nrHighlights);
    fc4direct::setNrModelPreferences(active.nrModelIntensity,active.nrModelStructure,active.nrModelTone,active.nrModelSkin);
    fc4direct::setNrPhotoPreferences(active.nrWhitePoint,active.nrDetailTransfer,active.nrColorTransfer);
    gLaunchNrPhotometric=active.nrPhotometric;gLaunchNrResolution=active.nrResolution;
    gLaunchNrModelPreset=active.nrModelPreset;gLaunchNrDeferred=active.nrDeferredPre;gLaunchNrPasses=active.nrPasses;
    gLaunchModelTuning=fc4direct::nrModelPack(active.nrModelIntensity,active.nrModelStructure,active.nrModelTone,active.nrModelSkin);
    gLaunchMode = active.mode;
    gLaunchAf = active.af;
    gLaunchMip0 = active.mip0;
    gLaunchHd = active.hdTextures;
    gLaunchRoute = active.route;
    gLaunchNr = fc4nr::methodPreference(active.mode,active.route,{active.nrEnhanced,active.nrMotor,active.nrHybrid});
    wchar_t hybridMode[16]{};
    gLaunchMenuHybrid = active.mode >= 0 && active.mode <= 4 && !diagnostic && GetEnvironmentVariableW(L"FC4_DIRECT_HYBRID",hybridMode,16)==4 && !_wcsicmp(hybridMode,L"menu");
    gLaunchDiagnostic = diagnostic;
    gLaunchLighting = active.lighting;
    gLaunchWaterColor = active.waterColor;
    gLaunchMouseFix = active.mouseFix;
    gLaunchNoIntro = active.noIntro;
    gLaunchSharpSights = active.sharpSights;
    gLaunchDx12 = active.dx12;
    { wchar_t dir[8]{}; gLaunchFrameGen = frameGenActive(active) && active.mode >= 0 && active.mode <= 4 && !diagnostic &&
        GetEnvironmentVariableW(L"FC4_DIRECT_FRAMEGEN_DIR", dir, 8) > 0; }
    fc4direct::setFrameGen(frameGenLive(active));
    fc4direct::setDisplay(active.dx12 != 0, active.hdr != 0, hdrPaperNits(active.hdrWhite));
    fc4direct::setTerrainMipBias(sharpBias(active.sharp));
    fc4direct::setPostEffects(sharpenAmount(active.sharpen), vibranceAmount(active.vibrance));
    fc4direct::setPostTargetFinal(active.postFinal != 0);
    fc4direct::setDepthOfFieldOff(active.dof != 0);
    fc4direct::setImageGrade(contrastAmount(active.contrast), saturationAmount(active.saturation), exposureEv(active.exposure));
    fc4direct::setVignetteOff(active.vignette != 0);
    fc4direct::setAimDot(aimDotSize(active.aimDot, 2160));
    fc4direct::setSparks(active.sparks ? 1.f : 0.f);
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
    if (table[kSlotBuild] != gBase + kRvaBuild || table[kSlotApply] != gBase + kRvaApply || table2[0] != gBase + 0x154ae20 ||
        table[kSlotUnregister] != gBase + kRvaUnregisterPage || table[kSlotUpdate] != gBase + kRvaUpdate ||
        table[kSlotUser] != gBase + kRvaUser || table[kSlotApply3] != gBase + kRvaApply3) {
        logLine("menu_skipped vtable_differs"); return S_FALSE;
    }
    gAssign = reinterpret_cast<AssignFn>(gBase + kRvaAssign);
    gCopy = reinterpret_cast<CopyFn>(gBase + kRvaCopy);
    gInsert = reinterpret_cast<InsertFn>(gBase + kRvaInsert);
    gFree = reinterpret_cast<FreeFn>(gBase + kRvaFree);
    gAddRow = reinterpret_cast<AddRowFn>(gBase + kRvaAddRow);
    gAssignA = reinterpret_cast<AssignAFn>(gBase + kRvaAssignA);
    gSetField = reinterpret_cast<SetFieldFn>(gBase + kRvaSetField);
    oBuild = reinterpret_cast<BuildFn>(gBase + kRvaBuild);
    oApply = reinterpret_cast<ApplyFn>(gBase + kRvaApply);
    for (uint32_t i = 0; i < kVtableSlots; ++i) gTable[i] = table[i];
    gTable[kSlotBuild] = reinterpret_cast<void*>(&hkBuild);
    gTable[kSlotApply] = reinterpret_cast<void*>(&hkApply);
    gRegister = reinterpret_cast<RegisterFn>(gBase + kRvaRegister);
    gUnregister = reinterpret_cast<RegisterFn>(gBase + kRvaUnregister);
    oUnregisterPage = reinterpret_cast<PageFn>(gBase + kRvaUnregisterPage);
    oUpdate = reinterpret_cast<PageFn>(gBase + kRvaUpdate);
    gSaveAction = reinterpret_cast<PageFn>(gBase + kRvaSaveAction);
    oUser = reinterpret_cast<BuildFn>(gBase + kRvaUser);
    gUserHandler = reinterpret_cast<HandlerFn>(gBase + kRvaUserHandler);
    oApply3 = reinterpret_cast<Apply3Fn>(gBase + kRvaApply3);
    gTable[kSlotUnregister] = reinterpret_cast<void*>(&hkUnregisterPage);
    gTable[kSlotUpdate] = reinterpret_cast<void*>(&hkUpdate);
    gTable[kSlotUser] = reinterpret_cast<void*>(&hkUser);
    gTable[kSlotApply3] = reinterpret_cast<void*>(&hkApply3);
    {   // render config: vtable slot 0 and the texture resolution config's GetClass (0x129420)
        const auto* cfg = reinterpret_cast<void* const*>(gBase + kRvaConfigVtable);
        const auto* tex = reinterpret_cast<void* const*>(gBase + kRvaTexResVtable);
        const auto* terrain = reinterpret_cast<void* const*>(gBase + kRvaTerrainVtable);
        gStreamOk = cfg[0] == gBase + 0x14ac70 && tex[3] == gBase + 0x129420 && terrain[3] == gBase + 0x130e30;
        if (!gStreamOk) logLine("stream_skipped vtable_differs");
    }
    if (gStreamOk) {
        const auto* karma = reinterpret_cast<void* const*>(gBase + kRvaKarmaVtable);
        const auto* karmaBase = reinterpret_cast<void* const*>(gBase + kRvaKarmaVtableBase);
        const auto inImage = [](const void* f) { return f >= gBase && f < gBase + kImageSize; };
        if (inImage(karma[9]) && inImage(karmaBase[9])) {
            oKarmaShow = reinterpret_cast<KarmaShowFn>(gBase + kRvaKarmaShow);
            gKarmaType = reinterpret_cast<KarmaTypeFn>(gBase + kRvaKarmaType);
            gKarmaLookup = reinterpret_cast<KarmaLookupFn>(gBase + kRvaKarmaLookup);
            // The four functions the guard relies on, byte for byte as in the owner's build.
            static const unsigned char kShow[] = {0x44, 0x89, 0x4c, 0x24, 0x20, 0x44, 0x89, 0x44, 0x24, 0x18, 0x48, 0x89, 0x54, 0x24, 0x10, 0x55};
            static const unsigned char kType[] = {0x48, 0x83, 0xec, 0x28, 0x48, 0x83, 0x3d, 0x84, 0xaf, 0x03, 0x02, 0x00, 0x0f, 0x85, 0x81, 0x00};
            static const unsigned char kLookup[] = {0x48, 0x89, 0x5c, 0x24, 0x18, 0x56, 0x48, 0x83, 0xec, 0x20, 0xf7, 0x41, 0x60, 0x00, 0x00, 0x10};
            static const unsigned char kLoop[] = {0xff, 0x87, 0x54, 0x01, 0x00, 0x00, 0x8b, 0x97, 0x54, 0x01, 0x00, 0x00, 0x29, 0x87, 0x44, 0x01};
            static const unsigned char kStep[] = {0x4c, 0x8b, 0x41, 0x30, 0x33, 0xc0, 0x41, 0x3b, 0x90, 0xb0, 0x00, 0x00, 0x00, 0x73, 0x2c, 0x85};
            const bool same = std::memcmp(gBase + kRvaKarmaShow, kShow, 16) == 0 && std::memcmp(gBase + kRvaKarmaType, kType, 16) == 0 &&
                std::memcmp(gBase + kRvaKarmaLookup, kLookup, 16) == 0 && std::memcmp(gBase + 0x12c2bd2, kLoop, 16) == 0 &&
                std::memcmp(gBase + 0x144ced0, kStep, 16) == 0;
            gKarmaHook = same && buildKarmaTable(gKarmaTables[0], karma, kKarmaMaxSlots) && buildKarmaTable(gKarmaTables[1], karmaBase, kKarmaBaseSlots);
            logLine("karma_guard_ready hook=%d", gKarmaHook ? 1 : 0);
            if (HANDLE w = CreateThread(nullptr, 0, &watchThread, nullptr, 0, nullptr)) CloseHandle(w);
        } else logLine("karma_meter_skipped vtable_differs");
    }
    HANDLE t = CreateThread(nullptr, 0, &scanThread, nullptr, 0, nullptr);
    if (!t) { logLine("menu_skipped thread"); return E_FAIL; }
    CloseHandle(t);
    logLine("menu_installed mode=%d preset=%d reflex=%d counter=%d af=%d stream=%d mip0=%d detail=%d sharp=%d lod=%d vegetation=%d shadows=%d sharpen=%d vibrance=%d fov=%d a2c=%d dof=%d post_final=%d density=%d world=%d blood=%d hd_textures=%d weapon_fov=%d ads_sens=%d ads_zoom=%d water=%d dx12=%d hdr=%d hdr_white=%d dlss_route=%d contrast=%d saturation=%d exposure=%d vignette=%d lighting=%d water_color=%d", active.mode,
        active.preset, active.reflex, active.counter, active.af, active.stream, active.mip0, active.detail, active.sharp, active.lod, active.vegetation,
        active.shadows, active.sharpen, active.vibrance, active.fov, active.a2c, active.dof, active.postFinal, active.density, active.world, active.blood, active.hdTextures, active.weaponFov, active.adsSens, active.adsZoom, active.water, active.dx12, active.hdr, active.hdrWhite, active.route, active.contrast, active.saturation, active.exposure, active.vignette, active.lighting, active.waterColor);
    logMods(active);
    return S_OK;
}

#endif
} // namespace fc4menu
