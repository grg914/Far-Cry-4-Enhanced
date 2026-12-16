# Registre des références externes — 2026-12-10

T99 · Open-Source-Modding/FarCry4-File-Lists, 8a39b1cf2ef5cd430ca72d0728a3e06efd64ed64. common.filelist et patch_chn.filelist contiennent h_reticule.feu. Nom et CRC uniquement, aucun élément graphique importé. Voir docs/evidence/t99-rendu.md.

Owner-supplied source index. Consult before changing the relevant subsystem;
record new upstream revisions only after targeted comparison. Pinned reference
revisions are not build dependencies. No third-party binaries, SDK redistribution,
game assets, blind source imports or automatic runtime changes.

| Reference | Reviewed revision / scope | Use / constraint |
|---|---|---|
| [HenDGS/fc5-dlss](https://github.com/HenDGS/fc5-dlss) | [88605f3](https://github.com/HenDGS/fc5-dlss/tree/88605f305892c0941e36dc990556b62d9151274f) | Dunia temporal route, camera upload, native TAA jitter; custom MIT-like attribution/commercial permission; FC5 encodings not FC4 evidence. See docs/fc5-dlss-reference.md. |
| [Filoppi/Luma-Framework](https://github.com/Filoppi/Luma-Framework) | [30c4045](https://github.com/Filoppi/Luma-Framework/tree/30c4045a47edc1a175646bd8a0e18b89778f91e5) | Temporal reprojection, GPU isolation, deferred consumer, HDR; custom MIT with attribution/commercial permission. See docs/luma-reference-and-source-audit.md. |
| [emoose/DLSSTweaks](https://github.com/emoose/DLSSTweaks) | [1d2fddb](https://github.com/emoose/DLSSTweaks/tree/1d2fddbe3d1e8f403f795afc17e7db239a83f6a2) | MIT root; parameter observations already adapted; no runtime patches or foreign IDs. See docs/dlsstweaks-reference.md. |
| [gibbed/Gibbed.Dunia](https://github.com/gibbed/Gibbed.Dunia) | [a43405c](https://github.com/gibbed/Gibbed.Dunia/tree/a43405cab3ea206ed0e9fcc6222fc2e36d545eea) | zlib license; Big/EntrySerializerV09.cs, hash and archive tools; no wholesale import. |
| [Open-Source-Modding repositories](https://github.com/orgs/Open-Source-Modding/repositories) | organization inventory inspected; not a single revision or license | Select relevant repositories only; per-project license/audit required. |
| [Open-Source-Modding/Gibbed.Dunia](https://github.com/Open-Source-Modding/Gibbed.Dunia) | [4346e3b](https://github.com/Open-Source-Modding/Gibbed.Dunia/tree/4346e3b30a5b162d783efd36eea76198d0721e38) | FC4 unpack entry point, BigFileV2, BigFileV2_64, Big/BigFileLayoutV09, EntrySerializerV09, NameHasher64, EntryDecompression; zlib source notices. V9 type 2 is LZ4, not zlib. See below. |
| [Open-Source-Modding/Gibbed.Dunia2](https://github.com/Open-Source-Modding/Gibbed.Dunia2) | [d8d9937](https://github.com/Open-Source-Modding/Gibbed.Dunia2/tree/d8d99375934da0d0c8f4511e346455d396fc031c), tree only | Historical sub-FAT, binary object formats; inspect exact file and license before use. |
| [Open-Source-Modding/FCBConverter](https://github.com/Open-Source-Modding/FCBConverter) | [03555d3](https://github.com/Open-Source-Modding/FCBConverter/tree/03555d358ce159f7dd2334c9259de73b72228ffb), README/tree | GPLv3; independent reference for binary objects, FCB/menu/FOV and archive tooling, no code imported. |
| [Open-Source-Modding/FarCry4-File-Lists](https://github.com/Open-Source-Modding/FarCry4-File-Lists) | [8a39b1c](https://github.com/Open-Source-Modding/FarCry4-File-Lists/tree/8a39b1cf2ef5cd430ca72d0728a3e06efd64ed64), README, selected list prefixes | README: 345319 unique names seeded from FCCU 2017, unverified against real install. Shader list header says 6/34925, only index.cso/dso/hso/pso/rs/vso names; useful for archive navigation, not naming all shaders. common.filelist leads engine/settings and Domino. No bulk list import; license/rights not established. CRC64 path identity is not DXBC SHA256 or runtime provenance. |
| [NVIDIA-RTX/Streamline_Sample](https://github.com/NVIDIA-RTX/Streamline_Sample) | [94da85b](https://github.com/NVIDIA-RTX/Streamline_Sample/tree/94da85b6594e6c5109e84f995f5969811014c71f) | StreamlineSample.cpp lines 1307–1329: raster pixel jitter, reverse depth, pixel motion normalized by render size, reset on new passes; SLWrapper tags resources with render extent and lifetime. NGXWrapper includes D3D11/Reflex/latewarp. Official sample, SDK-specific license and dependencies; no import or SDK switch. Our normalized UV -> NGX pixel scaling is the inverse of sample pixel -> SL normalized scaling. |
| [NVIDIA/DLSS](https://github.com/NVIDIA/DLSS) | [9981c63](https://github.com/NVIDIA/DLSS/tree/9981c6350dc58c0ce21f024fd65e31e851c31689) | Exact local authorized SDK only; private build pins headers/library/DLL. Native DLAA preset M requested, actual model unverified. |
| [NVIDIA-RTX/Streamline](https://github.com/NVIDIA-RTX/Streamline) | [625db07](https://github.com/NVIDIA-RTX/Streamline/tree/625db07d4bca5abc67d781c42af7e7fb0761f1b6) | Existing pinned public headers and programming guide; alternative backend only, no simultaneous NGX/SL. |
| [Universal Modder — FC6 Dunia/SWF/FEU](https://github.com/rehan-remade/universal-modder/blob/a34eae75732d7fd5e7810abde188063e72829525/knowledge/games/far-cry-6/dunia-engine-modding-and-swf-format.md) | [a34eae7](https://github.com/rehan-remade/universal-modder/tree/a34eae75732d7fd5e7810abde188063e72829525); [companion format note](https://github.com/rehan-remade/universal-modder/blob/a34eae75732d7fd5e7810abde188063e72829525/knowledge/techniques/dunia-swf-file-format.md) | MIT root; secondary community notes, FEU/AVM1 and merge strategy; not proof of FC4 receiver or rendering. FC6 v11 packing differs from FC4 v9. No code or assets imported. |
| [REAC 2023 — Far Cry Dunia Engine Shader Pipeline](https://enginearchitecture.realtimerendering.com/downloads/reac2023_dunia_shader_pipeline.pdf) | Illner / He; original conference PDF, 60 slides, reviewed 2026-12-10 | Public technical presentation; dynamic D3D11 state and shader-family architecture; FC6 migration evidence only. No copying license established; reference only. |
| [Force67/CryHook5](https://github.com/Force67/CryHook5/tree/31b83c90faf02f1d3e9bb549abd3614b9a451466) | [31b83c9](https://github.com/Force67/CryHook5/tree/31b83c90faf02f1d3e9bb549abd3614b9a451466); targeted source review, archived | GPLv3 code/cryhook5, separate MIT-style shared hooks. Lua registration, version-sensitive D3D11 boundaries; F8 overlay not native menu; disabled dump/localization prototypes. Reference only, no imported code. |

Other organization leads (not source-audited): FC_Plugins, blender-io-dunia,
Gibbed.IO, Gibbed.ProjectData, FarCry3/5/6/Primal/NewDawn-File-Lists,
WD_Cam_Tools and XeGTAO. Later priorities only; no new dependency.

## Pass88: archive evidence applied

Existing owner metadata (A56, pass72): fcc_main FAT2 v9, 118852 root entries,
128219 child entries, 55 subarchives, FAT 4941672 bytes. From the fork's
BigFileLayoutV09.cs and EntrySerializerV09.cs, zero localization and zero
unknown-block counts followed by one four-byte count per child block and
20 bytes per entry predicts:

32 + 20 * (118852 + 128219) + 4 * 55 = 4941672 bytes.

This matches the metadata exactly, not actual original bytes. Implement
a narrow corpus-only reader for Windows flags 769 and this exact framing.
Require full validation of every count and EOF before yielding any entry,
then retain existing bounds, duplicates, resource size and decompression
checks across root/child entries. No encryption, localization sections,
unknown2 blocks, additional platform variants, LZ4 decoder or archive
writing added. All strict exact-identity callers remain flat-only.
Target only the missing archive if further corpus recovery is necessary;
no full rescan or hardware trial requested. The source list cannot prove
which shader was selected by the actual renderer. Existing corpus metrics
remain unchanged until original FAT/DAT is scanned.

Pass88 follow-up: cap Windows v9 child block count at 4096 before allocating ranges (owner archive has 55), enforce actual FAT read ceiling of 64 MiB even if file grows after stat. Add synthetic exact-size excessive empty-block negative. Original bytes still unavailable; limits are defensive policy, not engine format limits. CI791 pending at inspection; new CI pending.

## Owner reference review — 2026-12-10

Owner-supplied Universal Modder FC6 FEU/SWF note and companion format note reviewed at a34eae75732d7fd5e7810abde188063e72829525 (MIT root; community workflow not independently reproduced). Existing Gibbed.Dunia pinned revision a43405c unchanged; rechecked EntrySerializerV09 and EntryDecompression. FC6 BigFile v11 uses different bit packing from FC4 v9; never port its offsets or D3D12 shader layout to FC4. Existing FC4 evidence is stronger: 20 original records/11 keys decoded and UEF8 structure verified; shared CSidePanel action structure and original widget library audited, original class preview assembly verified, synthetic AVM1 execution only. Native registration/receiver ABI and game execution remain unverified. FEU header normalization and merge-not-replace policy already implemented as constrained previews; no source imports, archive modification, new scan or change to rendering. Keep these references for native menu/installer after first DLAA publication. CI827 on 2c3f25baa129f3334e582f4c62afab47ee582a42 verified all five jobs successful; CI828 5/5 verified. Fresh licensed private build and five targeted fixtures still required before offline base trial; no SDK/game validation claimed.

## REAC 2023 — architectural implications

Owner REAC 2023 reference: Illner/He, Far Cry Dunia Engine Shader Pipeline, 60-slide conference PDF, reviewed 2026-12-10; public presentation, no reuse license established, no copied slides/code/assets. Slides 8/18 distinguish old dynamic D3D11 render state from shader data; slides 15–17 describe families and FC6 32-bit ShaderID, not a proven FC4 archive encoding. Slides 39–41 describe migration-time mismatches and >90% initial runtime-state fallback, with blend and target formats prominent. Slides 35–36 distinguish essential layout/output/skinning from optional variations; slides 46–48/54 describe runtime observations for validation and prioritization. Project implication: key admission on live shader pair/stages and actual bindings/state, not digest alone; prioritize observed producer-consumer edges; preserve native path for unsupported cases, never skip original draws on the strength of this reference. Existing Pass109 native-color hypothesis and state reason trace implement a narrow step; paper does not establish exact FC4 producer state, color encoding, exposure, motion, or a valid NGX boundary. Existing corpus/census not a complete runtime contract. No new render changes before exact CI827-green prototype trial; no redundant capture, no D3D12 port, no relaxed identity/query/rollback guards. CI829 3/5 not fully verified.

## CryHook5 — source-level scripting and renderer comparison

Pass 110 — CryHook5 native scripting reference and CI reconciliation: Owner reference Force67/CryHook5 archived repository, revision 31b83c90faf02f1d3e9bb549abd3614b9a451466, reviewed README, LICENSE, D3DHook, ScriptSystem, Menu, Init, Game, ContentDumps, CustomText and InputHook. License: code/cryhook5 GPLv3; shared hooking code separately permissive (MIT-style), bundled vendor licenses not fully audited. No imports. ScriptSystem uses signature-resolved engine Lua state, ExecuteString/ExecuteFile and closure/field registration; ContentDumps entire implementation disabled by #if 0, CustomText initializer returns immediately. These are source-level leads only, not operational exports or evidence of FC4 ABI. D3DHook shows FC5 factory/Present call-site differences between builds, but uses raw global swapchain pointer, unchecked COM initialization, direct vtable patching without demonstrated protection restoration, and legacy Present drops flags; no validated resize/teardown or NGX temporal route. Init runs substantial work in DllMain; Menu executes Lua from ImGui drawing path without established game script-thread ownership; arbitrary local script loading and F8 overlay are not accepted Enhanced design. No copying offsets, signatures, hooks, loading third-party DLLs, authentication checks, or changing game assets. Future FC4 work after DLAA: require exact build identity and unique validated script entry/registration context, script-thread and VM epoch ownership, typed limited callbacks, explicit lifetime and rollback; distinguish Lua/C++ bridge from Scaleform/AVM1 host receiver. Existing FC4 FOV adapter and original menu evidence remain unchanged; no repeated receiver/FEU scans. No new evidence for current FP16 raster refusal or first NGX evaluation. Prototype CI827 5/5 verified on 2c3f25baa129f3334e582f4c62afab47ee582a42, private build and five targeted checks/receipt still required before short reversible offline main campaign AA Off trial. CI829 run 48485460769: 5/5 successful, verified; CI830 run 48485732538: 3/5 successful, not fully verified. No runtime change or game validation.

- NVIDIA NVAPI (https://github.com/NVIDIA/nvapi, licence MIT) — Pass 208 : seuls les identifiants publics de nvapi_QueryInterface (NvAPI_Initialize 0x0150e828, NvAPI_D3D_SetSleepMode 0xac1ca9e0, NvAPI_D3D_Sleep 0x852cd1d2, NvAPI_D3D_SetLatencyMarker 0xd9984c05) et la disposition des structures NV_SET_SLEEP_MODE_PARAMS_V1 / NV_LATENCY_MARKER_PARAMS_V1 sont repris ; aucun en-tête ni bibliothèque NVIDIA n'est copié dans le dépôt. nvapi64.dll est chargé depuis System32 (installé par le pilote).

## Owner's third-party mods — ideas only (2026-12-13)

The owner's downloaded mods were studied to see which engine settings they
change and in which direction. Nothing from them is copied, merged or
derived here (no files, resources, textures, shaders or values): any feature
inspired by them is our own implementation, with values chosen and tested by
us. Inspiration credited to: Improved Graphics 1.1, Blood Size Splatter 1.0
(op1344), FC4E Weapons and Attachments 014, Competent Weapons, FC4 FOV Mod,
FC4Hook 1.24, FC4 Golden Path 1.48, RTGI Realistic Visual 3.0, SweetFX Ultra
Realism, Fixed 16x AF (Ev3rgr33n).

## SweetFX Ultra Realism and FC4 Golden Path — inspiration for Pass 272 (2026-12-13)

SweetFX Ultra Realism (2015) adjusts levels, contrast curves and saturation
on top of the game; Golden Path offers lighting and colour presets. Taken
from them: only the idea of contrast, saturation and exposure choices and of
removing the vignetting. Our own shaders (`kPostShader` in
`direct-dlaa/direct_dlaa_runtime.cpp`, `native-runtime/final_post.cpp`) and
our own values; no preset, curve or file of either is used.

## Improved Graphics 1.1 — owner's own copy (Pass 267, 2026-12-13)

At the owner's request, for personal use: the row "textures et arbres HD"
merges the textures and tree / vegetation models of Improved Graphics 1.1
(Nexus Mods, mod 115) from the owner's own downloaded zip on their PC.
Nothing of the mod is stored in this repository or in any build output:
`private-ngx/mod-sources.json` holds only file sizes and SHA-256 pins. The
mod's configuration files (XML) are never installed. Credit: the authors of
Improved Graphics.

## FC4 Golden Path 1.48 — owner's own copy (Pass 273, 2026-12-13)

At the owner's request, for personal use: the rows "éclairage E3 2014" and
"eau émeraude" add two packages of the owner's own FC4 Golden Path 1.48 file
to patch_hd at launch: E3 2014 Lighting (author mlleemiles, ported by MadMax)
and Vibrant Water (author kronos). Nothing of them is stored in this
repository or in any build output: `private-ngx/mod-sources.json` holds only
offsets, sizes and SHA-256 pins. Credit: those authors and the Golden Path
compilers.

Pass 285 (2026-12-15), same terms: the row "souris corrigée" adds the Mouse
Fix package (LowPolyOWG, from the Far Cry 3 fix by Kronos and DoerOfThings
on PCGamingWiki): `actionmaps\inputactionmapcommon.xml`, pinned the same way.
Better Reflections was looked at again and NOT taken as a file: it is a whole
`defaultrenderconfig.xml` (older shadow, LOD, terrain and post settings, shore
effect off at ultra) whose only reflection change, Ultra water reflections
1024 -> 2048, is already our row "reflets de l'eau" (Pass 268).

Pass 287 (2026-12-15), same terms: rows "sans vidéos de démarrage" (No
Startup Videos by Amichai-Oz Yannai: its `empty.bik` under
`ui\singleplayer\video\nvidia.bik`, `ubisoftlogo.bik` and
`fcc_logoshort_wsound.bik`) and "viseurs plus nets" (Ceano's Sharper Vanilla
Sights by Ceano, ported by LinkHero95: `reticle_01..04.xbt` and
`sight_06_d.xbt` in `graphics\_common\_textures\weapons\_shared`). None of
these keys is in Improved Graphics 1.1's patch_hd (checked), so they combine.
Disable Objects Flashing was NOT taken: it edits FC64.dll on disk (the
parameter name `HighLightColor3` renamed), which this project never does.

## FC4 Golden Path 1.48 — inspiration for Pass 268 (2026-12-13)

Rows weapon FOV, aiming zoom and water reflections take only the idea of the
Golden Path packages Selectable Viewmodel FOV (Schrotflinte12, LowPolyOWG),
More Scope Zoom (LowPolyOWG) and Better Reflections (kronos): which engine
values to change. Fields were found in FC64.dll by us; values are ours; no
file of the pack is used.


## FarCry4-DLSS 0.2.1 (Nexus Mods 192, MIT) — Pass 269 (2026-12-13)

github.com/s1910238061/FarCry4-DLSS, MIT licence. Idea taken for the row
"affichage DX12": the D3D11 picture goes through a texture and two fences
shared with a D3D12 device, which presents it in its own flip-model chain on
the game's window (only borderless/windowed, game chain not flip, started once
per launch). Our own implementation (native-runtime/dx12_present.cpp); no file
of the mod is used. Its frame generation and native render scale
(SubResolution) are studied for the next passes.

## FarCry4-DLSS 0.2.1 — MIT (Pass 271, 2026-12-13)

Source: github.com/s1910238061/FarCry4-DLSS (Nexus Mods 192), MIT License,
Copyright (c) 2026 the FarCry4-DLSS author. Used, at the owner's request,
for the idea and the facts behind our "Moteur" DLSS method: FC64's
console-only SubResolution (video settings +0x20/+0x24 window size,
+0x60 enabled, +0x64/+0x68 size), the code pattern that finds them, and the
frame structure (small LDR picture, then the display-size picture the game
enlarges it into, HUD afterwards). Our code is written again inside
`direct-dlaa/direct_dlaa_runtime.cpp` (Pass 271); no file of that project is
copied. Its fur motion vector fix (`src/fur_motion.cpp`) is a candidate for a
later pass.

## FarCry4-DLSS (MIT) — fullscreen with the DX12 output, Pass 305 (2026-12-16)

Source: github.com/s1910238061/FarCry4-DLSS at 857d1c6 (2026-12-14), MIT
License, Copyright (c) 2026 the FarCry4-DLSS author (Flauxhol). Read at the
owner's request: `src/fullscreen.cpp` (while the D3D12 chain shows the game,
SetFullscreenState makes the window borderless and screen-sized,
GetFullscreenState answers TRUE, ResizeTarget is ignored, a real fullscreen
is left before a frame is shown). Written again in
`direct-dlaa/direct_dlaa_runtime.cpp` (`hkSetFullscreenState`,
`hkGetFullscreenState`, `hkResizeTarget`, `leaveExclusive`); no file copied.

## FarCry4-DLSS (MIT) — frame generation, Pass 293 (2026-12-15)

Source: github.com/s1910238061/FarCry4-DLSS at 69d9c23 (2026-12-14), MIT
License, Copyright (c) 2026 the FarCry4-DLSS author (Flauxhol), who allows
reuse of the code (owner, 2026-12-13). Read for our DLSS Frame Generation
row: `src/frame_generation.cpp` (Streamline start order: slInit before the
D3D12 device, slSetD3DDevice, slUpgradeInterface on device and factory,
queue from the proxy device, native chain through slGetNativeInterface; per
frame token, constants, tags valid until Present, PCL markers around
Present, slReflexSleep; retain resources when off and free them later;
ExitProcess redirected so slShutdown runs first; crash flag file),
`src/dx12_presenter.cpp` (sync interval 0 while generating) and
`src/inner_window.cpp` (child window on its own message thread when the
game window refuses a flip chain). Our code is written again in
`native-runtime/frame_gen.cpp`, `native-runtime/dx12_present.cpp` and
`direct-dlaa/framegen_math.hpp`; no file of that project is copied, and no
NVIDIA binary is in the repository (the launcher copies the owner's signed
Streamline DLLs at run time).

## GPT test consolidation

GPT T01–T03 (2026-12-13) — owner explicitly requests gpt-test consolidation: all 16 existing claude/* tip PRs merged into main Pass274 996fea6, base CI49165990808 five successful jobs inspected. Main/Claude/old enhanced branch unchanged. T01 a0c5e28 common 36-row schema, strict bounded parser, BOM/space handling, atomic per-process temp save, dirty retry, Windows known LocalAppData and aligned PowerShell root. T02 eebc57b engine-only multiple-of-four internal geometry, exact source PS t0 candidate and full viewport/scissor admission, no unwritten publication, CS SRV1 restored for two-SRV scope, private output copy before restoring RTV, cache key includes display extents, zero motion jitter parameter when jitter disabled. Viewport jitter remains; not a proven blue-band fix, matrix jitter requires full camera/motion contract; no WARP peripheral pixel fixture yet. T03 5b610e1 append rows 36/37, persisted nr_enhanced/nr_motor 0 off 1 pre-SR 2 post-SR; preserve original 36 IDs and dlss_route. Both choices clearly labeled preferences 'en attente' because actual NR backend unavailable; startup selectMenu logs requested/effective, mode0 uses Enhanced, mode5/copy/unknown/refused paths off; each method/stage admission independent and default no evidence, no auto fallback. Imported project-owned exact blobs from dbd0efb (NR policy, D3D11 output preflight and tests, route/interop source as reference, E45 NR and E48 Latewarp standalone private probes, three technical docs); added SDK-free policy/menu/route tests and native WARP preflight test target, no D3D12 interop test registration in this branch. Private CMake optional targets copied without changing SDK pins or actual SR runtime. No third-party code or binaries imported. Private probes uncompiled/unrun; no live NR seam, MRT4/matrix integration, real HDR hybrid or Latewarp evaluation yet. T01/T02/T03 no push CI returned because workflow branch filter excludes gpt-test; extend existing filter only, permissions/read-only and pin guards unchanged. No private build or game test. Next CI exact, fix failures, implement verified geometry/matrix temporal route and actual NR adapter qualification, then hook placements in each existing path. No FG.

- T08: NVIDIA-RTX/Streamline_Sample 94da85b6594e6c5109e84f995f5969811014c71f src/NGXWrapper.cpp 640–668 reviewed for native D3D11 Latewarp helper contract; requires authorized local helper SDK. No sample code imported. NR candidate reuses existing E43/E45 original fixtures and documented community experimental parameter recipe; no external code copied.

- T09: [chasmlol/reflex2-warp-lab](https://github.com/chasmlol/reflex2-warp-lab/tree/c29f1c27d216b9abbae4af7fc57222e38c81eeb3), MIT license verified, src/latewarp.cpp/h and src/main.cpp inspected for D3D12 parameters and formats, not native D3D11 proof. Original isolated D3D11 test, own Project ID, no borrowed sample AppID or binary import. NVIDIA/DLSS 9981c635 nvsdk_ngx_params.h public SetD3d11Resource and SetVoidPointer confirmed. No source transplant.

- T10: s1910238061/FarCry4-DLSS MIT pinned 41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647: src/upscaler.cpp 245–280 distinguishes LDR engine SR and HDR DLAA; src/shaders.h LoadPicture/Finish. Adopted color contract only, original implementation; no proof of FC4 blue-band root cause.

- T17: pinned NVIDIA/DLSS 9981c635 include/nvsdk_ngx_defs.h inspected for FAIL_NotInitialized (Fail|7), SDK >=0x14 LoggingInfo, AppLogCallback calling convention and concurrency. Original bounded callback, no imported source, no undocumented keys or identity change. T16 hardware evidence is NR-first creation refusal only.

- T18: reuse original E41/E42 D3D12 isolated queue/fence and synthetic surfaces, previously reviewed community wilsjo2/OptiScaler a8a7a950 and general SDK 9981c635; no additional external code imported. Public comparison uses runtime default preset rather than guessing private enum. Actual T17 SR-first refusal justifies comparing API, not declaring D3D12 support.

- T61: inspected exact NVIDIA-RTX/Streamline_Sample 94da85b6594e6c5109e84f995f5969811014c71f `src/NGXWrapper.cpp` lines603–635, official D3D12 Latewarp helper calls, frame token and four matrices. Existing sample license/authorized private Frame Warp SDK limitations apply. No imported code, no public-general-SDK D3D12 parameter ABI or game support inferred. Added same-session capability discovery only using existing exact pins and private project identity.

- T62: chasmlol/reflex2-warp-lab c29f1c27d216b9abbae4af7fc57222e38c81eeb3, MIT; exact Latewarp DLL hash matches T52; external D3D12 pointer/GPU matrix-buffer tests, no code imported or external AppId adopted. FransBouma gist 02a69738eb200f8747de475520f491cd historical build unknown/licence unverified; addresses as leads only. FC4Hook 1587cbb3 input.cpp DirectInput/XInput description, no code imported. NVIDIA 2026-12-09 launch and original next-frame-camera explanation. See docs/evidence/t62-latewarp-camera-d3d12.md for precise scope.

- T63: T62 Warp Lab same-hash pointer parameter contract implemented with existing original parameter writer and transport, no imported source/identity. Historical FransBouma 2018 table single instructions in disable section independently encoded for bounded read-only exact comparison, no table scripts/patches imported, no proof of local ABI. See T62 evidence and T63 handoff.

- T64: CinematicTools b548db679d9964a0503cc536e62f9902d6e17676 FC5 camera functions/structs, license unverified; XPAR 15f6e561535fde8405897c9527fb6047f28db99a GPLv3, camera estimator/NGX D3D12/HUD learner; Luma 8d5bfae1684d6ee77f242533d706bc7bc4e735dc custom MIT (attribution, commercial permission) cross-API fences; Microsoft official fence APIs; NVIDIA upcoming frame camera header; no code imported. See docs/evidence/t64-four-workstreams-sources.md.

- T65: original queue-only hybrid Latewarp transport based on T64 Luma D3D12Interop.cpp and Microsoft shared-fence semantics, separate warp allocation/fence ownership, no source imported. Existing same-session synchronous path preserved for qualification.

- T69: [FC4Hook 1587cbb3b771ba9a2da4a6bfd97a281a177c7184](https://github.com/PropertyNotYours/FC4Hook/tree/1587cbb3b771ba9a2da4a6bfd97a281a177c7184), `dist/fc4hook/scripts/autorun/47_cheats_extra.lua` 249–265 (camera position offset separate from clamped aiming offset; CAPI_Player setter names as anchors only), `src/game.cpp` 978–1012 (script-thread Lua and message-pump ticks, no proven late-render ordering). Third-party license file is not evidence of reuse permission for FC4Hook's own source; no source imported, no setter call, no hardcoded offsets or hook. No actual FC4 pose/ABI proof.

- T70: [chasmlol/reflex2-framewarp-reshade d102837cb6f0e0f68f7aacf0ce49b64b58a12385](https://github.com/chasmlol/reflex2-framewarp-reshade/tree/d102837cb6f0e0f68f7aacf0ce49b64b58a12385), MIT code only; source review of native_cameras.h, camera_profiles.h, framewarp.cpp camera and input sections, hud_rebuild.h, latewarp.cpp and tests. Native camera matcher vs prediction, coverage and no-warp mask leads. Cyberpunk only; native FG prerequisite, DXIL compositor, second Init/sample ID/extra frames not reusable under FC4 constraints. No copied code. FC4Hook pinned native name enumeration lead (dump_natives.lua), names only. See T70 evidence plan.

- T72: re-audited DarkStarSword/3d-fixes dd9a3555e33d746113dbcb77d19afa4abeb9b388 Far Cry 4/d3dx.ini 545–563 and 749–825, existing historical evidence in docs/accelerated-integration-plan.md and audit/dunia-3dmigoto-original-map.json. All twelve existing FNV matches; four exact vertex SHA256/length associations now diagnostic-only on original draws. No code/assets imported; source license not established. NVIDIA official NGXWrapper 94da85b6594e6c5109e84f995f5969811014c71f already reviewed T08/T61; confirms D3D11/D3D12 four matrices, optional NoWarpMask null, distinct marker sequence; no new ABI assumption.

- T73: [REST Enhanced c30ae1a47f49d2ab8c0a68792c4e9771215e86cd](https://github.com/Moshi-Shian/ReshadeEffectShaderToggler/tree/c30ae1a47f49d2ab8c0a68792c4e9771215e86cd), MIT LICENSE verified; src/RenderingSafety.h (single sample/mip/layer whole target), RenderingManager.cpp and RenderingEffectManager.cpp (per-draw target resolution, safe continuation, state restore). Original FC4 ordered alpha-layer snapshots and composition, not REST code or dependency. lnx00/FarCry-Modding-Docs 9579f52eb76a728253b8ab7cdf696a1298852ec5 docs/Lua/Classes/API/CAPI_Player.md desired/effective look, near/world FOV and signal functions mostly undocumented signatures: related engine only, no FC4 addresses. Cyberpunk d102837c framewarp.cpp 3702–3718 and 6897–6908 depth-only mask explicitly not adopted as proof of viewmodel ownership. NVIDIA 94da85b6 NGXWrapper official optional mask null and matrix ordering retained. No source copied.

- T74: reuse existing FC4 Dx12Presenter implementation (native-runtime/dx12_present.hpp/.cpp; FarCry4-DLSS MIT reference already registered) and direct_dlaa_runtime.cpp ordered Present pipeline. Read-only SDR capture before final grading/counter/transfer; HDR scene/compose sources separate, explicitly refused. Existing T70 native camera and T61/T73 private pass; equal real projection only, no source import or new ABI assumption.

- T75: existing owner-provided FC4Hook 1.24.0 archived name evidence docs/evidence/fc4hook-124-source-logs-2026-12-04.json (other installation, selected C names Get/SetPlayerFOV and Get/SetPlayerNearFOV), docs/fc4hook-engine-api.md, native-builder/viewmodel-targets.json (archetype IDs, not pixel/shader ownership). Original conservative D3D11 constant-buffer binding check across existing draw/dispatch callbacks, no new source import, foreign ABI or weapon depth heuristic. Does not establish independent native pose.

- T76: existing FC4 Dx12Presenter HDR shader and Pass269 compose capture audited; exact pre-reset frame/swapchain provenance and source lifetime correction; reuse existing curve/reference grid/presenter, no foreign code. Current T51/T69 NGX RGBA8 Latewarp recipe does not qualify FP16/scRGB, do not infer HDR support from the existing SR FP16 format.

- T77: NVIDIA Streamline_Sample 94da85b6594e6c5109e84f995f5969811014c71f NGXWrapper.cpp 603–667 rechecked, no explicit FP16 capability or HDR creation flag established there. Original isolated same-session FP16 capability probe using existing T65/T69 transport/recipe; no copied code/SDK, no inferred HDR flag or live support. WARP tests transport only; private RTX criteria require real unclipped output.

- T78: reuse T52/T54/T73 private compositing and T65/T77 shared transport; no external code, no new ABI. Native HUD absence candidate must exactly match original RGBA, no semantic promotion. Real shared output initialization for the existing grouped probe avoids stale-output false positives. No independent native pose or weapon ownership obtained.
