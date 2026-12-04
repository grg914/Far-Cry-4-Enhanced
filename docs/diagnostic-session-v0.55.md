# v0.55 — consolidated focused temporal evidence

CI168 5/5 passed including WARP full-surface statistics, intervening binding
leads and synthetic compiled vertex-position dependencies. This kit is an
experimental read-only rendering diagnostic, NOT DLSS/DLAA or a game release.

Run from the extracted v0.55 kit folder in PowerShell, with the game closed:

    python full_validation.py "C:\Game\Far Cry 4\bin" --focused --dense-surface --frames 1200 --confirm-experimental

One launch only, main Kyrat campaign offline. The tool backs up and temporarily
requests AA off and two-thirds internal resolution through GamerProfile.xml,
then installs three temporary project DLLs after consent. Load a normal
single-player save, choose a scene with fixed geometry and visible moving
objects, press Enter to trigger after the five-second countdown, return to
the game and rotate/walk until capture completes. Close the game completely
and confirm the requested content. Return only the generated results ZIP.
Keep the original output directory for recovery. Do not upload the backup
GamerProfile.xml. On interrupted cleanup use the existing --recover path
with the campaign directory after closing the game.

The optional dense surface mode explicitly requests one full depth/motion
readback (cap 8,388,608 pixels) and bounded direct output-binding leads, no full
images exported. Child-process flags are scoped to the requested focused
launch; inherited stale flags are cleared. The summary distinguishes
requested coverage from successful capture and includes availability of
position dependency candidates and counts if reported. The default mode
does not enable dense readback. No need to repeat the spatial preview, DLC
campaign or standalone RTX test just for this diagnostic.

A successful capture does not establish actual raster jitter, last writer,
dense semantic motion, HDR encoding, native menu registration or DLSS
evaluation. Position dependencies are conservative static candidates.
All activation gates remain disabled. A real game test is required to
interpret any captured candidates. CI169 passed 5/5 (37/37 native Windows tests). Exact validated artifact:
https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47053525308/artifacts/15694215957 .
Do not use older kits for this option.

## Incident réel 2026-12-03 — v0.55 (PRIORITÉ, suspend les commandes historiques)
L'utilisateur a transmis fc4-validation-8b1a22155921405e8ff2f9872175ca41.zip
(86 140 octets) et Capture d'écran 2026-12-03 080157.webp. La capture montre
une portion d'image valide et l'étirement persistant des pixels de bord vers
la droite et le bas. Le rendu est visiblement incorrect. Le ZIP reste illisible directement; les rapports extraits ont été reçus et
analysés (voir dernière section et audit/dunia-v055-focused.json).
La commande v0.55 demandait AA off et root subresolution 2/3, sans option
--spatial-preview. Le root subresolution est une hypothèse importante :
le screenshot évoque un sampling hors du domaine valide avec clamp.
Ce n'est pas une preuve de la cause exacte. Aucun DLSS effectif démontré.
Ne pas demander de nouvelle session tant que les rapports ne sont pas lus.
Si les bandes persistent après fermeture et relance normale, vérifier
summary.json (profile_restored, cleanup); si restauration incertaine,
fermer jeu et lanceur puis depuis kit extrait, utiliser le dossier original
de campagne (pas ZIP) :
    python full_validation.py "C:\Game\Far Cry 4\bin" --recover ".\fc4-validation-8b1a22155921405e8ff2f9872175ca41" --confirm-experimental
Adapter le chemin au dossier réellement conservé. Le script contrôle le
hash du backup et ne retire que les DLL diagnostiques correspondantes.
Aucune suppression manuelle de DLL ou sauvegarde.
Correctif conservatoire : full_validation.py refuse focused sans opt-in
--allow-unsafe-subresolution, omet main_root_subresolution en campagne
par défaut. Ne pas employer cet opt-in actuellement. Le kit v0.55 déjà
téléchargé n'inclut PAS ce correctif. Ne pas confondre garde-fou et
correction du moteur. Aucun nouveau kit matériel demandé.

