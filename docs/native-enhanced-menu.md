## Pass 248: Apply key on the Enhanced page, restart outside Ubisoft's job

Sur gpt-test, [T96](evidence/t96-coherence.md) conserve les sélecteurs Reflex classique et compteur quand DLSS est désactivé. Aucun appel NGX en mode natif. Les descriptions historiques de la passe 262 sont antérieures à ce changement.

4678e8c trial: tile, page, saves and `menu_restart now` all worked, but the Apply key did
nothing (page mode 3) and the game was not started again. The Enhanced page now uses page mode
4 (Graphics: entries reach slot 0x100, hkApply). The restart helper is started through WMI
(`Win32_Process.Create`) by a first hidden PowerShell, so it is not in the game's job and
survives the game; it logs `menu_restart_helper waiting|launched|failed` in the trial log.

## Pass 247: Enhanced tile and restart prompt

- Tile next to "Crédits" (main menu PROFIL page id 0, pause pages 0xb and 0x1d): one item of
  type 0 appended in place to the game's in-memory menu definitions (registry 0x2e44cb0; only
  when the section has spare capacity). Label: game text 0x541b2 (the "advanced settings"
  button text, since a tile name must be a game text), icon of the Video tile. Its event
  `OnRequestGameplayOptions` has no game handler: the page's update slot (0x28) registers one
  on the UI thread (0x761ef0), removed by the page's unregister slot (0x20, 0x759fd0). It runs
  the user options handler 0xf9a770 with a flag so slot 0xB0 builds only the Enhanced rows
  (page mode 3, applied by slot 0xF8). Logs: `menu_tile_added`, `menu_tile_registered`,
  `menu_tile_opened`, `menu_tile_rows`.
- Changing the DLSS mode asks "Relancer Far Cry 4 maintenant ?". Oui: a hidden PowerShell waits
  for the game to end and starts FarCry4.exe again; the game ends at once. `run_direct_dlaa.ps1`
  now waits 60 s without the game before rolling back, so the restart keeps the mod. Logs:
  `menu_restart now|declined|failed`.

## Pass 245: faster page discovery, settings folder fallback

c526289 trial: each options page sat in a fresh 64-192 KB private region, so rescanning the
regions of earlier finds never helped and pages were found by the 15 s full scan only (rows
missing in the main menu). Regions up to 1 MB are now scanned every 250 ms (`menu_scan ... mb=`
gives the size scanned). `saved=0` with no file error meant the game process had no usable
LOCALAPPDATA: the folder now falls back to USERPROFILE\AppData\Local and to the log path;
`menu_settings_path from=... path=...` logs the choice.

## Pass 244: rows on every menu opening, settings saved

The 6d46da6 trial showed the game creates a new options page object each time the menu opens
(found 20-40 s apart), so rows vanished and changes went to the unswapped object; and the
settings file next to d3d11.dll could not be written (`saved=0`). Now the regions where pages
were found are rescanned every 250 ms (whole address space every 15 s, 1-3 s of idle CPU),
`menu_page at=... region=...` logs each find, and the file lives in
`%LOCALAPPDATA%\FarCry4Enhanced\fc4-enhanced-menu.ini` (`menu_save_failed ... err=` on failure).

## Pass 243: mode "Désactivé"

The DLSS mode row gains a sixth choice, "Désactivé (jeu d'origine)" (`dlss_mode=5` in
`fc4-enhanced-menu.ini`). At the next launch the proxy then installs no DLAA/DLSS runtime
(no upscaling, counter or Reflex: the game renders as shipped) and only installs the menu,
so the player can pick DLAA or a DLSS mode again. Log: `proxy_menu_off`.

# Pass 242 (2026-12-12): no code patch in FC64.dll

