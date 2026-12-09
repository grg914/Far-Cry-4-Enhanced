# Point de reprise inter-conversations — Far Cry 4 Enhanced

Mis à jour : 2026-12-09. Ce document est le point de reprise court; le registre canonique est `docs/project-state.json`. Les anciennes synthèses et prompts ne déterminent plus les priorités. Les preuves techniques restent dans les documents référencés.

## Dernier état vérifié

- CI750 5/5 verified; CI751 (48386374007) completed 4/5, gate two obsolete source assertions. Pass 68 : correction des deux tests Present, sans changement runtime ; nouvelle CI en attente.

- CI749 5/5 verified; CI750 (48385576075) 5/5 successful, all jobs completed and inspected. Pass 67 : contrôle du témoin pour Present sur périphérique indépendant ; nouvelle CI en attente.

- CI748 completed 4/5 (gate only); CI749 (48384843799) 4/5 successful, remaining jobs pending at inspection. Pass 66 : exclusion des interventions privées pendant Present natif ; nouvelle CI en attente.

- CI747 (48383529012) 5/5 verified. CI748 (48384013658) gate failed on obsolete source assertion; 3 successful, Windows pending at inspection. Pass 65 : correction du test ExecuteCommandList, sans changement runtime ; nouvelle CI en attente.

- CI747 (48383529012) 2/5 successful at inspection, remaining jobs pending. Pass 64 : preuve immédiate des pertes de preuve GPU et abandons raster entre échantillons ; nouvelle CI en attente.

- CI746 (48382439390) 5/5 verified, all jobs completed and inspected. Pass 63 : ordre des preuves et bornes physiques de publication A63/repli ; nouvelle CI en attente.

- CI745 (48378219473) 5/5 verified, all jobs completed and inspected. Pass 62 : témoin des mutations observées pendant Present natif ; nouvelle CI en attente.

- CI743 and CI744 5/5 verified, all jobs completed and inspected. Pass 61 : calcul MRT5 exact sur paires de lanes temporaires, hors ligne uniquement ; nouvelle CI en attente.

- CI743 (48366230124) 4/5 successful at inspection, remaining jobs pending. Passe 60 : propagation des expressions mouvement MRT5 entre lanes, analyse hors ligne uniquement; nouvelle CI en attente.

- CI742 (48365073363) 5/5 successful, all jobs completed and inspected. Passe 59 : témoin synchrone des acquisitions et compositions temporelles, nouvelle CI en attente; aucun essai jeu.

- CI741 (48363099491) 5/5 successful, all jobs completed and inspected. Passe 58 : contrôle de frontière au trampoline de soumission raster synchrone, nouveau CI en attente; aucune preuve jeu.

- CI740 5/5 successful at inspection, all jobs completed; CI739 documentation regression resolved. Passe 57 : protocole indépendant de repli/resize après A63, même build et preuves originales revalidées. Nouvelle CI en attente; aucun essai jeu.

- CI738 verified 5/5; CI739 4/5 successful at inspection, gate failed (test_resume_prompt_consistency: pass55 index heading differed from journal), all jobs completed. Passe 56 : correction de l'index et refus de preuve en cas d'intervention temporelle observée après suspension. Nouvelle CI en attente.

- CI737 5/5 verified; CI738 5/5 successful at inspection, all completed. Pass 55 : preuve séparée du retour ResizeBuffers et de 60 Present sélectionnés après suspension. Nouvelle CI en attente; aucun effet jeu validé.

- CI736 5/5 verified; CI737 5/5 successful at inspection, all completed. Pass 54 : rétention TEST/alternate conditionnée par le témoin de requêtes et la stabilité de la chaîne sélectionnée. Nouvelle CI en attente; aucun effet jeu validé.