## Isolation du remplacement spatial expérimental
CI171 a confirmé 5/5 pour la quarantaine initiale. Le lanceur commun
supprime maintenant FC4_ENHANCED_SPATIAL_PREVIEW héritée, même en mode
focused. Seul un paramètre explicite du processus enfant peut la réintroduire;
la campagne exige focused ET l'opt-in de quarantaine déjà existant. Le
résumé et la confirmation visuelle dépendent du paramètre explicite,
pas de l'environnement parent. Tests de non-héritage et transmission.
Cela ferme un chemin d'activation involontaire, sans établir qu'il a causé
les bandes v0.55. Ne pas activer cette option ni relancer le jeu actuellement.

## Recovery receipt identity and explicit replacement (CI177 green)
The recovery command remains compatible with original v0.55 receipts. It
validates the bounded receipt, exact backup filename and SHA256 before
prompting; an explicit --profile must resolve to the original recorded
profile. It displays both hashes and warns that current settings will be
replaced. A changed current profile between approval and replacement is
refused, and an already restored profile is not rewritten. The existing
late byte comparison is reused before atomic replace; concurrent writers
must still be excluded (not filesystem CAS). No current user profile or
backup inspected, no new game launch. This is a recovery safeguard, not
a fix for the v0.55 rendering incident. The older downloaded kit does not
contain it. CI of the new commit must be checked.

## Actual v0.55 reports recovered (post CI178)
The user provided extracted JSON/CSV/log sidecars; Python remains unavailable,
but text reads and independent JS calculations succeeded. See
 audit/dunia-v055-focused.json (archive hash not verified). Report says
profile_restored=true, cleanup=complete, process_exit=0. Baseline AA5,
trial AA0 and root 2560x1440 -> 3840x2160, persistent bands user-reported.
Spatial preview enabled=false, armed=false, drawn=0, all counters zero.
Therefore the spatial replacement did not draw in this trial; do not blame
it as a direct cause, and do not conclude root fields alone prove causality.
The native 130fccec -> 1f572a8b route reaches the backbuffer on three
consecutive segments, same resource identity within each late trace;
viewport_count=5, exact final viewport/UV/sampler/raster coverage unobserved.
Dense probe 3686400 pixels, all depth finite/in-range, 272797 zero (7.4001%),
all motion finite, no zero pairs or half-max. Zero depth is not invalid by
itself; no spatial mask or object-motion verification. Write-binding leads
198 draws/2 dispatches, expected copy 1, zero unexpected tracked bindings;
not last-writer proof. 8/8 camera samples ready, all full fields present,
position dependency unavailable for all. Independent row-vector reconstruction
of motion matrix max error 7.1047275e-8, nine same-coordinate
sample max absolute axis error 0.0090594156 render pixels, using
sample coordinates floor((2*i+1)*extent/6). H-FOV motion candidate 112.5 deg,
projection identical to v0.53 (vertical 39.43 deg); no absolute jitter or
raster proof. No DLSS activation. Keep root quarantine; do not repeat v0.55.
Next investigate final native blit viewport/UV and sampler on original code
or offline capture evidence; exact cause remains unknown. No new test requested.

CI179 validée 5/5. Nouvelle observation read-only final_blit_state, voir
 docs/subresolution-experiment.md; pas de nouvelle capture demandée.


## TXAA stack provenance post-processing

2026-12-04 — CI255 (47264639494) all five jobs success on 6d6f64d, including fixed PE regression and Windows diagnostic stack helper; no actual game stack capture. Extend existing game_preflight --engine-linkage with --txaa-stack-csv: strict 8x24 bounded CSV parser, per-sample identity/order/depth checks, reject mixed process logs, map both FC64 and TXAA return RVAs on SHA-pinned disk images to unwind ranges, flag candidate range containing TxaaResolveDX export, correlate startup event sequences by PID/TID only. No direct call, ABI, frame, chain, or activation attestation. Empty header yields zero samples, no absence claim. Tests for exact mocked linkage, resolve range, thread correlation, process mismatch, malformed CSV. No runtime change. Prior zero FF15/FF25 result archived, not rerun. Next discriminating real evidence is grouped phase-A native startup + TXAA shader stack with unchanged native rendering; no SDK activation, no repeated static campaign. Other phases remain blocked and must be skipped until their prerequisites; actual native selection, raster jitter, ABI, crash classification, menu receiver unresolved. New CI pending.

