# Campagne unique d'intégration Enhanced

Exigence propriétaire du 2026-12-05 : une campagne groupée de collecte, un kit, une commande guidée, une archive de retour. Réutiliser les preuves déjà acquises. Ne pas solliciter de nouvelle manipulation isolée tant que les prérequis du kit global ne sont pas satisfaits. Une campagne peut comprendre des phases incompatibles à orchestrer explicitement (AA off/TXAA, menu principal/pause, gameplay), pas nécessairement un seul processus. Ne pas promettre qu'une observation passive valide les fonctionnalités qui ne sont pas encore implantées.

## Matrice de couverture avant livraison

| Domaine | Preuve à collecter ou préserver | État avant campagne |
|---|---|---|
| Sécurité | Empreintes des builds, démarrage, sortie/rollback et absence de DLL temporaires | Garde et reçu existants ; classification du vrai processus partielle |
| Swap chain | Identité device/chain, provenance blit, Present et cycle de vie avant usage SDK | Collecteur existant, propriété avant usage non établie |
| DLAA | Géométrie raster actuelle/précédente, jitter réellement consommé, profondeur, PS offsets, mouvement caméra/objet dense, couleur FP16 et exposition | Collecteurs natifs présents ; injection et contrat pré-exposition non prouvés |
| DLSS SR / bandes / MSAA | Dimensions internes et sortie, routage des viewports, résolutions intermédiaires et MSAA primaire/secondaire | Ne pas appliquer root scaling ni supprimer AA avant preuve |
| Menu Enhanced | Enregistrement moteur, récepteur, navigation, persistance menu principal/pause | Récepteur réel non identifié ; aucune option déclarée disponible |
| FOV monde/arme/ADS | Appel moteur effectif, preuve 511 ressources et restauration originale | Audit statique acquis ; preuve dynamique et rollback combiné restent |
| AF16x / mip / qualité | Identité sampler/matériau, valeurs effectives et conflits | Pas d'override global sans route |
| Reflex / Boost | Chaîne primaire, marqueurs SDK et latence réelle | Aucun effet jeu attesté |
| HDR | Encodage/pré-exposition FP16, tone mapping, swap chain et sortie HDR | Pistes de composition ; mode HDR non attesté |
| FPS / frametime / stabilité | Échantillons Present, overlay déjà observé, comparaison non instrumentée ultérieure | Mesure instrumentée non benchmark final |
| Modules / installateur | Dépendances, fichiers d'origine préservés et restauration | Tests locaux/CI ne remplacent pas validation release |

## Première étape implémentée (pas encore le kit final)
Le nouveau --integration-bundle de diagnostic_session.py implique guided + publication trace + native temporal samples, garde les vérifications et le consentement existants, archive les seuls fichiers de diagnostic autorisés et un manifeste SHA256 avec integration-coverage.json. Limites 16 MiB/fichier, 64 MiB cumulés hors métadonnées. Une omission est explicite. Aucun fichier jeu binaire, aucune recherche récursive, aucune activation. La vérification de couverture est post-session, non un mécanisme de relance automatique ni de preuve de correction. Ne pas demander au propriétaire de lancer ce mode maintenant : couverture observatoire native seulement, pas menu/FOV/Reflex/HDR/SR effectifs.

## Conditions de livraison
1. Vérifier toutes les CI du commit épinglé ; tests hors jeu et réutilisation des archives avant lancement.
2. Préparer les collecteurs manquants ou documenter précisément une preuve non accessible avant implémentation. Respecter les conflits de modes et rollback.
3. Donner une commande unique, avec étapes guidées et archive unique ; les observations manquantes doivent être signalées honnêtement, pas considérées comme réussies.
4. Après collecte, exploiter hors ligne sans nouvelles demandes de diagnostic intermédiaires ; si une preuve ne peut exister avant implémentation (effet SDK réel, menu, stabilité finale), distinguer la validation finale de la collecte. Aucune garantie de réussite universelle en une seule exécution.


## Native MRT output policy observation

2026-12-05 — CI320 run 47460397215 completed 5/5 on 6604ae5. Single campaign: existing publication trace had viewport/sampler/topology but lacked native MRT output policy used by real backend gates. Record sample mask, alpha-to-coverage, independent blend, effective RT0/RT1 blend and logic enables/write masks, fill mode and predication only on already bounded compose/final-blit snapshots. Default-state semantics explicit, no game changes, no resource copy. Parser validates optional nine-word policy and computes conservative native BGRA8/R8 1x/2x full-write candidate; not coverage, actual execution, full backend gate or activation proof. WARP actual bound default/partial independent blend metadata test and Python old/new/malformed tests. Bundle adds observed/full-write candidate coverage rows. New CI pending. Remaining single-campaign work: compatible mode orchestration, real menu/engine interfaces, effective camera/sampler/geometry/exposure/ownership. Do not request user capture yet.


## Matched geometry sampling observation

2026-12-05 — CI321 run 47460745865 completed 5/5 on fe4dcf1. Single campaign: capture actual PS sampler descriptors (16 slots; filter, max anisotropy, U/V/W, bias/min/max LOD as raw words) and independent ordinary Texture2D SRV descriptors (first 16 slots; width/height/resource mip count/view format/first mip/view count) at the exact already selected geometry draw, replacing metadata atomically only on accepted same-target retry. Preserve through accepted depth route, export only matched incoming motion identity. No texture pixels or addresses, no resource writes, no new GPU copies or hooks. WARP verifies actual sampler slot3 and independent SRV slot7 after retry, Python validates limits and finite LOD. Bundle coverage distinguishes sampler and texture presence. Does not prove sampler/SRV pairing, material identity, full geometry coverage, AF16x suitability or mip override. New CI pending. Next: shader sampling association via existing exact static audit, broader bounded policy and campaign orchestration; native menu and effective camera remain blocked. No user diagnostic yet.


