# DLAA / DLSS qualification progress

E12 / MV-A1 — CI989 on 10929d8 verified 5/5 (48973725275). Owner supplied Claude counter-review: historical 1638/100000 draws is not pixel coverage, native t1 semantics/coverage unresolved, prefer raw t1 and conditional +J/E only after zero test, mask not a flicker fix. Read-only exact compare with 3db8b3b (7 upstream / 11 branch-only commits from b85c5cb); no merge or base replacement while Pass237 owner FPS trial pending. Add opt-in -MotionProbe / FC4_DIRECT_MOTION_PROBE=1 to existing branch only: before twin substitution at roleMotion, sample raw PS t1 every 120 frames; check format/real extent against depth, bounded GPU per-group reduction, asynchronous DO_NOT_WAIT staging poll at Present, counts finite nonzero/zero/invalid and descriptor, no NGX input changes. Refuse mismatched sizes, class linkage and predication; no OM mutation. Actual GetDesc may be virtualized: conservative refusal possible in SR; no resampling or proof of writer identity. WARP synthetic odd extent, signed zero, nonzero, Inf/NaN, busy/refusal/reset and CS t0 restore fixture; CI pending. No producer b0+832 verification, spatial coverage or jitter calibration yet; no hybrid activation, no performance claim or owner trial until synchronized baseline and CI. Main and Claude branches untouched.

E11 — CI985 on 8c40d79 completed success (48972078056); CI986 on 8d509cd failed 4/5 (48972616550), Windows build only: warp_hdr_pass_test.cpp C2373/C2664 duplicate first variable colliding with prior RGB reference. Rename range variables and print exact failing fixture check, no test weakening. Cache canonical destination IUnknown once during alias preflight instead of per bound SRV; preserve six-stage refusal. Reviewed exact archived publication semantics and native CI220/281 evidence: compose PS 130fccec reads FP16 t0/t1, R11G11B10 t2, R16 t3 in the recorded old 2x MSAA route; RT0 BGRA8 2x and RT1 R8 2x, immediately followed by e1be1808 shader resolve to BGRA8 single-sample backbuffer; 27 later backbuffer draw bindings per segment, no observed later MRT1 sample matches within bounded tail. Static compose leads include focus, bloom, radial, nonlinear tonemap, sRGB-like transfer, LUT, color adjustment, noise, secondary luminance. Do not replace whole compose or infer linear exposure from FP16. Prior exact private FC4-publication-assembly.json not located in current accessible files/Library search; only derived metadata available. Need existing report to choose precise instruction/dataflow boundary; no repeat global scan or game capture. Candidate sidecar tap before SDR compression preserves native MRT0/MRT1 and original draw semantics, not implemented or verified. Main 5b5911b unchanged by us. E11 CI pending.

E10 — replace HdrPass global state swap/ClearState with narrow manual immediate-context fullscreen scope. Preflight refuses destination read alias across all six shader stages, active CS/OM UAV, SO, GS/HS/DS and dynamic VS/PS class instances; capture only, no mutation on refusal. Preserve touched shader/IA/RS/OM/predicate bindings, PS SRV/sampler and D3D11.1 CB range; explicit private raster/blend/depth states. WARP fixture adds non-default state, ranged CB and alias/UAV refusal. No live direct hook, swapchain or engine exposure changes. Host still must prove quiescent query boundary, suppress hook observation and own render thread; no proof of absence of GPU hangs in actual game. E09 CI985 last checked 4/5 jobs success, Windows pending; E10 CI pending. Main observed 5b5911b Pass236 unchanged by us.

E09 — Owner requests native scRGB FP16 HDR with independent peak/paper/UI white, adaptive exposure and black calibration while protecting DLSS. CI984 on 65f6d82 verified completed success (48970791865). Read main 5b5911b Pass236: anisotropic mip-bias compensation added by Claude; no merge, no direct temporal changes. Existing hdr_pass uses SwapDeviceContextState (previous live direct route freeze risk); do not connect mid-frame. Extend existing controlled HDR CPU/shader/API with per-frame relative exposure EV [-4,+4] and optional scene-only near-black cutoff [0,1] nit; default zero preserves legacy behavior, UI exposure unchanged, bounded extreme input. Original ABI retained; new FC4HdrRenderCalibrated entrypoint and 32-byte CB; CPU/WARP tests for calibrated pixels, UI, bad values. No engine exposure binding or native swapchain recreation; no native HDR in game, no live activation. Exact exposure leads remain unverified, see audit/dunia-native-exposure-leads.json. Microsoft Advanced Color guidance rechecked. New CI pending.