- CI736 5/5 vérifiée sur [07fc23f](https://github.com/grg914/Far-Cry-4-Enhanced/commit/07fc23fa97aa06a2297945702a5eca6ca473d956), [run 48352106369](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48352106369). Pass 53 : témoin de génération Begin autour de Present, nouvelle CI en attente; aucun effet jeu validé.

- CI734 5/5 verified; CI735 5/5 successful at inspection, all completed. Pass 52 : preuve de dépendance MAD fusionnée MRT5 hors ligne, nouvelle CI en attente; aucun effet réel validé.

- CI733 5/5 verified; CI734 5/5 successful at inspection, all completed. Dernière base entièrement vérifiée : [0a70fe66](https://github.com/grg914/Far-Cry-4-Enhanced/commit/0a70fe66eef4137cb53e4056813b3ae3890ccdeb), [CI734](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48350214317). Pass 51 : LOD indépendant MRT5, CI nouvelle en attente; aucune exécution locale ou jeu.
- Priorité propriétaire 2026-12-09 : corpus actualisé (déjà reçu, pas de rescan global), blocages shaders ciblés, A60 risques résiduels/non-régression, A61/A62 campagne principale, A63 DLAA réel dans Kyrat, DLC pipeline commun, A64 DLSS 4.5 Quality (résolution interne/bandes/performances), autres fonctionnalités (menu natif, FOV, Reflex, HDR, AF16x, modules), release intégrée et installateur réversible. Les critères et dépendances de sécurité restent obligatoires.

- Code de référence : [7af78e76](https://github.com/grg914/Far-Cry-4-Enhanced/commit/7af78e7651fd78b748e59e925db8c6f1ef980e66), [CI726](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48341110585), 5/5.
- Dernier commit documentaire vérifié : [0658962b](https://github.com/grg914/Far-Cry-4-Enhanced/commit/0658962bcbefbaa5bc8535b7cb3a4c9fef3d90f8), [CI727](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48342285772), 5/5. Consolidation 447061cd: CI728: 5/5 successful at final inspection, all complete; CI727 was fully green.
- A53–A64 : [tableau actuel](pre-dlaa-progress.md). A60 reste partiel au sens empirique; aucun DLAA/DLSS activé, aucune nouvelle validation privée SDK ou jeu.
- Prochaine action : vérifier CI pass 68, cibler la couverture shaders et les blocages A60 concrets, puis qualification base. Exploiter les preuves MRT5 exactes si accessibles. Aucun nouveau scan global ni lancement jeu intermédiaire.

## Dernier résultat propriétaire — corpus

Owner compact summary received and fully inspected (44,213 bytes, SHA-256 6b53f2b054defc736e4c83e819c5f02e02b9d3ff394d9ce2e7a3e05909b71e0b); source 7af78e7651fd78b748e59e925db8c6f1ef980e66, analyzer SHA-256 41e87a57d98b6dc8f252454118318e3def1d03cded43cbe4dc0a59795a82c74e, self-test and boundary checks true, analyzer-source attestation false. 893,242 resources scanned, 98 archives / 2 incomplete. All 34,663 observed unique shaders are in fully scanned shadersobj.fat. 23,286 classified (67.1783%), 11,377 unproven; prior 23,283, +3 hash-dependent vertex camera candidates (water/grass exact identities; aggregate category comparison, no full-corpus per-digest comparison). PS class distribution unchanged: 19,643 invariant, 9,422 unknown, 232 no-color, 18 exact material, 9 exact motion. Structural parity 1,140/7,236 attempts vs prior 1,034 (+106); 1,122 still unclassified (721 MRT4, 401 MRT5), all refusal 6. Strict MRT4 chroma 608, buffer proof 121 (469 material, 18 missing). Mixed motion isolated-current/previous UV/strict chroma/constant ZW all zero; first failures mad 422, lod 112. Exact digest review 13 plain replacement candidates, 5 dither live-binding required, 12 exact still required/unmeasured (3 VS +9 PS motion); none removed. These categories are overlapping diagnostics, not admissions or live coverage.

Archive evidence: patch_chn.fat flat v9, 1,820/1,827 resources; 7 refusals share a broad size/bounds label. Only one entry is reported larger than 128 MiB, raw 412,304,188 bytes in DAT, above current 256 MiB limit. Reader also labels zero length and invalid decoded length as oversized, and diagnostic computes decoded size differently for raw entries; cannot attribute all seven to large size or claim 512 MiB will recover all. fcc_main.fat FAT2 v9, 55 subarchives, 128,219 subentries, header declares 118,852 entries; 4,941,672-byte FAT, 9,875,839,728-byte DAT, flat layout unsupported. Do not guess nested layout. Installed DLC, precedence, runtime pairs, raster admission and activation all unverified. No full rescan; if archive work is required, target only the remaining archives with a verified layout and distinct entry reasons. For further per-shader analysis use existing full local JSON (not yet supplied), not another scan. STATUS-02 numeric scope corrected in pass 48; A63 handoff implemented in pass 49; next actual runtime-weighted blockers/remaining A60 risks. No new shader admission, private SDK/game test or measured performance.

## Dernier audit de maturité

[Audit transversal du dépôt (2026-12-09)](repository-status-audit-2026-12-09.md) : 486 fichiers, 36 clés de réglages, zéro option native disponible, aucune validation DLAA/DLSS réelle. STATUS-02 : périmètre numérique corrigé (CI en attente), sept scènes 3D de base, aucun DLC; handoff A63 implémenté pass 49, CI en attente; acceptation réelle et resize/repli restent requis. A04/A15 restent partiels; pass 50 renforce le verdict de requêtes observées avant/après Present (CI en attente). Résumé compact reçu et analysé; pas de nouveau lancement jeu. CI ne suffit pas à clôturer A60.

## Découvertes et décisions à conserver

| ID stable | Constat / preuve acquise | Limite / condition de réouverture |
|---|---|---|
| CORPUS-20261208 | Ancien 34 663 shaders, 3 947 classés; nouveau 23 283/34 663 (67,17 %), 19 336 PS reclassés; 96/98 archives. Pass 26.9–32 du journal d'audit. | Classification statique, pas couverture runtime. Comparer le prochain corpus, pas refaire l'ancien scan. |
| FAT-A56 | patch_chn : sept exclusions de taille; fcc_main : format non supporté. Limites 256/512 MiB et diagnostics ajoutés. | Résumé reçu : 7 refus agrégés et FAT hiérarchique à 55 sous-archives. Ne pas refaire le scan global ni inventer le format. |
| CAMERA-A48-A54 | Exceptions eau/herbe reflétées dans l'analyseur; patch caméra 960 octets, seules words 176–183 et 212–213 autorisées, PS split 212–213. | Pas de preuve GPU ni nouvelle paire caméra réelle; ne pas redévelopper les contrôles déjà testés. |
| MRT-A49-A59 | LOD indépendant, contrôle conditionnel, sélecteur chroma strict, buffers MRT4, admission privée plain MRT4; dither et MRT5 diagnostics; aucune exception SHA retirée. | Dither : ressources live; MRT5 : producteurs/semantique mouvement; aucun élargissement sans preuve. |
| RUNTIME-A60 | Pass 01–46 : ownership, queries, repli, prédication, historique, resize, COM, copies, registres, VRAM, chronométrage. | CI ≠ validation jeu, les risques résiduels A04/A15 et autres limites du journal restent ouverts selon leur portée. |
| VRAM-P36-P38 | Plan logique 20 octets/pixel d'entrée + 8 sortie au natif; qualification seule évite 221,48 Mio de textures 4K et l'initialisation NGX. | Gain calculé, pas résidence ni FPS mesurés. |
| PERF-P39-P42 | Identités COM groupées, registre PS consulté une fois, timings 1/128 callbacks; macro Windows max corrigée CI722. | Pas de preuve de gain CPU/GPU global. |
| GATES-A61-A62 | 7 scènes 3D de base chacune, 594/600 et 99% cumulés, puis 600+600; reprise uniquement après pause réussie, preuves strictes. | 0/7 chacune; menus/cinématiques à A63, DLC ensuite. Aucun contournement, aucune preuve de raster GPU ou de DLAA. |
| OWNER-CMAKE | PSSecurityException puis cmake introuvable; chemin standard essayé sans succès. Détection via vswhere proposée; exact chemin pas confirmé. | Ne pas redemander le même préambule : toujours fournir bypass session, PATH dynamique, cmake --version. |
| CORPUS-P46 | Mode CMake FC4_CORPUS_ONLY, compilation et autotest CI726 verts; pas besoin de MinHook ou SDK. | Scan réalisé, résumé détaillé reçu et analysé. |
| CI-REGRESSIONS | CI711 dither fixture corrigée CI712; CI715 snapshot annulé corrigé CI716; CI721 macro max corrigée CI722. | Ne pas refaire les corrections ni relancer une CI historique sans régression. |
| RELEASE-A63-A64 | DLAA natif stable campagne principale, ensuite DLC, puis DLSS 4.5 Quality après preuve indépendante de résolution. | Bloqués, jamais de promotion sur base de CI ou corpus seul. |

Les 22 campagnes clôturées avec portée et fichiers de preuve restent dans `closed_campaigns` du registre canonique. Ne pas les répéter; leur portée n'est pas une preuve de fonctionnalités supplémentaires.

## Index des passes déjà réalisées

Le détail (constat, correction, limites, CI de référence) est dans [le journal d'audit](pre-dlaa-project-audit-2026-12-08.md). Pass 01 : voir ouverture du journal. Pour chaque nouvelle pass ajouter son titre ici et une entrée détaillée au journal, plutôt que recréer un diagnostic.

- Pass 02 — owner-only Present reads and upload mirror cost
- Pass 03 — opaque command lists and route lifetime
- Pass 04 — failed start ownership and rollback
- Pass 05 — remaining startup paths and diagnostic COM retention
- Pass 06 — terminal DXGI failure and resize interval
- Pass 07 — cached scratch state device affinity
- Pass 08 — predicated resolve and query isolation
- Pass 09 — hidden UAV counters, active query witness and SDK exclusion
- Pass 10 — exception-safe teardown and temporal discontinuities
- Pass 11 — compute shader registry lookup
- Pass 12 — creation-local DXBC reflection reuse
- Pass 13 — creation-local reflection across raster and tessellation stages
- Pass 14 — paged geometry metadata storage
- Pass 15 — paged camera and vertex identity registries
- Pass 16 — texture allocation, copy traffic and canonical resource sets
- Pass 17 — nonblocking readback and predication integrity
- Pass 18 — distribution security and diagnostic installer hardening
- Pass 19 — CPU storage and pixel identity lookup
- Pass 20 — COM ownership and terminal diagnostic staging
- Pass 21 — local D3D11 state-query consolidation
- Pass 22 — registry mutex critical-section reduction
- Pass 23 — native upload hook routing
- Pass 24 — same-frame temporal matrix reuse
- Pass 25 — failed geometry interval and publication evidence
- Pass 25.2 — observed asynchronous query exclusion (A15 partial)
- Pass 25.3 — sticky selected raster refusal (A04 partial)
- Pass 25.4 — prevalidated raster admission (A04 partial)
- Pass 25.5 — scoped jitter substitution reentrancy (A37)
- Pass 25.6 — structural color-writer stage requirements (A38)
- Pass 26.1 — correct A38 regression before functional qualification
- Pass 26.2 — qualification progress integrity (A40)
- Pass 26.3 — raw progress integrity and exact water-pair metadata (A41)
- Pass 26.4 — offline original camera pair discriminator (A42)
- Pass 26.5 — staged base-only private qualification (A43)
- Pass 26.6 — sticky abort after actual functional raster submission (A44)
- Pass 26.7 — opaque deferred query proof and A44 source fixture repair (A45)
- Pass 26.8 — observable qualification blockers (A46)
- Pass 26.9 — review of Claude's corpus critique (A47)
- Pass 27.0 — align offline exact vertex camera evidence (A48)
- Pass 27.1 — parity refusal triage and independent LOD (A49)
- Pass 27.2 — independent conditional control flow (A50)
- Pass 27.3 — strict MRT4 chroma selector evidence (A51)
- Pass 27.4 — joined MRT4 buffer reflection evidence (A52)
- Pass 27.5 — private plain MRT4 admission (A53)
- Pass 28 — live CPU upload bitwise invariance (A54)
- Pass 29 — runtime-weighted refusal prioritization (A55)
- Pass 30 — A56 archive recovery evidence
- Pass 31 — A57/A58 strict dither and mixed-motion diagnostic
- Pass 32 — A59 exception review and A60 targeted audit
- Pass 33 — A61/A62 bounded grouped qualification harness
- Pass 34 — A60/A61/A62 qualification integrity
- Pass 35 — A60 temporal provenance and publication invalidation
- Pass 36 — A60 texture accounting and callback regression
- Pass 37 — A60 DXGI extended resize protection
- Pass 38 — qualification-only allocation removal
- Pass 39 — A60 copy identity and reusable upload evidence
- Pass 40 — A60 immutable pixel metadata hot-path lookup
- Pass 41 — bounded CPU callback timing
- Pass 42 — A60 Windows non-regression and timing report consistency
- Pass 43 — reproducible corpus collection and identity checks
- Pass 44 — resumable A61/A62 qualification, not failed-scene bypass
- Pass 45 — strict qualification marker evidence
- Pass 46 — standalone owner corpus build
- Pass 47 — owner corpus evidence and targeted next blockers
- Pass 48 — base-first numeric qualification scope (STATUS-02)
- Pass 49 — same-build A63 handoff from completed base qualification
- Pass 50 — final observed query isolation at Present (A04/A15 partial)
- Pass 51 — independent LOD in offline mixed-motion MRT5 proof (A58 partial)
- Pass 52 — exact fused MAD current-motion dependency proof (A58 partial)
- Pass 53 — observed Begin epoch across final Present (A04/A15 partial)
- Pass 54 — nonlogical Present retention requires final query witness (A04/A15 partial)
- Pass 55 — actual resize return and selected Present recovery witness (A60 partial)
- Pass 56 — resize witness intervention refusal and CI739 index correction (A60 partial)
- Pass 57 — independent same-build resize fallback acceptance (A60 partial)
- Pass 58 — synchronous raster admission witness (A04/A15 partial)
- Pass 59 — temporal acquisition and composition call witness (A04/A15 partial)
- Pass 60 — lane-aware offline MRT5 motion expression transport (A58 partial)
- Pass 61 — ordered temporary lane pairs for offline MRT5 arithmetic (A58 partial)
- Pass 62 — observed context mutation across original Present (A04/A15 partial)
- Pass 63 — ordered and physically bounded base publication evidence (A60 partial)
- Pass 64 — immediate sticky fault evidence beyond progress samples (A60 partial)
- Pass 65 — repair opaque command-list regression fixture (A60 partial)
- Pass 66 — suppress private rendering during original Present (A04/A15 partial)
- Pass 67 — independent-device Present retention uses scoped witness (A04/A15 partial)
- Pass 68 — repair Present witness source fixtures (A60 partial)

## Pass 51 — constat et limite

CI733 5/5 verified; CI734 5/5 successful at inspection, all completed. A58 targeted MRT5: 112 first mixed-motion LOD refusals in owner compact summary, 422 MAD; the ordinary independent LOD proof explicitly excluded mixedMotion despite common checks for position, offset and tracked previous clip/current UV. Remove only that mode exclusion; keep declared float Texture2D/default sampler, scalar temporary destination, plain independent coordinates, no control flow or output writes. Previous clip exclusion is established only in the separate previous-register proof; current-only mode is not a previous-producer proof. New portable fixtures exercise independent LOD before/after motion, current-only and combined strict chroma, plus raw position, previous clip, offset, tagged current/previous UV, overwritten proof lane, wrong/dynamic resource, sampler and destination refusals. The modified mixed path is used by offline_shader_corpus.cpp; no shader admission, exact digest removal, GPU work or runtime activation. No actual corpus replay or count improvement claimed: full per-digest JSON is not accessible in this session; no repeat global scan requested. No local checkout (network unavailable); new tests not executed locally. Public CI for new commit pending; A04/A15, private SDK and game remain open. Next discriminate MAD/LOD using original existing per-digest evidence and resolve remaining A60 risks.

## Pass 52 — constat et limite

CI734 5/5 verified; CI735 5/5 successful at inspection, all completed. Pass 52 (A58): 422 first mixed-motion MAD refusals in owner compact summary, but no operands in that summary. Project file search found the older 20261208-080058 full corpus, not the current full per-digest report or original assembly. Do not assert the cause or a recovered count. Add only a mathematically defined offline MAD alternative for previous UV minus compensated current pixel times the exact cb0[52].zw reciprocal extent. Require negative tagged current XY (after exact cb0[53] subtraction), positive exact reciprocal, plain previous term, separately proven previous UV in strict mode, exactly one normalization and final motion term, and the existing output/taint rules. MAD versus separate MUL/ADD can differ in rounding and zero sentinel; no numerical equivalence or producer/target proof. Synthetic fixtures cover direct/commuted/temporary form, current-only versus full previous/chroma proof, sign/swizzle/buffer/prior/output/overwrite and duplicate normalization refusals. No general arithmetic relaxation, runtime admission, SHA removal, GPU work, private SDK or game test. Local git DNS failed; new tests added but not executed locally. No global rescan or owner launch. A58 remains partial; next prioritize actual per-digest evidence when available and A04/A15 residual safety/acceptance.

## Pass 53 — constat et limite

CI736 (48352106369) 5/5 completed, all jobs inspected; baseline 07fc23fa97aa06a2297945702a5eca6ca473d956. Pass 53 A04/A15: both Present endpoint query checks could miss an entire observed paired Begin/End within origPresent. Add a saturating uint64 Begin epoch to the existing mutex-protected observer (atomic snapshot, no wrap), reset only during existing quiescent teardown; require clear and unchanged epoch after original Present. Retain earlier clear check, native HRESULT, logical boundary selection, all query loss bits and existing publication/warmup/coverage/SR history gates. End-only EVENT/TIMESTAMP without an active interval does not advance the epoch. WARP fixture drives a real occlusion Begin/End, tests endpoint-clear/old-witness refusal, fresh-witness acceptance, issued-raster abort, end-only EVENT, opaque loss and reset; source wiring regression updated. No new hook, COM ownership change, GPU command, query, wait or allocation in production. Two additional atomic reads per observed owner Present and bounded epoch update on Begin, no measured performance. This does not establish an unsafe query actually occurred in FC4, nor detect a transient pair wholly outside the sampled call, pre-install/deferred/internal/foreign-context queries, or concurrent submission; existing serialized contract required. Nonlogical TEST/alternate preservation unchanged. Previously issued shifted draws remain irreversible, A04/A15 partial; A60 not closed. No local tests executed, private SDK/game unavailable. New public CI pending. Next audit selected-chain nonlogical Present/resize fallback and remaining prequalification gates, then authorized base-first qualification; no global rescan or diagnostic launch.

## Pass 54 — constat et limite

CI736 5/5 verified; CI737 5/5 successful at inspection, all completed. Baseline 666030cb2d162f50d347a47355e75538b4264ab2. Pass 54 A04/A15: prior pass added observed Begin epoch but same-device alternate Present and selected viewport TEST still ignored the failed query witness; alternate also retained on S_OK despite changed post-call selected-chain/conflict/resize state. Share one retention predicate: exact S_OK, candidate, stable selected chain and post-call safety, both query witnesses. Capture selected identity before original call, preserve original HRESULT and positive prior alternate identity for device-loss handling. Only report alternate_ignored if actually preserved. On refusal use existing conservative interrupted-boundary/expireInputs path (not a successful logical frame); independent-device path unchanged. WARP truth table 16 Boolean combinations x 6 HRESULT values and Python wiring regression. No new GPU calls, waits, hooks, COM retention or allocation; existing serialized owner contract still required. Not evidence FC4 actually invokes these problematic paths. Does not undo issued raster, attest pre-hook/deferred/internal queries or provide resize/recovery game acceptance; A04/A15/A60 remain open. New tests not executed locally, private SDK/game unavailable. New public CI pending. Next audit real qualification harness fallback/resize acceptance and remaining A60 blockers without repeating historical runs or global corpus scan.

## Pass 55 — constat et limite

CI737 5/5 verified; CI738 5/5 successful at inspection, all completed. Baseline 796e83f8586ee82097d161cd6f21f46e220a7d14. Pass 55 A60: resize suspension marker alone did not distinguish successful native ResizeBuffers/ResizeBuffers1 from a failed call. Preserve original HRESULT and pre-call permanent suspension; record first actual return in separate bounded trial.ngx-resize.log, then only after exact S_OK on the same selected render owner, observe 60 successful selected ordinary Presents with suspension still latched, active route and no context conflict. A failed selected Present resets the streak; other-chain/TEST calls do not count. Foreign-thread transition records HRESULT but cannot arm the owner witness. No extra GPU commands, new hooks, COM ownership, allocation or wait. Portable witness fixtures, Python strict ordered PID/TID correlation with the original suspension marker, malformed/torn/missing/foreign/failed-return cases and source-order regression added. This is observational evidence only: no proof of actual new extent, image quality, post-resize absence of all extra work, exact pixel fallback, subsequent resize outcomes, final tail, concurrent callbacks or complete teardown. First transition only, not automatic rearm. Existing A61/A62/A63 rejection of suspension unchanged; no new owner launch, no repeat numeric campaigns. Independent fallback acceptance remains open; next define separate same-build acceptance with positive real resize and no post-suspension temporal work, then close remaining offline blockers. Local tests not run; private SDK/game unavailable; new CI pending.

## Pass 56 — constat et limite

CI738 verified 5/5; CI739 4/5 successful at inspection, gate failed (test_resume_prompt_consistency: pass55 index heading differed from journal), all jobs completed. Baseline 4a2a2c943fa875e81631859cfcd61d6a8aa3fc24. Correct the exact handoff index heading to match the existing journal; do not relax the consistency test. New resize evidence: observe eight existing temporal intervention entrypoints (depth route, two liveDraw sites, SR replacement, two preflight and two submission callbacks), latch refusal on any observed attempt after permanent resize suspension and emit separate one-shot native_resize_temporal_attempt_after_suspend marker. Diagnostic only, does not change callback semantics. The portable witness cannot rearm after observed activity; owner-only recovery cannot arm from insideDraw/overlayInternal, and a Present already entered before the resize returns is not counted. Reject any present or unreadable resize log in A61/A62/A63 regardless of missing main suspension marker. Strict resize parser refuses activity before or after positive marker, null/malformed logs. Portable and Python regression fixtures added; original native HRESULT, existing suspension and qualification thresholds unchanged. Eight extra latch checks at observed temporal entrypoints and one owner witness read at Present, no measured cost; no new GPU work, waits or hooks. Scope is these observed entry attempts, not all GPU commands or SDK-internal activity, not proof of zero in-flight work or native pixels, actual changed extent, concurrent callbacks, unsampled final tail or clean teardown. A60 remains open; no owner launch or scan. Local tests not executed. Private SDK/game evidence absent. New CI pending; next independent same-build fallback acceptance and remaining offline blockers.

## Pass 57 — constat et limite

CI740 5/5 successful at inspection, all jobs completed; CI739 documentation regression resolved. Baseline 298ae8b9e394403d25a9d35a4982f46822fedad5. Add explicit --base-resize-from mode after completed base A63. Re-read original complete A61/A62 and A63 local reports, exact source/build/runtime hashes and installation binding, ordered nonduplicate session identities, visual confirmations and numerical gates; refuse incomplete or changed evidence before launch/installation. Require unchanged conditions and one independent base projection functional session, not a repeated numeric campaign or an automatic launch. In this session require actual projection submission, compose and joined Present markers in write order before the unique selected resize suspension, exact S_OK native resize return and 60 selected Presents on same PID/TID, nonzero sampled jitter/compose/join, clean exit, rollback, crash check, no observed query/raster abort or invalid camera evidence, and absence of observed post-suspension temporal attempt. Keep normal A63 no-resize and latest 600 joined Present gate; independent resize gate does not repeat the 600-frame requirement, since A63 is revalidated. Explicit owner confirmations of pre-resize stability, actual extent change once, stable recovered native gameplay/HUD and normal exit; new report never promotes game_verified/deployable/activation_allowed or native pixel equivalence. Python regressions include ordered/correlated recovery, failed HRESULT, activity, missing/contradictory evidence, changed A63 report and no launch on refusal. No runtime changes, new hook, allocation or GPU work. Actual extent, native pixel equivalence, internal/in-flight GPU work, final unsampled tail, hardware stability/performance and teardown remain unverified; owner visual claims not cryptographic evidence. No local tests or game launch. Independent acceptance protocol implemented, actual pass pending. Next verify CI and resolve remaining A60 offline blockers; no global corpus rescan or intermediate owner diagnostic.

## Pass 58 — constat et limite

CI741 (48363099491) 5/5 successful, all jobs completed and inspected. Baseline 304227f930184e419f44f56457974b00b8a1e99d. Private projection/viewport query exclusion formerly ran before shader/binding preparation and synchronous geometry callback; an observed Begin/End or loss of lifecycle/interval proof could occur before the actual original draw trampoline. Capture the existing Begin epoch at the early selected-raster gate (keep noninjecting coverage-only query exception), require stable owner, active/ready geometry, selected chain, interval, no fault/rejection/conflict/resize and unchanged clear query witness. Recheck immediately before and after preflight; guard the actual submission before callback, at the void trampoline, and after callback return. The optional stack-local admission predicate leaves public callbacks unchanged when absent. A blocked trampoline does not issue the shifted draw; forward the original once after synchronous binding restoration, distinguish attempted versus issued versus contract fault, reject the interval and cancel pending temporal acquisition. If already issued, never repeat; record issued raster in existing warmup, refuse coverage commit on lost proof. WARP fixture exercises allowed, refused before callback, refused before draw, lost proof after draw, duplicate submission and exactly-once native fallback; source-order regression added. No new GPU commands, hook, retained COM identity, allocation or wait; bounded additional atomic/owner/interval checks and indirect predicate calls per selected private raster callback, no measured overhead. Callback must honor synchronous restoration and existing serialized owner contract. No rollback of issued draw, no proof of pre-install/deferred/hidden queries, arbitrary concurrent or reentrant lifecycle mutation, actual FC4 query occurrence, or native pixel equivalence. A04/A15 partial and A60 remains open. No local tests, private SDK/game execution or global scan. New public CI pending. Next verify CI and prioritize remaining concrete raster/temporal blockers and exact MRT5 evidence; no owner diagnostic launch.

## Pass 59 — constat et limite

CI742 (48365073363) 5/5 successful, all jobs completed and inspected. Baseline 92f0c70202337614b618b313d756c9f151b18114. Private temporal direct draw previously reused querySafe after resource inspection; depth route and SR replacement likewise lacked a generation witness across the observed call. Add stack-local PrivateTemporalCall bound to the existing serialized owner, selected chain, geometry interval, active route, no conflict/resize and clear unchanged observed Begin epoch. Sticky portable witness refuses renewal within the same call. Check before and after actual depth acquisition, both liveDraw paths and SR replacement; preserve initial unrelated native nonwriter behavior, native observation, noninjecting coverage-only depth exception and public nonprivate semantics. On lost witness reject geometry, cancel live route/history and pending private SR, clear evaluation and compose clock; preserve the issued composition fact and original suppression return to avoid a duplicate draw. Already submitted GPU output cannot be undone. Portable eight truth sequences and source-order regressions added; no new GPU commands, hooks, waits, allocations or COM references; additional bounded atomic reads and branch checks, cost unmeasured. Scope is observed call boundaries only, not internal SDK or unhooked/deferred/preexisting queries, all concurrency, or actual engine behavior; no claim of complete raster rollback or game functionality. A04/A15/A60 open, no shader admission or corpus reclassification. New tests not executed locally, private SDK/game unavailable; new CI pending. Next prioritize exact remaining raster and MRT5 discriminators, then base qualification; no repeat global scan or diagnostic launch.

## Pass 60 — constat et limite

CI743 (48366230124) 4/5 successful at inspection, remaining jobs pending. Baseline 63455af4cc52b9b25f02ecd1437cfcebd724d3e3. The compact owner corpus reports 401 unclassified MRT5 structural parity candidates and 422 MAD / 112 LOD first mixed-motion failures, but not their operands; neither the current full report nor original disassembly was available in prior inspection. Do not assert this change fixes a specific archived digest or increases counts. Existing strict previous-UV proof only accepted RCP into temporary X, although an exact scalar reciprocal of reflected previous clip W can be allocated in any lane. Use the actual destination-lane source swizzle, require one temporary destination lane, exact previous input Z and no modifier. Also allow exact temporary-to-temporary MOV of motion dependency tags 9–21 in mixed mode only; each written lane must select an existing tagged source, preserve its semantic identity and handle in-place permutations from pre-write tags. No plain parity/noise relaxation, raw input/offset copy, untracked lanes, sign/absolute modification or writes into other targets. Existing motion normalization/term/write counts, axes, constant ZW, strict chroma selector and reflection checks retained. Synthetic fixtures cover four reciprocal placements, source lane choice, moved current and previous expressions, in-place swap roundtrip, fused MAD transport, wrong component/sign/swizzle, unknown lane, color escape, overwrites and multi-lane reciprocal refusals. Offline classification only; no shader digest removed, no runtime admission, new hook, GPU work, or measured coverage improvement. Previous producer, actual offsets/RTV identity, dither/water and MRT5 corpus replay remain unverified. New tests not executed locally, private SDK/game unavailable; new CI pending. Next verify CI; target remaining exact dataflow/producer blockers or existing per-digest evidence without global rescan or owner diagnostic launch.

## Pass 61 — constat et limite

CI743 (48366230124) and CI744 (48367020606) verified 5/5 each; all jobs completed and inspected. Baseline 41d69973d87ab7a141f03da7694a0dfed647f653. Pass 60 transported exact tags but still required XY destinations for vector motion arithmetic. In the offline mixed proof, permit exactly two ordered destination lanes in a temporary, index source swizzles and literal scale/bias by those actual lanes, and write exact X/Y semantic tags to them. Target4 motion arithmetic remains XY only; packed XYZW MOV and constant ZW checks unchanged. Existing sign, axis, exact CB0[52]/[53], previous clip W, counts, chroma, and all unrelated parity/noise/control-flow checks remain. Synthetic fixtures cover all six lane pairs, previous DIV and RCP/MUL, fused and split UV, current normalization, fused motion, strict chroma, incorrect input/extent swizzle, incorrect scale, overwritten lane and wrong output. No claim any archived digest matches; current full operands/replay unavailable. No admission, SHA removal, runtime change, GPU commands, private SDK or game execution. Local git DNS failed; new fixtures not executed locally. New public CI pending. Next use existing exact per-digest evidence if accessible; otherwise prioritize remaining concrete A60 safety/acceptance blockers, no global rescan or owner diagnostic launch.

## Pass 62 — constat et limite

CI745 (48378219473) 5/5 successful, all jobs completed and inspected. Baseline 06687ca6e8c4ac79e1bd6e0dac6cb1f3fb8a9c62. Pre-Present coverage/depth flags could become stale if the original Present reenters an observed selected-context draw, dispatch or resource-altering API, while endpoint queries remain clear. Install a stack-local sticky witness via a thread-local nonowning pointer only during the selected render owner's original Present in the private native-upload route. Clear pointer immediately after return; nested legacy Present forwards without renewing it. Latch refusal at observed direct/opaque draw, direct/indirect dispatch and existing native-write owner checks (Map/Unmap, updates, copies, clears, discard, resolve, ExecuteCommandList); Begin/End remain under existing query-epoch proof, including end-only events. Exclude internal overlay calls and other contexts. Combine witness with the final query check for ordinary geometry publication/history/warmup, coverage qualification, SR confirmation and nonlogical alternate/TEST retention. Native HRESULT, resize witness and fallback paths unchanged. Portable regression tests all four mutation/query combinations, irreversible abort after issued raster, fresh-call independence; Python source wiring checks scope and all consumers. Conservative: even a read-only Map or empty draw in the observed interval may refuse. No new hooks, allocations, COM references, GPU commands or waits; additional thread-local check in observed entrypoints, performance not measured. No proof FC4 actually reenters Present, no coverage of unhooked commands, internal overlay/SDK activity, foreign concurrency or already issued raster rollback. No local test execution, private SDK or gameplay test; new public CI pending. A60 remains open. Next verify CI, target concrete remaining A60 acceptance blockers; no repeat global scan or owner diagnostic launch.

## Pass 63 — constat et limite

CI746 (48382439390) 5/5 successful, all jobs completed and inspected. Baseline 6a6e0c856c782aaf933dd327ee8829aac7111bdb. The normal A63 gate checked marker identity but not write order, unlike independent resize acceptance. Both now require actual geometry submission, composition and joined Present in that order, after existing unique same-PID/TID marker and SDK start checks. Both re-read cumulative progress and refuse any retained sample where joined images exceed Presents, successful compositions or jitter submissions, or any adjacent retained-sample delta where joined images exceed elapsed Presents. A valid later 600-frame streak cannot rehabilitate contradictory earlier retained evidence. Preserve physical ring ordering, permitted gaps, normal A63 latest 600-window threshold, resize ordering and nonzero requirements, all prior rollback/identity/crash/query gates. Historical grouped runner unchanged. Regression covers reversed/duplicate witnesses, all three impossible totals, impossible delta despite valid later window, valid ring reorder/gap, and resize jitter contradiction. No new runtime hook, SDK/GPU work, activation or hardware test. Not authentication, no proof of unsampled tail, complete GPU raster equivalence or actual gameplay; A60 remains open. New tests not executed locally; new public CI pending. Next verify CI, focus on remaining concrete qualification/safety blockers, no repeat global scan or owner diagnostic launch.

## Pass 64 — constat et limite

CI747 (48383529012) 2/5 successful at inspection, remaining three jobs in progress; latest fully verified CI746 (48382439390) 5/5. Baseline e035b59a72358b4bb179cf428b214b3b1aaebd29. A61/A62/A63 and independent resize acceptance previously inspected sticky query-loss and raster-abort counters only at periodic Present snapshots. Loss after the last snapshot could escape acceptance. Emit a separate bounded process-lifetime fault log immediately after observed Begin/End/opaque command-list tracking reports a nonzero loss mask, including before private geometry attachment, and at the existing first functional shifted-raster-abort transition. Reuse StartupTrace with two event IDs, thread-safe existing implementation and no lock held across nativeCalls or observer mutex. Any present or invalid fault log (including empty/torn/oversize) refuses shared qualification blockers; preserve strict collection, historical sampled counters and jitter-only abort marker. No new GPU commands, hooks, COM retention, periodic samples or per-draw I/O; query observations add one atomic read and first fault may do synchronous bounded disk I/O. Tests cover healthy prior sample followed by fault, empty/torn/unreadable/oversize collection, source ordering. This is negative evidence only: failed file creation/write, unobserved GPU operations, unclassified shutdown and unsampled nonsticky faults remain unproven. No local test execution, private SDK or game; new public CI pending. A60 remains open. Next verify CI747 and new CI; address remaining concrete risks or assemble same-build qualification once prerequisites met, no rescan or intermediate owner launch.

## Pass 65 — constat et limite

CI747 (48383529012) verified 5/5, all jobs completed. CI748 (48384013658) at inspection 3 successful, gate failed, Windows pending. Downloaded actual gate log: audit suite ran 370 tests, one failure, two skipped; test_opaque_command_list_invalidates_without_fake_present line 1040 asserted the obsolete unbraced guard after pass64 added immediate fault logging. Production guard, ordering, invalidation and original command forwarding remain intact. Update the fixture to require the exact guarded block including noteObservedQueryLoss and explicitly require fault observation before origExecute; preserve all original no-fake-Present, cancellation and owner conditions. No production runtime or acceptance threshold change. Register CI regression; do not count pass64 as fully verified until corrected exact commit passes. No local test execution, SDK or gameplay test. New CI pending. Next verify full CI748 outcome and corrected CI before progressing A60; no rescan or intermediate launch.

## Pass 66 — constat et limite

CI748 (48384013658) completed 4/5, only obsolete gate assertion failed; CI749 (48384843799) 4/5 successful, remaining jobs pending at inspection. Gate regression resolved in pass65. Baseline 0fe86faac5504f2b720cb6a494a9a32f36376e61. Pass62 detects observed selected-context mutation during original Present but the private direct draw and dispatch callbacks could still attempt temporal intervention while the stack-local mutation witness was installed. Block private geometry admission (including viewport through shared caller), native temporal Draw, native depth acquisition/learning/seal and spatial replacement at their entry gates while the witness pointer is nonnull. Add the same check to private raster and temporal witnesses. Original native calls, draw/write observation, final sticky refusal, query tracking, ownership and fallback remain unchanged. The pointer is render-thread-local and already scoped to the existing private native-upload Present; public nonprivate routes unchanged. No new hook, COM lifetime, GPU command or wait. Source wiring regression checks entry ordering, observation and native forwarding. This is not proof that FC4 reenters Present, nor isolation of other threads, opaque SDK operations, or rollback of issued raster. No local test execution, SDK or gameplay test; new CI pending. A60 remains open. Next verify exact CI; use existing shader evidence where discriminating, no global rescan or intermediate owner launch.

## Pass 67 — constat et limite

CI749 (48384843799) verified 5/5, all jobs completed; CI750 (48385576075) 5/5 successful, all jobs completed and inspected. Baseline a759ca9a965927bae835ffcb26f8d070fbd172b8. The pass62/66 scoped mutation witness applied to any original Present on the private render owner, but ignoreBoundary unconditionally preserved a positively different-device swap chain. If that original call reenters the selected context, the observed mutation or lost query proof can invalidate the selected interval despite device mismatch. Require stable selected identity, pre-call clear query proof and final sticky mutation/query witness for independent retention only in the existing scoped private owner route; otherwise expire inputs and follow existing interrupted-boundary disarm/abort behavior. No new logical Present or resize success, native HRESULT/forwarding, device-loss classification and foreign/public independent retention unchanged. Conservative refusal possible with an already active query. Portable regression exhausts 32 predicate combinations and tests interrupted native-only versus already-issued raster; source wiring checks shared witness and expiry. Reviewed fixed 4096 pixel identity cap versus corpus count: no evidence available proving actual runtime saturation; do not expand COM retention or claim this is the observed blocker. No new hooks, allocation, GPU commands, waits or measured performance change. No proof of actual reentrant FC4 path, unobserved operations or rollback of issued raster. No local test execution, SDK or gameplay; new public CI pending. A60 remains open. Next verify CI; use discriminating existing shader evidence, no rescan or intermediate owner launch.

## Pass 68 — constat et limite

CI751 (48386374007) completed 4/5, Windows, both full-adapter jobs and AVM1 successful; gate failed. Actual downloaded gate log: 371 tests, one failure and one error, two skipped. test_explicit_dlaa_and_sr_share_isolated_camera_and_result line 960 still expected the old inline owner guard; test_nonlogical_present_preservation_requires_final_query_witness line 1185 still searched for the old alternate-only prefix. Update both assertions to require the exact new scoped owner predicate, witness installation, original Present and epoch proof, and full independent/alternate/TEST expiry before publication. Checked both corrected source literals and ordering directly against pinned native_hooks.cpp before commit; this is not execution of the Python suite. Keep all other assertions and the portable truth-table regression intact. No runtime changes, no lower thresholds. Register both actual regressions; avoid duplicate stale source assertions on subsequent changes. Last fully verified baseline CI750 (48385576075), a759ca9a965927bae835ffcb26f8d070fbd172b8. New CI pending; no local suite, private SDK, gameplay or new shader classification. A60 remains open. Next verify corrected CI, then prioritize actual shader coverage and empirical qualification prerequisites without rescan or intermediate launch.

## Règle de passation obligatoire

Avant toute reprise, rechercher le sujet dans les découvertes, les campagnes clôturées et le journal; inspecter HEAD et les jobs CI exacts. À chaque commit significatif et à la fin d'une conversation de travail, actualiser le registre canonique, le tableau de progression et ce point de reprise; conserver les découvertes dans le journal par identifiant stable. Enregistrer aussi les essais refusés, erreurs utilisateur, causes confirmées ou hypothèses, solutions déjà tentées, preuves manquantes, fichiers/empreintes non sensibles, CI et prochain blocage. Pas de nouveau pourcentage arbitraire ni de campagne répétée sans justification. Ne pas publier des fichiers privés/propriétaires ou données personnelles. Une CI en attente doit rester signalée comme telle.

Historique intégral avant consolidation : [snapshot immuable 0658962b](https://github.com/grg914/Far-Cry-4-Enhanced/tree/0658962bcbefbaa5bc8535b7cb3a4c9fef3d90f8). Les anciennes versions du registre, du long prompt et des annexes restent récupérables dans Git. Aucun résultat historique n'est déclaré obsolète hors de son périmètre; les anciennes priorités sont remplacées par ce point de reprise.
