# DLAA / DLSS qualification progress

GPT T10 — corrected real LDR/HDR mismatch in Moteur: native engine SubResolution final color is tone-mapped LDR, not HDR. NgxBackend factory receives actual cfg.subres; Moteur omits IsHDR/AutoExposure flags, keeps MVLowRes/DepthInverted; Enhanced/DLAA retains exact existing HDR flags. Shared actual engine load/store shaders no longer artificially expand r/(1-r) and compress again. Existing post sharpen/grade uses LDR path only for Moteur, same sRGB-view conversion and native alpha, HDR path unchanged. Jitter is no longer prematurely ended by unrelated small LDR targets. No crop, no coordinate guess, no claims blue bands gone; exact source comparison s1910238061/FarCry4-DLSS MIT 41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647 src/upscaler.cpp 245–280, src/shaders.h LoadPicture/Finish; original changes, no copied code. New WARP test compiles actual shared LDR shaders, odd 29x19 extent checks every RGB and alpha pixel including edges; not actual SR inference or game. Test included in native CTest and private aggregate, build receipt list updated. T08 CI 49173156628 4 jobs passed, Windows cancelled by T09; T09 pending. No local private SDK/RTX/game. T10 CI pending. Continue grouped actual NR and Latewarp execution before real game wiring and final acceptance; no repeat detection.

GPT T09 — added opt-in actual Latewarp D3D11 isolated execution candidate using public general NGX SDK, --evaluate-public-d3d11 and FC4_NGX_LATEWARP_PUBLIC_EXECUTION. Exact pinned SR+Latewarp files, Windows signature checks, own project identity, positive pre/post-init discovery, SR capability, same native device, distinct textures/map/handle, no direct snippet call or copied foreign identity. Original synthetic 1280x720 fixture uses community D3D12 parameter names from chasmlol/reflex2-warp-lab MIT c29f1c27d216b9abbae4af7fc57222e38c81eeb3 src/latewarp.cpp/h and src/main.cpp (formats/matrix convention), adapted to documented D3D11 resource setter (NVIDIA/DLSS 9981c635). Official NVIDIA Streamline_Sample 94da85b D3D11 helper confirms four camera inputs and resource roles but its private helper not used. Two actual evaluations with stationary and 3-degree yaw target, fresh output poison, input byte preservation, GPU retirement bounded with event query, >95% stationary RGB near-match and >1% change after yaw; refusal inconclusive, synthetic threshold not proof of correct full warp, low latency or in-game use. No external code copied; no borrowed sample app ID, caller bypass, private ABI/vtable probing or D3D12 bridge. This is a candidate contract, not official D3D11 support. Private compile and RTX execution unavailable here. T07 CI 4/5 success + Windows cancelled by T08, T08 49173156628 observed 3/5 success, two Windows jobs in progress; T09 pending. NR and Latewarp still not wired to actual game render path; NR guide/color contract and real Frame Warp camera/HUD-less/late input capture outstanding. No game test until those and blue bands resolved; no repeat standalone detection. Main unchanged.

GPT T08 — owner agrees Reflex 2 requires classic Reflex. Active launch method selects Latewarp preference; requesting Frame Warp forces classic Low Latency when Off, preserves Boost, restores the original saved classic choice when Frame Warp request is disabled. Classic is forced only on temporal routes (not native/off, not by inactive route or diagnostic Latewarp request). Live menu uses actual launch mode/route, not pending restart choices. Logs distinguish classic requested/effective and unavailable Frame Warp. Tested truth table added; no Latewarp execution yet. Public general NGX SDK isolated D3D11 NR/SR execution candidate added, explicitly opt-in FC4_NGX_NR_PUBLIC_EXECUTION, --evaluate-nr-sr-public-d3d11. Reuses E43/E45 real create/evaluate/retirement and pixel-readback fixture, exact pinned pair, own project ID, positive discovery + initialized SR availability/driver and module checks; does not invent private capability keys or preset values (runtime default). Strict private-header path unchanged. No game hook, no SDK bypass, no D3D12 or FG; controlled experiment not official support, not compiled or executed here. Private direct build aggregate now also runs menu, route and DX12/HDR WARP tests before receipt (WARP skip is not GPU proof). T06 CI cancelled by newer push (3 success/2 cancelled), T07 49172650848 observed 4 success/1 Windows running. Official NVIDIA Streamline_Sample 94da85b NGXWrapper.cpp 640-668 confirms D3D11 Latewarp helpers and four camera matrices, separate HUD/scene/depth/motion/output; requires local authorized helper header, not part of public general SDK. Next add isolated actual Latewarp helper test, then qualify game contracts and blue bands. Do not rerun discovery-only probes. main unchanged.