E08 — CI980 on 66e7ae5 verified 5/5 (48970086051). Read main 892a0b4 Pass235: author documents Balanced/UltraPerf clean, Performance half-size collision and proposed 0.52 fix; no independent runtime validation. No merge or temporal algorithm change. Add branch-only launch guard checking pinned original patch_hd FAT/DAT SHA256 before build selection and after confirmation, uninstall exempt. Blocks any modified pair (including our own staged modules) until coexistence qualification; does not detect other archives, loose files, concurrent changes or launches outside this script; no change to Claude launcher. Add explicit offline --experimental-ads staging using existing 240-target authenticated stock inventory and per-resource selective editor, report every refusal and unchanged key; native request only, reject competing FOV/bulk weapon/graphics modules, no writes to game. Coverage and actual engine effect unknown; partial staging is explicitly experimental, not all weapons. Reuse native FAT/DAT verified readback. Synthetic Python and PowerShell fixtures added, E08 CI pending. No user test requested.

E07 — Owner requires DLSS compatibility as a priority. CI977 on 3dabbc8 completed success (48968445117). Read main 238d259 Pass234: documented actual c5163ff trial HBAO+ viewport fix resolves Quality ghost shadows; UltraPerf added. No temporal runtime edits or merge. Actual Improved Graphics profile SHA0310aa1b... compared against stock SHA7be5a91c... reconstructed from individually SHA-pinned Golden DOF package using existing exact restoration map; not an original archive read. Notable mod deltas include AO distance 100->500, terrain 200->5000, trees 100->5000, Ultra shadow 2048->4096, decals 200->2000; no bulk adoption. Add selective --detail-mip0 (AlwaysMip0Loading 0->1) and separate --terrain-detail (two Ultra terrain detail distances 200->400, conservative new experimental choice, not mod preset). Exact source FAT/record/decoded hash and output hashes pinned; semantic and byte preservation checked; native builder integrated, no game install. Selected rebuild rejects unqualified graphics/E3/water/DOF modules with explicit temporal request, and terrain-detail with explicit temporal request; report blockers without refusing preference parsing. Separate direct launcher does not consume settings, so no universal runtime enforcement; no verified DLSS compatibility or performance. CI pending; no new user test.

E06 — CI974 on dc9f852 verified completed success (run 48967654097). Actual re-extraction of pinned Sharper Vanilla Sights package from available Golden ZIP prefix: SHA256 matches; info.xml exact five target paths under graphics/_common/_textures/weapons/_shared. Five XBT v0x70 DDS wrappers, four 128²/8 mips and one 256²/9 mips, complete BC1/BC3 payloads. Actual Weapons 014 FAT/DAT targeted read shows all five keys overlap; reticle_03 byte-identical, four differ; reticle_01/02/04 BC1->BC3, sight_06_d same dimensions/BC3 different content. No resolution increase versus Weapons. Implement optional --sharper-sights in selected native rebuild: exact package/payload pin, authenticated original common/patch lookup, require full five-target stock coverage, refuse conflicting original candidates and unsupported layouts, equal dimensions/mips, only three known BC1->BC3 transitions, refuse native resource overlap/Weapons/separate Golden packages, reuse FAT/DAT readback. Stock original archives not accessible here; staged transaction not yet executed on original game, other archive precedence unknown, visual/game effect unverified. CI pending. No assets published, no Claude changes.

