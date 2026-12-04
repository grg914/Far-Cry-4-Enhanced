# Camera settings and offline geometry audit

The existing configuration pipeline now exposes a camera mode (preserve/custom),
a native FOV multiplier (100–175%), an optional viewmodel FOV request
(75–120 degrees in steps of five), and a pending action/vehicle FOV request.
Defaults preserve the original profile, including existing FOVScaleFactor.
Only the custom multiplier is written into a staged GamerProfile.xml, never
the input profile. Values are requests: the engine may clamp or ignore them.
The prior 75-degree baseline is an approximation, not a verified angle conversion.

The user's supplied original XML has FOVScaleFactor=1.5, UseWidescreenFOV=1,
AspectRatio=0 and ResolutionX/Y=3840/2160; the nested quality element contains
1280/720. Both dimension pairs are 16:9. These fields alone do not demonstrate
actual render resolution or a stretched HUD. The staging report records these
values without guessing the aspect-ratio enumeration or changing resolution.

The local Golden Path 1.48 container was inspected. Selectable Viewmodel FOV.a3
has an option WpnFOV (75–120) and replaces weapon/drive-and-shoot near FOV
fields in entity archetypes. Rebuild stages the original hash-verified package
and reports the requested option; applying it requires a compatible installer
and conflict review with Weapons and Attachments. No proprietary files committed.
FOV Scaler and FOV Unlocker are NOT enabled because they modify FC64.dll,
which would invalidate the native diagnostic preflight. The former can also
change the meaning of the profile factor; the latter targets ultrawide slider
availability rather than gameplay actions. The action/vehicle FOV remains a
request, not an implemented patch. No live engine hook, native game menu, or
DLSS/HDR activation. The generated optional FC4Hook menu remains configuration only.

Reference: NVIDIA Far Cry 4 Graphics, Performance & Tweaking Guide,
https://www.nvidia.com/en-us/geforce/news/far-cry-4-graphics-performance-and-tweaking-guide/

## Alternative FC4Hook (not integrated or game-tested)

The upstream FC4Hook source now provides camera and weapon FOV overrides through the game's CAPI_Player functions, including a release during aiming. See [engine API audit](fc4hook-engine-api.md). Prefer its existing menu over stacking another runtime override. This is an independent degree-based control, not a conversion of FOVScaleFactor and not a reason to modify FC64.dll. The existing Enhanced menu remains configuration-only.

## Targeted profile byte edits

CI226 passed 5/5. The existing shared staging/apply transformer now uses Expat byte offsets for the exact validated RenderProfile and CustomQuality/quality elements, replaces only changed attribute values (ASCII schema values), and inserts Quality=custom only under the existing policy when absent. Preserve all other original bytes, including BOM, declaration, line endings, whitespace, quote style, entity spellings, unrelated elements and processing instructions. Independently parse the result and compare its complete serialized semantic tree with the validated expected tree. Unsupported structures still fail closed; existing no-op and receipt/restore behavior unchanged. Tests cover mixed quotes, CRLF, UTF-8 BOM, repeated unrelated attribute names, exact insertion, entities and idempotence. New CI pending. This is an offline profile safety improvement, not a verified native settings receiver or an engine quality/FPS gain. The previously audited FEU controller, widget libraries, native receiver scans and class append are unchanged; the actual host registration/dispatch ABI remains the blocker. No repeated source extraction or gameplay diagnostic requested.


## Local-only vehicle and mount FOV