GPT T07 — HDR output-grid fix: exact native SDR reference extent/mip/sample check before pixel-coordinate Sdr.Load and highlight expansion. A reduced-resolution reference now falls back to paper-white scRGB conversion, not an out-of-bounds HUD comparison. Moteur promotes the SDR reference to the actual successful SR output only when the captured compose texture is exactly the small input consumed by the same dispatch; otherwise no assumed mapping. Compose captures cleared per draw; SRV view-format cache key and mip checks hardened. WARP DX12 presentation regression adds a 32x16 reference against a 64x32 output, expects HDR frame but unchanged expandedFrames; no claim of game HDR or blue-band resolution. T06 CI 49172434099 observed 3/5 success with both Windows jobs still running; T07 CI pending. No actual NR/Latewarp execution, no rediscovery, no main change.

GPT T06 — T05 exact HEAD 468165c7bec4d8e8f2bbeb2fcda2e70e43af656b, CI 49171534456 completed 5/5 (both full adapters, Windows, AVM1, gate). T06 adds two separately persisted Reflex 2 Frame Warp preferences (latewarp_enhanced/latewarp_motor, off/on pending, 40 native rows, preserves NR 36/37 and Reflex classic row 2). Selects requested method with DLAA on Enhanced and diagnostic/copy/off blocked; logs effective=0 because no authorized actual Latewarp Create/Evaluate contract exists. No NR execution change; do not repeat successful discovery. Persistence now verifies complete bytes and all parsed fields after atomic rename, reports density/world/blood/grade/HDR and NR/Latewarp values on load and verified save, retries failed writes on bounded UI update and defers restart until original update returns and settings are saved. Existing older game persistence root cause remains unproven; T01/T06 need grouped game validation. Engine route invalidates stale preparation on subsequent capture and scene identity changes; validates private resources and cached geometry immediately before evaluation, preserves native output on invalidation. This is a concrete stale-frame guard, not demonstrated removal of owner blue bands at steady 4K Quality. DX12 presenter retries invalid/unsupported creation with optional tearing removed (as upstream FarCry4-DLSS presenter does); records initial and final HRESULT; no retry for device loss or non-descriptor failure, no new FG or D3D12 NR. Exact cause of swap_chain failure remains unknown. No private build or game trial; T06 CI pending. Next: actual authorized NR/Latewarp creation and evaluation contract, real integration both routes and matrix/edge validation, final grouped RTX run.

GPT T05 — owner evidence archive ngx-data.zip SHA256 63f45b8495ec94265f0668c9ade88e1c0172c45767f9dbf8750540f6a13dde8b, three sessions 2026-12-13 (22:29:51,22:43:12,22:52:52). Runtime exact game proxy commit not provided; all log old menu_settings_path from=localappdata (not T01 knownfolder), no T03 NR menu traces. All Quality K (NGX runtime 310.9.16 explicit K hint, 2560x1440 ->3840x2160), Reflex LowLatency=1 Boost=1 status0; no device removal or backend failures in final samples. Enhanced first: 32024 publications, 8533 max contiguous, 98 misses/12 fallbacks; Moteur:29770,13150,40/5, native subres 29770 runs,29786 enlarged,29770 prepared, failed0, no shrunk textures; Enhanced last:46533,15853,50/6. Last session requested dx12/hdr but dx12_not_used why=swap_chain; no HDR proof. Filter tick mode=armed with delta published>=55 over previous 60-present sample: n522/491/771, median frame_ms_avg 14.585/11.41/14.49 ms, median reported PC latency 22.75/18.4/22.6 ms; observational not matched benchmark, no FG evidence from these paths. Menus/loading included elsewhere, do not divide total publications by total presents as gameplay efficacy. All three mods applied (326 entries) and stock patch_hd restored at end; lighting/water_color already imported; no manual reimport needed. Persistence regression corroborated: session1 saved=1 after density2/world2/contrast2/saturation2/hdr1; session2 startup density1/world1/contrast1/saturation1/hdr0; session2 saved blood2/other values2, session3 startup blood1/density1/world1/contrast1/saturation1. Same logged INI path; no actual INI or between-session writes, root cause unproven. T01 not exercised. Actual NR/Latewarp diagnostics explicitly built on dbd0efb: all four exit0. NR Reserved18 SR positive preinit, both exact modules resident, support mask0, minimum_hw432, public D3D11 init/caps/shutdown success, SR available1 needs_driver0, d3d12_resident0. No NR creation/evaluation or private NR cap header proof. Latewarp SR+Latewarp WinVerifyTrust status0 NVIDIA signer true, feature15 pre/post init support mask0, minimum_hw352, SR cap positive, exact modules resident during discovery, unload after shutdown, d3d12_resident0. Strong real RTX discovery and general SDK compilation evidence, not native inference or in-game integration; no need to repeat these four probes. Next qualify actual Create/Evaluate with authorized contract; preserve FG OFF. Blue bands not evidenced visually in this archive; render sizes already exact multiples of4 so T02 alignment alone cannot resolve Quality symptom. CI49170371925 T04 3/5; gate two stale assertions (work folder/branch allowlist), Windows mods fixture wrote real known-folder instead of isolated test root, failed before full runtime compile. T05 fixture copy replaces only exact resolver with temporary environment path and restores env; production known-folder unchanged; source assertions updated preserving controls. No actual user resource modified; new CI pending. Main untouched.


