#pragma once
// Far Cry Enhanced settings rows in the game's own Options > Graphics page
// (main menu and pause menu share the same page code in FC64.dll).
//
// Rows are added with the game's own row builder, right after the page's own
// rows, and the game's own selector widgets show them. Their values come back
// through the page's per-entry apply, where ours are kept from the game.
// FC64.dll is never written: the page objects get a private vtable copy.
// Every address belongs to the one FC64.dll build accepted by
// game_build_guard.hpp; the bytes used are compared with that build first.
#include <cstdint>
#include <cstddef>
#ifdef _WIN32
#include <windows.h>
#endif

namespace fc4menu {

struct Settings {
    int mode{0};     // 0 DLAA, 1 Quality, 2 Balanced, 3 Performance, 4 Ultra Performance, 5 off: game rendering untouched (next launch)
    int preset{0};   // 0 Auto (K, L in Ultra Performance), 1 K, 2 L, 3 M (live)
    int reflex{0};   // 0 off, 1 on, 2 on + boost (live)
    int counter{3};  // 0 off, 1 FPS, 2 latency, 3 FPS + latency (live)
    int af{0};       // 0 game, 1 16x anisotropic filtering (next launch; ChatGPT's AF16 rule)
    int stream{0};   // ground/road virtual texture budget per frame: 0 game (2 ms), 1 6 ms, 2 12 ms (live)
    int mip0{0};     // 0 game, 1 AlwaysMip0Loading: full-resolution texture files always loaded (textures loaded afterwards)
    int detail{0};   // terrain detail texture distances: 0 game (200 m), 1 x2, 2 x3 (live)
    int sharp{0};    // Pass 255: ground/road virtual texture mip bias: 0 game, 1 -1 level, 2 -2 levels (live)
    int lod{0};      // Pass 258: object detail distance: 0 game, 1 high, 2 extended (live)
    int vegetation{0}; // Pass 258: trees and vegetation detail distance: 0 game, 1 high, 2 ultra (live)
    int shadows{0};  // Pass 258: sun shadow distance: 0 game, 1 high, 2 extended (live)
    int sharpen{0};  // Pass 259: our sharpening after DLSS/DLAA: 0 off, 1 light, 2 strong (live)
    int vibrance{0}; // Pass 259: our vibrance after DLSS/DLAA: 0 off, 1 light, 2 strong (live)
    int a2c{0};      // Pass 260: alpha to coverage (foliage edges): 0 game, 1 level 2 (written live, may need a reload)
    int fov{0};      // Pass 262: horizontal field of view: 0 game, 1 90, 2 100, 3 110, 4 120 degrees (live)
    int dof{0};      // Pass 262: depth of field blur: 0 game, 1 off (live, DLAA/DLSS modes)
    int postFinal{0}; // Pass 262: sharpen/vibrance on: 0 the DLSS/DLAA output (no interface), 1 the final image (live; always 1 in mode Off)
    int density{0};  // Pass 264: vegetation density per zone type: 0 game, 1 x1.5, 2 x2 (areas loaded afterwards)
    int world{0};    // Pass 264: world loading rings (characters, landmarks, terrain): 0 game, 1 x1.5, 2 x2 (live)
    int blood{0};    // Pass 264: blood decals on surfaces: 0 game, 1 size x1.5 lasting x2, 2 size x2 lasting x3 (new decals)
    int weaponFov{0}; // Pass 268: weapon (viewmodel) field of view: 0 game, 1..5 = 70/80/90/100/110 degrees (live)
    int adsSens{0};  // Pass 268: mouse sensitivity while aiming: 0 game, 1..5 = x0.5/x0.75/x1.25/x1.5/x2 (live)
    int adsZoom{0};  // Pass 268: zoom while aiming (sights and scopes): 0 game, 1..3 = x1.25/x1.5/x2 (live)
    int water{0};    // Pass 268: water reflection resolution: 0 game, 1 x2 (when the game recreates its reflection target)
    int route{0};      // Pass 271: DLSS method: 0 Enhanced (render-scale textures, effects at display size), 1 Moteur: the engine's own SubResolution (next launch)
    int hdTextures{0}; // Pass 267: HD textures and tree models from the owner's Improved Graphics zip: 0 game, 1 on (next launch, fc4e_mods.ps1)
    int dx12{0};     // Pass 269: our Direct3D 12 presentation (needed by HDR): 0 off, 1 on (next launch)
    int hdr{0};      // Pass 269: HDR output on the Direct3D 12 presentation (Windows HDR on): 0 off, 1 on (live)
    int hdrWhite{0}; // Pass 269: HDR paper white: 0 Windows "SDR content brightness", 1..5 = 100/150/200/250/300 nits, 6 = 400 nits (live)
    int contrast{0};   // Pass 272: our contrast: 0 game, 1 light, 2 strong, 3 reduced (live)
    int saturation{0}; // Pass 272: our saturation: 0 game, 1 light, 2 strong, 3 reduced (live)
    int exposure{0};   // Pass 272: our exposure: 0 game, 1..4 = -0.5/-0.25/+0.25/+0.5 EV (live)
    int vignette{0};   // Pass 272: darker corners of the game's picture: 0 game, 1 off (live, DLAA/DLSS)
    int lighting{0};   // Pass 273: E3 2014 lighting package of the owner's Golden Path file: 0 game, 1 on (next launch, fc4e_mods.ps1)
    int nrEnhanced{0}; // requested only: 0 off, 1 pre-SR, 2 post-SR
    int nrMotor{0};    // independent preference, no automatic route fallback
    int latewarpEnhanced{0}; // Reflex 2 Frame Warp preference, not Reflex LowLatency/Boost
    int latewarpMotor{0};    // independent, default off
    int nrHybrid{0}; // independent third method: off, pre, post
    int latewarpHybrid{0}; // independent Frame Warp preference
    int nrStrength{4}; // 0/25/50/75/100 percent, 5 = A/B comparison (Pass 282), live
    int nrLimit{6}; // 5/10/20/40/60/80/100 percent RGB edit bound, live
    int nrHighlights{2}; // strong / standard / light / none (Pass 281), live
    int nrPhotometric{0}; // Pass 281: 0 auto (sRGB proxy on HDR scenes), 1 classic forced, restart
    int nrModelIntensity{4}; // 0..100%, live in photometric mode
    int nrModelStructure{2};
    int nrModelTone{3};
    int nrModelSkin{0}; // auto, then 0..100%
    int nrWhitePoint{1}; // fixed 1, auto, fixed .5 / 2 / 4
    int nrDetailTransfer{4}; // luminance contribution 0..100%
    int nrColorTransfer{4}; // chroma contribution 0..100%
    int nrResolution{1}; // 0 placement native, 1 render extent on photometric Post-SR
    int nrModelPreset{0}; // Auto, Original, Optimized FP8 (request)
    int nrDeferredPre{0}; // keep original SR input, apply NR residual after SR
    int nrPasses{0}; // one or two independent model instances
    int waterColor{0}; // Pass 273: vibrant water package of the owner's Golden Path file: 0 game, 1 on (next launch, fc4e_mods.ps1)
    int aimDot{0};     // Pass 279: dot drawn by the mod at the screen centre in play: 0 off, 1 fine, 2 medium (live, all modes since Pass 283)
    int sparks{0};      // Pass 283: small bright particles (sparks, embers) kept bright after DLSS: 0 off, 1 on (live, Enhanced/DLAA)
    int mouseFix{0};   // Pass 285: Mouse Fix package of the owner's Golden Path file (input action map): 0 game, 1 on (next launch, fc4e_mods.ps1)
    int noIntro{0};    // Pass 287: No Startup Videos package (logo videos replaced by an empty one): 0 game, 1 on (next launch, fc4e_mods.ps1)
    int sharpSights{0}; // Pass 287: Ceano's Sharper Vanilla Sights package (5 sight textures): 0 game, 1 on (next launch, fc4e_mods.ps1)
    int frameGen{0};    // Pass 293: DLSS Frame Generation: 0 off, 1 x2, 2 x3, 3 x4 (loads at launch, then live; Enhanced/DLAA, DX12 SDR)
    int dlssExposure{0}; // Pass 283: exposure given to DLSS: 0 the game's (1.0, the scene is already exposed for the tone curve), 1 DLSS auto (live, feature recreated)
};

#ifdef _WIN32
// %LOCALAPPDATA%\FarCry4Enhanced\fc4-enhanced-menu.ini. False: no file or no valid key.
bool loadSaved(Settings& inOut) noexcept;
bool save(const Settings&) noexcept;
// Pass 267: <LocalAppData>\FarCry4Enhanced (created if missing), the same
// folder as the settings file. False: no usable folder.
bool workFolderPath(wchar_t* path, size_t cap) noexcept;
// FC4_DIRECT_DLAA_PRESET for the NGX backend (Auto clears it).
void applyPresetEnvironment(int preset) noexcept;
// Pass 283: FC4_DIRECT_DLSS_EXPOSURE for the NGX backend ("auto", or unset = the game's 1.0).
void applyExposureEnvironment(int exposure) noexcept;

// Starts the page watcher (background thread). `active` = settings the runtime started with.
// S_FALSE: unknown FC64.dll bytes, nothing done.
HRESULT install(const Settings& active, bool diagnostic = false) noexcept;
// Pass 282: the proxy says whether it was built with the NR (hybrid) backend.
void setNrBuild(bool nr) noexcept;

#endif

// Pure helpers, shared with the portable test.
namespace detail {
constexpr uint32_t kFirstIndex = 0x7E01; // far above the page's own rows (0x22..0x48)
constexpr int kRows = 64;
// Row 0..59 of an entry index, false for the game's own entries.
bool ourRow(uint32_t index, int* row) noexcept;
// Settings with row = value; out-of-range values leave them unchanged.
Settings withValue(Settings s, int row, int value) noexcept;
bool sameSettings(const Settings& a, const Settings& b) noexcept;
unsigned parseSettings(const char* data, size_t length, Settings& out) noexcept;
size_t formatSettings(const Settings& s, char* text, size_t capacity) noexcept;
// Seconds per frame the engine may spend painting virtual texture pages (0: keep the game's).
float streamBudget(int stream) noexcept;
// Factor applied to the game's terrain detail distances.
int detailScale(int detail) noexcept;
// Mip levels added to the game's ground/road virtual texture bias (0: keep the game's).
float sharpBias(int sharp) noexcept;
// Pass 258: which group a render config field belongs to, and the factor our
// value gives the game's own for a row value (1: keep the game's).
enum class Group { Lod, Vegetation, Shadows };
float groupFactor(Group g, int value, int field) noexcept;
// Pass 262: the row's horizontal angle (0: the game's) and the vertical angle of a horizontal one.
float horizontalFovDegrees(int fov) noexcept;
float verticalFromHorizontal(float horizontal, float aspect) noexcept;
// Pass 259: strength given to the runtime's post pass (0: off).
float sharpenAmount(int sharpen) noexcept;
// Pass 264: factor of the vegetation density and world ring rows (1 = game's).
float densityFactor(int density) noexcept;
float worldFactor(int world) noexcept;
float bloodSize(int blood) noexcept;
float bloodLife(int blood) noexcept;
float vibranceAmount(int vibrance) noexcept;
// Pass 272: grade rows: contrast / saturation amount (0 = game's) and exposure in EV.
float contrastAmount(int contrast) noexcept;
float saturationAmount(int saturation) noexcept;
float exposureEv(int exposure) noexcept;
// Pass 268: weapon rows. Weapon near FOV in degrees (0: the game's), factor on the
// aiming mouse sensitivity, magnification on the aiming FOV, and the aiming FOV
// (degrees) giving that magnification over the game's.
float weaponFovDegrees(int weaponFov) noexcept;
float adsSensFactor(int adsSens) noexcept;
float adsZoomFactor(int adsZoom) noexcept;
float zoomedFov(float gameDegrees, float zoom) noexcept;
int waterScale(int water) noexcept;
// Pass 269: paper white of the HDR row in nits (0: Windows SDR white).
float hdrPaperNits(int hdrWhite) noexcept;
// Pass 279: why a row cannot be used with the other current settings (shown
// locked in the menu, its value kept), or nullptr when it can. nrBuild: the
// proxy was compiled with the experimental NR (hybrid) backend.
const wchar_t* lockReason(const Settings& s, int row, bool nrBuild) noexcept;
// Pass 293: row 63 asks for frame generation and nothing locks it.
bool frameGenActive(const Settings& s) noexcept;
// Pass 279: side of the aim dot in back buffer pixels (0: none) for a height.
unsigned aimDotSize(int aimDot, unsigned height) noexcept;
} // namespace detail

} // namespace fc4menu