Phase-A opt-in only: `diagnostic_session.py guided <bin> --confirm-experimental --startup-identity --txaa-provenance` (native TXAA, no root subresolution, no frame trigger, no FPS). Collect `.startup.csv`, `.txaa-stack.csv`, `.guard.log`, `.bridge.log`, `.hooks.log` after normal exit and verified temporary DLL cleanup. If files exist: `game_preflight.py <bin> --engine-linkage --startup-csv <startup.csv> --txaa-stack-csv <txaa-stack.csv>`; omit a missing optional log, record missing explicitly. No repeat `--txaa-callsites`. Do not proceed to DLAA/SR based on this report. Phase-A only once CI and exact-build preflight pass, no other changes.


## Virtual-only section evidence and TXAA coverage

2026-12-04 — CI258 (47266739303) five jobs successful on 8613c48. User FC4-engine-sections.json read directly, 7923 bytes SHA256 dd52ea9232fae943ffadf384cde77643677a3801e2c4deef4aacc62c9622953a. All pins reported matching. Four FC64 return RVAs in section 0, RVA 0x1000, VirtualSize 39724948, SizeOfRawData 0, execute flag true; exception directory 114930784/2857872 bytes (238156 entries) parsed. Unique unwind candidate ranges: TEST 0x185FA3–0x186008, factory1 0x193100–0x193314, factory2/3 0x193348–0x193648, normal Present 0x196AB0–0x196FBD. Metadata only, no code mapping, no mechanism inferred. Archive audit/dunia-engine-sections-2026-12-04.json; contract records scoped virtual-only 4/4 and unwind leads 4/4, file-backed mapping still 0/4. Close direct static instruction scan at these sites; do not repeat or attempt to reconstruct absent code. To discriminate CI255 header-only stack, existing opt-in TXAA trace now emits .txaa-coverage.csv with up to 8 cumulative snapshots on successful selected diagnostic-chain Present (1/30/120/600/1800/3600/7200/14400), existing shader creation/drop and context bind/draw counters, examined/matched binds, checked/mismatched draws, stack attempts, budget and chain changes. No new hooks, no argument or memory dump, no changes to normal rendering, no claim of ownership or actual GPU execution. Missing snapshots do not prove absence; context conflict may stop selected checkpoints. Tests schedule and final inventory; no new game test requested. Next review CI, then distinct grouped evidence only after prerequisites; actual ABI, primary chain, crash recovery, menu and temporal contract still blocked. New CI pending.


## Coverage interpretation and cleanup summary

2026-12-04 — CI259 (47267400553) at inspection 4/5 jobs successful (gate, AVM1, both full adapters), Windows still in progress; do not call green. Re-read actual CI255 hooks.log: ready, render_thread_selected, alternate_present_candidate, present_chain_followed; no logged context_used_by_second_thread, but absence not proof. Fix TXAA coverage checkpoint ordering: after original successful selected diagnostic-chain Present, on selected thread, CPU-only checkpoint before conflict early return; no D3D work after conflict. Stack file failure or module identity change closes stack handle independently, retains coverage for discrimination. Add strict bounded Python coverage parser and scope-only classifier, validates schedule/identity/cumulative counters/budget/match bounds; correlation only, no game activation. Guided startup session now reserves all output paths before install and writes exclusive .session-summary.json after completion/interruption with cleanup status, case-insensitive temporary DLL/receipt absence, provisional/final log inventory, initial process exit not crash classification, optional coverage interpretation. No original profile/path contents in summary. Existing tests extended for coverage malformed rows, correlation, summary and cleanup scope; no new game capture. New CI pending; exact ABI, primary engine ownership, menu and temporal remain unproven. Static FC64 instruction route closed; no repeated scans or proprietary code reconstruction. Need next real discriminating grouped session only after CI and explicit criteria; no activation.

For startup provenance, keep the generated `.session-summary.json` with `.txaa-coverage.csv`, `.txaa-stack.csv`, `.startup.csv` and guard/bridge/hooks logs. The summary is diagnostic metadata, not crash attestation. The optional `--txaa-coverage-csv` flag to game_preflight correlates existing logs without launching the game. No need for another disk scan of virtual-only FC64 instructions.