The Pass 241 trial logged `menu_skipped enable`: MinHook could not make FC64.dll
code writable (the game's protection), so nothing was hooked. Pass 242 writes
no FC64.dll memory at all. A background thread (idle priority, every 3 s until
found, then every 20 s) scans the process's private read-write memory for
options page objects (first word = vtable 0x28b4ea0 and word +0x128 = 0x28b4e98)
and swaps their vtable pointer for a private copy with two slots replaced:
0xC0 (Graphics builder 0x1553550: our rows after the game's) and 0x100 (apply
one Graphics entry 0x1540ba0: our indexes are applied by the mod and never
reach the game). The SetOptions payload filter is gone (not needed).
Logs: menu_installed, menu_scan (pages found, scan time), menu_rows_added, menu_apply.

# Pass 241 (2026-12-12): first live rows in Options > Graphics

The native entry point is found. Decoding FC64.dll from the owner's memory dump
(guarded build) showed the options page class (vtable RVA 0x28b4ea0, also
used by the pause menu: both callback registrars 0xfe6780 and 0xfe6cf0 bind
the same functions). OnRequestGraphicsOptions calls vtable slot 0xC0
(RVA 0x1553550), which builds the rows with the game's row builders
(0x13df890 = selector row: name, description, index, current value, values)
into a global list that the callback then publishes as "DataOptions". The
page's save action is "SetOptions" (native SetSaveAction at 0xfc58db); its
callback (0xfb9e10) gets "index;value,index;value,...".

direct-dlaa/enhanced_menu.cpp hooks these four functions (bytes compared with
the dump first, image size checked, nothing hooked otherwise) and appends four
selector rows after the game's graphics rows, indexes 0x7E01-0x7E04: DLSS
mode, DLSS preset, NVIDIA Reflex, counter. Their entries are removed from the
SetOptions payload before the game sees it, then applied: Reflex level,
counter mode (off / FPS / latency / FPS + latency) and preset (NGX feature
re-created at the next Present) are live; the DLSS mode is saved for the next
launch (textures are shrunk at creation). Choices are saved in
fc4-enhanced-menu.ini next to d3d11.dll and replace the launcher's options.

Pass 250 adds a fifth row, 0x7E05 "Enhanced : filtrage anisotrope" (Jeu
d'origine / 16x, ini key `af16`, launcher `-AF16`), applied at the next launch
with the same restart prompt as the DLSS mode. The rule comes from ChatGPT's
E01 AF16 work on branch chatgpt/enhanced-features (direct-dlaa/af16_scope.hpp,
kept as written there): only ordinary anisotropic samplers with wrap/mirror
U/V and 1..15x get 16x, nothing else of the descriptor changes. main applies
it once, when the game creates the sampler (hkCreateSamplerState, together
with the DLSS mip bias), instead of per draw: no per-frame cost. Logs:
`proxy_af16`, `af16_sampler n= game_aniso=`. No effect in mode "Désactivé"
(runtime not installed).

Pass 253 adds two rows for texture streaming (owner: road textures appear
late in a fast vehicle). Both write into the game's render config objects
(vtable 0x26d0190, recognised with the texture resolution config embedded at
+0x670, vtable 0x26cfb00), found by the menu's memory scans; the game's own
values are kept and put back on "Jeu d'origine". Works in every DLSS mode,
"Désactivé" included.
- 0x7E06 "Enhanced : affichage du sol et des routes" (ini `stream`, live):
  VirtualTextureRenderingTimeThreshold at +0x1b8, the time per frame the
  engine may spend painting terrain virtual texture pages (roads are decals
  painted into them). Game 2 ms; Rapide 6 ms, Très rapide 12 ms. Read every
  frame at 0x41db63 (stops after the budget once 6 pages are done, at most
  128 pages a frame). Setting the attribute in GamerProfile.xml did nothing
  (the profile reader ignores it; 2026-12-13 trial).
- 0x7E07 "Enhanced : textures pleine résolution" (ini `mip0`): the active
  TextureResolution AlwaysMip0Loading (+0x670 +0x14), ChatGPT's
  `--detail-mip0` choice without rebuilding patch.dat. Read when textures
  load, so the restart prompt is offered.
Field offsets come from the engine's own descriptors (0xd03e0, id >> 6).
667d934 trial: the GamerProfile attribute was in fact read (game budget 6 ms
at start), and neither 6 nor 12 ms changed the road: the budget is not the
cause. Pass 254 adds 0x7E08 "Enhanced : détails du sol au loin" (ini
`detail`, live): the terrain config embedded at +0x7b0 (vtable 0x26d0070,
class 0x2d194a0) holds TerrainDetailViewDistance +0x24 and
TerrainDetailBlendViewDistance +0x28 (game 200 m) and VistaTransitionStart
+0x7c (165 m, terrain -> distant "vista" look); the row multiplies the three
by 2 or 3 (ChatGPT's terrain-detail choice was 200 -> 400).

Pass 254 also arms DLAA/DLSS with any game setting: after 120 frames with
the motion pass but no hash-listed anchor (LightingQuality ultrahigh draws
other shader variants: 667d934 trial never armed), the anchor is the first
draw after the motion pass reading a full-extent RGBA16 scene texture at t0
(log `anchor_structural`, then `anchor_adopted`).
Logs: `stream_config at= game_budget_ms= game_mip0=`, `stream_apply`,
`stream_skipped`, `stream_config_gone`.

d585f98 trial: 600 m detail distance, 12 ms budget and mip0 all applied, road
unchanged (owner keeps the three rows). Pass 255 adds 0x7E09 "Enhanced :
netteté du sol et des routes" (ini `sharp`, live: 0 game, 1 = -1 mip level,
2 = -2). Terrain pixel shaders read `_VTextureMipBias`
(CTerrainSectorVTextureParameterProvider, with PageTableTexture and
PageIDOutputTexture), the level picked in the virtual texture where roads are
painted as decals. FC4 shaders keep their RDEF reflection chunk
(direct-dlaa/dxbc_rdef.hpp reads slot/offset/size at CreatePixelShader; checked
on 711 shaders of the dump). The runtime remembers the buffers bound at that
slot during terrain draws and adds the bias when the game fills them (Map
WRITE_DISCARD/Unmap or full UpdateSubresource); a buffer seen with two offsets
or a value outside +-8 is left alone. Logs: `vt_shader`, `vt_buffer`,
`vt_buffer_mixed`, `vt_bias_patch game= new= next=`, `vt_bias` summary every
~20 s.

780da92 trial: 13 terrain shaders found (slots 3/4/6, offset 16, cbuffer 32 B)
but `draws=0`: only ~90-100 draws per frame reach the immediate context; the
terrain is recorded on deferred contexts by worker threads, which the
render-thread filter skipped. Pass 256: the last pixel shader is kept per
thread, buffers go into a lock-free table, Map/Unmap/UpdateSubresource patch
on every context and thread; CreateDeferredContext (device slot 27) compares
the deferred methods with the immediate ones and hooks them separately if they
differ (`vt_deferred_context same_methods=`, `vt_deferred_hooks`,
`vt_context deferred`). Summary: `vt_bias ... draws_immediate= draws_deferred=
contexts=`.

ad432b6 trials: terrain VT draws are on the immediate context after all (later
areas: ~170 draws/frame, 3 buffers, bias applied once per frame); road still
unchanged, road work stopped by the owner. Owner then saw new shimmer on
leaves and distant landscape with every setting, original profile included.
Log: the anchor was never the listed one; `anchor_structural` fired in the
main menu (no listed anchor there), 1f572a8b (first scene reader after the
motion pass) became a known adopted anchor and then fired before the listed
anchor/compose in every game frame, so the passes in between ran after DLAA
on jittered inputs. Pass 257: any listed anchor/compose draw in a frame resets
`noHashFrames` (even after an adopted anchor fired), and adoption (Pass 252
and 254) needs a previous frame with no listed anchor at all. Log
`anchor_hash_resumed after=`.

# Required final UI: native Options > Enhanced
The user explicitly requires the original game settings screen (both main menu and pause menu), not an F8 overlay, external launcher, config-only controls or a mockup. Original FEU front-end assets and AVM1 callback structure have been recovered in prior sessions; see the evidence sections below. The actual native host receiver and registration ABI remain unverified. Do not repeat the original FEU handoffs or the complete on-disk anchor scan. Do not guess a GFx address, ActionScript class, menu identifier or callable engine setter. Public Dunia modding documentation identifies unpacked gfx assets and unpacking FAT archives, but not a verified FC4 Options injection path. FC4Hook F8 remains separate and is not acceptance of this requirement.
## Backend status
- FPS top-left: observed in game; diagnostic launch toggle works.
- FOV factor and existing Ultra/lighting/alpha-to-coverage/texture/mip fields: actual profile transaction implemented in settings/apply_profile.py, requiring game closed and restart. Original SHA backup. Rejects unrelated/pending settings; restoration refuses newer changes. Engine acceptance beyond native limits still unverified.
- Spatial publication: actual optional SDR path v0.48, WARP coverage, game test pending. Not DLSS.
- DLSS/DLAA: controlled-host adapter, not live engine integration. v0.47 matrix prefix implausible, jitter zero, no registered camera VS. Need original shader bytecode and verified convention; do not tag BGRA8 final composite as HDR or mask as scene.
- Reflex: no verified markers, not active. HDR: controlled path only, not game.
- ADS and weapon FOV: no verified field or binding; no live writes.
- Archive modules: local rebuild, not live toggles.
Native menu will require a versioned mapping for menu construction, input/focus/close, value read/set, persistence, immediate vs restart, capability gating and revert; acceptance requires actual runtime effects, no silently inert controls.
## Source collection (no game launch)
Use the user's own already unpacked game folders from a trusted Dunia unpacker. Run from kit:
    python native_source_inventory.py --unpacked "path to unpacked game data" --output native-source-inventory.zip --include-files
Without --include-files only relative paths, hashes and categories are collected. With it, bounded candidate original UI/weapon source files are included in a local ZIP; review before sharing. No user profile, saves, executables or game modification. Filename/keyword heuristics can miss hashed or stripped sources. Also obtain the original shadersobj.fat/.dat pair (or exact selected DXBCs with matching hashes) separately for shader semantics. Do not commit or redistribute proprietary game assets. Old uploads no longer accessible. No repeated gameplay diagnostics requested for source collection.

## Performance overlay — final requirement
Native Options > Enhanced, upper left: Off / FPS only / FPS + measured PC latency. The legacy diagnostic `on` is explicitly FPS + Present-derived frame time (1000/FPS), not latency. Retain as a separate diagnostic option for backwards compatibility. `fps` and `--fps-only` select the implemented FPS-only backend; `fps_latency` records the requested final mode but falls back to FPS only until validated Reflex/PCL measurements are available. Do not synthesize latency from frame time. If a valid latency sample becomes unavailable, suppress it (never report 0 ms). Native menu binding and true latency backend remain pending; no new hardware test requested.

## FEU source recovery — 2026-12-03
The saved UI audit counted 290 common and 143 patch resources with magic
55454608 (UEF version 8); the old scanner only recognized FWS/GFX/CWS/CFX.
Community documentation for Dunia FEU describes an uncompressed SWF with
the three-byte signature replaced. This is a lead, not a verified FC4 movie
parse: the original volumes were located in Library, but the container
became inaccessible after materialization. No new original movie was parsed.

The public Open-Source-Modding/FarCry4-File-Lists common.filelist
(blob cbf247be8873a18ae2ae6f771026c5ba1190ab48) and patch.filelist
(blob c9f890121553d189a3664e74e0867f7ca2b0f842) name actual menu assets.
CRC-64/ISO (reflected polynomial, zero initial and final XOR) agrees exactly
with saved audit keys for inputactionmapcommon.xml, inputactionmapsingle.xml,
defaultgameconfig.xml, profilespecificdefaultgameconfig.xml, and three
weapon/icon FEUs. See Gibbed.Dunia NameHasher64/CRC64 for reference.
New targeted reader `audit/feu_menu_sources.py` reads only 11 named keys
from common/patch FAT2 v9, keeps both variants, validates sizes/offsets,
supports raw or installed system liblzo2, validates UEF/FWS v8 and bounded
SWF tag structure, reports action-tag string candidates and optionally
exports normalized SWF for private JPEXS decompilation. It does not execute
movies, patch archives or infer native signatures. Existing unpacked
inventory now includes .feu. Synthetic tests are wired into existing gate.

    python audit/feu_menu_sources.py "/path/to/data_win32" --output menu-evidence.json --export-dir private-swf
    python audit/feu_menu_sources.py "/path/to/unpacked" --unpacked --output menu-evidence.json --export-dir private-swf

Only use locally owned original data; output may contain proprietary strings
and must not be committed. Next: inspect the selected actual FEUs and
decompile their AS2 code; determine shared options registration, navigation
and dispatch signatures from real code. Do not call guessed callbacks or
claim that the native Enhanced menu exists. No gameplay test required.
References: https://github.com/Open-Source-Modding/FarCry4-File-Lists ;
https://github.com/gibbed/Gibbed.Dunia ; https://universalmodder.app/games/far-cry-6 .

## Live FPS backend (controlled host)
FC4Enhanced.dll now exports `FC4RequestFpsOverlayMode` and
`FC4ReadFpsOverlayState`. Accepted requests require active hooks and a
Present observer. Values 0 Off, 1 FPS only, 2 legacy diagnostic frame time
(not PC latency). UI thread changes only the atomic preference; the selected
render thread applies it on the next eligible legacy Present, resets timing
on a mode transition, and leaves other chains/test Presents alone. Requested
mode and last processed mode/result are distinct. The result is the last
eligible Present, not a live visibility or compatibility assertion.
Environment launch modes are retained. WARP integration regression exercises
cross-thread request and real Present; original pixel coverage test unchanged.
Native Options binding, persistence, HDR overlay and true PC latency still
require implementation. Do not expose diagnostic mode 2 as PC latency.

## Minimal presentation-only runtime
`FC4StartPresentationOnly(device, immediateContext, primaryChain)` provides
a controlled-host alternative to the diagnostic session: installs one legacy
Present hook, no factory/shader/draw/dispatch interception, no SHA provider,
no capture or render discovery. Explicit same-thread context and Present
ownership is a prerequisite; a foreign-thread Present of this chain
invalidates overlay eligibility. Start Off, apply existing live FPS API.
Stop quiescently before replacing the chain. Existing diagnostic mode and
tests remain separate. This is not the actual Dunia startup/menu connection
and cannot yet supply DLSS or Reflex evidence. WARP test verifies mode
transitions, rejected diagnostic calls, uncounted shader creation and
diagnostic reattachment after stopping.

FPS overlay optimization: cache the rendered glyph-mask texture contents.
Only a visible text change submits UpdateSubresource; timer tick and mode
changes mark the label dirty. Resize of the same chain keeps the cached mask;
no backbuffer/RTV is retained. QPC frequency cached once. WARP checks uploads
on initial/repeated draw, equivalent reset, resize and mode transitions.
No claim of measured FPS improvement; normal overlay draw/state restoration
still occurs per eligible Present.

## Targeted private source handoff (no Windows LZO dependency)
Download the current `audit/feu_menu_sources.py` (single stdlib-only script).
With the game closed, from the directory containing the script:
    python feu_menu_sources.py "C:\\path\\to\\Far Cry 4\\data_win32" --raw-bundle --output FC4-menu-sources.zip
The game root is accepted if it contains data_win32. Use a new ZIP filename.
Only the 11 known keys from common and patch are read (both versions retained);
exact stored bytes, compression flags, record offsets and hashes are collected.
No game launch, DLL install, saves, user profile, network, or entire DAT copying.
A raw record may need LZO or another decoder, and may still fail FEU parsing.
The bundle includes FAT hashes and DAT sizes, not complete DAT hashes.
Do not publish the ZIP or commit game resources; use it for private analysis.
Analyze later: python feu_menu_sources.py FC4-menu-sources.zip --bundle-input --output menu-evidence.json --export-dir private-swf
The analyzer verifies member sizes/hashes and expected names without extracting
ZIP paths; undecodable movies are listed independently rather than losing the
whole bundle. This is source extraction, not another gameplay diagnostic.

## Original FEU recovery — actual user sources
All 20 stored records were recovered from the private text handoff; all 20
stored SHA-256 values, LZO decoded sizes and UEF v8 tag trees matched.
Both FAT hashes agree with the existing original audit, and all 11 target
keys are present. See audit/feu-original-menu-evidence.json (metadata only).
The patch systemicmenu and mainroot each contain exported CSidePanel,
CSidePanelOptions and PauseFacade classes. CSidePanel has matching tag size
and candidate methods/offsets; its DataOptionsUpdate, ApplyAndSaveOptions,
SaveData and SetSaveAction bodies were structurally located, as well as
OnRequestAdvancedSettings/SaveOptionData constant-pool references. These
are AVM1 script-level findings, not a verified engine dispatch ABI.
The new optional --avm1 indexes exported DoInitAction class blocks and
anonymous member-assignment candidates with offsets, body hashes and string
references, without executing or rewriting movies. It is intentionally
not a full decompiler or a proof of native callable addresses.

## AVM1 dispatch evidence (CI141 validated)
The two patch CSidePanel DoInitAction payloads after the 2-byte sprite ID
are byte-for-byte identical (9643 bytes). Static instruction indexing found
FSCommand2 (0x2d) after literal Send and argument-count pushes. SaveData
sends the serialized values and configured save action; onValueChange writes
iCurrentValue and emits onValueChanged; RequestPopup emits
OnReceiveCurrentValues. The serialization uses index;value, skipping entries
with undefined index/value. onListActivate handles graphics/color/advanced
requests through a popup path, not simply direct default dispatch.
See the offset-based metadata in audit/feu-original-menu-evidence.json.
The analyzer now records immediate FSCommand2 command/count candidates,
typed Push operands, branch target evidence and body hashes; no emulation
or engine-side signature inferred. Reference: https://open-flash.github.io/documentation/avm1/actions/ .
Next: map DataOptions provider and native receiver of Send, then introduce
only validated Enhanced routing and capability/persistence mapping. Do not
reuse stock action names for custom settings or assume free numeric indices.

## DataOptions provider and isolated FPS setting controller
CI142 4/4 passed. The original CSidePanel Init constructs
fire.utils.DataProvider("DataOptions"), assigns onDataReceived to
DataOptionsUpdate, and wires list callbacks via m_oFacade.components.CreateList.
ResetData emits the configured reset action with Send; CheckIfChanged compares
current and initial values. Metadata in the original menu evidence JSON.
The new portable FpsMenuSession is an isolated controller for an explicitly
owned Enhanced FPS row. Host must allocate index/value mapping and verify
provenance before routing. It stages changes, rejects unknown/mixed/duplicate
or malformed serialized rows, checks stale backend preference, applies only
on explicit confirmation, and keeps failed changes pending. Close discards
unapplied changes; reset restores initial requested value. Off/FPS only;
diagnostic frame time and true latency are not mapped. A WARP regression
connects the controller on the UI thread to the real FC4RequestFpsOverlayMode
and checks the next eligible Present. No native receiver registration,
proprietary data modifications, persistent config or atomic cross-writer CAS.
Host must serialize preference writers; native FPS API itself is unchanged.

Follow-up: FC4CompareRequestFpsOverlayMode(expected,desired) is now an
atomic conditional preference update under the existing lifecycle mutex.
FpsMenuSession calls it instead of the unconditional setter after checking
its baseline, closing the check/write race with a concurrent FPS writer.
Mismatch keeps pending changes and does not overwrite the newer request.
Tests cover simulated intervening write, actual mismatch and stopped runtime.
Mode comparison does not identify a lifetime or detect ABA; the host must
still close the menu before teardown/replacement and serialize controller calls.

Revision-aware preference contract: FC4ReadFpsPreference and
FC4CompareFpsPreference expose a monotonically increasing 64-bit revision
under adoptionMutex. Every actual preference change (including legacy
setters) and successful Present-hook attachment advances it; no-op does not.
No wrap or reuse during a loaded DLL lifetime. FpsMenuSession now compares
revision even on no-op Apply, rejects ABA and stale attachments, and receives
the applied snapshot atomically. WARP exercises off/on ABA and stop/reattach.
The host still owns the DLL lifetime and menu provenance. No persistent writes
or native engine callback registration introduced.

Controlled-host C ABI: fps_menu_api.hpp exports FC4FpsMenuOpen/Read/Change/
Reset/Apply/Close inside FC4Enhanced.dll. One bounded panel, explicit host
mapping, monotonic non-pointer menu token, opening-thread ownership and
mutex-protected routing. Old tokens cannot affect a reopened panel; an
Apply uses the revisioned backend. Host must verify menu provenance, own
payload memory and close the panel. No stock action interception. WARP now
exercises actual DLL exports, foreign-thread rejection, wrong row, reset,
Apply and token invalidation, followed by real Present. These are controlled
host APIs, not a registered Dunia menu or a persistent setting.

## Explicit FPS persistence in existing Enhanced.cfg
FC4LoadFpsConfig and FC4SaveFpsConfig operate on an explicitly supplied,
trusted existing absolute local Enhanced.cfg. Load uses the revision-aware
runtime API; save checks runtime revision and expected on-disk mode, edits
only the fps_overlay value bytes, writes a new same-directory temp file,
flushes, rechecks original bytes and replaces the file. No-op does not rewrite.
Only off/fps are supported; diagnostic on and pending fps_latency are rejected
rather than silently downgraded. Missing/duplicate/malformed FPS fields reject.
The host must exclude all competing preference/file writers and own the
trusted directory; not a hostile-filesystem or cross-process CAS guarantee.
Runtime Apply and disk Save remain separate transactions with separate results;
no automatic loading, profile writes, durability across power loss or verified
Dunia callback. WARP checks real load/save roundtrip in a temporary directory;
portable tests verify byte preservation and refusal paths.

## Read-only native receiver reconnaissance
New audit/native_ui_receiver.py inventories FEU-observed protocol anchor
substrings (ASCII and UTF-16LE) and generic GFx/Scaleform clues in non-executable
file-backed sections of a local AMD64 FC64.dll. Restricted RIP-relative
LEA/MOV byte patterns are mapped to candidate anchor RVAs and unambiguous
exception ranges. This is not disassembly; unaligned matches, hashed and
indirect registrations, engine signature and callback ownership remain
unresolved. The report contains offsets/metadata only, not executable bytes.
    python native_ui_receiver.py "C:\\Game\\Far Cry 4\\bin\\FC64.dll" --output FC4-native-ui-receiver.json
Use a new report name. No loading, patching, installation or game launch.
Synthetic fixtures test ASCII/wide references, malformed PE and false positives.
The saved original DLL cannot currently be read by the analysis container;
no result from the actual FC64 binary is claimed. Do not hook any candidate
without further disassembly and validation.

## Local ActionScript provider alternative (CI149 validated)
Original patch systemic/mainroot contain identical DataProviderAS,
DataProviderCreator, CThumbnailMenuPage, IDataProvider, IEventsProxy and
DataBinderUtils action payloads (see offset metadata in evidence JSON).
DataProviderCreator.__set__dataId chooses fire.utils.DataProvider for a
nonempty id and DataProviderAS for an empty id. DataProviderAS stores an
array, implements getLength/insertAt/SetAt/remove/replace/request, and returns
DataResult without a FSCommand2 in indexed methods. CThumbnailMenuPage's
DataRowsUpdate already constructs DataProviderAS, inserts aItems and calls
facade.components.CreateList. This is a credible local-list reuse path,
not proof of native Enhanced registration or arbitrary side-panel compatibility.
No implementation export for fire.utils.DataProvider and no import-assets tags
in four inspected patch code movies. Native receiver still needs evidence.
The PE inventory now includes additional provider/navigation anchors,
string-boundary/termination evidence and co-reference candidates in exception
ranges; schema 2. Grouping remains heuristic, not disassembly or a hook address.

## Original FC64 static report (schema 2)
User report matches the audited binary SHA-256. Zero hits across 29 anchors,
zero co-reference candidates, 238156 nonoverlapping PE exception ranges.
The original search covered only 1,237,504 bytes in three non-executable
sections of 44,515,840 file-backed bytes; executable .UBX2 was excluded.
See audit/native-ui-receiver-original-evidence.json. This is a scoped
negative result, not evidence of encryption, absence of a receiver, or an ABI.
Schema 3 reports coverage explicitly. Optional --all-sections scans raw bytes
in all file-backed sections, including executable ranges; never loads or
unpacks the binary. Even an executable-section hit remains a heuristic.
No hook address is accepted solely on this evidence. FC4Hook's documented
F8 overlay is not an acceptable substitute for original Options > Enhanced.

## Full on-disk scan closed; original widget libraries identified
CI151 passed 4/4. The user's schema 3 report covers every file-backed section
(44,515,840 bytes), same audited SHA. Only five nonterminated GFx substrings
in .UBX2, no references, no co-reference groups. No native ABI evidence.
Do not repeat the native string scan or infer packing/encryption. See original
receiver evidence JSON full_scan.
Actual patch systemic assets ImportAssets2 tags explicitly import
UI/Common/SidePanelLib.feu (sidePanel_REF id 98), ButtonLib.feu, lib_PC.feu
and lib.feu. Mainroot assets import ButtonLib and lib. CSidePanel creates
mcButtonOptions via CreateList and sets setValueChangeFunction on list items.
The four dependency movies are not in the initial 11-target handoff.
The reader now indexes import symbols, and --widget-libraries selects only
these four observed paths, both archive variants, with existing bounds and
hashes. Default original menu bundle remains compatible. No movie rewriting,
execution, receiver registration or UI claim. Use a new output name:
    python feu_menu_sources.py "C:\\Game\\Far Cry 4\\data_win32" --widget-libraries --raw-bundle --output FC4-widget-libraries.zip
Analyze with --widget-libraries --bundle-input. Synthetic test validates
import parsing, malformed import rejection and target-set separation.

## Recovered original widget libraries (CI152 validated)
The private handoff contains all four observed libraries in common and patch.
All eight stored SHA-256 hashes matched their manifest and decoded UEF v8
tag trees validated, with matching FAT identities from the original audit.
See audit/feu-widget-library-evidence.json for decoded identities and offsets.
Patch lib.feu exports mcButtonOptions (id 125) and controls.CButtonOptions
(id 245); the sprite init references Object.registerClass. Its setData reads
sWidgetType, sName, sLocCurrentValues, sDescription, iCurrentValue, iIndex,
bIsNvidia, bIsLocked, iStep and other fields. Selection attaches mcSelector,
sets the values array, numeric current index and control ID. setValueChangeFunction
assigns mCtrl.onValueChange. C_Selector renders m_aValues[m_iIndex]; C_SimpleBar
clamps its value to 0..100. These are real widget semantics, not verified
engine IDs. Enhanced must map selection indices and slider positions explicitly;
stock Nvidia focus events are not custom settings dispatch. No modified FEU
or active menu has been produced. The reader now exposes exported symbols,
top-level init references and immediate literal member/method access candidates.
The analysis runtime remains unavailable; these findings were reconstructed
through Files and a bounded independent JS decoder, without committing assets.

## Original widget row adapter (CI153 validated)
Original C_Selector.move calls onValueChange(index, helper) at 201883 or
onValueChange(index) at 201910. CButtonOptions.onUnfocus clears the callback
at 199925; CSidePanel.onValueChange updates native DataOptions and sends
onValueChanged, which Enhanced must NOT reuse. The new original source
menu/EnhancedFpsRow.as constructs an isolated Selection row with positions
0=off, 1=fps, uses a per-focus callback lease and routes stage/apply/reset/close
only through explicit host-supplied synchronous functions. On reset rebuild
from rowData before rebinding; on focus rebind after setData, unbind before
removal. On backend stage or invalid snapshot fault close is required.
Host owns the 64-bit native token, never stores it as an AS Number; host
must supply verified widget provenance, open and route the six actual C
ABI methods, serialize calls, and handle errors/cleanup. Node fixture tests
the shared ES3 subset only; no AVM1 compiler or execution, FEU injection,
receiver registration, automatic config save or actual game UI is asserted.
WARP now tests the actual exported API with selector values 0/1 as well as
the previous arbitrary mapping, followed by Present. Other pending features
are not exposed as inert rows. No original asset contents are included.

## Isolated AVM1 compilation gate (CI154 validated)
MTASC 1.14-3 amd64 archival package (2013-06-11): SHA256
86210e92dd51790c910b36d52f5075e35624833963a91f82deb9d83d3be4d782,
from the Debian published upload record:
https://tracker.debian.org/news/403232/accepted-mtasc-114-3-source-amd64/ .
Package is extracted without installation, only in a separate CI job;
no compiler or proprietary game assets are distributed. It is an obsolete
toolchain and the published digest is pinned (PGP signature not independently
validated here). menu/compile_avm1.py wraps the existing controller in an
AS2 class, runs MTASC twice with version 8 and explicit classpaths, normalizes
CWS if needed, checks size/tags/expected strings, rejects imported assets and
AVM2, compares normalized bytes, outputs compile-only SWF and hash report.
This is a compilation gate, not a VM test, native receiver, FEU patch, or
release artifact. The original Node test remains separate. Local container
is still unavailable; actual toolchain compatibility must be confirmed by CI.

## Verified compilation and AVM1 fixture execution gate
CI156 passed 5/5. The original controller compiles reproducibly to 2674 bytes
of SWF8; exact hashes and artifact recorded in audit/avm1-compile-evidence.json.
New FC4Avm1Fixture.as calls the same compiled source through a synthetic
host and synthetic widgets; Ruffle 0.7.1 desktop (release API SHA256 pinned)
under Xvfb/software GL runs the movie, verifies fifteen ordered trace cases
and a unique pass marker. No real C++ callback or Scaleform engine in this
fixture. The compile-only movie is unchanged, the execution fixture is not
published as a game asset. CI must confirm emulator compatibility. Tool
source: https://github.com/ruffle-rs/ruffle/releases/tag/v0.7.1 .

## Explicit combined Apply and persistence
FC4FpsMenuApplyAndSave joins the existing runtime transaction and config
save at the host API boundary. It uses the exact revision returned from
Apply, not a subsequent uncorrelated read. S_OK means both accepted and
saved; S_FALSE means accepted but save failed, with exact persistence
HRESULT and accepted snapshot. Failed Apply leaves output untouched and
never calls disk Save. Retry the same payload with the expected disk mode;
no-op acceptance does not advance the revision. No atomic cross-resource
transaction, rollback, or implicit write. The existing volatile Apply and
boolean AS2 adapter remain unchanged until a host can handle the richer
result. Host still must verify widget provenance, exclude other writers,
provide a trusted absolute Enhanced.cfg path and keep ownership valid.
WARP tests exact snapshot, stale disk, accepted real change with failed
save, retry, no-op and byte preservation. No new game deployment.

## Separate compiled module relocation fixture
CI160 passed 5/5; all fifteen Ruffle cases executed from the combined
fixture (not the standalone module), and Windows ApplyAndSave passed.
Evidence is recorded under independent_vm_fixture. The new test compiles
the original host fixture against a nonfunctional stub class, then replaces
only its empty DefineSprite and DoInitAction using the independently
compiled module. A narrow MTASC tag allowlist, unique registry, matching
export and synthetic stub marker are required; remap the leading UI16
character ID and preserve all other host tag bytes and export table.
The initializer code is byte-identical to the separately compiled module.
Run the merged original fixture in Ruffle with the same fifteen cases;
reject any stub trace. This tests a limited class relocation mechanism,
not a general linker or an original FEU patch. No proprietary host accepted
as supported; no native callback or actual Scaleform test. CI pending.

## Exact-version offline FEU class preview
CI161 Ruffle passed 15/15 with separately compiled initializer (2585 bytes)
relocated from ID 20480 to 20481. Audit fixture generator error (missing
empty payload) corrected separately. Original patch systemic/mainroot code
movies contain 56/66 empty class sprites and one root frame; only observed
triplets, initial header tags and final ShowFrame/End. New private tool
menu/feu_class_preview.py pins exact UEF hashes and compiled module hash,
checks the narrow topology, appends a new class triplet before ShowFrame
(ID57 or67), preserves original tag bytes and writes a NEW preview directory.
No stock action changes, no automatic registration, no archive repacking,
no native receiver. Synthetic tests only at this commit; actual private
preview not yet produced. --module-evidence exposes our own compiled SWF
as Base64 in CI for private offline verification; no original bytes logged.

## Private original class assembly evidence (CI162 green)
Independent in-memory JS reconstruction verified the exact original UEF
identities and the CI-built module digest. Both original class registries
and all original tag bytes were preserved; the appended initializer hash
matches the CI module exactly. See code_movie_class_preview.private_assembly_verification
in audit/feu-original-menu-evidence.json. No proprietary bytes persisted.
The Python preview CLI now pins the independently obtained output lengths
and SHA256 values and accepts the existing extractor's lossless FWS8
exports (restore only the UEF signature, then require the exact UEF hash).
This is a regression oracle for a single compiled module version; intentional
module changes require fresh reference generation, not bypassing the pin.
No actual Python invocation on the original private movies was performed
here. Structural evidence is not an engine execution or native binding.
The remaining decisive gap is the actual game UI host and native receiver;
no additional on-disk string scan or speculative game ID is justified.

## Native navigation boundary and camera FOV candidate (CI163 green)
Original mainroot CMainRoot.requestPageChange dispatches a native Send;
SetPageToLoad receives feu, parentID, stateMask and menuIndex from the host.
MainMenu top/sub items are populated via providers; CSystemicMenu initializes
native event/provider wiring. The verified class append is not registration.
Public FC4Hook API v3 at commit 1587cbb3b771ba9a2da4a6bfd97a281a177c7184
has script/render callbacks and no dedicated Scaleform receiver API. Its
public source corroborates CAPI_Player.SetPlayerFOV and SetPlayerNearFOV
(player, degrees, blendSeconds, enabled) and GetLocalPlayerId. No dependency
on FC4Hook or its F8 UI is introduced. New original Lua 5.1 adapter
EnhancedFovNative.lua calls these functions only when a controlled host
attests safe offline local camera context, epoch and exclusive ownership.
Limits world 50..150 degrees and weapon 75..120 degrees (project policy,
not an engine limit); no conversion of existing profile factor percentage.
Explicit release uses 0,false only for owned requests, stale context refuses;
no auto-reassert, no guessed native addresses. Request success means no Lua
exception or explicit false, not effective camera verification. No native
binding, actual game call, ADS/cutscene behavior or installation validated.
Fixture runs stock Lua 5.1, not Dunia's VM. See audit/native-navigation-fov-evidence.json.

## Scoped original common Lua UI bridge search (CI172)
The analysis container is operational again. The previously supplied
FC4-Development-Files.7z.001 contained the matching common.dat and common.fat;
both full SHA256 identities verified against the saved original manifest.
All 3281 FAT2 v9 entries decoded with the existing LZO1X format; 13 met the
narrow Lua candidate rule (Lua signature or text starting with --, local,
function after whitespace). A bounded ASCII identifier heuristic for CAPI_,
UI, GFx, Scaleform, Movie, Flash, DataProvider, PageChange or Menu found only
CAPI_Entity in one Lua 5.1 resource. No native UI registration/dispatch
candidate from that scope. This is a limited negative result, not an opcode
analysis or a search of patch Lua, and does not exclude a binding elsewhere.
Do not repeat the common scan. No original bytes committed or executed.

## Append-only original patch archive preview (CI176 green)
The private FEU class previews already have independent exact output hashes.
New menu/feu_patch_preview.py accepts only the pinned original patch FAT/DAT
and both verified UEF8 previews. It copies the entire original DAT unchanged,
appends two aligned uncompressed resources and redirects only their two existing
FAT2 v9 records, preserving key order, other records and trailer. Uncompressed
PC records use zero scheme/uncompressed-size field (Gibbed.Dunia2 BigFile.cs
format reference: https://github.com/gibbed/Gibbed.Dunia2/blob/master/Gibbed.Dunia2.FileFormats/BigFile.cs).
It independently rehashes the original DAT prefix and compares appended bytes,
checks source and output hashes and creates a new private preview folder only.
No compression library needed, no game installation, no registration, no stock
callback changes and no native binding. Requires roughly 1.92 GB free space
for the output plus the existing inputs. Synthetic tests cover preservation,
identity mismatch, duplicate records, bounds, corruption and refusal to replace.
Actual original patch pair could not be read this turn (container ClientError);
no real archive output or Dunia loading is claimed. Do not install the preview.


## Playable trial priority — 2026-12-04

Stock rebuild user 1a53c6b PASS 406 resources, 166 unchanged (153 LZO/13 raw), 240 targets/480 fields, 3 fixed, cleanup, exact FAT/DAT SHA in audit. User prioritizes playable FOV/DLSS in original Options > Enhanced; stop secondary work. Experimental 95-degree stock archive trial with exact pinned output, closed game, backup receipt, per-file atomic replacement and recovery, no DLL/no DLSS/no menu, fixture added not executed. Actual menu receiver, camera safe live context, primary chain/temporal contract remain blockers. FC4Hook trusted native dump if available separate session as name lead, no F8 substitute or co-loaded diagnostics. No hosted CI.


## Pass 258 — detail, vegetation and shadow distance rows (2026-12-13)

Our own implementation of an idea seen in the owner's mods (graphics mods
lower the engine's LOD scales and lengthen sun shadow cascades): nothing is
copied from their files, values are ours. Three live rows, written into the
render config objects the streaming rows already find (CRenderBaseConfig):

| Row | ini | Fields (offset in the config) | Jeu / 1 / 2 |
| --- | --- | --- | --- |
| 0x7E0A "Enhanced : distance des détails" | `lod` | geometry +0x868: LodScale +0x74, KillLodScale +0x78 | x1 / x0.7 / x0.5 on LodScale only; KillLodScale stays the game's (Pass 274; Pass 259 x0.6 / x0.35 on both made objects vanish with the view angle) |
| 0x7E0B "Enhanced : distance de la végétation" | `vegetation` | geometry: RealTreesLodScale +0x54, ClustersLodScale +0x6c, RealTreeLeafMinSize +0x9c, RealTreeHLeafMinSize +0xa0 | x1 / x0.75 / x0.5 (Pass 259: x0.6 / x0.3) |
| 0x7E0C "Enhanced : distance des ombres" | `shadows` | both sun shadow configs +0xa98 and +0xb68: SunShadowRange0 +0x30 (kept), Range1 +0x34, Range2 +0x38, NightRange +0x3c | x1 / x1.5, x2 far / x2, x3 far (Pass 259: x2, x3 far / x3, x5 far) |

Lower LOD scales keep detailed models farther (the game's low quality uses
the highest scale). Offsets are descriptor id >> 6 of the float field
registrations (calls to 0xd0960 near 0x12a8d7 and 0x12b7f4); the renderer
reads them from the config each frame (0x322b2f LodScale x
RealTreesLodScale, 0x360309 SunShadowRange2). Game values in the owner's
dump: LodScale 0.5, KillLodScale 0.5, trees and clusters 1, leaf min sizes
0.02/0.015, shadows 3/20/80 m, night 20 m. Sub-object vtables are checked
(geometry 0x26d0128, shadow 0x26d0020) before any write; a value the game
writes later (quality changed in its menu) becomes the game's own. Logs:
`distance_config`, `distance_apply`, `distance_skipped`,
`menu_apply_distances`. Shadow map size is unchanged, so the far shadows
are softer; changing it needs the shadow textures recreated (not done).

## Pass 259 — stronger distances, image sharpness and colour vibrance (2026-12-13)

d6c3e95 trial (DLAA, the three distance rows at their maximum): applied from
launch, re-applied after the game rewrote them once, 2-3 FPS cost. The owner
asked to push them further: LOD x0.6 / x0.35, vegetation x0.6 / x0.3,
shadows middle cascade x2 / x3 and far cascade x3 / x5 (80 m becomes 240 or
400 m), nearest cascade kept.

Two live rows run our own compute pass on the DLSS/DLAA output, right after
NGX and before publication, so the game's tone mapping, post effects and
HUD come after it (the HUD is never sharpened): 0x7E0D "Enhanced : netteté
de l'image" (ini `sharpen`, 0.35 / 0.7) and 0x7E0E "Enhanced : vibrance des
couleurs" (ini `vibrance`, 0.15 / 0.3). The idea comes from post-process
presets (sharpen + vibrance); the shader and the values are ours. It works
on x / (1 + x) of the HDR scene so highlights get no halo; sharpening pushes
the centre away from its 4 neighbours, less where local contrast is already
high, clamped to the neighbours' min/max; vibrance raises saturation most
on dull colours. Cost: one copy and one 8x8 compute dispatch at output size.
Logs: `post_apply`, `post_failed`, `menu_apply_post`; RuntimeStats
`postPasses`, checked in the WARP test (section 6e). Off in mode
"Désactivé" (no runtime).

## Pass 260 — field of view row (2026-12-13)

Idea from the owner's FOV mods (wider view); our own implementation. Row
0x7E0F "Enhanced : champ de vision" (ini `fov`): game / +10 % / +20 % / +30 %
of the game's own FOVScaleFactor, written live into CRenderBaseConfig +0x54
(descriptor near 0x14ed74, "Set a scale factor for FOV"; 1.5 in the owner's
dump, which the game's FOV slider writes). Same machinery as the Pass 258
distance rows: a value the game writes later (slider moved) becomes the base.
Logs: `distance_config ... fov=`, `distance_apply ... fov=`, `menu_apply_fov`.
Weapon (viewmodel) FOV is not changed.

Row 0x7E10 "Enhanced : alpha to coverage" (ini `a2c`, owner's request): forces
AlphaToCoverage (CRenderBaseConfig +0xcf0, int, descriptor near 0x14ea02, "Set
alpha to coverage level (0,1,2)"; 1 in the owner's dump) to 2, the engine's
maximum; off puts the game's value back. Written live like the other fields;
the engine may only read it when it builds materials, so a reload or a
restart may be needed. Logged as `a2c=` on the distance lines and
`menu_apply_a2c`.

Next lead (not done): depth of field off. DOF shaders keep RDEF cbuffer
CPostFxDepthOfFieldParameterProvider with `_BlurScale`, `_FocusDistances`,
`_FocusPlane`, `_BokehMaskParams` (from shader bytecode in the dump); the
Pass 255 cbuffer patch route could zero `_BlurScale`.
## Pass 261 — settings that re-create render targets (soft shadows, distances)

Owner trial 2026-12-13 (DLSS Quality, preset K, 7eb5f8a): NVIDIA soft
shadows (PCSS) cost 60-70 -> 50 fps and, with the shadow distance row below
its maximum, the image pixelated. Log: `shrunk_textures=512` before the first
armed frame; 17 fallbacks, armed stretches of 30-250 frames after soft
shadows were switched on; `gpu_split full=1.4-2.7 ms` (0.3 before).

Cause: the render-scale safety stop counted every texture created since
launch. The game creates display-size targets by the hundred at its first
world load, so the cap was reached at once and every target re-created later
(soft shadows, shadow distance, any setting that rebuilds targets) kept its
4K size among render-scale targets: those passes ran in 4K and DLSS lost the
frame. Fix: the cap (512) now counts render-scale textures that are still
alive; each carries a private-data sentinel (`SetPrivateDataInterface`) whose
last release, when the texture is destroyed, counts it out. Logs:
`shrunk_live=` on status lines, `quality_shrink_cap` once if 512 live
textures are ever reached.

Miss diagnosis kept for the next trial: `frame_miss` for the first two
misses of every run (300 max, was 12 per session) and one `frame_ok` per
armed stretch, with `cmdlists` (command lists executed on the immediate
context), `def_motion/def_anchor/def_compose` (role shaders bound on
deferred contexts), `ms` and `live_shrunk`. ExecuteCommandList is hooked
for that count; without RestoreContextState it resets the tracked state
like ClearState (D3D11: the immediate context is left in its default state).

## Pass 262 — no depth of field, FOV in degrees, sharpening on the final image (2026-12-13)

Row 0x7E11 "Enhanced : flou de profondeur" (ini `dof`, Jeu / Désactivé).
FC4's depth of field shaders keep their RDEF reflection: cbuffer
`CPostFxDepthOfFieldParameterProvider` with `_BlurScale`. The Pass 255/256
constant-buffer patch (found at CreatePixelShader, buffers learned at draw
time, patched on Map WRITE_DISCARD/Unmap or full UpdateSubresource, any
context) now carries a kind: terrain mip bias, DOF (writes 0 to
`_BlurScale`), or FOV reading. `dxbc_rdef.hpp` `findCbVariable` takes an
optional cbuffer name. Logs: `dof_shader`, `dof_patch`, and `dof_off on=
shaders= patches=` in the 20 s summary. DLAA/DLSS modes only (the runtime is
not installed in mode Désactivé).

Row 0x7E0F "Enhanced : champ de vision" is now in degrees across the screen:
Jeu / 90° / 100° / 110° / 120° (ini `fov` 0..4). The runtime reads the camera
angle the game sends to the GPU (`_CameraDirection_FOVDeg`, w = degrees, in
the first non-terrain pixel shaders that have it) while the row is on. The
menu divides it by the FOVScaleFactor in use; the most frequent ratio
among those within 15 % of the widest one is kept (aiming down sights,
narrower, never moves it). A ratio under 62 means a vertical angle,
converted with the display's width / height. Until 30 samples (or in mode
Désactivé) the game's 1.0 is taken as 75° across at 16:9. Factor clamped to
0.5..3. The DLSS jitter and motion vectors come from the game's own
projection, so DLSS keeps working at any angle. Logs: `fov_shader`,
`fov_read`, `fov_apply target_h= measured= per_unit= samples= aspect= scale=`
and `fov_camera deg= reads=` in the summary.

Row 0x7E12 "Enhanced : netteté et vibrance sur" (ini `post_final`): Image du
jeu (Pass 259 pass on the DLSS/DLAA output, interface untouched) or Image
finale (new `native-runtime/final_post.cpp`: pixel shader on the swap
chain's back buffer right before Present, before the counter, in a private
device context state so the game's state is kept; 8-bit, 10-bit and FP16
back buffers). In mode Désactivé the proxy calls
`fc4direct::installFinalOnly` (Present and ResizeBuffers hooks only), so the
sharpening / vibrance rows also work there, always on the final image. Log:
`post_final hr= ... lite=`, `final_only_installed`, `proxy_final_only`.
WARP test `warp_final_post_test`; runtime test 6e checks the DLSS output is
left alone when the final image is chosen.

## Pass 263 — FOV row without the GPU camera reading (2026-12-13)

Trial 12:29 local (a25264f, Quality K): every `_CameraDirection_FOVDeg`
read held 90 whatever FOVScaleFactor was (a buffer of another camera), so
the learned ratio grew and the factor drifted from 1.89 to 1.75 in a few
minutes. The reading is switched off (`kReadCameraFov`, its 64 shaders also
filled the buffer table needed by DOF/terrain patches) and the row uses the
fixed reference only: 1.0 = 75° across at 16:9, converted with the display's
width / height (120° at 16:9 = factor 1.89). `fov_apply target_h= aspect=
scale=`. Same trial: DOF shaders found (5) but never drawn while playing
(`dof_off patches=0`).
## Pass 264 — firing frames alternate with normal frames (soft shadows)

Combined trial a25264f (Quality K, soft shadows, 12:29 local): Pass 261
holds (`shrunk_live` 21-30, no cap), but firing pixelated distant scenery,
more with soft shadows. Log: 9 fallbacks, misses shaped `motion=1 anchor=0
anchor_bound=0`, alternating with `frame_ok` frames (miss / ok / miss).
Pass 257 refused adoption in any frame that followed a frame with the listed
anchor, and Pass 252 adopted an unknown reader only right after a missed
frame: alternating misses matched neither, so every firing frame missed.

Change: the Pass 257 gate is gone; its shimmer case is handled by
contradiction instead: an adopted anchor followed in the same frame by the
listed anchor is dropped and becomes a pre-reader (`anchor_unadopted`, one
frame). Scene readers of a frame that drew the motion pass but no anchor are
kept as miss candidates (`anchor_miss_candidate`) and adopted at their next
appearance. Pre-readers are never adopted, as before.

## Pass 266 — vegetation density, world loading and blood rows (2026-12-13)

Idea from the Improved Graphics mod (inspiration only, no file or value
reused): its engine config sets denser vegetation per zone and wider world
rings. Our rows scale the game's own values:

- 0x7E13 "Enhanced : densité de la végétation" (ini `density`): ZoneConfig
  Density[4] (clear / light / medium / dense) x1.5 / x2. Applies to areas
  loaded afterwards.
- 0x7E14 "Enhanced : distance de chargement du monde" (ini `world`):
  WorldConfig RingData (characters, landmarks near / far, terrain; 25 m
  steps) x1.5 / x2, the preload flag kept.

- 0x7E15 "Enhanced : taches de sang" (ini `blood`): the blood decal of the
  impact decal library (decal class vtable 0x275d070, record hidKey
  1058545779 "Bdec_Medium/Bdec_Blood_splatter"; fLifeTime +0x4c, fSizeX/Y and
  variances +0x64..+0x70; game 40 s, 1.1 +- 0.3 m): size x1.5 / x2, lifetime
  x2 / x3, for new decals. Idea from Blood Size Splatter (inspiration only).
  Logs `blood_decal`, `blood_apply`, `menu_apply_blood`.

Engine config object: vtable 0x278e1d0 (sub-objects PhysicConfig +0x8,
WorldConfig +0x80 vtable 0x278d618, ZoneConfig +0x100 vtable 0x278c700),
found by the menu's region scan like the render config. Game values in the
dump: density 0.5/1/1.5/2, rings 4/4/10/20/1. PhysicConfig already holds
the engine's highest tier (128 objects, 40 ragdolls): not changed. Logs:
`engine_config`, `engine_apply`, `menu_apply_world`.
## Pass 268 — weapon FOV, sensitivity while aiming, aiming zoom, water reflections (2026-12-13)

Owner's request (from the mods: "surtout la FOV et la sensibilité en visée").
Ideas from FC4 Golden Path 1.48 packages (Selectable Viewmodel FOV, More
Scope Zoom, Better Reflections), inspiration only: our fields found in FC64,
our values, written live.

- Weapon properties: class CWeaponProperties (vtable 0x2804280, constructor
  0xdb0c30, 0x14d0 bytes, one per weapon archetype), found by the menu's
  region scan. Descriptor offsets (registrations 0xdc4c50 / 0xdc6124 /
  0xdc6194): IronSight fLookSensitivityFactorMouse 0x378,
  fIronsightFOVDegrees 0x3a8, fIronsightNearFOVDegrees 0x3ac, transition time
  0x3b4, fNearFovDegrees 0x454, fDriveAndShootNearFOVDegrees 0x45c. The menu
  dump holds no weapon, so each object is checked with plausible values at its
  start and at +0x20, and the base used is logged (`weapon_props base=`).
- 0x7E17 "Enhanced : FOV de l'arme" (ini `weapon_fov`): 70 / 80 / 90 / 100 /
  110 degrees on the weapon's near FOV (and drive-and-shoot); aiming keeps the
  game's own near FOV, so sights stay aligned.
- 0x7E18 "Enhanced : sensibilité en visée (souris)" (ini `ads_sens`): x0.5 /
  x0.75 / x1.25 / x1.5 / x2 on the aiming mouse factor; hip-fire sensitivity
  unchanged.
- 0x7E19 "Enhanced : zoom en visée" (ini `ads_zoom`): magnification x1.25 /
  x1.5 / x2 over the game's aiming FOV (tan of the half angle divided).
- 0x7E1A "Enhanced : reflets de l'eau" (ini `water`): render config water
  block +0x6c0 (vtable 0x26cff30, registrations 0x12c9f5..:
  ReflectionTextureSizeX/Y +0x34/+0x38, 1024 x 1024 in the dump) x2. Used when
  the game recreates its reflection target (water quality changed, or next
  launch).
- Logs: `weapon_props`, `weapon_skipped`, `weapon_apply`, `water_config`,
  `water_apply`, `menu_apply_weapon`. Game values written since our last write
  (archetype reloaded, quality changed) become the base again.

## Pass 267 — HD textures and tree models from the owner's own zip (2026-12-13)

Owner's request, for personal use: the HD textures and tree / vegetation
models of Improved Graphics 1.1 (Nexus Mods 115). The repository is public,
so it holds none of the mod's files: `private-ngx/fc4e_mods.ps1` reads the
owner's own download on their PC, checks it against `mod-sources.json`
(sizes and SHA-256 only) and merges it locally.

- Row 0x7E16 "Enhanced : textures et arbres HD" (ini `hd_textures`, Jeu /
  Activé), next launch with the restart prompt. The restart helper runs
  `<work>\mods\fc4e_mods.ps1 -Apply` between exit and relaunch.
- `run_direct_dlaa.ps1` copies the script and pins to `<work>\mods`, runs
  `-Apply` before the game starts and `-Restore` at the end and on
  `-Uninstall`. The stock pair is kept in `<work>\mods\stock` the first time.
- Merge (FAT2 v9): stock entries, then the mod's new or changed entries,
  **except its configuration files** (payload starting with `<`: engine and
  render config, sampler states; 5 entries in 1.1). The Enhanced rows keep
  control of the render settings. 149 of the 154 changed entries are taken.
- Logs: `mods_script apply ... xml_ignores=`, `mods_menu hd_textures= applied=`,
  `menu_apply_hd_textures`, `menu_restart_helper mods exit=`.
- `audit/test_fc4e_mods.ps1`: synthetic archives (an XML entry must be left
  out), Windows PowerShell 5.1 and pwsh in CI.

The final installer will offer the same choice: a field to pick the mod's
zip, like the NVIDIA DLL folder.

## Pass 265 — anchor search in heavy firing frames

3119b0f trial (Quality K, soft shadows then Ultra, firing, 16:36 local):
owner sees the first shot pixelate, later shots barely. Log: in-game
fallbacks with 8 misses in a row shaped `motion=1 anchor=0`, and no
`anchor_miss_candidate` for most of them. The adoption search spent its
256-check budget on the hundreds of particle draws that firing adds after
the motion pass, and only readers of the last anchor's scene texture
qualified. Now fullscreen draws (<= 6 vertices or indices, one instance)
are always checked, the budget only limits other draws, and a reader of any
full-extent RGBA16 scene texture is a candidate. `anchor_adopted` logs only
new adoptions; `frame_miss` adds `fs_after reads_scene reads_shaped checks
cands pre`.

## Pass 267 — first firing frame without fallback (2026-12-13)

6f62f59 trial (Quality K, soft shadows): the only in-game miss is the very
first firing frame (`frame_miss ... motion=1 anchor=0 fs_after=107
reads_scene=4 cands=0`). Its anchor, `6aa862e8` (another variant of the scene
shader), was unknown: it was remembered as a candidate and adopted on the
next frame only, so the first shot showed one 1440p frame.

- The render targets the hash-listed anchor draws into are remembered (up to
  4). In a frame with the motion pass and no anchor yet, a fullscreen draw
  that reads the last anchor's scene and draws into one of those targets is
  the same pass in another variant: it is adopted at its first draw
  (`anchor_adopted ... why=anchor_target`). Any effect, animation or setting
  that swaps the anchor shader is covered, not only firing.
- Safety: if a reader of the normal chain (before the listed anchor) matches
  that test, or an adoption by target is followed by the listed anchor in the
  same frame, the route is off for the session (`anchor_target_ambiguous`)
  and the earlier rules apply.
- Anchors adopted after publication (not the structural ones) are written to
  `%LOCALAPPDATA%\FarCry4Enhanced\anchors-learned.txt` and adopted at their
  first draw in later launches (`why=learned`, `anchors_learned loaded=N`).
  An anchor that turns out to come before the listed one is removed from it.
- `frame_miss` adds `anchor_rts`, `target_ambiguous`, `learned`;
  `anchor_adopted` adds `why` and `fs`.

## Pass 283 — mode Désactivé chain, menu dot, DLSS exposure, sparks (2026-12-15)

Trial 75ae97e (18:26 NR Post comparison, 18:34 mode Désactivé): no counter or
dot in mode Désactivé, dot still in the options tiles, NR comparison not
wanted by the owner.

- Mode Désactivé: the lite path bound the first swap chain that presented. In
  the trial it was not the game's picture (pacing ~1100 fps, GPU 0.6 ms after
  the intro), so the counter and the dot were drawn where nobody sees them.
  The bound chain is now the best chain of the game device: visible window,
  then the foreground window, then the larger back buffer; another chain is
  looked at every 32 presents. Tags carry a generation; draws on the immediate
  context are serialised by an SRW lock. Log `lite_chain bind= size= fmt=
  visible= foreground= windowed= swap= buffers=`.
- Aim dot: the game hides the Windows cursor and draws its own
  (`UI\Common\MouseCursor\MouseCursor.feu`) at the Windows cursor position.
  FC64 imports neither ClipCursor nor SetCursorPos; play reads the mouse
  through DirectInput. The dot is hidden while the Windows cursor is visible
  with a shape or moved during the last 40 presents. Log `aim_dot_cursor
  menu= shown= flags= shape= at=` on every change (80 lines). The dot row is
  usable in mode Désactivé.
- NR comparison (mix value 5) removed: `nr_strength` back to 0..4.
- Row 58 (0x7E3B, ini `dlss_exposure`: 0 game, 1 DLSS auto). Idea from a DLSS
  mod for another game, our own code. FC4's compose pass applies its tone
  curve to the HDR scene as it is (no exposure texture or factor), so the
  game's exposure for DLSS is 1.0: a 1x1 R32_FLOAT texture and no AutoExposure
  flag (D3D11 backend, Enhanced and DLAA). Live: the feature is recreated.
  Locked for Moteur (SDR) and Hybride (keeps DLSS auto). Log `ngx_exposure=`.
- Row 59 (0x7E3C, ini `sparks`: 0 off, 1 on). Same source of the idea. In our
  post pass on the DLSS output: where the DLSS input (render size) holds a
  small isolated highlight (luminance above 1.0 and above 3x its 4
  neighbours) that the output lost, the output goes back toward the input's
  colour. HDR scene only (not Moteur); runs at the DLSS output even when the
  other effects go to the final image. Log `post_apply ... sparks=`.
- Extra jitter (third idea): the Halton phases already follow NVIDIA's
  8 x (display/render)^2 (18 Quality, 24 Balanced, 32 Performance); nothing
  changed.

## Pass 282 — trial fixes: NR rows, locked rows, aim dot, counter (2026-12-15)

Trial 796d2b0: NR rows could not be changed, no row looked locked, the dot
showed in the main menu, no counter or dot in mode Désactivé, NR showed no
visible change and cost ~7-8 ms GPU (dlss segment 10-12 ms vs 3.3 ms SR).

- `enhanced_menu.cpp` is built into the runtime library, which never sees the
  proxy's `FC4_DIRECT_HYBRID_EXPERIMENT`: the NR build locked every NR row.
  The proxy now calls `fc4menu::setNrBuild(true)`.
- The game draws a `bIsLocked` row like any other: the name now starts with
  `[INDISPONIBLE]`.
- NR mix value 5 = comparison: full NR on the left half, the game on the right
  (negative strength in both resolve shaders).
- Aim dot hidden while the mouse cursor shows (menus), logged as
  `aim_dot_cursor shown=`; drawn in mode Désactivé too; 8/10-bit sRGB formats.
- Counter: same formats; `meter_skip hr= fmt=` logged when it cannot draw.

## Pass 281 — NR visible and without the per-frame CPU wait (2026-12-15)

Owner trials on 2ace671 / b941dde: NR changed nothing visible; NR off (hybrid
backend still active) 50 fps, NR on 35 fps, native route ~115 fps.

Causes found in the code:

- Classic NR fed the scene's linear HDR values straight to the model. DLSS 5
  is the last stage of a frame and expects a display-referred image.
- The guard then dropped most of what was left: per channel the edit was
  bounded to `limit x reference` (dark pixels could barely change) and pixels
  whose 3x3 peak reached 1.0 (linear) passed through untouched (fade from 0.5).
- No model tuning was sent on Classic (`creation_tuning=0`): the menu values
  had no effect. Our default local tone was 0, which keeps the game's colours
  (NVIDIA: tone 0 shows the exact rendered colours), so lighting and faces
  could not change even on the photometric path.
- `HybridTransport::run` waited on the CPU, every frame, until the GPU had
  finished the whole frame so far (D3D11 -> D3D12 -> D3D11 round trip). The
  CPU could not prepare the next frame while the GPU worked.

Changes:

- `nr_photometric` 0 now means Auto: the sRGB proxy (with HDR recomposition)
  whenever the scene is HDR; 1 forces the old Classic input. Moteur (scene
  already SDR) keeps Classic.
- Model tuning and preset are sent on every NR method; the create log prints
  them. New defaults: intensity 100 %, local structure 50 %, local tone 75 %,
  skin Auto, guard strength 100 %, limit 100 %, highlight protection light
  (new choice "Aucune"), white point Auto, Post-SR at render resolution.
- Deferred retirement: a normal frame returns after queueing both GPUs' waits;
  the next `run` / `setup` / `resize` (or `retired()`) settles it with the
  same bounded fence wait. Audit and qualification frames stay synchronous.
  WARP test `warp_hybrid_transport_test` checks 24 deferred frames.

## Pass 280 — mod CPU cost (2026-12-15)

- Mapped constant buffers: a 16-entry table instead of `unordered_map`
  (no allocation or hashing per Map/Unmap).
- `mayHoldSize`: SSE2 scan, 4 words at a time (equivalence-tested against the
  scalar version on 200k random buffers).

## Pass 279 — locked rows, aim dot (2026-12-15)

Owner's requests: rows that cannot work with the options already chosen are
shown unavailable; a small dot instead of the game's crosshair, as an extra
option (off keeps no crosshair and no dot).

- Locked rows: the options selector of the game (ActionScript C_Selector)
  reads a row field `bIsLocked` into `m_bIsLocked` (no arrows, no change;
  seen in the 2026-12-12 dump next to sLocCurrentValues / iCurrentValue /
  bIsNvidia). The add-row function 0x13df890 pushes each field into global
  arrays with 0xdc10 (narrow key) + 0x13d8700 (set field, releases key and
  value) and commits them in 0x13de270, so a field set just before it belongs
  to the same row. `detail::lockReason(settings, row, nrBuild)` gives the
  reason, written first in the row description ("Indisponible : ...").
  Values are kept; a change reaching the apply of a locked row is ignored
  (`menu_locked_ignored`). The page shows the state of its last opening.
  Rules: mode Désactivé locks preset, method, DOF, vignette, target of
  sharpening, aim dot and NR; DLAA locks the method; HDR needs DX12, HDR
  white needs HDR; Frame Warp rows are locked (no backend); NR rows need the
  NR build, belong to the current method (DLAA = Enhanced), their settings
  need NR on, photometric settings need the photometric method (not Moteur),
  NR resolution is Post-SR and deferred application Pre-SR only.
- Aim dot (row 57, 0x7E3A, ini `aim_dot`: 0 off, 1 fine 3 px, 2 medium 5 px,
  live): white with a one-pixel dark ring, two ClearView rectangles each on
  the back buffer after final post and before the counter, only while a
  DLSS/DLAA frame was published in the last 30 presents and the right mouse
  button is up (aiming). Log `aim_dot first size= at=`.
- Not yet checked in game: that the selector greys/blocks with
  `bIsLocked=1` on the Graphics page and the tile page.

## Pass 276 — NR and the D3D12 backend in every DLSS mode (2026-12-15)

Owner's request: NR must be selectable with every DLSS mode and preset, and
with every method. Before, the Hybrid launcher, `menuHybridRequest`,
`admitHybrid` and the D3D12 backend all required Quality (the backend even
required the exact optimal Quality render size).

- `menuHybridRequest` / `admitHybrid`: modes 0-4 (DLAA, Quality, Balanced,
  Performance, Ultra Performance); 5 (game's own picture) stays off.
- `hybrid_pre_backend.cpp`: DLSS mode from the render scale (same thresholds as
  `direct_ngx_backend.cpp`), render size checked against NGX's dynamic range
  (DLAA: exact size), `InPerfQualityValue` and the preset hint of that mode,
  default preset K (L in Ultra Performance) like the native backend.
- Reduced / deferred NR need an output 1x..2x the render size: in DLAA and
  Ultra Performance they fall back to full-extent NR (`hybrid_nr_extent_full`)
  instead of stopping the backend.
- `run_direct_dlaa.ps1 -Hybrid Menu` no longer requires `-Mode Qualite` (the
  saved menu decides the mode anyway).
- The DX12 presenter row is independent: NR runs on the hybrid backend's own
  D3D12 device with either presentation path. In DLAA the NR row "Enhanced"
  applies whatever the method (DLAA has a single pipeline).
- Not done: NR inside the pure D3D11 path. The 2026-12-13 discovery saw the NR
  feature (id 18) on D3D11, but creation/evaluation on D3D11 is unproven.

## Pass 275 — Moteur blue band, DX12 display refused, 400-nit HDR white (2026-12-15)

Base: gpt-test T119 (00a5ae0, GPT's 119 commits on main 996fea6), merged into main.

- **Moteur, blue band at the bottom and right.** The 2026-12-13 Moteur trial
  (`subres_rt` lines) shows a render-size LDR target (BGRA8, no depth) right
  after the motion pass, before the depth-tested HDR passes (RGBA16 + main
  depth) and before the anchor. `subresTargets` ended the scene jitter there,
  so those passes ran unjittered over a jittered depth: the mismatch that made
  the old bottom bar (Pass 200-205). The jitter now ends at the anchor, as with
  Enhanced; the enlarged picture ends it in a frame whose anchor was not
  recognised (`subres_summary late_jitter_end=`).
- **Edge probe** (Moteur only, 4 shots per run, after 240/1200/3600/9000 DLSS
  frames): bottom 16 rows and right 16 columns of the game's small picture, of
  the game's own enlarged picture and of ours, read back without waiting.
  `subres_edges shot= src=small|game_enlarged|ours bottom_edge=r,g,b
  bottom_inner=r,g,b right_edge=… right_inner=…`: a band shows as edge values
  far from the inner ones, and the source says who drew it.
- **DX12 display.** The trial logged `dx12_not_used why=swap_chain`: Windows
  refuses a second swap chain on the game's window. GPT T90 added a
  DirectComposition chain for `E_ACCESSDENIED`; the exact code was never
  logged, so the fallback now also takes `DXGI_ERROR_ACCESS_DENIED`,
  `DXGI_ERROR_INVALID_CALL` and `DXGI_ERROR_UNSUPPORTED` (never a device loss
  or a bad descriptor). Without the presenter, the HDR row could do nothing.
- **HDR white** (row 0x7E1D, `hdr_white`): new value 6 = 400 nits. Highlights
  still rise to the display peak read from Windows (`peak=` in the `dx12`
  line); a white at the peak leaves no headroom, so 300 keeps more contrast.

## Pass 273 — E3 2014 lighting and emerald water from the owner's Golden Path (2026-12-13)

Owner's request ("a,b,c,d en 1"): lighting and water among the other mods,
the lighting from the owner's own FC4 Golden Path file (as planned for the
installer). Same route as Pass 267: nothing of the mod in this repository.

- Rows 0x7E23 "éclairage E3 2014" (ini `lighting`) and 0x7E24 "eau émeraude"
  (ini `water_color`), Jeu / Activé, next launch (restart offered).
- `private-ngx/fc4e_mods.ps1` reads `_FC4_GoldenPath.bin` (loose, or inside
  `FC4GoldenPath*.zip` without extracting it: the zip entry is read forward to
  the two packages), checks each package's SHA-256, then takes only the
  pinned files: E3 2014 Lighting = `generated\worlds\fcc_main\
  fcc_main.managers.fcb` (its three XBT textures equal the stock patch_hd
  ones, not taken); Vibrant Water = ten `graphics\_materials\*.material.bin`.
  Each file is checked against its hash and its archive key (CRC-64 ISO,
  reflected, of the lower-case backslash path; checked on
  `engine\settings\pc\defaultrenderconfig.xml` = 5c8ccadf9d542a47).
  Copies in `<work>\mods\sources\lighting|water_color\<key>.bin`.
- `-Apply` imports a chosen package that is missing (so the in-game restart
  works without a separate `-Import`), then adds the files to patch_hd with
  the HD textures if chosen (patch_hd has the highest stock priority, 0).
  None of these keys is in the Improved Graphics patch_hd (no conflict).
- Logs: `mods_script import lighting extrait ...`, `mods_script apply ...
  mods=graphics+lighting+water_color ... lighting +1/~0 water_color +10/~0`,
  `mods_menu hd_textures= lighting= water_color= applied=`,
  `menu_apply_golden`.
- Test: `audit/test_fc4e_mods.ps1` (synthetic Golden Path zip: auto-import,
  replace a stock entry, previews left out, altered copy refused).


Owner's request: continue with the other mods. Ideas from SweetFX Ultra
Realism and Golden Path (see `docs/external-source-registry.md`), our own
implementation.

- Rows 0x7E1F contrast / 0x7E20 saturation (Jeu, Léger, Fort, Réduit: +0.1 /
  +0.2 / -0.1 and +0.15 / +0.3 / -0.2), 0x7E21 exposure (Jeu, -0.5, -0.25,
  +0.25, +0.5 EV), 0x7E22 vignetting (Jeu, Désactivé). Ini `contrast`,
  `saturation`, `exposure`, `vignette`. Live.
- Grade: same pass and same target choice as sharpening / vibrance. On the
  DLSS/DLAA output (linear scene, before the game's tone mapping): exposure
  x 2^EV, contrast on the luminance in log space around 0.18 (hues kept),
  saturation around the luminance after the vibrance. On the final image
  (and in mode Off): display values, exposure x 2^(EV/2.2), contrast around
  0.5. Logs: `post_apply ... contrast= saturation= exposure=`, `post_final`.
- Vignetting: the compose pass 130fccec multiplies the picture by
  pow(1 - r², `_VignetteNoiseParams.x`) (cbuffer
  CPostFxHDRBloomEffectsParameterProvider, reflection read from the owner's
  dump); x is set to 0 when the game writes that buffer, y/z/w kept. DLAA and
  DLSS modes (needs the buffer hooks). Logs `vignette_shader`,
  `vignette_patch`, `vignette_off` in the summary.
- Film grain: the compose pass multiplies its noise by 0 (no random grain in
  this game build), so no row. Chromatic aberration (`_ColorSeparation*`) and
  lens flares: semantics not established yet, no row.
- DOF row fix: the buffer table kept the variable's byte size in bits 56-63,
  over the kind bits, so the DOF patch always read a size of 36+ bytes and
  returned: the row "flou de profondeur" never changed anything. Sizes are now
  float4 lanes in bits 56-58; the vignetting kind is bit 55.
- `menu_installed` lines were cut at 256 characters and the ini reader at
  2 KB: both enlarged.

## Pass 271 — second DLSS method: the engine's own lower resolution (2026-12-13)

Owner's request after the review of FarCry4-DLSS 0.2.1 (MIT, see
`docs/external-source-registry.md`): keep our method and add the engine's
SubResolution as a second one, to compare.

- Row 0x7E1E (index 29, after the DX12/HDR rows of the other Pass 269)
  "Enhanced : méthode DLSS" (ini `dlss_route`), shown under the
  mode row: **Enhanced** (ours: textures shrunk at creation, DLSS on the HDR
  scene, game effects at display size) or **Moteur**. No effect in DLAA and
  in mode Off. Next launch.
- Moteur (`RuntimeConfig::subres`, `quality` stays false so nothing is shrunk
  or twinned): at every Present FC64's video settings get SubResolution on at
  the mode's render size (`subres_found`, `subres_set`, `subres_refused` if
  the game's window size differs from the swapchain). Motion and depth are
  prepared at the motion pass of armed frames. After it, target bindings are
  watched: the last render-size LDR target without depth is the small
  picture, a display-size LDR target bound alone after it is the enlarged
  one. At the next binding (or the next draw into it, the HUD) DLSS runs on
  the small picture (expanded x / (1 - x), compressed back after our
  sharpening / vibrance) and the result is copied over the enlarged picture.
  An LDR target without depth also ends the jitter, anchor or not.
- The controller's "anchor" in this method is the enlarge itself: no shader
  hash decides whether a frame is upscaled.
- Logs: `subres_rt` (first 40 bindings after the motion pass), `subres_run`,
  `subres_skip`, `subres_summary` every ~20 s.

## Pass 270 — shimmer after a shadow switch: no adoption by target (2026-12-13)

e14d18b0 trial (Quality K, 4367e26): no more pixelation at the first shot,
but after switching the game's shadows (soft <-> Ultra) leaves and distant
landscape shimmered with both settings. The log shows `cdc0d2c3` and
`df5f15eb` adopted at their first draw by the Pass 267 target route, where
the earlier trials adopted `6aa862e8` after one miss: they are earlier passes
of the same chain, so DLSS ran before the real anchor (the Pass 257 kind of
shimmer). Changes:

- The immediate adoption by target is off (`kAnchorTargetNow`); its matches
  are only logged once each (`anchor_target_match ps=`).
- Only anchors found after a miss or as a reader of an anchorless frame are
  kept across launches, in `anchors-learned-v2.txt` (the v1 file may hold the
  wrong ones and is no longer read). So the first shot can miss one frame in
  the first session only; later launches adopt that anchor at its first draw.
- An adopted anchor followed in the same frame by the listed compose (not
  only the listed anchor) is dropped and becomes a pre-reader.

## Owner FOV choices

2026-12-04 — Owner requests FOV choices up to 120 degrees. Policy for future native Enhanced: independent world 50..120, weapon/vehicle/mount 75..120, step 5, Original/preserve for each, ADS separate. Lower bounds and step follow existing controlled adapter/archive conventions; no engine angle-axis or limit inferred. Updated existing EnhancedFovNative.lua world maximum from 150 to 120 and validate step 5 for both world/weapon requests; release semantics unchanged (only owned override), all endpoints and step choices regression-tested in fixture code; CI pending. Existing archive vehicle/mount/viewmodel choices already 75..120 by five. Existing FOVScaleFactor percent profile schema 100..175 preserved and not interpreted as degrees. No new settings key, actual native menu binding, script host, vehicle setter or activation. Prior pinned FC4Hook source confirms candidate CAPI names and script-thread host, but not actual runtime binding or license for copying upstream implementation. No repeat of closed FOV/TXAA campaigns; retain original archives. Need actual verified script entry/receiver before calling setters in game.

## External format comparison — 2026-12-10

See [FC6 Dunia note](https://github.com/rehan-remade/universal-modder/blob/a34eae75732d7fd5e7810abde188063e72829525/knowledge/games/far-cry-6/dunia-engine-modding-and-swf-format.md) and [FEU format note](https://github.com/rehan-remade/universal-modder/blob/a34eae75732d7fd5e7810abde188063e72829525/knowledge/techniques/dunia-swf-file-format.md). Owner-supplied Universal Modder FC6 FEU/SWF note and companion format note reviewed at a34eae75732d7fd5e7810abde188063e72829525 (MIT root; community workflow not independently reproduced). Existing Gibbed.Dunia pinned revision a43405c unchanged; rechecked EntrySerializerV09 and EntryDecompression. FC6 BigFile v11 uses different bit packing from FC4 v9; never port its offsets or D3D12 shader layout to FC4. Existing FC4 evidence is stronger: 20 original records/11 keys decoded and UEF8 structure verified; shared CSidePanel action structure and original widget library audited, original class preview assembly verified, synthetic AVM1 execution only. Native registration/receiver ABI and game execution remain unverified. FEU header normalization and merge-not-replace policy already implemented as constrained previews; no source imports, archive modification, new scan or change to rendering. Keep these references for native menu/installer after first DLAA publication. CI827 on 2c3f25baa129f3334e582f4c62afab47ee582a42 verified all five jobs successful; CI828 5/5 verified. Fresh licensed private build and five targeted fixtures still required before offline base trial; no SDK/game validation claimed.

## CryHook5 — script-system reference, not a native menu implementation

Pass 110 — CryHook5 native scripting reference and CI reconciliation: Owner reference Force67/CryHook5 archived repository, revision 31b83c90faf02f1d3e9bb549abd3614b9a451466, reviewed README, LICENSE, D3DHook, ScriptSystem, Menu, Init, Game, ContentDumps, CustomText and InputHook. License: code/cryhook5 GPLv3; shared hooking code separately permissive (MIT-style), bundled vendor licenses not fully audited. No imports. ScriptSystem uses signature-resolved engine Lua state, ExecuteString/ExecuteFile and closure/field registration; ContentDumps entire implementation disabled by #if 0, CustomText initializer returns immediately. These are source-level leads only, not operational exports or evidence of FC4 ABI. D3DHook shows FC5 factory/Present call-site differences between builds, but uses raw global swapchain pointer, unchecked COM initialization, direct vtable patching without demonstrated protection restoration, and legacy Present drops flags; no validated resize/teardown or NGX temporal route. Init runs substantial work in DllMain; Menu executes Lua from ImGui drawing path without established game script-thread ownership; arbitrary local script loading and F8 overlay are not accepted Enhanced design. No copying offsets, signatures, hooks, loading third-party DLLs, authentication checks, or changing game assets. Future FC4 work after DLAA: require exact build identity and unique validated script entry/registration context, script-thread and VM epoch ownership, typed limited callbacks, explicit lifetime and rollback; distinguish Lua/C++ bridge from Scaleform/AVM1 host receiver. Existing FC4 FOV adapter and original menu evidence remain unchanged; no repeated receiver/FEU scans. No new evidence for current FP16 raster refusal or first NGX evaluation. Prototype CI827 5/5 verified on 2c3f25baa129f3334e582f4c62afab47ee582a42, private build and five targeted checks/receipt still required before short reversible offline main campaign AA Off trial. CI829 run 48485460769: 5/5 successful, verified; CI830 run 48485732538: 3/5 successful, not fully verified. No runtime change or game validation.

## Pass 269 — "affichage DX12" and HDR (2026-12-13)

Owner's request: HDR for the Odyssey G70B (HDR400), DX12 display as an option
(off by default), later frame generation on it. Idea of the DX12 presentation
from the FarCry4-DLSS mod (MIT, see external-source-registry.md); our code.

- Rows 0x7E1B "affichage DX12" (ini `dx12`, next launch, restart offered),
  0x7E1C "HDR" (ini `hdr`, live), 0x7E1D "luminosité HDR" (ini `hdr_white`:
  0 = Windows "SDR content brightness", 1..5 = 100/150/200/250/300 nits, 6 = 400 nits since Pass 275).
- native-runtime/dx12_present.cpp: at the game's Present, the back buffer is
  copied (SDR) or converted (HDR pass) into a D3D11 texture shared with a D3D12
  device on the same adapter; D3D11 waits on the GPU for the previous copy,
  D3D12 waits for this frame, copies into its FLIP_DISCARD chain (3 buffers,
  tearing when the game's sync interval is 0) and presents. At most two frames
  queued. Not used in exclusive fullscreen, with a flip or MSAA game chain
  (log `dx12_not_used why=`).
- HDR: our chain becomes FP16 scRGB only when Windows HDR is on for the
  display (ColorSpace G2084). Paper white = row or Windows SDR white level
  (DisplayConfig), peak = DXGI MaxLuminance (400 assumed when unknown). The
  picture is the game's picture made linear at paper white. In DLAA/DLSS modes
  the compose pass 130fccec is copied (t0 scene, t2 bloom before the draw, RT0
  after): where the back buffer equals RT0 (no interface), scene pixels above
  1.0 get H(y)/T(y), T = the game's curve, H = T up to the knee then an
  exponential shoulder with T's slope towards peak/paper. Interface and mode
  "Désactivé" stay at paper white. Final-image sharpening is skipped while HDR
  runs (it would hide the scene from the interface test).
- Logs: `dx12 frames= size= format= tearing= display_hdr= hdr= paper= peak=
  max_lum= hdr_frames= expanded= sources= present_ms=` every 1200 frames,
  `hdr_capture slot=`, `dx12_present_failed`, `menu_apply_display`.
- Test: warp_dx12_present_test (curve, SDR and forced-HDR frames, resize;
  skipped where WARP cannot share between D3D11 and D3D12).

## Pass 284 — mode Désactivé per-chain rates, dot always on, grade highlights (2026-12-15)

Trial ac1c0b7 (19:02 Enhanced Quality, 19:12 mode Désactivé): still no counter
or dot in mode Désactivé (the one bound chain ran at ~1100 fps, GPU ~0.6 ms, in
play), the dot vanished whenever the mouse moved, and strong contrast or
saturation made some lights (red candle glows) far too bright.

- Mode Désactivé: no single bound chain any more. Every chain gets an id
  (private data, no COM reference) and a smoothed present interval. We draw
  (final pass, dot, counter) on each chain of the drawing device that presents
  at a game rate (interval >= 2 ms; the first 8 presents are drawn) and skip faster ones. If
  only a chain of another device presents at a game rate for 2 s, the drawing
  device follows it (final pass and counter are recreated). Pacing and Reflex
  markers follow one primary chain. Logs `lite_chain_seen id= same_device=
  size= fmt= visible= foreground= windowed= swap= buffers=` (first sight),
  `lite_chains primary= id:fps=:dev=:size=:drawn=:fast=` (~10 s),
  `lite_chain primary=`, `lite_device_switch`.
- Aim dot: the Windows cursor moves in play too, so the Pass 283 cursor rule
  hid the dot. Removed: the dot shows in play whenever the row is on, hidden
  only while the right mouse button is held.
- Grade (post pass on the DLSS output): the contrast gain fades back to 1x
  between luminance 1 and 4, and saturation / vibrance never lift a channel
  more than 25% above the pixel's brightest channel (in the compressed HDR space 0.9 -> 0.99
  is x9 -> x99 once expanded). Final-image pass with HDR: contrast slope fades
  to 1 at both ends, same channel cap.
- NR rows need the NR build (`-HybridExperiment`, launched with `-Hybrid Menu
  -ConfirmExperimentalHybrid`); with NR off it runs the native route. Test
  blocks now always use it.

## Pass 285 — Golden Path Mouse Fix row (2026-12-15)

- Row 60 (0x7E3D, ini `mouse_fix`: 0 game, 1 on), next launch: the Mouse Fix
  package of the owner's own Golden Path file
  (`actionmaps\inputactionmapcommon.xml`, key 36a67ce0d3c22326, not in the
  stock patch_hd) is merged into patch_hd by `fc4e_mods.ps1` like the
  lighting and water rows. The file still imports the player's own bindings
  (`%APPDATA%InputUserActionMap.xml`). Log `menu_apply_golden mouse_fix=`,
  `mods_menu ... mouse_fix=`.
- Better Reflections not taken: whole render config, its only reflection
  change (Ultra 2048) is already row "reflets de l'eau".

## Pass 286 — menu scanner almost free in play (2026-12-15)

Owner's 25 min trial (19:49, freeze dump): the menu's scan thread used about
4 min of CPU (150-280 MB of private memory read every 250 ms). Owner: it must
cost nothing. FC64.dll memory still cannot be written (Pass 242), so the
options page objects are still found by reading memory, now only when needed:

- fast (as before: regions up to 1 MB every 250 ms, larger ones 64 MB a time):
  the first rounds, while no DLSS/DLAA frame has been published for 1.5 s
  (loading screens, menus without a 3D picture) and for 10 s after the game's
  options row count (FC64 0x2e457d8) changes, i.e. an options page was built;
- catch-up: when play resumes after at least 3 s without a published frame (a
  load), one full pass over the large regions (config objects, weapon
  properties created by the load);
- otherwise (play, and mode Désactivé, which publishes no frame): every 2 s
  only the small regions not read before (key: base, size, protection; all of
  them every 30 s), plus 32 MB of the large regions every 2 s only when a
  weapon row (FOV, aiming sensitivity, aiming zoom) is set or in mode
  Désactivé: weapon properties also appear in play. A weapon met for the first
  time in play can take up to about two minutes to get its row values.
- The apply of the objects already found (a few stores) still runs every
  250 ms.

Runtime: `fc4direct::inPlay(ms)` (time of the last published frame). Logs
`menu_scan_state fast|catch_up|slow round= play= lite=` (first 60 changes),
`menu_scan_catch_up_done`, and every ~5 min
`menu_scan_cost ms= fast= slow= idle= catchups=`.

Freeze of the 19:49 trial (owner's 7 GB dump, no exception: the game hung,
main thread waiting for a job). The job thread looped in FC64 0x12c2b10, the
HUD karma meter (object at HUD +0x878, vtables 0x287ff50 / base 0x287ff00):
it adds the karma change to the points of the current rank (+0x144,
unsigned), then moves up while the points cover the next rank's step
(0x144ced0: steps of the 8 ranks 1000 / 2200 / 3600 / 5200 / 7000 / 9000 /
12000 / 16000, 0 past the last). Dump values: change -50 (machete on a
friendly), points 0xfffe88ce, rank 0x531b7951: a loss larger than the points
wraps them, so the loop never ends. The game's own bug (no Enhanced write
touches karma); FC64 code cannot be patched, so a watchdog thread (normal
priority, every 50 ms, two reads per meter) finds the meters with the same
scans and, when the points went negative or the rank ran past 64, sets the
points to 0 and the rank to one below the last sane rank: the loop's next
step ends it (a stall of at most ~50 ms). Only the meter's display state is
touched. Logs `karma_meter n= at= rank= points=`, `karma_meter_repair`,
`karma_meter_skipped`.

## Pass 287 — Golden Path startup videos and sharper sights rows (2026-12-15)

Owner: take the rest of the Golden Path packages proposed on 2026-12-15.
Two more packages of the owner's own Golden Path file, merged into patch_hd
at launch by `private-ngx/fc4e_mods.ps1` like Mouse Fix (next launch):

- row 61, 0x7E3E "Enhanced : sans vidéos de démarrage" (ini `no_intro`): No
  Startup Videos, its empty video under the three logo videos' paths
  (nvidia, ubisoftlogo, fcc_logoshort_wsound);
- row 62, 0x7E3F "Enhanced : viseurs plus nets" (ini `sharp_sights`): Ceano's
  Sharper Vanilla Sights, 5 sight textures (handguns, rifles, recurve bow;
  sniper scopes unchanged).

A pinned golden file may now name its zip entry (`entry`) when the package
stores it under another name than its archive path (one entry, three
videos). Logs `menu_apply_golden no_intro= / sharp_sights=`, `mods_menu ...
no_intro= sharp_sights=`. Disable Objects Flashing is not taken: it patches
FC64.dll on disk. Next free row 63 = 0x7E40 (the menu test allows 64 rows).

## Pass 288 — karma meter freeze fixed at its cause (2026-12-15)

Known Far Cry 4 bug (also on consoles, PCGamingWiki): with the karma
indicator off (`GamerProfile.xml` `KarmaIndicatorEnabled="0"`), losing karma
(hitting an ally) can freeze the game; players work around it by turning the
indicator on. Owner: keep the indicator off and never freeze.

The loop (owner's dump, Pass 286): meter slot 9 (FC64 0x12e7240) shows the
popup and returns false when the indicator is off; 0x12c2b10 then does
`points += change` on an unsigned field (+0x144) and moves up ranks while the
points cover `step(rank)` (0x144ced0: difference of the cumulative table,
0 past the last rank). Invariant needed for the loop to end: after the add,
0 <= points < sum of the steps left. Broken by a loss larger than the points
(wraps to ~4 billion) and by a gain past the last rank (step 0 forever).

Fix (`direct-dlaa/karma_meter_policy.hpp`, `fc4karma::decide`): each meter
found by the scans gets a copy of its vtable (data only, like the options
pages; both vtables share slot 9) whose slot 9 calls the game's and, only
when it returned false, looks the rank table up the same way 0x12c2b10 does
next (0xdfadc0, 0x724220, record +0x30) and sets the meter's points so that
the game's own add lands in [0, steps left - 1]: a loss shows an empty bar of
the current rank, a gain past the last rank a full bar. Finite cases (every
case that would end anyway) are left exactly to the game. The real karma
score and its progression, the popup path (indicator on) and the rest of the
HUD are not touched; independent of the DLSS mode (the menu module runs in
every mode, Désactivé included). The function bytes are checked first
(`karma_guard_ready hook=`), and the Pass 286 watchdog stays as a last resort.

Tests (`enhanced_menu_test`, owner's table 1000 ... 16000): the dump case
hangs unguarded; losses below, equal to and above the points; a rank change;
a gain past the last rank; broken points; a rank past the table; a table
without steps; and a sweep of every rank, points and change (-20000..20000)
where the guarded loop always ends and no finite case is changed. Logs
`karma_meter ... guarded=`, `karma_change n= change= popup=` (first 12),
`karma_guard n= change= points= rank= ranks= shown= action=` (first 30).
In game: hit an ally with the indicator off and on, at low and high points.

## Pass 289 — Reflex 2 (Frame Warp) live on the Enhanced method (2026-12-15)

Row 38 (`latewarp_enhanced`, 0x7E27) is now live: "Reflex 2 - Enhanced
(Frame Warp)", Désactivé / Activé, applied immediately. Locked in mode
Désactivé, on the Moteur and Hybride methods (DLSS modes; DLAA ignores the
route), with DX12 HDR on and with DLSS NR on for Enhanced. Rows 39 and 41
stay locked. Classic Reflex is unchanged and should stay on.

Per frame (`frameWarpPresent`, before the final grade, the aim dot and the
counter):

1. Rendered camera: the game's camera cbuffer (928/960 bytes, column-major,
   projection at word 120, view at 140, RH reverse-Z) is shadowed on Map /
   UpdateSubresource and decoded when the main pass binds it
   (`framewarp_live.hpp` `decodeCamera` refuses anything that is not a
   rigid view and a symmetric reverse-Z projection with the display aspect).
2. Hudless image: the compose pass (shader 130fccec) writes the finished
   scene before the HUD; its RT0 is copied right after that draw.
3. HUD layer: `framewarp_pass.hpp` splits the back buffer: scene = hudless
   copy, UI = back buffer with alpha = smoothstep(1.5/255, 3.5/255,
   max |final - hudless|) (same threshold as the HDR presenter); depth is
   point-sampled to display size; motion vectors are zero (rotation only).
4. Late camera: the mouse counts the game consumes (DirectInput
   GetDeviceState/GetDeviceData and Raw Input, observe only, never altered)
   are regressed against the camera's yaw/pitch per frame at lags 0..3.
   With a lag of at least one frame (the render thread is behind input), the
   counts the game has already read but not yet rendered give the late turn;
   `rotateView` applies it to the rendered view (position kept). Warp only
   when trusted: lag >= 1, r² >= 0.6, mismatch < 0.35, turn < 0.06 rad.
5. NGX Latewarp (Reserved15, D3D11 backend) evaluates with the rendered and
   target matrices; the output is copied (RGBA8) or drawn (BGRA8, sRGB) to
   the back buffer. Still frames (turn < 2e-5 rad) cost no GPU work.

The SR feature recreate drops the warp feature (`ngx_latewarp_dropped`) and
it is created again next frame. 30 failed creations or 8 failed evaluations
turn it off for the session (`framewarp_off why=`). The launcher stages the
exact SR / Latewarp pair (`runtime-latewarp`) whenever the reviewed
`nvngx_latewarp.dll` 310.7.0 is found, also with `-Hybrid Menu` (NR off uses
the D3D11 backend).

Logs: `proxy_latewarp ... live=`, `framewarp_on`, `framewarp_inputs hooks=`,
`framewarp_first_warp`, `framewarp_refused why=` (moteur_route, hdr_output,
back_buffer, back_buffer_format, hudless_size, no_depth), `ngx_latewarp_*`
and every ~20 s `framewarp_summary frames= warped= still= no_camera=
no_hudless= untrusted= ... source= lag= up= r2= k_yaw= k_pitch= mismatch=
trusted= avg_turn_mrad= di_calls= raw_calls=`.

Tests: `framewarp_live_test` (view rotation, camera decode accept/refuse,
predictor with lag, scale, axis, menu freeze, no camera, lag 0 never
warped) and `warp_framewarp_pass_test` (WARP: scene/UI split, HUD alpha,
noise ignored, depth sampling, zero motion, both publish paths).
Limits of this first version: translucent HUD pixels become opaque UI,
disocclusion at the screen edges is filled by NGX, no translation warp.

## Pass 290 — 240 fps cap in menus, first clean-up (2026-12-15)

Trial 2026-12-15 19:49: the game's menus and loading screens ran at ~1100
fps (`frame_ms_avg=0.91`), full GPU load and one CPU core busy for nothing.
`menu_pacing.hpp`: when the work between two Presents stays under 2.5 ms for
60 frames in a row (gameplay at 4K is never near 400 fps), Present is delayed
to 240 fps (high-resolution waitable timer); one slower frame leaves the cap
at once. Main and lite (mode Désactivé) paths, main chain only. Log
`menu_cap on n= work_ms=` (first 8). Test `menu_pacing_test`.

Clean-up: `docs/archive/` (2.1 MB copy of the pre-direct main, unreferenced)
and the unused `noteLoadTwins` removed.

## Pass 291 — less mod cost per frame in DLSS modes (2026-12-15)

From the 19:49 trial (Quality K, heavy zone): mod CPU 1.4 ms per frame, of
which the constant updates (≈3000 Map/Unmap) 0.72-0.87 ms; mod GPU depth
stand-in 0.39 ms per frame (3 SV_Depth passes at 4K).

1. CPU, constants: a constant buffer whose WRITE_DISCARD updates never held a
   screen size for 2048 updates in a row goes "cold": the game writes it
   straight to the driver's mapping again (no copy, no scan), and one update
   in 32 is still copied and scanned. A size seen on such a re-check pins the
   buffer as watched for the session. Camera-sized buffers (928/960 bytes,
   Frame Warp) never go cold. `cpu_split ... cb_cold= cb_cold_skips=
   cb_pinned=`.
2. GPU, depth: when a post-anchor depth twin is filled from the same depth
   as the pre-anchor full-size stand-in, and nothing wrote that depth (or the
   stand-in: a draw with depth/stencil writes, a command list) since the
   stand-in was filled, the stand-in is copied (CopyResource) instead of a
   new 4K SV_Depth pass; a lazy stencil still pending is queued for the twin.
   Log `quality_depth_reuse` (first 4).

DLAA (no render-scale textures) is not affected. To check in game: no
flashing or misplaced shading in DLSS modes; compare `cpu_split` const and
`gpu_split depth=` with the 19:49 trial.

## Pass 292 — menu in English unless the game is in French (2026-12-15)

Owner request: every mod option in English when the game is in English, and
kept in French when the game is in French. Rule: French for a French game,
English for every other language.

- Language: Ubisoft Connect's `UPLAY_INSTALLER_GetLanguageUtf8` (from the
  loaded `uplay_r1_loader64.dll` / `uplay_r164.dll`, called under SEH), else
  Windows' display language. Read once, at the first row added. Log
  `menu_language source=uplay|windows value=<tag> english=0|1`.
- `direct-dlaa/enhanced_menu_text.hpp`: 212 French → English lines (row
  names, descriptions, values, lock reasons, restart prompt). The French
  source text stays the key; strings without a line (DLAA, K, 90°, 100 nits)
  are shown as they are. Locked rows read `[UNAVAILABLE] ...` /
  `Unavailable: <reason>. ...` in English.
- Lock reasons now use `\u` escapes like the rest of the file (they were raw
  UTF-8, read differently by MSVC without `/utf-8`).
- `enhanced_menu_test`: every lock reason of every settings combination has
  its English line, one line per French string, French kept for French.

To check in game: game in English → all Enhanced rows in English; game in
French → unchanged.

## Pass 293 — DLSS Frame Generation (2026-12-15)

Owner request: real frame generation (DLSS-G), not the driver's Smooth
Motion. Row 63 (`0x7E40`, `frame_gen`): Désactivé / x2 / x3 / x4. It is the
last free row (64 rows).

- Needs: Enhanced method with DLAA or a DLSS mode, the DX12 display row, no
  HDR, no DLSS NR (locked rows say why, in both languages). Frame Warp
  (row 38) is locked while frame generation is on. Changing the row from off
  to on asks for a restart (Streamline must start before the D3D12 device);
  x2/x3/x4 and off apply live once it started.
- Launcher (`run_direct_dlaa.ps1`): finds `sl.interposer.dll`,
  `sl.common.dll`, `sl.dlss_g.dll`, `sl.reflex.dll`, `sl.pcl.dll` (same
  folder, newest) and `nvngx_dlssg.dll` under `-FrameGenDir` or the owner's
  DLL folder, accepts only valid NVIDIA signatures, copies them to
  `runtime-framegen` and passes `FC4_DIRECT_FRAMEGEN_DIR`.
- `native-runtime/frame_gen.cpp`: Streamline DLSS-G, Reflex and PCL on the
  presenter's D3D12 device (manual hooking, DXGI factory proxy). Before each
  Present: depth (reverse Z), motion vectors (UV, scale 1), the image without
  HUD when its format matches, camera matrices and jitter from the frame DLSS
  just used (`direct-dlaa/framegen_math.hpp`, tested by `framegen_math`).
  Generation waits for 4 game frames in a row and pauses in menus; Present
  uses sync 0 while generating. If the window refuses the flip chain, a
  child window is used. Our NVAPI Reflex hands over to Streamline's
  (`reflex_handover to=streamline`).
- Safety: signature check of the interposer, a crash flag file
  (`%LOCALAPPDATA%\FarCry4Enhanced\framegen-starting.flag`, generation
  stays off at the next launch if the game died while starting it),
  slShutdown before the process exits.
- Logs: `proxy_framegen`, `framegen_loaded`, `framegen_ready max=`,
  `framegen_off why=`, `framegen_input_refused why=`, `framegen state=`,
  `framegen_on/off`, `framegen_summary` (~20 s: real, generated, shown per
  real frame, status, VRAM), `streamline <message>`.
- CI compiles it with the pinned public Streamline headers; the first run
  is in game.

## Pass 294 — frame generation and DLSS together (2026-12-16)

First trial of Pass 293 (owner, 15:31 local): Streamline started (the game
window refused the flip chain, the child window worked, `framegen_ready`),
but the D3D11 DLSS backend then refused to start because `sl.interposer.dll`
was loaded (`backend_broken mode=dead last_backend=0x80070057`), so the
DLSS modes showed a black picture. Fixes:

- `direct_ngx_backend.cpp` no longer refuses when Streamline is loaded.
- Streamline starts NGX with the DLSS backend's project id
  (`FC4_ENHANCED_NGX_PROJECT_GUID`) and engine version, as FarCry4-DLSS
  does (one NGX per process). Log `framegen_loaded ... project=dlss`.

## Pass 295 — "Paramètres avancés" tile slow to work (2026-12-16)

Trial 2 (owner, 15:35 local): the tile did nothing for minutes. The menu
scanner switched to its slow play mode (`menu_scan_state slow play=1`)
while still in the main menu, because the main menu draws a 3D scene
through DLSS (a published frame). The page object was found only at round
360, and only then was the tile's handler registered. `inPlay()` is now
false while the menu frame cap (Pass 290) is on, so the scanner stays fast
in the main menu and the pause menu.

## Pass 296 — Reflex 2: no jerky turns, HUD kept (2026-12-16)

Trial 2 of the 16th (owner): the picture jerked when turning and subtitles
looked transparent. Log: warps were made (`warped=1119`), but about half the
frames were not (`untrusted=835`), with `lag=1 r2=1.000`.

- Jerks: the late turn was "the counts of the last `lag` frames". FC4 reads
  the mouse on its own thread, so a frame's counts reach the presented
  camera now or one frame later: some counts were shown twice. Now the
  camera angle is tied to the running count total. When the mouse and the
  camera are both still, nothing is pending: that moment anchors the
  offset, and two such moments give the exact counts-to-angle factor. While
  moving, the late turn is exactly the counts the camera does not hold yet.
  Warping waits for two agreeing measures (`calibrations=`), and stops until
  the next still moment when the camera does not follow the mouse (menus,
  vehicles: `dropped=`). Test: random timing, sweeps, menu, no camera.
- Subtitles: the warp's output was not seen to hold the HUD (GPT T52 test),
  so the HUD came and went between warped and plain frames. The publish
  step now lays the HUD over the warped picture itself, and the HUD mask
  grows by 2 pixels (text edges and soft shadows). `framewarp_summary` adds
  `anchored= calibrations= rejected= dropped= ui_grow=`.

## Pass 297 — counter with frame generation, Reflex 2 without stops (2026-12-16)

Frame generation trial (owner, 16:10 local): `framegen_summary
shown_per_real=2.00`, about 50 rendered frames per second (65 without
generation: it costs about 5 ms of GPU per frame in 4K), so about 100 on
screen, but the counter showed 50. The counter now shows the images on
screen while generation runs: rendered rate x shown/real (measured over 32
rendered frames from the presenter's counts), frame time divided the same
way, and `X2`/`X3`/`X4` after `FPS` (new X glyph).

Reflex 2 trial (owner, 16:15 local, with a video): still jerky. Log: about
4 moving frames in 10 not warped (`untrusted=1359 warped=1770 dropped=24`):
a k off by about 1 % built up over long turns until the bound check dropped
the warp, which then stayed off until the next still moment, and the
picture jumped back by the late turn each time. Changes (framewarp_live.hpp):

- The pending turn must lie between none and all of the last two frames'
  counts; outside, the pending reference follows to that edge (the
  still-to-still measure of k keeps its own anchor). The warp is dropped
  only when the camera follows less than half of the frame's counts twice
  in a row (menu, vehicle). Log `corrections=`.
- Once two measures of k agreed, a later differing measure refines k without
  stopping the warp.
- The shown late turn eases in over 4 frames and eases out (halving) when
  trust is lost.

Test: k 2 % off with 1400 frames of turns and no still moment: the warp
keeps going, the late turn stays within the last two frames' counts, no
jump larger than that.

## Pass 298 — Frame Warp trace (2026-12-16)

Trial 16:45 (Pass 297): still jerky by the owner's account. The warp ran
mostly in the last minute (`warped=478 untrusted=162` in that window,
`corrections=238 dropped=5`) with `avg_turn_mrad=30` (one whole frame of
counts, as `lag=1 r2=1.000` says). The counts and the predictor agree, so
the remaining cause needs to be seen frame by frame. New log lines:

- `framewarp_calibration n= k= verdict=a|g|r k_now= trusted=` (first 30
  still-to-still measures: accepted, agreed, rejected);
- `framewarp_trace_start burst=` then up to 240 `fwt` lines per burst (two
  bursts: once k is first measured, then a minute later), only for frames
  where the mouse or the camera moves: `c=` this and last frame's counts,
  `turn=` camera turn this frame, `yaw= pitch=` camera angles, `pend=` the
  predicted late turn, `out=` what is shown, then the predictor's flag
  (N no camera, S still, D dropped, C corrected, W pending, U not anchored)
  and T when trusted. Angles in mrad.

## Pass 299 — "Paramètres avancés" tile in the main menu (2026-12-16)

Owner, Pass 298 trial: the tile did nothing again. Every log of the day
shows the same thing: the main menu draws its 3D scene through DLSS at
~125 fps (7.8 ms a frame), above the 2.5 ms of the menu frame cap, so
Pass 295's rule (`inPlay()` false while the cap is on) never applied
there. The scanner went slow (`menu_scan_state slow play=1`) and found the
main menu's page object only by chance; the tile worked in the pause menu
(cap on) only.

The Frame Warp counters gave the signal: `no_camera` grew on every main
menu frame and never in play. The game camera (upload bound at VS b0 with
the main depth) is now tracked for everyone (`CameraWatch`, every frame
with DLSS upscaling, Frame Warp or frame generation, one frame in 8 with
DLAA), and `inPlay()` needs that camera in the last 1.5 s. Should the
camera never be found, published frames alone count again after 3 minutes
of them (log `menu_play_rule camera=never fallback=published_frames`).
`menu_scan_state` lines end with `camera=` (camera found once since start).

## Pass 300 — locks shown live, reason in the name, Frame Warp F7 test (2026-12-16)

Owner: with HDR switched on, "luminosité HDR" stayed greyed, and a locked
row's reason is never seen (a locked row cannot be selected, so its
description does not show).

- The reason now goes in the row's name: `[INDISPONIBLE : <raison>] <nom>`
  (`[UNAVAILABLE: <reason>] <name>` in English).
- When an applied change locks or unlocks another row, the Enhanced page is
  built again right after the Apply (`menu_relock rebuild`), with the game's
  own handler 0xf9a770 (it only reads the page; the tile click does the
  same).

Frame Warp, trial 17:01 (Pass 298 trace): `fwt` shows the predicted late
turn equal to the next frame's camera turn on every traced frame (lag 1,
k = -0.000592 rad/count, trusted). The prediction is right, yet the owner
sees jerks with the warp on only, so the turn given to NGX is checked in
game: F7 cycles 1 normal / 2 opposite sign / 3 half / 0 the pass with no
turn; the counter shows the digit after F7, log `framewarp_variant v=`.

## Pass 301 — Reflex 2 smooth, diagnostic tools removed (2026-12-16)

F7 trial 17:32 (owner): 1 (full turn) jerky, 3 (half) and 0 (no turn)
smooth; vegetation distance and preset M do not change the far leaf
shimmer. With the traced late turn equal to the next frame's turn, a full
turn that jerks and a half turn that is smooth mean NGX moves the image by
twice the rotation between the rendered and target cameras it is given.
The turn sent is now half the predicted one (`kNgxTurnScale`): the shown
frame matches the next frame's view, one frame less of mouse latency.

Removed (they ran or held memory in normal sessions, or only served closed
investigations): F7 variants and the digit after the counter, the `fwt`
trace bursts and `framewarp_calibration` lines, the start-of-session scene
probe and texture probe (shader scans for DLAA, a map of every large render
target, `scene_pass` / `tex` lines), the Pass 227 capture (bytecode copies
of every vertex shader with DLSS upscaling, up to 64 MB), the Moteur edge
probe (staging readbacks), the pixel-shader bisection and F9 variants
(`-Diag`, `FC4_DIRECT_DLSS_DIAG`). The Latewarp capture route stays (opt-in,
off unless `FC4_DIRECT_LATEWARP_CAPTURE` is set; no cost when off).

## Pass 302 — scene depth refilled only when written (2026-12-16)

Trial 17:32 (DLSS Quality, about 73 fps, GPU-bound): the mod's GPU work was
about 1.1 ms per frame, of which `depth=0.42/3` (three 4K depth passes) and
the Pass 291 reuse never ran (no `quality_depth_reuse` line). The full-size
stand-in of the scene depth was marked stale every time the game bound the
scene depth itself, even for passes that only test depth. It is now stale
at the first draw that can write depth or stencil while the scene depth is
bound (`sourceWriteCheck`), at a clear or copy into it (as before), and
after any command list (deferred work may write it). `gpu_split` ends with
`depth_standin= depth_twin= depth_reuse=` (fills of the sampled frame).
Not covered: indirect draws (not hooked), which FC4 is not seen to use
for depth writes.

## Pass 303 — Reflex 2 while aiming: one turn speed per zoom (2026-12-16)

Trial 18:09 (Pass 302): Reflex 2 better than before, still jerky at times,
and jerky all the time while aiming a weapon. Log: `corrections=891` for
2570 warped frames and `k_yaw` drifting from -0.000592 to -0.00054.
Aiming narrows the field of view and the game turns less per mouse count
there. With one k, every aimed frame showed the hip-fire turn and the next
frame came back (constant jerk), and the aimed still-to-still measures
pulled the hip-fire k down (jerks after aiming).

The predictor now gets the projection's focal length and keeps one
calibration per zoom (up to 6, least recently used replaced). While the
zoom changes nothing is shown and the anchor ends (a still moment, also
during the change, anchors again, but never measures k across a change).
A zoom seen before warps again with its own k from the next still moment.
A new zoom warps once a measure agrees with the k it came from (same turn
speed, e.g. sprint) or once two of its own measures agree.
A sensitivity change in the options used to stop the warp for good (every
later measure was more than 50 % off k and rejected); now two measures in a
row that agree with each other and that the camera follows replace k (and
scale the pitch k alike). `framewarp_summary` adds
`zoom_changes= focal= sensitivity_changes=`. `gpu_split` splits the
twin depth fills: `depth_twin_compute=` (before the anchor, for compute
readers) and `depth_twin_post=` (after it).

Trial 18:09 also showed `depth_standin=0 depth_twin=3 depth_reuse=0`: the
three 4K depth passes (`depth=0.42/3`) are twin fills, not stand-in fills,
so Pass 302 did not lower them; the new split says which path to target.

## Pass 304 — Reflex 2 keeps the weapon still (2026-12-16)

Trial 18:2x (Pass 303): aiming smooth now (`zoom_changes=16`, focal 1.570
hip / 1.731 aimed, k -0.000592 / -0.000528), but slight jerks without
aiming, "as if the weapon caught while the picture moves". The weapon is
drawn in the scene, so the warp turned it with the world by the late turn
and the next frame put it back where the game draws it: it shook while the
world turned smoothly (less visible when aiming, where turns are slower).

The split pass now puts every pixel nearer than 1 m (`kViewmodelMeters`,
reverse-Z depth `B / d - A` from the frame's projection,
`depthAtDistance`) into the unwarped layer with the HUD, grown by
`kUiGrow`. Under it, the scene takes the colour of the nearest farther
pixel along x or y (up to 48 pixels, 3-pixel steps), so the warp shifts
world colour, not a copy of the weapon, into the strip beside it. A wall
closer than 1 m stays unwarped too. WARP test: weapon rows in the layer,
world untouched, fill colour from past the edge.

Also answered: the counter's latency (render pipeline) does not change with
Reflex 2; the warp shows the turn one frame earlier (~14 ms at 70 fps).

## Pass 305 — DX12 output and frame generation in exclusive fullscreen (2026-12-16)

Owner asked to take point 2 of the FarCry4-DLSS update of 2026-12-14
(credited in `docs/external-source-registry.md`). In exclusive fullscreen
Windows shows only the game's own chain, so our Direct3D 12 chain refused to
start (`dx12_not_used why=exclusive_fullscreen`) and frame generation and
the DX12 row did nothing. While the DX12 output is wanted (row on, presenter
not given up), the game's chain now has SetFullscreenState (window made
borderless and screen-sized, restored when the game leaves fullscreen),
GetFullscreenState (TRUE for the game) and ResizeTarget (ignored) answered
by us, and a real fullscreen (setting at launch, Alt+Enter) is left before
our chain shows a frame. Our own calls (`tInside`) reach DXGI unchanged, so
the presenter still sees the real state. Logs: `dx12_fullscreen hooks=ok`,
`dx12_fullscreen left_exclusive hr=`, `borderless=1/0`. Off when the DX12
row is off: the game's fullscreen requests go to DXGI as before.

## Pass 306 — weapon layer off, depth profile logged (2026-12-16)

Trial 18:44 (Pass 304): with fast turns the pistol showed twice and a band
along the bottom of the picture looked transparent. Both fit a depth test
that found "nearer than 1 m" over a whole bottom band: that band went to the
unwarped layer (seam with the warped picture), and the fill found no far
pixel within 48 px, so the warp still shifted a copy of the pistol beside
the unwarped one. The depth given to the warp is not what the threshold
assumed there. The weapon layer is off again (Pass 303 behaviour); the
warp logs `framewarp_depth near= a= b= mid=16 values right=16 values` (the
centre column and a column at 72 % of the width, top to bottom, of the
display-size depth given to NGX) after 300 warped frames, then every 1200,
12 lines at most, to set the layer from measured values.


## Beta stability — 2026-12-30

Nexus feedback: DX12 black screen on one machine (owner reports DX12 works), RTSS 1 FPS resolved by disabling application detection, Steam no menu, asset-streaming stutters. Keep existing Reflex 2 default off and exact build guard intact.

- DX12: child presentation window begins hidden, reveal only after copy submission; hide on native fallback, pause FG, detach composition. Non-S_OK statuses do not count as presented frames. Retire ordinary failed HWND chain only with tracked completed work; never release a Streamline stand-in on failure. Existing DX12 successful route remains available. WARP regression checks status classification; actual GPU/FG child route requires in-game qualification.
- Steam: detect registered Steam libraries and appmanifest 298110; installer warns if either game hash is not qualified. No new supported hash or engine offset is asserted. Collect exact version and hashes for later qualification.
- RTSS: warn in installer when process is present and log loaded hook DLL at proxy startup. No changes to RTSS settings or automatic unloading.
- Streaming: existing timing log and native streaming options are retained; no speculative increase of per-frame budget. Compare matched vanilla/mod runs to distinguish CPU streaming from presentation stalls.