2026-12-04 — Développement LOCAL exclusivement demandé par propriétaire. GitHub documentation seulement, aucun code/DLL/asset/CI. Lot local FC4-local-fov-vehicle-01.zip SHA256 a571d0145b9d9204df6239074dc836108b1ec980c0d40c2ac63de5b9428afe6b. Référence privée mod 110/120 ZIP SHA 8c951f185ca830a7273bbf53e9f4857398669c39c591732e210ea361b8e442e1 : 573 ressources décodées, 166 stock HD identiques, 278 paires near-FOV (240 existantes +38); remplacement FC64 non utilisé. Comparaison 312 FCB stock/mod (194 existantes +118 autres), trois paires candidates 120 déjà stock; deux paires réellement modifiées dans 105 archétypes, objet D0558B01 champs D2412148 et 34218EA9 (104 changements dans le second, une valeur déjà 120). 95 véhicules et 10 éléphants identifiés par noms d'archétypes. Noms sémantiques précis des champs et effet jeu inconnus. 105/105 modifiables sans altérer autres octets, 1050 essais de niveaux 75–120 réussis. Outil local vehicle_fov_stage.py + manifeste SHA 2ece29a3ef2ef7155b97b8d742cf1ad45408a6608de3fea8169fff8251ba14ae, lecture originale FAT et SHA compressé/décodé de chaque cible. Reconstruction réelle hors jeu sur patch.fat complet, préfixe réel DAT 22848408 octets avec fichier creux complété à taille d'origine (pas de validation DAT entier), HD original complet épinglé : 271 ressources, 166 inchangées, 210 champs, FAT SHA 039fcea899839c110a8504c4b287df50b3d1d17fd819c524cdf6b24b9dbcedba DAT SHA b728f1b8aaea1b90b5593712b2b0f1bf843282711675d3da7ce6ca3bd6e59063. Aucun effet moteur/précédence/installation. Ne pas superposer à Viewmodel 95; fusion et native menu/DLSS restent à réaliser. Priorité native Options > Enhanced, pas F8, pas de scan répétitif. Les prochaines modifications de code sont livrées localement uniquement, sans push ni Actions.

## Unified FOV staging after CI242

2026-12-04 — CI242 (47254743288) 5/5 success on ae0a3c8, native Windows/Linux, AVM1 and Streamline, quota unblocked. Vehicle/mount staging moved into original native builder with 95+10 pinned keys, independent stored and decoded SHA256 aggregates, shared strict FCB editor, collision refusal and existing FAT/DAT readback. settings/rebuild.py accepts --vehicle-fov and --mount-fov (75..120 step 5), only stock or stock+Viewmodel without other mods/G​olden; no schema/native menu change. Combined expected 511 resources/345 modified targets/690 FOV fields at Viewmodel95+vehicle120+mount120; actual combined rebuild on user's stock multicommon still required, no in-game or archive precedence proof. New regression tests added; CI pending. Original source files never committed.

Example (new output outside game): `python settings/rebuild.py --settings local/fov.cfg --base <data_win32> --output <new-directory> --vehicle-fov 120 --mount-fov 120` with `viewmodel_fov=95` in the config. The two vehicle fields have not been semantically named; both are assigned the selected degree request. Do not install before independently verifying combined output and recovery.

## Combined verification after CI243

2026-12-04 — CI243 (47255725668) success 5/5 on 3a7db16. Four stored/decoded SHA256 aggregates for 95 vehicles +10 mounts recomputed from local manifest 2ece29a3... and match code. Extended audit/viewmodel_rebuild_verify.py supports --vehicle-fov 120 --mount-fov 120 together with --fov 95 (no Weapons). Uses existing builder once, then reauthenticates original target sources, checks full FCB layout and all bytes outside the selected Float32 spans, verifies non-FOV stored and decoded identities, target counts and independent output aggregates, deletes temporary output and exports JSON only. Four regression cases added. Expected 511 resources, 166 unchanged, 240 Viewmodel +95 vehicle +10 mount, 690 fields; no combined source run yet, no game installation/effect or native menu. New CI pending. One new targeted combined verification needed on user stock install, no repeated locator/stock-only campaign.

`python audit/viewmodel_rebuild_verify.py --data-dir <data_win32> --output <new-json-outside-game> --fov 95 --vehicle-fov 120 --mount-fov 120`

## Combined FOV proof — completed offline

2026-12-04 — CI244 (47256452147) 5/5 success on d981812. Rapport utilisateur docs/evidence/fov-combined-2026-12-04.json PASS sur d981812 : 511 ressources, 166 inchangées (153 LZO/13 raw), 240 Viewmodel (3 fixes) +95 véhicules +10 montures, 690 champs, autres octets FCB conservés, cleanup vrai. FAT SHA 5e1200e5c3401f741853f66b5a5d620ef1d816e3d66ae7e8156ef3c2142ac8ae DAT SHA 4606a93756e4ac70a43251931bb500d6c7d509b496ffc4caf4f9f53b68c9aad1. Campagne combinée hors jeu clôturée; ne pas répéter. Installer existant 406 uniquement, rollback combiné et effet jeu non prouvés. Critères propriétaire docs/owner-acceptance-criteria.md prioritaires : P1 interface ouvert malgré plan Python testé, aucun Expérimental sans effet jeu observable; SHA startup hors DllMain, seuil 3 échecs confirmés avant stable, exclusions fermeture normale/Alt+F4/arrêt Windows, log circulaire release, provenance swap chain et jitter TXAA on/off. Ordre 01→09 accepté. Documentation seule dans ce commit, aucun nouveau test ni activation.