## Geometry sampling Windows compilation correction

2026-12-05 — CI322 run 47461161006 completed 3/5 on d5cc1f0; both Windows jobs failed MSVC C2397 at frame_surface_probe.cpp:158, DXGI_FORMAT to UINT list initialization. Explicitly convert the typed view format to UINT for the existing wire metadata; no descriptor semantics, hooks, GPU copies, test expectations or activation changed. Verified CI remains 321; new CI pending, no local Windows build performed. Continue exact shader sampler/SRV association and grouped campaign orchestration; no user capture yet.


## Exact shader sampling association replay

2026-12-05 — CI323 (47461419951) 3/5 successful at inspection, Windows jobs pending. Add offline sampling replay to existing camera_shader_audit.py: exact full reported pixel SHA join against validated matched geometry capture, parse direct SM4/5 static tN/sN operands (not same-slot heuristic), group by sampling opcode and count; dynamic/unrecognized instructions explicitly unresolved, missing descriptors retained. Accept bounded existing private active audit JSON/ZIP, no new FAT scan or proprietary assembly in output; report source/assembly hashes, bound descriptors and ordinal. Regression covers s3/t7 unequal slots, repeated ops, s3/t8 missing descriptor, dynamic indexing, comments, mismatch and duplicate SHA. No runtime changes or AF/mip activation, no evidence of actual access, material instance or exclusive sampler use. Previous private active archive not recovered in this session; actual replay not executed. New CI pending; no user diagnostic. Next integrate automatic exact sampling inventory and remaining campaign phases; keep post-FX/UI excluded until actual role proof.


## CI323 verified checkpoint

2026-12-05 — CI323 run 47461419951 completed 5/5 success on 3de219b; Windows compile regression resolved, controlled-host sampler descriptor tests now verified. CI324 run 47461743134 on f797840 observed 2/5 successful, three jobs running at checkpoint; new offline pairing parser not yet CI-validated. Next integrate bounded automatic exact shader sampling metadata with the grouped campaign, then native engine interfaces and phase orchestration. No user diagnostic requested; no actual shader access/material/AF eligibility proven.


## FC5 DLSS reference adaptation

2026-12-05 — CI324 run 47461743134 completed 5/5 on f797840. Owner requests reuse of applicable FC5 DLSS techniques. Reviewed HenDGS/fc5-dlss pinned 88605f305892c0941e36dc990556b62d9151274f and its custom license (credit, commercial permission); independent FC4 implementation, no third-party code imported, see docs/fc5-dlss-reference.md. Add rotation-invariant current/previous projection center comparison to existing camera analyzer (normalize W axis, remove offset, test orthonormal handed basis, FOV/depth/row agreement, both signs and storage orientations); off-center structural shift is not assumed jitter, previous unjittered/same camera/raster flags false. Integrate static sampling metadata into existing active audit and conservative per-sampler descriptor exclusion in exact replay: only ordinary anisotropic filter, implicit sample, all known bound textures with multiple view mips and no unresolved instructions remain candidates; no actual material role or override permission. Synthetic regressions for changing rotation, off-center baseline, invalid FOV/translation, comparison/linear/shared/explicit LOD/missing descriptors. No new game capture, hooks, activation or local Windows build; CI pending. FC5-specific hashes/offsets/RG8 decoder, TAA/ADS routes and native HDR not transferable. Upload interception requires FC4 CPU/GPU freshness and deferred context proof before production. Preserve existing pre-tonemap FP16/MRT and native fallback. One grouped diagnostic remains the requirement.


## Licensed FC5 reuse and CPU affinity

2026-12-05 — CI325 run 47462609819 completed 5/5 on 63163fb. Owner requests direct reuse of applicable FC5 source and reports Ryzen 7 9700X, CPU affinity tweak 0/2/4/6. Vendor HenDGS/fc5-dlss pinned 88605f305892c0941e36dc990556b62d9151274f GPUProbe verbatim and UploadSnapshot/UploadTrust/UploadDeviceGate with minimal byte-range template and size assertion (default 896, FC4 test 928); original license and attribution retained, commercial use requires prior permission. Controlled WARP test actual dynamic CB upload at nonzero offset, readback equality, stale/thread/partial invalidation, trust and timestamp query fail-closed. Not a live hook, no ReShade/Luma runtime dependency, no proprietary data. FC5 upload hooks are not copied into existing MinHook ownership; no fast path until all FC4 writes/identity/ordering/invalidation and GPU equality are verified. Add opt-in CPU affinity backend for homogeneous single-group topology: native original mask, one logical CPU per physical core, four physical cores, four excluding physical core containing CPU0. Read actual Windows processor relationships, intersect original process mask, refuse hybrid/multigroup/insufficient cores, preserve original mask and explicit restore, reject unexpected external mask change. No live activation, no menu setting yet. Synthetic 9700X-style masks 0xffff/0x5555/0x55/0x154, nonadjacent siblings/restrictions, real host read and native no-op only. Community reports suggest benefit but no measured 9700X gain; default native, no BIOS SMT change. Compare same save/route, warm-up, identical graphics and resolution, native vs physical vs legacy4 vs alternate with frame-time distributions (median/p95/p99, 1% low and stalls); retain best only after evidence and rollback. Include optional phases in one grouped campaign, not separate user tests. No local Windows build, CI pending; current game temporal and native menu blockers remain.