## CI260 verified — next distinct phase-A evidence

2026-12-04 — CI259 and CI260 now completed 5/5, CI260 (47267795257) on 8777e8c: 41/41 native Windows, gate 11/11 CTest, 209 audit tests (208 passed, 1 skipped), 49 settings tests; both full adapters and AVM1 success. Windows artifact fc4-experimental-diagnostic-v0.55-windows-x64 id 15809833350, 328372 bytes, not expired at inspection. Phase-A diagnostic-only follow-up is now necessary: use this exact CI260 kit, unique fresh absolute output directory, original game offline single-player, native output, no root subresolution, native TXAA explicitly selected, load same save, move camera, close normally, confirm temporary DLL removal. Run diagnostic_session.py guided <bin> --confirm-experimental --startup-identity --txaa-provenance --report <fresh-dir>/capture.json, no manual trigger or FPS/SDK activation. Return archive of all generated metadata including .session-summary.json, .txaa-coverage.csv, .txaa-stack.csv, .startup.csv, .guard.log, .bridge.log, .hooks.log. Distinct evidence sought versus CI255: cumulative creation, examined/matched bind, checked/mismatched draw, stack attempt, budget and conflict counters across selected diagnostic Presents, plus observed cleanup status. Acceptance: valid schedule prefix with at least one checkpoint, classify last checkpoint scope and any missing files; if no matching bind or no checkpoint, do not infer TXAA absent; if stack contains TXAA frames, map candidate ranges only, not ABI or ownership. If cleanup incomplete, stop and recover through explicit uninstall after closure. This test does not establish primary chain or permit Streamline; dependent phases B-F still blocked, no repeat static PE/IAT scans or generic RTX validation, no game files or proprietary code exported. No runtime changes in this documentation-only handoff. Next turn inspect user capture; no speculative further TXAA instrumentation until discriminating evidence or a concrete failure. Crash classification and native menu remain unresolved.


## CI260 actual capture and chain-epoch coverage

2026-12-04 — Actual CI260 capture archive FC4-Provenance-260-20261204-063036.zip (2705 bytes SHA256 7e05e42a0a91157ae99e24a41ec665de0866f50c938625987542d042694f0a3b), seven files inspected and normalized in audit/dunia-provenance-ci260.json. Cleanup complete, temporary DLL/receipt absence reported, final inventory, initial process exit 0 not actual exit classification. Guard/hooks ready. 38 startup events, 13 device IDs, three same-device/window chains, normal Present shared RVA 0x196B8F; all three successful, diagnostic chain1 followed chain3 at seq36. All eight cumulative coverage checkpoints through 14400 successful selected Presents report chain_changes=0; therefore no checkpoint covers recorded follow. 1418 selected-device shader creations, 12 exact TXAA creations from first checkpoint, no registry drops, 122640 examined/selected bindings, 152556 selected draws, zero matching binds, zero checked draws/stack attempts, no observed other-context activity, no budget exhaustion or context conflict. TXAA x2 requested, actual mode/gameplay interval not independently attested. Negative result scoped to pre-follow prefix; stack still header-only. Fix schedule to eight checkpoints per diagnostic chain epoch (max five epochs/40 rows), reset only checkpoint schedule on chain change, preserve cumulative counters and existing stack/bind budgets, explicit chain_present header, legacy parser support, monotonic epoch and schedule validation and uncovered-follow classifier. Tests for follow after exhausted startup schedule, epoch bounds, legacy/current parsing and scoped evidence. No new hooks, no render changes, no new game request now; need separately anchored gameplay evidence and verified primary ownership before activation. Next review CI and design bounded gameplay marker without enabling existing heavyweight observation; no repeat same session or static scan. ABI, actual raster jitter, native receiver and crash classification remain blocked. New CI pending.


## TXAA user-marker scope