## Real FOV trial and baseline comparison

2026-12-04 — CI270 (47283557831) on bb9ae17 completed 5/5 success; portable CTest 11/11, audit 220/221 (one skipped), settings 49/49. User baseline JSON 3795 bytes SHA256 bde35ed75d63b980fa9a9e255d53941e9059d120c1e51eb046c9826d3c61e2e3 directly inspected. All 345 resources have at least one changed field; 689/690 fields increase, one vehicle field already 120, zero decreases. Mean deltas viewmodel near +27.9375 / drive-and-shoot +28.08333; vehicle candidate pair +35.26316 / +9.02106; mount +45.00001 / +30. Original modal values 65/65, approximately 85/110, 75/90; requested modal 95/95, 120/120, 120/120. This rules out generally unchanged or tiny archive field edits, not visual sensitivity or camera interpretation. User previously perceived no effect; no controlled A/B or actual resource lookup proof. Do not repeat baseline/rebuild/install/rollback campaign, keep original archives and verified receipt. World FOV not tested. Next discriminating evidence: actual script-thread camera setter binding (CAPI_Player.SetPlayerFOV / SetPlayerNearFOV as corroborated in prior pinned public source), effective projection or verified live resource selection; no guessed addresses, no FC64 mutation, no third-party F8 UI. Native receiver remains unverified. No new code or CI in this checkpoint; no new user test until concrete engine evidence path.


## Owner camera range policy

2026-12-04 — Owner requests FOV choices up to 120 degrees. Policy for future native Enhanced: independent world 50..120, weapon/vehicle/mount 75..120, step 5, Original/preserve for each, ADS separate. Lower bounds and step follow existing controlled adapter/archive conventions; no engine angle-axis or limit inferred. Updated existing EnhancedFovNative.lua world maximum from 150 to 120 and validate step 5 for both world/weapon requests; release semantics unchanged (only owned override), all endpoints and step choices regression-tested in fixture code; CI pending. Existing archive vehicle/mount/viewmodel choices already 75..120 by five. Existing FOVScaleFactor percent profile schema 100..175 preserved and not interpreted as degrees. No new settings key, actual native menu binding, script host, vehicle setter or activation. Prior pinned FC4Hook source confirms candidate CAPI names and script-thread host, but not actual runtime binding or license for copying upstream implementation. No repeat of closed FOV/TXAA campaigns; retain original archives. Need actual verified script entry/receiver before calling setters in game.


## Runtime resource selection versus FOV archive deltas

2026-12-04 — CI271 (47415299252) on 562c6c0 completed 5/5 success; gate CTest 11/11, audit 220/221 (one skipped), settings 49/49, Lua FOV fixture passed. Owner 120-degree cap validated in controlled host only. Examined pinned public FC4Hook 1587cbb3b771ba9a2da4a6bfd97a281a177c7184 src/game.cpp L906–1030, L1080–1090, src/vfs.cpp L362–556/L780–795 and src/extract.cpp L169–185, src/page_file_activity.cpp L9–30. Source describes script-thread protected dispatch with VM identity checks and same-thread idle message-pump fallback; separate watcher mutates hook state, not adopted. Source comments describe globally sorted archive priorities patch_hd=0, patch=1 (lower first); this weakens reversed global priority hypothesis but is not actual player resource selection or per-world priority proof. File Activity records path-to-ID requests and nonnull resource creation once per ID, separate animation package events, loose-mod annotations not archive winner evidence. FAT ID construction agrees with project's two high/low u32 representation; no byte swapping. No upstream code/signatures/offsets copied, no license for FC4Hook implementation assumed. Add original offline audit/fov_resource_activity.py accepting existing third-party file_log.txt, bounded size/rows, exact 345-key match grouped by camera kind, unique path vs creation vs package counts and annotations, no paths, no payloads, no hooks, no claims of coverage or winner. Three synthetic tests added; CI pending. Only if a compatible FC4Hook installation already trusted/used, an existing native dump or File Activity log is useful; no instruction to install or co-load with diagnostics, no repeat of FOV trial. Actual native script host/receiver and effective camera remain blocked. No new game activation.
