# Far Cry 4 Enhanced — current status (2026-12-10)

**Development / diagnostics only. No playable DLAA/DLSS release.** Start with [AGENTS.md](AGENTS.md), [current handoff](docs/session-handoff.md), [canonical state](docs/project-state.json), [A53–A64 progress](docs/pre-dlaa-progress.md) and [repository maturity audit](docs/repository-status-audit-2026-12-09.md).

- Last verified prototype [CI849](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48513753639) 5/5 on 56a1c55; Windows 58/58 including 300 direct + 300 single-instance synthetic conversion draws. Strict main CI838 separately.
- Last actual base trial 56a1c55: NGX initialized but no evaluate; pre-compose E_UNEXPECTED, terminal opaqueDepthWrite first4 mask65. [Prototype 6932edb](https://github.com/grg914/Far-Cry-4-Enhanced/commit/6932edb949bf18cc1662c66c971332b4607c3fd0) fixes independently identified redundant inverse camera ambiguity and logs exact pre-compose stage; [CI850](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48518391862) verified 5/5 (native 58/58, Windows adapter 20/20).
- CI849 actual trial did not reach evaluation. CI850 private receipt reviewed; six executions of five fixture binaries inferred successful. One offline base-only permissive trial conditional on runner preflight; no independent DLL rehash or game proof. No game publication proof. Actual source t0 identity and publication still unproved. Synthetic WARP rendering is not actual game/NGX or DXGI display evidence. No generic bypass, no corpus rerun, no private binary release.
- Strict A60/A61/A62/A63 acceptance outstanding. First sustained native DLAA and visual/temporal validation in base campaign; DLC afterward, then DLSS 4.5 Quality.

---

# v0.46 — one supervised validation campaign across Kyrat and DLC

[Complete validation instructions](docs/full-validation-v0.46.md). One command, isolated profile variants, one ZIP; offline single-player only. DLSS activation remains gated.

---

# v0.45 — bounded Dunia pass identity graph

See [v0.45 instructions](docs/diagnostic-session-v0.45.md). Opt-in --fps or --settings Enhanced.cfg (fps_overlay=on) on the reversible diagnostic, no ReShade needed. FPS is top-left. DLSS/HDR/Reflex are not enabled by these preferences.

---

# v0.41 — découverte du chemin de rendu actif

Le rapport réel v0.40 a confirmé le hook, mais aucun shader temporel reconnu n'a été utilisé pendant la collecte. Le nouveau [diagnostic v0.41](docs/diagnostic-session-v0.41.md) inventorie les pixel shaders réellement liés, indépendamment des signatures. Diagnostic seulement. Le runtime DLSS autonome RTX est déjà validé ; ne pas refaire le même test matériel.

---

# Validation RTX autonome réussie — prochaine étape Dunia 2

Le premier essai RTX utilisateur a réussi dans les trois modes. Voir [résultats agrégés](audit/rtx-hardware-validation.json) et [protocole](docs/validation-materielle.md). La [CI 87](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/46989671628) est verte. Le diagnostic v0.40 en jeu est maintenant requis ; le DLSS natif Far Cry 4 reste inactif.

---

# Point d'arrêt : validation matérielle requise

Suivre [le protocole de validation matérielle](docs/validation-materielle.md) et [ETAT_AVANCEMENT.txt](ETAT_AVANCEMENT.txt). Les composants contrôlés sont testés en CI ; le DLSS dans Far Cry 4 n'est pas activé. Ne pas confondre un test WARP avec un test RTX.

---

# v0.40 — collecte dynamique des matrices caméra

Voir [le diagnostic v0.40](docs/diagnostic-session-v0.40.md) et [la passation](ETAT_AVANCEMENT.txt). Diagnostic uniquement ; aucun DLSS/HDR activé dans le jeu. Utiliser le kit complet d'une CI réussie.

---

# v0.39 — diagnostic du chemin single-sample et multisample

Voir [le kit v0.39](docs/diagnostic-session-v0.39.md) et [ETAT_AVANCEMENT.txt](ETAT_AVANCEMENT.txt). Diagnostic uniquement ; aucune activation DLSS/HDR en jeu. Utiliser les artefacts d'une CI entièrement réussie.

---

# État du projet et reprise de session

Lire [ETAT_AVANCEMENT.txt](ETAT_AVANCEMENT.txt) avant toute nouvelle session de développement. Kit de diagnostic [v0.38](docs/diagnostic-session-v0.38.md) et [banc RTX autonome](docs/rtx-smoke.md). Utiliser uniquement les artefacts d'une CI entièrement réussie. Ni DLSS ni HDR ne sont actuellement activés dans le jeu.

---

# v0.37 compute/pixel dependency diagnostic

See [v0.37 diagnostic kit](docs/diagnostic-session-v0.37.md). Compute discovery, bounded resource identity correlation and adjacent compute-inventory analysis. Diagnostic only; no renderer activation. Use a fully successful CI artifact.

---

# v0.36 targeted diagnostic

See [v0.36 diagnostic kit](docs/diagnostic-session-v0.36.md). Adds exact candidate-usage tracking and offline static-role correlation. No rendering activation. Use only a fully successful CI artifact; do not mix versions.

---

# v0.35 experimental diagnostic update

See [diagnostic kit v0.35](docs/diagnostic-session-v0.35.md). New sampled-depth, viewport, TXAA usage and direct instanced-draw evidence. No playable DLSS/HDR mod. Check the complete CI before using the kit.

---

# Controlled render-target separation

See [target allocation and resize](docs/streamline-resize.md). SDK-recommended internal textures and isolated output are available to a controlled host. Native engine allocation/viewport binding and RTX tests remain pending.

---

# Connected controlled-host DLSS pipeline

See [Dunia frame evidence](docs/dunia-frame-assembly.md), [scene publication](docs/streamline-scene-publication.md) and [DLSS mode lifecycle](docs/streamline-modes.md). The portable evidence-to-SDK path is now connected to D3D11 publication. The game engine binding and RTX validation are still pending; defaults remain native.

---

# Controlled FP16 scene publication update

See [scene publication](docs/streamline-scene-publication.md). Opt-in controlled host, not a game hook.

---

# Temporal frame assembly update

See [Dunia frame evidence contract](docs/dunia-frame-assembly.md). Synthetic validation only; real resource provenance remains unverified.

---

# DLSS controlled-host mode update

See [DLSS mode lifecycle](docs/streamline-modes.md) and [resize lifecycle](docs/streamline-resize.md). Quality K/M, Balanced K and Performance M are selectable requests. No automatic game activation. Check CI.

---

# v0.28 development update

See [guided experimental diagnostic](docs/diagnostic-session-v0.28.md). One interactive command, explicit cleanup consent, no real game validation or DLSS/HDR activation.

---

# v0.27 development update

See [experimental diagnostic with manual gameplay trigger](docs/diagnostic-session-v0.27.md). No DLSS/HDR activation or game validation.

---

# v0.26 development update

See [experimental reversible diagnostic](docs/diagnostic-session-v0.26.md). Opt-in game trial only; no playable graphics mod. Check CI before using the kit.

---

# v0.25 development update

See [static-import identity correction](docs/static-import-v0.25.md). Fixes the v0.24 test's import thunk check. No game installer.

---

# v0.24 development update

See [isolated ordinary-import experiment](docs/static-import-v0.24.md). Normal Windows loader test, not a playable game mod.

---

# v0.23 development update

See [diagnostic preflight and isolated kit](docs/diagnostic-preflight-v0.23.md). Read-only compatibility scan and standalone self-test; no game deployment.

---

# v0.22 development update

See [automatic diagnostic report](docs/present-report-v0.22.md). Explicit controlled host, legacy Present only. No game installation or DLSS/HDR activation.

---

# v0.21 development update

See [runtime evidence export](docs/runtime-report-v0.21.md). Controlled-host report and offline analyzer; no game deployment or DLSS/HDR activation.

---

# v0.20 development update

See [Dunia temporal constants](docs/dunia-constants-v0.20.md). Opt-in one-shot diagnostic and conservative decoder; no actual game capture or activation yet.

---

# v0.19 development update

See [controlled D3D11 frame submission](docs/streamline-frame-v0.19.md). Real D3D11 resource validation and mock SDK evaluation; not a playable mod.

---

# v0.18 development update

See [DLSS optimal settings and presentation lifecycle](docs/streamline-presentation-v0.18.md). Controlled host only; no frame evaluation or game deployment.

---

# v0.17 development update

See [Windows Streamline runtime host](docs/streamline-runtime-v0.17.md). Explicit verified runtime loading and initialization only; no in-game DLSS activation. Check CI for results.

---

# v0.16 development update

See [native HDR DLL API](docs/native-hdr-v0.16.md). Explicit host API and guarded DXGI output configuration. Not an in-game HDR integration.

---

# v0.15 development update

See [native HDR rendering pass](docs/native-hdr-v0.15.md). Actual controlled-host HLSL draw, not yet a game integration. Check CI for results.

---

# v0.14 development update

See [correlated frame geometry](docs/native-frame-evidence-v0.14.md). Native diagnostic only; no game deployment or DLSS/HDR activation.

---

# v0.13 development update

See [DXGI observation and resolution evidence](docs/native-dxgi-v0.13.md). Explicit controlled-host factory hook and backbuffer inspection; no game deployment, HDR or DLSS activation.

---

# v0.12 development update

See [isolated native D3D11 proxy experiment](docs/native-proxy-v0.12.md). New Windows WARP tests exercise real DLL loading; this remains a test-only prototype, not a game installer. No DLSS or HDR is activated.

---

# v0.11 development update

See [native temporal diagnostics](docs/native-temporal-v0.11.md). This is a diagnostic prototype, not a playable DLSS or HDR integration. Check GitHub Actions for compilation/test results.

---

# v0.10 development update

See [native bootstrap and CI](docs/native-bootstrap-v0.10.md). The independent D3D11 bridge is a controlled-host prototype, not a drop-in game proxy. CI results must be checked before using the development binaries.

---

# Far Cry 4 Enhanced — v0.9 (development only)

Native DirectX 11 observation DLL, independent of ReShade and FC4Hook. Not a playable mod. No DLSS, HDR or native menu activation. Full previous source retained; game/mod binaries and original assets excluded.

## v0.9 native module

`native-runtime/` builds the independent `FC4Enhanced.dll` on MSVC x64 using a local MinHook checkout. It hooks CreatePixelShader, PSSetShader, Draw and DrawIndexed for an explicitly supplied device and immediate context. It recognizes 12 known shader signatures, samples at most 32 candidate bindings per session, and sends texture descriptors and constant-buffer sizes to a caller-provided sink. No pixel or constant readback, extra GPU render pass, replacement shader or modification to the game files. No automatic bootstrap, injection, logging or DLL loading in the game. The host must initialize before shader creation, on the render thread, with all D3D work quiescent, and stop under the same conditions. Keep the module loaded and call FC4Stop if FC4Start fails after partial installation. Do not unload if stopping fails. Diagnostic coverage excludes deferred contexts, other draw variants and shader binds before initialization. The fixed table keeps at most 128 known shader objects alive until shutdown. Descriptor inspection may miss other engine passes; it is not proof of motion vector units, depth, jitter or HDR.

Build (portable gate test): `cmake -S native-runtime -B build-native && cmake --build build-native && ctest --test-dir build-native --output-on-failure`. On Windows use `-A x64 -DMINHOOK_SOURCE_DIR=C:/local/minhook`, build and test with `--config Release` / `-C Release`. WARP is a software D3D11 smoke test, not a DLSS or hardware benchmark. MinHook is not bundled. API contract: https://github.com/TsudaKageyu/minhook and https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11device-createpixelshader .

Verified locally: 6 inherited C++ suites and 1 new gate suite on Linux; Windows native hooks and WARP test not compiled or executed here. The SDK emits a deprecation warning for the legacy sharpness field. No FPS claim. No third-party executable run.

## Next engine milestones

1. Validate WARP hook forwarding, install/stop and failure rollback on Windows.
2. Implement a game-specific bootstrap at an early, verified render initialization boundary. No changes to game binaries.
3. Identify actual temporal pass and depth, jitter, motion units, exposure and independent internal render resolution. Keep native path as fallback.
4. Implement the pre-tonemap HDR and original menu binding. Test RTX hardware and display before enabling features.

## Earlier development

# v0.8 — Temporal shader registry and Windows observation prototype

See [v0.8 implementation and limitations](docs/temporal-probe-v0.8.md). Six C++ suites and three Python registry tests passed on Linux; eight actual constant-buffer layouts independently reflected. Windows probe and WARP smoke test not yet compiled. No hooks installed, no native menu modification, no HDR or DLSS activation.

# v0.7 — Native pipeline audit

See [new evidence and limitations](docs/native-pipeline-v0.7.md). v0.6 runtime prototype is unchanged; no DLSS/HDR activation or native menu patch is provided.

# Far Cry 4 Enhanced Edition — v0.6 (development)

**Not ready to install in the game.** DLSS and native HDR are inactive. The native Options menu is not modified. No third-party binaries or game archives are distributed. This is the continuation of DLSS v0.5, with the offline mod builder from Enhanced v0.3.

## Implemented

- Single settings schema (`settings/schema.json`, 15 options). All optional modules off by default; original texture/mip settings retained by default. DLSS K/M and HDR settings are requests only.
- Optional in-game F8 settings window `menu/Enhanced.lua` for the documented FC4Hook Lua 5.4 interface. It loads/saves `Enhanced.cfg` inside the hook directory, does not access process memory or call game functions, and clearly reports that changes are not applied. It is NOT an original-game Options submenu. FC4Hook is not bundled, was not executed and is not approved by the static audit; this route is a prototype only. No need to install it now.
- `settings/stage.py` validates settings, emits a new GamerProfile XML (preserves other XML attributes semantically), a matching SDR ReShade preset if requested, and a module plan. Original files untouched; no network or game write. Rejects SDR FC4Natural together with HDR. Preset not compiled in ReShade.
- `settings/rebuild.py` uses the hash-pinned builder to reconstruct selected native archive modules and stage selected Golden Path packages. Direct path conflicts between selected Golden Path packages are rejected; indirect, cross-archive and functional conflicts are not yet resolved. It stages Blood Size Splatter as a separate package. Does not run Mod Installer. Does not install.
- `src/hdr.*`: independently written reference mapping from pre-tonemap linear Rec.709 to linear scRGB, reference-white and peak-nits controls, smooth highlight shoulder, separate straight-alpha UI composition; CPU reference and activation guard. It is not a physical calibration or wide-gamut expansion. `shaders/FC4_HDR_scRGB.hlsl` is the corresponding reference GPU shader. It assumes reference diffuse white = 1, and must not be used on the already SDR-tonemapped backbuffer.
- `src/hdr_dxgi.*`: Windows DXGI output/float16 flip-model swapchain/scRGB capability query. Does not resize, modify the color space or set HDR metadata. The Windows bridge and HLSL are not compiled or tested here. Actual scRGB output requires a correctly upgraded swapchain, color space negotiation, color-resource compatibility, pre-tonemap binding, a separate UI pass and runtime validation. No actual HDR signal has been produced.
- Streamline 2.14.16 code and previous tests retained. Frame generation remains excluded. DLSS Quality K/M remains a development target, not an activated feature.

## Reproduction (developer only)

No actions are needed on the user's PC for this release. Python 3.11+ recommended. Use a local copy of the game and local original mods; never commit them. For Linux CPU/mock tests:

```
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/path/to/streamline/include -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
python settings/test_settings.py
lua5.4 tests/menu_mock.lua
```

The menu generator is `python settings/generate_menu.py`. The schema is authoritative. To stage config and native resources into **new directories**:

```
python settings/stage.py --settings settings/Enhanced.cfg --profile /local/GamerProfile.xml --output /local/staged-settings
python settings/rebuild.py --settings settings/Enhanced.cfg --base /local/original/data_win32 --graphics /local/graphics/data_win32 --weapons /local/weapons/data_win32 --blood /local/blood.a3 --golden /local/_FC4_GoldenPath.bin --output /local/staged-native
```

Enable requested modules in the cfg first; unselected source paths are not used. The preexisting `native-builder/build.py` also supports building the full filtered Golden Path staging container, separately. The original game is not modified by either workflow. Do not publish rebuilt game archives or other authors' assets without permission.

## Verified on this release

- Five C++ suites with the actual supplied Streamline headers: pass (`audit/v0.6-cpp-tests.txt`). CPU maths and mocked calls, not GPU tests.
- Five Python settings tests: pass. Lua 5.4 menu mock: pass; actual FC4Hook not tested.
- Staging from the actual supplied game XML and hash-pinned game/mod archives: succeeded, 524 HD archive resources, two selected eligible Golden Path packages and blood package staged; no cross-archive or in-game test. Temporary rebuilt game files deleted and not included.

## Native menu and HDR: remaining engine work

1. Obtain `common.dat`/`common.fat` (menu/HUD assets), `shadersobj.dat`/`shadersobj.fat` (shaders). Identify menu screen definitions, localization, callbacks and graphics setting storage. The F8 prototype is not the target architecture.
2. Identify actual HRAA/pre-tonemap buffers, exposure/jitter and renderer's internal/output resolution split. Prior TXAA findings are evidence of candidates only.
3. Bind verified menu events and settings to the renderer. Upgrade DXGI swapchain and resources for scRGB FP16; use CheckColorSpaceSupport and SetColorSpace1 with rollback/native path. Confirm HDR monitor/Windows HDR and correct UI composition. Distinguish the engine's internal HDR from HDR display output.
4. Validate on Windows with RTX hardware and benchmark native 4K versus DLSS Quality, preserving Ultra and mip0. No promised FPS. Shader source is not a ready game patch.

## Private repository

Suggested `farcry4-enhanced` (private), with this source tree, issues and releases containing our code only. `.gitignore` excludes local game files, executable binaries, packages, archives and SDK directories. Also inspect tracked files before first push. Use local `local/` or `game/` outside Git for licensed inputs; private repo does not imply redistribution permission. Do not store saves, login files, credentials, logs or proprietary premium shaders in Git. For huge legitimate external input files use local storage; no need for Git LFS unless authorized and actually necessary. No repository created or modified in this step.

## Public documentation

- Far Cry 4 file layout: https://mods.farcry.info/fc4 — `common.dat/fat` for menus/HUD, `shadersobj.dat/fat` for shaders.
- FC4Hook: https://www.nexusmods.com/farcry4/mods/185 — optional overlay only; actual script API checked against supplied `fc4hook/lua/README.txt` and `ui_demo.lua`.
- RenoDX: https://github.com/clshortfuse/renodx — shader replacement, resource and swapchain upgrades, overlays. Far Cry Primal reference: https://www.nexusmods.com/farcryprimal/mods/28?tab=description (not compatible directly with FC4).
- Microsoft Advanced Color: https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range — FP16 scRGB, DXGI color spaces and display support.
- NVIDIA: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md — DLSS inputs, motion, exposure and HDR color. Local 2.14.16 SDK is the compilation reference.
- GitHub: https://docs.github.com/en/repositories/working-with-files/managing-large-files/about-large-files-on-github — 100 MiB ordinary Git file cap.