2026-12-04 — CI261 (47275178443) completed success on c044b39; CI260 archive rechecked locally, SHA256 and all eight recorded counters match archived prefix. To avoid startup consuming TXAA budgets and to distinguish user-confirmed gameplay from startup, txaa provenance now requires a fresh separate .txaa-gameplay.start marker, created exclusively by guided Enter after loading save (q skips). Ordinary .start remains absent; no FC4SetObservationEnabled, constant readback, SDK activation or new detour. Marker polled at most every 30 successful selected-chain Presents; first row is baseline with zero examined/matched/checked/stack counters, existing global counters retained. Per-chain-epoch checkpoints begin only after marker; header gameplay_chain_present, backward-compatible parser with baseline validation, delta counts, explicit user marker scope and no-post-marker checkpoint; launcher summary records marker requested separately. Pure C++ gate and Python parser/launcher regression added. User marker not independent gameplay, engine ownership or TXAA mode attestation; alt-tab/pause may contribute until game resumes. No new game test before CI. Next capture only after validated artifact, TXAA x2 native, Enter after load, resume camera movement and require at least a second checkpoint; if not, don't infer TXAA absence. Cleanup must be complete. ABI/primary chain/temporal/menu/crash classification remain blocked. No repeated CI255/260 unanchored capture, no static scans. New CI pending.


## CI262 verified — marker-scoped capture ready

2026-12-04 — CI262 (47275800994) on 9db2522 all five jobs completed success; gate 11/11 CTest, 212 audit tests (211 passed, 1 skipped), 49 settings tests, Windows and both full adapters and AVM1 success. Verified diagnostic artifact fc4-experimental-diagnostic-v0.55-windows-x64 id 15812404422, 332630 bytes, not expired. New code gates TXAA binding/stack budget on the separate user gameplay marker, polled at most once per 30 eligible Presents, writes baseline then epoch checkpoints. This is a distinct required capture compared to CI255/260, not another unanchored run. Use exact CI262 kit and fresh output folder, offline solo, same save, native resolution, native TXAA x2, no root subresolution. Run guided with --confirm-experimental --startup-identity --txaa-provenance --report <fresh-dir>/capture.json; confirm temporary DLL installation, load save, return to console and press Enter at 'mark gameplay', return to active game and move camera, then close normally and confirm cleanup. Zip metadata folder, including gameplay marker, coverage, stack, startup and session-summary. No ordinary .start, no SDK or full frame capture. Acceptance: marker requested AND observed, baseline plus at least one later checkpoint with positive examined-bind delta, scope by chain epoch and counters, verify complete cleanup and no context conflict; if missing/invalid, report precise limitation, no absence inference. TXAA x2 selection user-reported, not effective-AA attestation; marker may include pause/alt-tab, not engine proof. If exact TXAA stack appears, map only candidate unwind ranges using existing offline tooling, no ABI inference. Do not repeat static scans or generic RTX validation. No further speculative instrumentation before interpreting new evidence. Primary-chain ownership, temporal SDK contract, native menu and crash classification remain blocked. Documentation only, no new runtime code or CI.


## CI262 actual marker-scoped TXAA stack evidence

2026-12-04 — User CI262 archive FC4-Provenance-262-20261204-064558.zip inspected directly, 3460 bytes SHA256 643eca9795b3362d10f7ac611c1cc6bcf5b9af2ddeb7ea7c7a9def5dbbcca076; all eight file hashes recorded in audit/dunia-provenance-ci262.json. Marker requested/observed, seven checkpoints 1..7200 all epoch1 after diagnostic follow chain3 (seq36); three chains share device/window and normal Present RVA 0x196B8F; 38 startup events, 12 observed device IDs. All records same process, stack/coverage same diagnostic render thread. Baseline 1467 shader creations, 768219 selected binds, 1502120 selected draws; last 1488, 3979490, 12350187; delta 21 creations, 3211271 binds, 10848067 draws. 12 exact TXAA creations, zero registry drops/other-context counters/conflict, 4402 examined bindings, eight matching binds and eight matching direct draw checks, zero mismatches; all eight stack attempts by checkpoint30. Budget stopped at eight stacks, not absence of later TXAA. Eight mode0 stacks, 88 total rows, identical sequence of 11 return PCs (TXAA 15023/0x3AAF, ten FC64); unique ordinals increasing. TXAA module provenance at observed draw now established, public TxaaResolveDX export entry 14368/0x3820 is 655 bytes earlier, distance alone is not function membership. No actual ABI/primary ownership/SDK contract proof; mode0 not sample count, marker not independent game-state proof. Cleanup complete, temporary files and receipt absent reported, initial exit0 not actual crash classification. Add evidence contract scoped checks and regression assertions, no runtime changes. Next necessary offline-only step: use current game_preflight.py --engine-linkage --startup-csv <CI262 startup> --txaa-stack-csv <CI262 stack> --txaa-coverage-csv <CI262 coverage> on exact local pinned binaries; return JSON only. Map eleven new PCs to unwind metadata, compare TXAA range with export, retain virtual-only FC64 distinction; no repeated IAT scan or live game test, no binary export, no activation. Native menu, primary ownership, crash recovery and actual temporal contract remain blocked. CI262 remains last verified runtime; new evidence CI pending.