E05 — Owner requests faithful vanilla restoration: texture and visual defect cleanup plus bug fixes, separate from artistic presets and gameplay changes. CI972 on ca2bc7d verified 5/5, run 48966832129. Actual Improved Graphics FAT/DAT match prior pinned source. Current Golden Path ZIP truncated (398458880 bytes; compressed member declares 459364825 bytes); seven individually recovered packages match pinned SHA256, not whole-archive validation. RTGI archive contains one ReShade INI, not native HDR or a texture pack. New curated restoration audit docs/vanilla-restoration.md; no activation, imported assets or runtime changes.

E04 — Competent Weapons 1.4 private ZIP read, 257 FAT2 v9 raw records, 107 FCB magic; existing restricted parser transcribed locally: 91 decoded, 16 header rejected. CRC32 fLookSensitivityFactor = DD39539B, found exactly twice in each decoded archetype, in CommonProperties and nested IronSight. ADS factors 0.2..1.0, common factor 1 in 89/91; 57 matching resource IDs in Weapons 014, 28 differing ADS factors (mod-vs-mod, not stock). 455 in-memory selective edit checks including 91 preserve, 364 changed-scale cases (25/50/150/200), same structure and all other bytes unchanged. CI970 on 22bc2fb verified 5/5 run 48966252689. Extend stage_ads with optional sensitivity_pct=100, 25..200 step 5, original factor domain (0,1] as experimental observed-domain restriction, shared-field/object guards unchanged; no game install, settings registration or live effect. E04 CI pending. Source hash and limitations in parallel journal.

E03 (2026-12-12) — CI967 on e10a519 verified 5/5 (run 48965328606). Owner uploads: Golden Path 1.48, FC4E Weapons and Attachments 014, FC4 FOV Mod 95, FC4Hook 1.24.0. New Golden metadata evidence: exact independent ADS scene/near fields and attachment modifier. On exact pinned Weapons 014 FAT/DAT, 66/95 FCBs accepted by restricted parser, 29 rejected; 62 contain both ADS fields under verified ancestry. Local in-memory equivalent prototype: 62 byte-identical preserve results, 310 successful selective edits (five scale combinations), no unrelated byte or structure changes. New native-builder/ads_fov.py helper and synthetic tests, no installer/schema/engine activation. Experimental 75–125% by 5 (100 preserve), independent base angle scaling, attachments preserved; magnification semantics and stock/game effects not verified. Sensitivity field still unresolved. FOV mod FC64.dll not executed; current restricted parse rejected 423/423 FCB candidates, no broad parser relaxation. FC4Hook RAR hash matches prior audit; no repeated extraction. Claude DLSS untouched. New CI not yet verified.

E02 (2026-12-12) — CI966 on 3049733: 4/5 jobs; Windows 61/61 including native_warp_direct_dlaa; gate failed solely at outdated trusted branch-list assertion in test_private_ngx_trial. Correct assertion to exact expanded allowlist, no weakened test. FOV prior owner trial 95/120/120 installed 511 resources and restored both originals but no perceived change: do not repeat. Add read-only audit/ads_fcb_compare.py for explicitly matched decoded stock/mod FCBs, using existing parser, reject structural differences, skip shared fields/objects and nonfinite/subnormal values, aggregate untyped scalar candidates, no payload export or engine writes. Three synthetic tests added; new CI pending. Priority external evidence: Competent Weapons (Nexus 59) author claims ADS sensitivity normalization and aim FOV change; obtain original package privately, preferably matched stock/mod decoded archetypes or semantic replacement metadata. No proof of exact field or license; no third-party code/assets imported. Owner reports AO caused DLSS displaced shadows; Claude owns correction. No merge into main.

Branche parallèle ChatGPT E01 (2026-12-12): base main b85c5cb / Pass 231, CI965 successful. AF16 opt-in -AF16 / FC4_DIRECT_AF16=1: scoped indexed PS sampler replacement before the anchor on main depth, ordinary tiled anisotropic samplers only, preserves mip bias/addressing, bounded 32-entry COM cache, restores original slots. No new D3D hook; WARP fixture added, not yet executed. No game/SDK verification; material association and CPU overhead unmeasured. HDR/FOV/ADS/quality/native menu remain open. Claude owns temporal path; no merge into main. See docs/enhanced-parallel.md.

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