## GPT test — current branch

GPT T01–T03 (2026-12-13) — owner explicitly requests gpt-test consolidation: all 16 existing claude/* tip PRs merged into main Pass274 996fea6, base CI49165990808 five successful jobs inspected. Main/Claude/old enhanced branch unchanged. T01 a0c5e28 common 36-row schema, strict bounded parser, BOM/space handling, atomic per-process temp save, dirty retry, Windows known LocalAppData and aligned PowerShell root. T02 eebc57b engine-only multiple-of-four internal geometry, exact source PS t0 candidate and full viewport/scissor admission, no unwritten publication, CS SRV1 restored for two-SRV scope, private output copy before restoring RTV, cache key includes display extents, zero motion jitter parameter when jitter disabled. Viewport jitter remains; not a proven blue-band fix, matrix jitter requires full camera/motion contract; no WARP peripheral pixel fixture yet. T03 5b610e1 append rows 36/37, persisted nr_enhanced/nr_motor 0 off 1 pre-SR 2 post-SR; preserve original 36 IDs and dlss_route. Both choices clearly labeled preferences 'en attente' because actual NR backend unavailable; startup selectMenu logs requested/effective, mode0 uses Enhanced, mode5/copy/unknown/refused paths off; each method/stage admission independent and default no evidence, no auto fallback. Imported project-owned exact blobs from dbd0efb (NR policy, D3D11 output preflight and tests, route/interop source as reference, E45 NR and E48 Latewarp standalone private probes, three technical docs); added SDK-free policy/menu/route tests and native WARP preflight test target, no D3D12 interop test registration in this branch. Private CMake optional targets copied without changing SDK pins or actual SR runtime. No third-party code or binaries imported. Private probes uncompiled/unrun; no live NR seam, MRT4/matrix integration, real HDR hybrid or Latewarp evaluation yet. T01/T02/T03 no push CI returned because workflow branch filter excludes gpt-test; extend existing filter only, permissions/read-only and pin guards unchanged. No private build or game test. Next CI exact, fix failures, implement verified geometry/matrix temporal route and actual NR adapter qualification, then hook placements in each existing path. No FG.


Pass 239 (2026-12-12) — FPS : preset K deux fois moins cher que M (DLSS 3,2 contre 6,3 ms en Qualité) ; moins de travail CPU par mise à jour de constantes et par draw ; option -SansMipBias.
Pass 238 (2026-12-12) — FPS : le CPU (~11 ms) limite autant que le GPU ; constantes lues depuis une copie en cache (plus de lecture write-combined), profil CPU des hooks (cpu_split).

Pass 237 (2026-12-12) — FPS : profil GPU par nature de travail (gpu_split) et CPU/GPU (frame_split) ; cache des jumeaux de calcul réparé, stencil copié seulement s'il est lu.

Pass 236 (2026-12-12) — Biais de mip DLSS sur les samplers anisotropes : textures plus nettes, surtout en Ultra Perf.

Pass 235 (2026-12-12) — Équilibre et Ultra Perf validés ; Performance passe à l'échelle 0,52 (lignes noires à 1/2).

Pass 234 (2026-12-12) — HBAO+ validé en Qualité (plus d'ombres fantômes). Ajout du mode Ultra Performance et du preset automatique (M, L en Ultra Perf).

Pass 233 (2026-12-12) — HBAO+ : le viewport 4K du jeu est réduit à la taille réelle de la profondeur pendant RenderAO (sinon statut 7 et scène noire).

Pass 232 (2026-12-12) — HBAO+ (occlusion ambiante NVIDIA) voit la taille réelle et garde ses viewports : cause des ombres fantômes en DLSS Qualité.

Pass 231 (2026-12-12) — stencil recopié bit par bit dans la profondeur de remplacement et les jumeaux de profondeur (il était effacé).

Pass 230 (2026-12-12) — bissection par texture (-KeepFull) et bissection de shaders sans les passes d'éclairage (-Diag).

Pass 229 (2026-12-12) — Pass 228 retiré : aucun effet sur les ombres fantômes, +3 ms.

Pass 227 (2026-12-12) — capture du bytecode et de l'état des dessins d'éclairage (cef26076…) pour désassemblage hors ligne ; ombres fantômes toujours là après Pass 226.

Pass 226 (2026-12-12) — scissors/viewports des cibles réduites toujours mis à l'échelle (lumières ombrées découpées 1,5x à côté : ombres fantômes).

Pass 225 (2026-12-12) — cheveux corrigés par Pass 224 ; ombres : paires entières et constantes VS corrigées aussi.

Pass 224 (2026-12-12) — constant buffers de la scène corrigés à la taille de rendu pour les dessins dans des cibles réduites ; routage Pass 222 retiré (image pire).

Pass 223 (2026-12-12) — la table d'analyse des shaders n'est plus vidée à la fin de la sonde en mode upscaling (Pass 222 ne s'appliquait pas aux shaders fautifs).

Pass 222 (2026-12-12) — bissection : éclairage cef26076 et cheveux 678abf14 lisent par ld à coordonnées pleine taille ; jumeaux pleine taille pour ces shaders ; marqueurs Reflex complets.

Pass 221 (2026-12-12) — bissection F11/F9/F10 des shaders pour trouver la passe des fantômes ; sonde de latence.

Pass 220 (2026-12-12) — fantômes attribués aux masques pleine taille dessinés depuis des entrées réduites ; jumeaux pleine taille pour ces dessins.

Pass 219 (2026-12-12) — diagnostic F9 (5 variantes) pour isoler la passe des ombres fantômes ; essai combiné avec Reflex Boost.

Pass 218 (2026-12-12) — DLSS ≈ 6 ms en sortie 4K mesuré ; petits jumeaux R16 corrigés ; modes Équilibré et Performance.

Pass 217 (2026-12-12) — Qualité : ombres fantômes, cheveux transparents et feuillage en blocs attribués aux sorties compute pleine taille lues par position ; copies réduites avant l'ancre (hypothèse).

Pass 216 (2026-12-12) — Qualité : image plein écran obtenue ; compute shaders remis en pleine taille sur jumeaux (ombres décalées, hypothèse) ; mesure GPU `gpu_ms`.

Pass 215 (2026-12-12) — Qualité : textures UAV réduites aussi, Dispatch réduit aux 2/3 (image en coin, hypothèse : compute shaders par identifiant de thread).

Pass 214 (2026-12-12) — Qualité : image visible ; de l'ancre au Present, textures réduites remplacées par des jumeaux pleine taille (image en coin corrigée, hypothèse).

Pass 213 (2026-12-12) — Qualité : une profondeur réduite liée avec une cible pleine taille est remplacée par une copie pleine taille (écran noir, hypothèse).

Pass 212 (2026-12-12) — Qualité : copies entre textures réduites et pleine taille converties en draw mis à l'échelle (écran noir corrigé, hypothèse).

Pass 211 (2026-12-12) — Qualité : GetDesc renvoie au jeu sa taille demandée (recréation infinie des cibles corrigée), arrêt de sécurité à 512.

Pass 210 (2026-12-12) — DLSS Qualité expérimental : textures de scène aux 2/3, viewports et ciseaux réduits, NGX Qualité vers 4K (-Mode Qualite).

Pass 209 (2026-12-12) — relevé en lecture seule des textures 4K écrites par la scène (préparation DLSS Qualité).

Pass 208 (2026-12-12) — Reflex + Boost (-Reflex) ; sous-rectangle 4K abandonné pour DLSS Qualité (passes en coordonnées normalisées).

Pass 207 (2026-12-12) — code mort du décalage plein écran retiré ; sonde de scène fermée après 1200 images.

Pass 206 (2026-12-12) — Valley of the Yetis validé ; sonde en lecture seule des passes de scène (sample/ld) avant le rendu en sous-rectangle de DLSS Qualité.

Pass 205 (2026-12-12) — ombres, barre et flou corrigés en jeu ; jitter « scène » par défaut ; DLAA au plus bas coût, suite : DLSS Qualité.

Pass 204 (2026-12-12) — sans jitter : ombres et barre réglées mais flou à l'arrêt ; option -JitterScene pour jitter aussi l'éclairage différé.

Pass 203 (2026-12-12, main + branche claude/project-thread-xz761j) — classement par profondeur désactivé (barre du bas) ; essai A/B -SansJitter pour isoler le clignotement des ombres.

Pass 202 (2026-12-12, branche claude/project-thread-xz761j) — jitter réservé aux draws testés en profondeur (ombres) ; sans-ngx 87 i/s, la cause du clignotement est le jitter.

Pass 201 (2026-12-12, branche claude/project-thread-xz761j) — 44 i/s contre 90 sans le mod en DLAA M ; retrait du plein écran non décalé (barre en bas) ; mesure sans-ngx à faire.

Pass 200 (2026-12-12, branche claude/project-thread-xz761j) — décalage limité à la géométrie avant l'ancre (interface et passes plein écran non décalées) ; compteur FPS en haut à gauche.

Pass 199 (2026-12-12, branche claude/project-thread-xz761j) — premier essai DLAA complet stable (3004 publications consécutives, aucun gel) ; mesure du temps d'image et choix du preset K/M. Ensuite : DLSS Qualité, Reflex + Boost.

Pass 198 (2026-12-12, branche claude/project-thread-xz761j) — gel reproduit sans NGX ; plus de SwapDeviceContextState au milieu de l'image, sauvegarde manuelle des seules liaisons du calcul.

Pass 197 (2026-12-12, branche claude/project-thread-xz761j) — DEVICE_HUNG après 3 évaluations sur b0ea27b ; étape d'isolement sans NGX et journaux NGX pour localiser le blocage GPU.

Pass 196 (2026-12-12, branche claude/project-thread-xz761j) — crash à l'entrée dans le monde analysé (device retiré puis Map sur ressource nulle dans FC64) ; NGX ne reçoit plus que des ressources du mod (copie privée de la couleur). Hypothèse à confirmer en jeu.

Pass 195 (2026-12-12, branche claude/project-thread-xz761j) — activation du proxy direct malgré la relance par Ubisoft Connect (fichier fc4-direct-dlaa.env à côté du DLL, attente du jeu relancé, raisons de non-activation journalisées). Aucun résultat en jeu.

Pass 194 (2026-12-12, branche claude/project-thread-xz761j) — C++17 exigé pour le proxy DLAA direct privé (échec C7525 de la première compilation privée de ddaf848). Aucun essai en jeu.

Pass 193 (2026-12-12, branche claude/project-thread-q70yzx, à fusionner dans claude/project-thread-xz761j) — corrections de l'audit du dépôt sur la route DLAA directe : chemin exact de nvngx_dlss.dll, aucune publication sans viewport décalé, plusieurs instances de shader par rôle, Present étranger ignoré, journal ouvert en continu, compilation à la préparation ; CI sur les branches claude/** avec annulation des exécutions dépassées. Aucun essai en jeu.

Pass 192 (2026-12-11, branche claude/project-thread-xz761j) — route DLAA directe ajoutée, voir docs/direct-dlaa-route.md. Aucun essai en jeu.

Updated 2026-12-10 — Pass 93 — fix actual private VS parent-solution MSB1009. Owner actual 8d1bb53 private Windows MSVC19.52/VS18/CMake4.3.1-msvc1 log: 75 Python tests OK, SDK configure and all three DLLs linked, second build fails MSB1009 native_geometry_warmup_test.vcxproj. No receipt, no game launch established. Test-generated temporary base/group reports and crash warnings are fixtures, not actual game events. Root cause: parent Visual Studio solution does not expose direct excluded child target build names. Add parent FC4PrivatePrototypeChecks aggregate with explicit dependencies and exact TARGET_FILE commands for all four existing fixtures. Script invokes only parent aggregate, propagates nonzero exit, receipt remains after checks. SDK-free Windows CI reproduces excluded nested projects using same include and verifies child failure propagation. No renderer changes, no bypass, no reuse/relabel of previous binaries. CI796 exact 8d1bb53 5/5 verified, but private parent graph was not covered. New CI pending; actual private rebuild not yet executed. No original console log or private SDK/assets in Git.

CI772 (48424348658) on c73bc603ecc8df96353634123da01a17ebfde97c: 3/5 successful at inspection (full-adapter (ubuntu-latest)=success, gate=failure, full-adapter (windows-2022)=success, avm1-compile=success, windows=in_progress). Gate log inspected: 379 audit tests OK (2 skipped); 49 settings tests, 1 failure: test_resume_prompt_consistency line 264, missing prompt-end delimiter in compact ETAT. Restore exact delimiter; prompt unchanged, history remains pinned in Git. This is a documentation regression, not a failed shader or survey test. No runtime change. New CI pending.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Owner summary inspected; patch_chn 7 entry refusals, fcc_main 55 subarchives unsupported |
| A57 | Dither MRT4 | 608 strict chroma, 121 buffer passes overall; dither live bindings unverified |
| A58 | MRT5 motion | Owner corpus: zero mixed-motion current/previous/strict chroma candidates; 112 first LOD and 422 MAD refusals. Pass 51 extends independent LOD; pass 52 adds exact fused MAD dependency form (CI736 5/5). Pass 60 adds exact reciprocal lane placement and tagged temporary MOV transport. Pass 61 extends exact ordered temporary pair arithmetic (CI745 verified). Pass 69 tracks exact raw previous clip copies (CI753 5/5 verified). Pass 71 broadens only documented independent Texture2D LOD syntax. Actual operands, replay and producer semantics unverified |
| A59 | SHA exceptions | 30 exact: 13 plain replacement candidates, 5 dither, 12 required/unmeasured; none removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling, A04/A15 residual risks (pass 50 endpoint checks, pass 53 observed Begin epoch, pass 54 nonlogical Present retention, pass 58 synchronous draw admission witness, pass 59 temporal call witness, pass 62 observed context mutation across original Present), pass 55 separate resize return/60-Present witness, pass 56 observed post-suspension temporal attempt refusal; pass 57 separate same-build resize/fallback acceptance protocol implemented; pass 63 shared ordered publication markers and physically bounded progress; pass 64 immediate sticky fault evidence (CI748 fixture regression, pass65 CI749 verified 5/5); pass66 excludes private render intervention during original Present; pass67 independent-device retention uses scoped witness (CI751 gate regressions corrected; CI752 and CI753 both 5/5 verified); pass70 PSSetShader mutation gap corrected (CI754 in progress); pass71 LOD syntax correction pending CI; final non-regression and actual acceptance pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; base-only plan 7 scenes, scope CI732 passed; real game 0/7 |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; base-only plan 7 scenes, scope CI732 passed; real game 0/7 |
| A63 | Functional DLAA | Same-build handoff implemented, CI733 verified; blocked by A60 and empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Latest inspected compact report: 23,286/34,663 (67.1783%), 96/98 archives, 30 exact exceptions, 1,140 parity candidates (1,122 unclassified). All observed shaders from complete shadersobj.fat. No real game or SDK evidence. CI752 and CI753 are 5/5 verified; CI754 was 4/5 with Windows pending; pass71 CI pending. Next: verify CI754/CI755, obtain actual per-digest operands through existing evidence if available, continue A60 residual review, then base A61/A62/A63; no global rescan. Latest full corpus JSON not received; older metadata-only JSON is not a replay input.

Current priority: Verify Pass93 hosted Windows nested graph check; rebuild exact prototype source in clean detached worktree, require four fixture successes and receipt, then one short offline Kyrat test. No 14-session prerequisite. Return trial-report.json only after game; if build fails return first error. Strict main unchanged.
