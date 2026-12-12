#pragma once
// Far Cry Enhanced settings rows in the game's own Options > Graphics page
// (main menu and pause menu share the same page code in FC64.dll).
//
// Rows are added with the game's own row builder, right after the page's own
// rows, and the game's own selector widgets show them. Their values come back
// through the page's SetOptions callback, where they are taken out of the
// payload before the game sees it. Every address below belongs to the one
// FC64.dll build accepted by game_build_guard.hpp; the bytes at each address
// are compared with that build before anything is hooked.
#include <cstdint>
#include <windows.h>

namespace fc4menu {

struct Settings {
    int mode{0};     // 0 DLAA, 1 Quality, 2 Balanced, 3 Performance, 4 Ultra Performance (next launch)
    int preset{0};   // 0 Auto (K, L in Ultra Performance), 1 K, 2 L, 3 M (live)
    int reflex{0};   // 0 off, 1 on, 2 on + boost (live)
    int counter{3};  // 0 off, 1 FPS, 2 latency, 3 FPS + latency (live)
};

// fc4-enhanced-menu.ini next to the proxy DLL. False: no file or no valid key.
bool loadSaved(Settings& inOut) noexcept;
bool save(const Settings&) noexcept;
// FC4_DIRECT_DLAA_PRESET for the NGX backend (Auto clears it).
void applyPresetEnvironment(int preset) noexcept;

// Hooks the Options page. `active` = settings the runtime started with.
// S_FALSE: unknown FC64.dll bytes, nothing hooked.
HRESULT install(const Settings& active) noexcept;

// Pure helpers, shared with the portable test.
namespace detail {
constexpr uint32_t kFirstIndex = 0x7E01; // far above the page's own rows (0x22..0x48)
constexpr int kRows = 4;
// Splits "i;v,i;v,..." into the game's entries (kept, same order) and ours.
// Returns the number of our entries written to `values` (row 0..3 -> value, -1 untouched).
int filterPayload(const wchar_t* payload, wchar_t* kept, size_t keptCap, int values[kRows]) noexcept;
bool ourIndex(const wchar_t* text, int* row) noexcept;
} // namespace detail

} // namespace fc4menu