## CI262 exact resolve range and sampling scope

2026-12-04 — User FC4-txaa-functions-262.json read directly, 99353 bytes SHA256 2ade411cfeaecb73cd026761e95e44d7b7b5b1aec8bdb66fa81173ac18ae9153. All three reported pins match; 8/8 repeated identical stacks map TXAA return 0x3AAF to unique file-backed executable unwind range [0x3820,0x3AE1), 705 bytes, beginning at named export TxaaResolveDX. Ten FC64 return PCs have unique virtual-only unwind leads, no file-backed instructions. Report and archived CI262 ordinals/signatures agree. Strong function membership evidence, not decoded call instruction or actual argument ABI/ownership. Archive normalized metadata audit/dunia-txaa-functions-ci262.json, add cross-source scoped contract checks and regression. Critical limitation: observed mode0 exact DXBC has no declared bindings/constant buffers; cannot treat this draw as temporal color/depth/motion resolve. Existing mode map 0–3 no inputs, 4–7 partial, 8–11 three texture inputs (static temporal candidates, not actual role verification). CI262 all 8 stacks consumed by mode0; change existing opt-in trace budget to reserve 2 resource-free, 2 partial, 4 three-input class samples, total unchanged at 8, existing one-million bind limit retained. Test repeated mode0 cannot exhaust other groups. No new detours, resource readback, argument access, SDK activation or render changes. No further game test requested now; prioritize evidence of actual resource-bearing pass and frame ownership using archived shader/route evidence first; if later distinct capture required, document criteria before requesting. No repeat of static PE/IAT or mode0-only campaigns. Exact ABI, temporal contract, primary chain, native menu and crash classification remain unverified. CI263 last inspected 4/5 successful, AVM1 pending; new CI pending.


## Bounded TXAA view descriptors

2026-12-04 — Reused archived CI220 native FP16 MSAA resolve→compose→BGRA8, v051 route (depth 41, motion 34, FP16 color 10 at 2560x1440; three ordered routes), v053/v055 numerical evidence. These are different sessions from CI262; descriptor or ordinal similarity cannot link resource identity to TXAA. Existing src/txaa_evidence.cpp permits candidate views only, no temporal semantics. Add descriptor-only .txaa-views.csv at already budgeted stack samples (max8, existing 2/2/4 reserved classes) after successful stack serialization, PS SRV0-2 and RTV0 base 2D dimensions/sample count/view format, sample/mode/ordinal/PID/TID and diagnostic chain epoch. No new hooks, no retained textures, no readback, no render mutation. Mode0 bound views may be unused; classifier explicitly resource-free, partial, or three-input equal-extent candidate (expected 2x/4x t0, single-sample t1/t2/RTV0), never proof of resource access/identity/content/last writer/ABI. Strict bounded parser and exact stack identity correlation in session summary, reports missing snapshots; new regression tests. Module identity check now occurs only after stack group quota admission. CI263 last checked 4/5, AVM1 still running; CI264 last checked 4/5, Windows running. Do not repeat CI262 mode0-only or static mapping. Next distinct real capture only after new CI validates; require marker plus reserved resource-bearing modes/descriptor rows (or bounded budget scope showing why unavailable), cleanup and no context conflict. Actual primary chain, resource identity/last-writer, ABI, six SDK temporal rules, menu and crash recovery remain blocked. No activation.
