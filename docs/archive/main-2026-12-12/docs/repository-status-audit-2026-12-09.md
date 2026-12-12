# Repository-wide maturity and consistency audit — 2026-12-09

Audited exact tree: [447061cd](https://github.com/grg914/Far-Cry-4-Enhanced/commit/447061cd55cc80c4b5b620022d230162f7b68903). Scope: complete Git tree inventory, cross-module status review of main source entry points, settings/schema and staging, owner acceptance, private NGX startup and qualification, historical evidence and current CI logs. This is a repository-wide maturity/status audit, not a line-by-line security audit or a new private compilation/game run. No user files inspected on the PC, no new GPU measurement.

## Inventory and CI

486 tracked files; tree response not truncated. Counts: audit 169, docs 97, native-runtime 110, src 37, tests 22, settings 10, menu 11, native-builder 10, private-ngx 8, third_party 5, shaders 1, root 5, workflows 1. Largest current blob audit/native-pipeline-evidence.json (2,060,241 bytes); no current tracked blob above 5 MB; no filenames matching inspected binary/game archive extensions (.dll/.exe/.fat/.dat/.zip/.pdb/.lib/.obj/.swf/.gfx/.feu/.dxbc/.bin/.7z). This is not an exhaustive history/content/license/secret audit. The size/corpus-name gate detects a violation after push, not before exposure.

[CI728](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48344131454) — CI728: 5/5 successful at final inspection, all complete; CI727 was fully green.
- windows: completed / success
- avm1-compile: completed / success
- full-adapter (ubuntu-latest): completed / success
- gate: completed / success
- full-adapter (windows-2022): completed / success
Completed gate logs: 16 CTest, 356 audit Python and 49 settings tests; full-adapter Linux 10 CTest, Windows 20 CTest plus 7 Python tests. AVM1 isolated fixture passed. Counts are test executions in distinct suites, not distinct product features. Latest completed whole baseline before CI728: CI727 5/5; standalone analyzer and runtime code baseline CI726 5/5. Workflow is public trusted-main push/manual, read-only token, pinned checkout and other inspected actions, manual-only AVM1 artifact retention one day. Public host compilation and WARP do not certify current private SDK build or gameplay.

## Product maturity — source and historical evidence

| Area | Implemented / verified scope | Remaining blocker |
|---|---|---|
| Native UI and settings | 36 schema keys, staged dependency/conflict policy, generated Lua and isolated AVM1 controller | settings/stage.py explicitly reports every native-menu option unavailable; 0/36 selectable. menu/Enhanced.lua is auxiliary FC4Hook. Native Options receiver/registration in main and pause unknown. |
| FPS | Actual diagnostic overlay observed; FPS mode only experimental in capability report | Real menu binding; no measured PC latency from frame time |
| Global FOV | Offline profile transaction | Real application in target game/conditions not demonstrated |
| Weapon/vehicle/mount FOV | Historical combined offline report 511 resources, 345 targets (240 weapon/viewmodel + 105 vehicle/mount), 690 fields; original archive rollback documented | Owner previously perceived no change; actual archive precedence/effective camera remains blocked; do not repeat same trial |
| Quality/performance | Profile staging and bounded configuration | No verified engine effects or FPS benefit |
| ADS | Request/configuration | Engine binding absent |
| SDR and archive modules | Natural staging, local builder and profile merge policies | Game effect, conflicts/precedence and temporal compatibility remain unverified |
| Primary DLAA/DLSS | Direct NGX D3D11 path, temporal reconstruction, private host and controlled fallback; preset M requested for DLAA and Quality | Actual raster jitter, motion/projection/depth/exposure and final scene publication, then real private build and gameplay. Preset request != actual model |
| Streamline alternative | Controlled RTX four modes, 64 evaluations, 56 publications, 8 fallbacks across separate historical builds | Not game integration; no identical standalone smoke rerun |
| Historical direct NGX | 2026-12-04 owner probe, two isolated DLAA evaluations/readbacks at native 1920x1080, cleanup | No swapchain/game inputs/current build; no repeat of isolated proof |
| Reflex / Boost | src/reflex_session.cpp validates ordered markers and measured frame timing in controlled contract | Real engine simulation and submit boundaries; independent integration not verified |
| HDR | Controlled HDR backend and WARP tests | Game colorspace, exposure/UI integration and output validation |
| AF16x, selective MSAA, beyond-stock LOD | Unmapped features in registry; controlled AF, pass analysis, quarantined root subresolution | No native schema toggle for AF, actual scene sampler mapping, selective primary MSAA and resolution/bands proof |
| Runtime safety | Exact on-disk build hash guard; ownership, query, predication, cancellation, resize, resource and fallback guards in audit passes | Three confirmed failed-start persistent recovery, release logging, actual thread/device teardown, partial shifted frame and query coverage; Present1 not found in inspected native_hooks.cpp |
| Distribution | Private trial rollback mechanisms and release design | No verified final installer or license clearance of exact payload. Public original source permitted, private SDK/game binaries excluded |

Sources: settings/schema.json, settings/stage.py, menu/Enhanced.lua, docs/project-state.json (settings_groups/dependency_nodes/closed_campaigns), docs/native-enhanced-menu.md, docs/owner-acceptance-criteria.md, docs/evidence/fov-combined-2026-12-04.json, audit/rtx-hardware-validation.json, docs/evidence/ngx-private-lifecycle-2026-12-04.json, private-ngx/ngx_frame_session.cpp, src/reflex_session.cpp, native-runtime/game_build_guard.hpp, native-runtime/native_hooks.cpp, docs/release-installer.md. All inspected at the audited tree.

## Critical findings and next discriminators

| ID | Priority | Finding / exact evidence | Next acceptance / no-repeat rule |
|---|---|---|---|
| STATUS-01 | Blocking | Latest owner corpus not received. Old/new corpus 3,947/34,663 vs 23,283/34,663 statically classified; 96/98 archives. | Run standalone corpus once with correct PowerShell/CMake prerequisites; compare digest set, diagnostics, candidates. Reuse report if already provided. No runtime coverage inference. |
| STATUS-02 | Blocking | A61/A62 qualification_plan in audit/private_ngx_trial.py iterates all 12 SCENES from audit/coverage_campaign_audit.py for coverage, then all for jitter, including Valley of the Yetis, Escape from Durgesh and Hurk before A63. AGENTS.md requires base campaign first, DLC only after functional common pipeline. It also includes menus/map/cinematics while the numeric gate requires 600 contiguous selected main-depth scene Presents. | Do not execute the current global 24-session plan. Reconcile base-first scope and scene applicability; retain strict numerical gates for eligible 3D scenes; explicitly handle non-scene UI/cinematic acceptance separately, never fabricate a pass or relax coverage silently. Establish one grouped, nonredundant owner procedure, with distinct base and later DLC gates. |
| STATUS-03 | Blocking | A04 and A15 remain partial in pre-DLAA audit. A shifted draw already issued cannot be undone by later rejection; observed immediate query boundaries cannot attest all preexisting/deferred queries. | Preserve fail-closed and abort policies; targeted proof for actual partial-raster risk and query boundary, no claim of completed full A60 merely from CI. |
| STATUS-04 | Blocking | A57 dither resource bindings and A58 MRT5 producer semantics not verified; water camera-pair disagreement and true screen-dependent PS remain open. | Use new corpus and original evidence, prioritize runtime-weighted blockers. No blanket SHA exception deletion or generic admission. |
| STATUS-05 | High | private-ngx SDK build script requires authorized pinned SDK, exact DLLs, clean source; CI does not compile/link actual SDK. | After offline corrections, private build receipt for the correct source then base-first functional acceptance. No isolated smoke repetition. |
| STATUS-06 | High | Native menu receiver and actual FOV integration remain unresolved despite completed FEU/AVM1/file-backed scans and archive rebuild. | Reuse existing evidence; investigate a distinct native receiver/precedence discriminator, not another identical scan. |
| STATUS-07 | High | No real comparative FPS, GPU, latency, VRAM or stability benchmark; logical texture removal for qualification is not an in-game DLSS speedup. | Measure equivalent scenes/settings after actual functionality. |
| STATUS-08 | Documentation | README opens on old v0.46 diagnostic and requests historical kits, conflicting with current handoff. Older docs contain historical plans and publication policy. | Add current status header linking canonical handoff; keep historical text explicitly subordinate. |
| STATUS-09 | High | Four unmapped feature families and 12/13 dependency nodes not game_verified; even backend_verified profile node is not native release readiness. | Preserve executable gating; actual native menu plus validated feature effects, installation/rollback, no inert options. |
| STATUS-10 | Operational | CMake path failure recorded, resolution proposed but not confirmed; script requires cmake visible. | Always include session bypass + dynamic discovery. Check existing user report before reissuing collection. |

## Current A53–A64

A53–A55 implemented and CI-tested, but real live coverage/upload/refusal observations pending; A56 incomplete archives; A57–A58 static proof only; A59 review only; A60 extensive corrections but full acceptance/remaining risks open. A61/A62 harness CI-tested, global plan requires correction (STATUS-02), 0 verified real scenes in available evidence. A63 DLAA and A64 DLSS blocked. Historical 67.17% is a static classification ratio, never product completion or coverage.

## Execution order

1. Obtain updated corpus summary using standalone build; if already provided, analyze it. No new game launch.
2. Resolve observed corpus blockers and the STATUS-02 base-first qualification design before any A61/A62 launch; retain remaining A60 audit blockers explicitly.
3. Authorized private build and grouped base coverage/jitter/functional DLAA acceptance, with visual checks, cleanup and no promotion from numerical gates alone.
4. DLC validation after base DLAA; separate DLSS SR resolution and bands validation, then measured performance.
5. In parallel where independently justified: real menu/receiver and FOV, startup/release safety, Reflex/HDR/AF and installer prerequisites. Keep prior closed evidence scoped.

No code, settings activation, or qualification thresholds changed by this status audit. No full history scan, exhaustive source review, actual GPU profiling, private build or game execution performed. The current documentation commit is not its own verified CI checkpoint.

## Subsequent owner evidence (2026-12-09)

Owner console 2026-12-09: standalone corpus generated successfully as partial output, reported checkout 7af78e7651fd, 98 archives / 2 incomplete, 34,663 unique, 11,377 unproven, 23,286 classified (67.18%), 30 hash-dependent. Exit 1 is expected incomplete-scan handling. Both full and compact JSON saved locally; compact JSON not yet received or inspected. Compared with prior summary: +3 classified, unchanged archive completion; exact transitions and archive error details unknown. Do not rerun or claim recovered archives. Request only the existing compact summary. PowerShell/CMake setup was sufficient for this run; exact CMake path not confirmed.

## STATUS-01 resolved (receipt/analysis only), 2026-12-09

Owner compact summary received and fully inspected (44,213 bytes, SHA-256 6b53f2b054defc736e4c83e819c5f02e02b9d3ff394d9ce2e7a3e05909b71e0b); source 7af78e7651fd78b748e59e925db8c6f1ef980e66, analyzer SHA-256 41e87a57d98b6dc8f252454118318e3def1d03cded43cbe4dc0a59795a82c74e, self-test and boundary checks true, analyzer-source attestation false. 893,242 resources scanned, 98 archives / 2 incomplete. All 34,663 observed unique shaders are in fully scanned shadersobj.fat. 23,286 classified (67.1783%), 11,377 unproven; prior 23,283, +3 hash-dependent vertex camera candidates (water/grass exact identities; aggregate category comparison, no full-corpus per-digest comparison). PS class distribution unchanged: 19,643 invariant, 9,422 unknown, 232 no-color, 18 exact material, 9 exact motion. Structural parity 1,140/7,236 attempts vs prior 1,034 (+106); 1,122 still unclassified (721 MRT4, 401 MRT5), all refusal 6. Strict MRT4 chroma 608, buffer proof 121 (469 material, 18 missing). Mixed motion isolated-current/previous UV/strict chroma/constant ZW all zero; first failures mad 422, lod 112. Exact digest review 13 plain replacement candidates, 5 dither live-binding required, 12 exact still required/unmeasured (3 VS +9 PS motion); none removed. These categories are overlapping diagnostics, not admissions or live coverage.

Archive evidence: patch_chn.fat flat v9, 1,820/1,827 resources; 7 refusals share a broad size/bounds label. Only one entry is reported larger than 128 MiB, raw 412,304,188 bytes in DAT, above current 256 MiB limit. Reader also labels zero length and invalid decoded length as oversized, and diagnostic computes decoded size differently for raw entries; cannot attribute all seven to large size or claim 512 MiB will recover all. fcc_main.fat FAT2 v9, 55 subarchives, 128,219 subentries, header declares 118,852 entries; 4,941,672-byte FAT, 9,875,839,728-byte DAT, flat layout unsupported. Do not guess nested layout. Installed DLC, precedence, runtime pairs, raster admission and activation all unverified. No full rescan; if archive work is required, target only the remaining archives with a verified layout and distinct entry reasons. For further per-shader analysis use existing full local JSON (not yet supplied), not another scan. Next autonomous task STATUS-02 base-first qualification design, then target actual runtime-weighted blockers/remaining A60 risks. No new shader admission, private SDK/game test or measured performance.

## STATUS-02 numeric scope correction (pass 48)

CI731 4/5 successful at inspection, pending; CI730 5/5. Scope correction: fourteen numeric sessions (seven base 3D scenes x coverage/jitter), no DLC. Explicitly defer base_menus_map/base_cinematics visual/stability checks to A63, never mark them passed. Schema 3 binds exact numeric and deferred scene sets; old global checkpoints refused, same-build/installation/report/strict-gate checks unchanged. Historical twelve-label census and older 95% runner preserved as diagnostic-only. 594/600, cumulative 99%, 600+600 and all safety gates unchanged. Tests cover scope, wrong schema, DLC injection, deferred visual claims and ordering. No runtime changes or owner launch; A63 same-build nonredundant publication handoff and visual/stability criteria still need implementation. A60 risks remain open. No global rescan. CI pending.

## STATUS-02 functional handoff (pass 49)

CI732 5/5 successful at inspection (complete); CI731 5/5. Explicit --base-functional-from mode uses the same clean source, exact proxy/NGX hashes, installation path and owner-confirmed unchanged conditions. Re-read all 14 original ordered A61/A62 reports and recalculate existing gates, reject incomplete, paused, old schema, altered/duplicate rows. No automatic launch or repeated numeric stages. Separate explicit owner audit-readiness confirmation (not proof of audit closure), private projection launch only, require clean exit/rollback, crash check, no observed query-loss/raster abort, no camera mismatch, strict same-owner geometry/compose/Present markers plus successful host NGX start and latest 600 joined Presents. Explicit human checklist of all base 3D scene types, menus/map/HUD, actual cinematic, artifacts and display/exit. Owner observations do not attest GPU/model quality or per-scene functional publication. Resize remains a fail-closed refusal; independent resize/fallback/stability acceptance and A60 risks still open. Report remains game_verified/deployable/activation_allowed false; no DLC. Historical diagnostic modes retained, not substitute for strict handoff. No new runtime code, scan, SDK compilation or game launch. Regression fixtures added; CI pending.


## Subsequent status checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 117
Prototype expérimental : cb254b3bd44d76f1f3725c7fc6843260223835c1 (`prototype-live`), CI842 5/5 vérifiée, run 48496947169. Main strict : CI838 5/5, e8a10f6be788041dbe1baed17d7e0d09b55ec003, critères inchangés. Dernier essai propriétaire 77a40c0 : 4500 Presents échantillonnés, NGX M demandé à 3840×2160, évaluation/handoff/composition réussis une fois, aucun Present DLAA joint, refus couleur mask64, pas de crash correspondant, trois DLL retirées. Le correctif mip0/GENERATE_MIPS conditionnel et le détail du prédicat refusé sont validés automatiquement, pas encore en jeu. Prochaine action : compilation privée neuve au commit exact, cinq fixtures ciblées, reçu valide, puis bref essai solo hors ligne campagne principale AA Off. Succès initial : diagnostic_present_offscreen_native S_OK, present_operations refused=0, postcompose_tail accepted=1, diagnostic_compose_present_join; objectif ensuite ≥600 publications consécutives et contrôle visuel/temporel (non atteints). Si refus : diagnostic_present_offscreen_refused reason/view/tex/dxgi/hr. Pas de retry post-compose, pas de bypass générique, ni DLC/DLSS SR ni promotion A60–A63. Aucun nouveau rapport, aucune nouvelle preuve de fonctionnement depuis la CI842. Historique et seuils stricts conservés.

This dated addendum is not a new repository-wide audit and does not close additional STATUS findings or acceptance gates.


## Subsequent Pass118 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 118
Prototype expérimental 65281d9c9b02db3058e42e8ff310d93b7a2693c4, CI843 5/5 vérifiée (run 48502468548), dernière CI prototype complètement vérifiée; main strict CI838 inchangée. Dernier essai cb254b3 : 10560 Presents, une évaluation NGX/handoff/composition, zéro Present joint. Refus reason7 : DXGI usage112 (BACK_BUFFER), FP16 3840×2160, un mip, aucun DSV. L'hypothèse texture hors écran ordinaire est réfutée; conversion de présentation possible mais non démontrée. Désassemblage exact des deux shaders et source/destination réelle nécessaires. Outil offline et fixture d'identité WARP publiés, non raccordés à l'admission. ARRÊT DES ESSAIS EN JEU demandé par le propriétaire jusqu'à résolution du point de composition/fin d'image/reprise bornée et tests WARP 2–4 réussis; pas de bypass générique, pas de retry après mutation inconnue ou corruption, pas de DLC/SR. Critère futur : ≥600 publications DLAA consécutives, diagnostic_present>0, sampled_joined_images>0 et observation visuelle.

No new repository-wide audit or acceptance promotion.


## Subsequent Pass119 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 119
Les deux shaders ont été authentifiés dans dxgi.dll : VS quad SV_VertexID, PS SdrSource t0 → HDR3DLUT t1/s1 → FP16, alpha conservé. Le DLAA reste en amont; identité réelle t0/composition et affichage restent à prouver en jeu. Prototype 0ad839323070a9563028e61671f1466eff6752b3, CI845 3/5 au contrôle (run 48505402973). CI844 4/5, erreur C2587 fixture corrigée; CI843 dernière verte vérifiée avant CI845. Classification DXGI exacte implémentée, source BGRA8 identique, destination FP16 distincte, retour natif intact; conversion connue non raccordée = aucun join/historique, reprise bornée sur nouvelle frontière saine uniquement first0/mask64, 8..256, six maximum. WARP bindings réels, usage DXGI synthétique, 600 joins logiques; pas 600 images du jeu. Pas de nouvel essai avant CI complète et cinq fixtures privées, points 2–4 WARP et revue du hold propriétaire. Aucun nouveau désassemblage. Main strict CI838 inchangée, DLC/SR après base stable.

No new repository-wide audit or acceptance promotion.


## Subsequent Pass120 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 120
CI845 5/5 vérifiée (48505402973) sur 0ad839323070a9563028e61671f1466eff6752b3. Prototype actuel eeb30ed07df34da634113c5246ea77c307204b20, CI846 3/5 au contrôle (48506232628). Nouveau test WARP synthétique : 600 vrais draws de conversion sur textures BGRA8/FP16 128×72, lecture CPU des deux coins à chaque image, alpha alterné, contrôle source aux extrémités, machine de reprise; résultat à confirmer. Aucun changement du code runtime. Shaders DXGI identifiés Pass119, pas de nouveau désassemblage. Le test utilise des shaders/LUT synthétiques et usage DXGI simulé, pas NGX ni affichage HDR réel. STOP jeu jusqu'à CI846 complète et cinq fixtures privées/reçu valide, revue du hold propriétaire. Critère ultérieur ≥600 vrais Presents DLAA consécutifs en jeu, diagnostic_present>0, sampled_joined_images>0 et visuel. Main strict CI838 inchangée.

No new repository-wide audit or acceptance promotion.


## Subsequent Pass121 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 121
CI845 5/5 vérifiée sur 0ad8393. CI846 4/5 (48506232628), compilation OK, 56/57 tests natifs; seul native_warp_hooks échoue sans code précis. Prototype actuel bb0670fc47e679287e1c6d91358da61507e963e2, CI847 3/5 au contrôle (48507170492). Correction test uniquement : état raster explicite, upload BGRA exact, coordonnées LUT demi-texel, logs des erreurs/pixels. Les 600 draws et comparaisons exactes restent obligatoires. Cause initiale non démontrée; résultat CI847 à confirmer. Aucun changement runtime. STOP jeu jusqu'à CI complète, cinq fixtures privées/reçu valide et revue du hold. Pas de désassemblage supplémentaire. Critère jeu ultérieur ≥600 vrais Presents DLAA consécutifs, diagnostic_present>0, sampled_joined_images>0 et visuel. Main strict CI838 inchangée.

No new repository-wide audit or acceptance promotion.


## Subsequent Pass122 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 122
CI845 5/5 vérifiée sur 0ad8393. CI847 4/5 (48507170492), 56/57 tests natifs; code8 au compteur historique des draws après réussite des assertions des 600 conversions WARP synthétiques. Compteur exact et mécanisme causal non démontrés. Prototype actuel 32b6fff6bdff3fec3e67de0f7242a8610ec3380d, CI848 3/5 au contrôle (48509435011). Deux CTests dans des processus indépendants, 58 tests attendus, aucune assertion supprimée ni changement runtime. STOP jeu jusqu'à CI complète et cinq fixtures privées/reçu valide et revue du hold. Aucun nouveau désassemblage. Critère jeu ultérieur ≥600 vrais Presents DLAA consécutifs, diagnostic_present>0, sampled_joined_images>0 et visuel. Main strict CI838 inchangée.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass123 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 123
CI848 5/5 vérifiée sur 32b6fff6bdff3fec3e67de0f7242a8610ec3380d (48509435011), Windows 58/58, dont native_warp_hooks et native_warp_dxgi_pixels (600 conversions synthétiques). CI847 code8 résolu par isolation; compteur exact et mécanisme non démontrés. Aucun changement runtime. Prochain blocage M5/postfx_route : compilation privée opt-in, cinq fixtures et reçu correspondant. STOP jeu jusqu'à vérification de ces résultats et revue du hold. Aucun nouveau désassemblage. Critère jeu ultérieur ≥600 vrais Presents DLAA consécutifs, diagnostic_present>0, sampled_joined_images>0 et visuel. Main strict CI838 inchangée.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass124 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 124
CI848 5/5 vérifiée sur 32b6fff6bdff3fec3e67de0f7242a8610ec3380d (48509435011), Windows 58/58. Reçu privé propriétaire conforme aux pins/commit/Release x64/opt-in et trois DLL; cinq fixtures déduites de l'ordre du script, logs individuels non fournis, binaires non rehachés indépendamment. Hold Pass118 revu : un seul essai privé permissif campagne principale hors ligne AA Off à taille native, conditionné aux vérifications locales du lanceur. Retour trial-report.json + visuel; cible ≥600 vrais Presents DLAA consécutifs, diagnostic_present_dxgi_joined, refused=0, accepted=1, diagnostic_compose_present_join et sampled_joined_images>0, nettoyage complet. Aucun nouveau build/scan ni changement runtime, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass125 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 125
Essai réel 32b6fff6bdff3fec3e67de0f7242a8610ec3380d : 3540 Presents, une évaluation NGX et composition, zéro publication, aucun crash, nettoyage complet. Nouveau refus DXGI reason18 count4/start0/kind3=DrawInstanced : garde appelant direct-only; instances/firstInstance réels et t0 non prouvés. Correctif prototype 56a1c55685975dc2ad7681312274dd8ec454a943 : quad direct ou mono-instance offsets zéro, mêmes guards, 300+300 WARP pixels, six exécutions privées sur cinq binaires. CI849 (48513753639) en cours, CI848 5/5 dernière vérifiée. STOP jeu jusqu'à CI complète et nouveau reçu privé. Cible ≥600 vrais Presents consécutifs et visuel. Aucun scan/bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass126 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 126
CI849 5/5 vérifiée sur 56a1c55685975dc2ad7681312274dd8ec454a943 (48513753639), Windows 58/58 en 4.02s, 300+300 conversions WARP direct/mono-instance validées. Essai précédent 32b6fff : 3540 Presents, une évaluation/composition, zéro publication, DXGI reason18 kind3. Instances/firstInstance réels et t0 encore inconnus. STOP jeu jusqu'à nouvelle compilation privée (cinq binaires/six exécutions) et reçu revu. Cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, visuel et nettoyage. Aucun changement runtime, scan/bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass127 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 127
CI849 5/5 vérifiée sur 56a1c55685975dc2ad7681312274dd8ec454a943 (48513753639), Windows 58/58, 300+300 conversions WARP validées. Reçu privé conforme, cinq binaires/six exécutions déduites de l'ordre du script, logs individuels et rehash indépendant des DLL absents. Hold Pass118 revu : un seul essai base hors ligne AA Off natif permissif après préflight du lanceur. Instances/firstInstance réels et t0 non prouvés. Retour trial-report.json + visuel; cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, refused=0, accepted=1, sampled_joined_images>0 et nettoyage. Aucun changement runtime/scan/bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass128 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 128
Essai 56a1c55685975dc2ad7681312274dd8ec454a943 : 2280 Presents, NGX initialisé mais zéro évaluation, refresh profondeur S_OK, compose E_UNEXPECTED avant callback, first4 opaqueDepthWrite mask65 terminal. Cause exacte du garde inconnue; DXGI mono-instance non atteint. Prototype 6932edb949bf18cc1662c66c971332b4607c3fd0 corrige fausse ambiguïté inverse redondante après validation complète, journalise refus route/caméra et écriture opaque non publiée. CI850 (48518391862) en cours. STOP jeu avant CI complète, compilation privée cinq binaires/six exécutions et reçu revu. Pas de bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass129 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 129
CI850 5/5 vérifiée sur 6932edb949bf18cc1662c66c971332b4607c3fd0 (48518391862), Windows natif 58/58, adapter Windows 20/20, nouveaux tests caméra/route et WARP DXGI validés. Essai précédent 56a1c55 : E_UNEXPECTED avant callback, first4 mask65 terminal; garde exact inconnu. STOP jeu avant nouvelle compilation privée cinq binaires/six exécutions et reçu revu. Cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, visuel et rollback; examiner logs route/camera-selection/postcompose. Aucun changement runtime, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass130 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 130
CI850 5/5 vérifiée sur 6932edb949bf18cc1662c66c971332b4607c3fd0 (48518391862), Windows natif 58/58, adapter Windows 20/20. Reçu privé conforme, cinq binaires/six exécutions déduites de l'ordre du script; logs individuels et rehash indépendant DLL absents. Hold Pass118 revu : un seul essai base hors ligne AA Off natif permissif après préflight lanceur. E_UNEXPECTED précédent : garde exact inconnu, causalité du correctif non prouvée. Retour trial-report.json + visuel; examiner route/camera-selection/postcompose, cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, refused=0, accepted=1, sampled_joined_images>0 et nettoyage. Aucun changement runtime/scan/bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass131 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 131
Essai 6932edb949bf18cc1662c66c971332b4607c3fd0 : 2220 Presents, une évaluation NGX et composition S_OK, zéro publication, caméra 1/1. DXGI DrawInstanced(4,1,0,0) caller_mask0 validé en jeu, nouveau reason9 viewport, first0 mask64 terminal, historique rejeté. Prototype 3a7758f468b1e2754e1f884bea88517c651374a2 corrige couverture viewport0 et instrumente viewport/scissor/blend/t0/LUT. CI851 (48525915773) en cours. STOP jeu avant CI et nouvelle compilation privée cinq binaires/six exécutions + reçu revu. Viewport réel et t0 inconnus. Cible ≥600 vrais Presents DLAA consécutifs, visuel, rollback. Main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass132 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 132
CI851 5/5 vérifiée sur 3a7758f468b1e2754e1f884bea88517c651374a2 (48525915773), Windows natif 58/58, adapter Windows 20/20, 600 conversions WARP synthétiques avec variantes viewport validées. Essai précédent 6932edb : NGX et composition S_OK une fois, zéro publication, reason9 viewport, caller_mask0, first0 mask64 terminal. Viewport réel et t0 inconnus. STOP jeu avant nouvelle compilation privée cinq binaires/six exécutions et reçu revu. Cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, visuel et rollback. Main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass133 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 133
CI851 5/5 vérifiée sur 3a7758f468b1e2754e1f884bea88517c651374a2 (48525915773), Windows natif 58/58, adapter 20/20, WARP 600 conversions synthétiques. Reçu privé conforme, cinq binaires/six exécutions déduites de l'ordre du script; logs individuels et rehash indépendant DLL absents. Hold Pass118 revu : un seul essai base hors ligne AA Off natif permissif après préflight lanceur. Viewport réel et t0 inconnus. Retour trial-report.json + visuel; examiner postcompose viewport/scissor/raster/blend/t0/LUT. Cible ≥600 vrais Presents DLAA consécutifs, DXGI joint, refused=0, accepted=1, sampled_joined_images>0 et nettoyage. Aucun changement runtime/scan/bypass, main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.

## Subsequent Pass134 checkpoint — 2026-12-10

Point de reprise actuel — 2026-12-10 / Pass 134
Essai 3a7758f468b1e2754e1f884bea88517c651374a2 CI851 : première publication DLAA réelle, 56 joins échantillonnés à Present60, DXGI joined accepted1/refused0; crash FC64.dll C0000005 RVA1806F9 récurrent malgré exit0, rollback 3/3. Abort interval78 first4 mask65, route reason4 mask7, transition exacte et pile inconnues. Prototype c5f3482155eaade5eff8340b72c882d3316195ab sécurise contrôle restauration/annulation historique et rapport crash; CI852 (48529252347) en cours. HOLD CRASH : aucun nouvel essai même CI verte avant désassemblage local exact FC64 ou dump existant et revue. Main strict CI838 inchangée, DLC/SR interdits.

No new repository-wide audit or acceptance promotion.
