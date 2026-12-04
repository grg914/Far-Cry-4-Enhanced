# Dépendances et validation — 2026-12-04

Le registre machine-readable [project-state.json](project-state.json) couvre les 36 clés de settings/schema.json exactement une fois. Il documente également quatre exigences non couvertes par une clé. Il ne change ni le schéma ni le comportement du jeu. Les conflits existants sont imposés par stage.py; les dépendances d'affichage conditionnel sont des règles du futur menu, pas encore implémentées.

## Ordre logique

- A: deux axes indépendants: récepteur natif + sélection réelle device/chain. FPS menu dès preuve de ces deux prérequis.
- B: provenance et contrat temporel réel, post-FX et géométrie. Utiliser CI220 et preuves précédentes; préciser la donnée discriminante manquante.
- C: DLAA à taille native en jeu, puis SR après explication des bandes et maîtrise de la taille interne; conserver AA natif jusqu'au raccordement vérifié et préserver MSAA secondaire.
- D: suppression MSAA sélective, AF16x et biais mip seulement après route démontrée.
- E: en parallèle, profils/caméra/Reflex/HDR/modules selon leurs propres dépendances. Vérifier effets réels.
- F: tests d'interactions et persistance native, performance comparable, installateur privé réversible.

## Options

### Affichage et FPS

Clés : `fps_overlay`.

État : FPS observé en jeu; liaison menu absente. Dépendances : primary_chain, native_menu.

Règles : Off/FPS uniquement opérationnels côté backend. on = frametime diagnostic, jamais latence. FPS + latence nécessite Reflex et mesure PC réelle.

Acceptation : Vérifier menu principal/pause, persistance, coin supérieur gauche, sans hooks de diagnostic.

### Reconstruction

Clés : `upscaler`.

État : 4 modes RTX synthétiques validés, pas Dunia. Dépendances : primary_chain, temporal_contract, resolution_geometry, postfx_route, native_menu.

Règles : Exclusivité AA primaire; DLAA à résolution native; SR à taille SDK optimale. quality_m expérimental non validé matériellement. Conserver MSAA secondaire au début; root subresolution quarantined.

Acceptation : DLAA réel d'abord, puis SR sans bandes, HUD natif, mouvements, reset, repli natif et FPS comparables.

### Latence

Clés : `reflex`.

État : Backend contrôlé. Dépendances : primary_chain, reflex_timing, native_menu.

Règles : Off/On/Boost; conserver file GPU; vrais marqueurs et frame token. Pas de sommeil injecté au Present ni latence fabriquée.

Acceptation : Vérification marqueurs, support réel, HUD de validation, mesure de latence distincte.

### HDR

Clés : `hdr`, `peak_nits`, `paper_white`, `ui_white`.

État : Backend contrôlé. Dépendances : primary_chain, hdr_contract, native_menu.

Règles : Paramètres de luminance actifs uniquement HDR on; Natural SDR incompatible; vérifier espace colorimétrique et exposition.

Acceptation : Sortie HDR effective, niveaux blancs, retour SDR et HUD sans double transfert.

### Qualité graphique

Clés : `quality_preset`, `lighting_quality`, `geometry_quality`, `terrain_quality`, `vegetation_quality`, `water_quality`, `environment_quality`, `postfx_quality`, `texture`, `alpha_to_coverage`, `mip0`.

État : Backend profil hors jeu. Dépendances : profile_transaction, native_menu.

Règles : Choix individuel prioritaire sur preset. Preserve = ne pas écrire. Ultra actuel = valeurs stock, pas LOD supérieur prouvé. AlphaToCoverage 1/2 incompatible avec demande temporelle sous politique actuelle. Mip0 reduced peut réduire le détail.

Acceptation : Lecture par moteur, effet visuel, préservation profil, redémarrage explicite.

### Performance

Clés : `gpu_buffered_frames`, `motion_blur`, `tree_tessellation`.

État : Backend profil hors jeu. Dépendances : profile_transaction, native_menu.

Règles : File 0..3 incompatible avec demande Reflex. Aucun abaissement automatique de qualité. Flou et tessellation indépendants.

Acceptation : Lecture moteur et mesure comparative isolée.

### Caméra

Clés : `fov_mode`, `fov_scale_pct`, `viewmodel_fov`, `action_fov`.

État : Mixte: profil, candidat Lua, package; action pending. Dépendances : profile_transaction, camera_contract, native_menu.

Règles : Facteur FOV actif uniquement en mode custom, 100..175% ≠ degrés. Arme indépendante; véhicule/actions non implémentés. Pas de patch binaire spéculatif.

Acceptation : FOV monde/arme/actions et comportement ADS/cutscene, persistance et restauration.

### Commandes

Clés : `ads_mode`, `ads_scale_pct`.

État : Demande seule. Dépendances : camera_contract, native_menu.

Règles : Multiplicateur ADS actif uniquement custom. Ne pas coupler FOV et sensibilité sans convention vérifiée.

Acceptation : Effet ADS réel et restauration sans changer hip-fire.

### Post-traitement SDR

Clés : `natural`, `sharpness_pct`, `saturation_pct`.

État : Staging hors jeu. Dépendances : postfx_route, native_menu.

Règles : Netteté et saturation actives uniquement Natural on; Natural incompatible HDR et DLSS/DLAA selon politique actuelle.

Acceptation : Ordre post-FX, HUD, effets réels et intégration réversible si retenu.

### Modules

Clés : `improved_graphics`, `weapons`, `blood`, `e3_lighting`, `vibrant_water`, `dof_remover`.

État : Rebuild hors jeu. Dépendances : asset_conflicts, native_menu.

Règles : Pas de changement d'archive à chaud; conflits de clés et précédence, sauvegarde. DOF distinct du motion blur; compatibilité temporelle à vérifier.

Acceptation : Rebuild privé réversible, redémarrage, effets réels sans collision.

## Campagnes clôturées (portée limitée)

- RTX_GENERIC: [preuve](../audit/rtx-hardware-validation.json) — 4 modes Quality K/Balanced K/Performance M/DLAA K; 64 évaluations, 56 publications, 8 fallbacks sur builds différents; pas jeu ni preset attesté indépendamment.
- NATIVE_4K_PUBLICATION: [preuve](../audit/dunia-publication-ci220.json) — 3 triplets, VS exacts, viewport 0 par défaut, resolve FP16 amont 71 ordres avant compose, resolve BGRA8 distinct. Pas couverture ni dernier écrivain réel.
- BANDS_V055: [preuve](../audit/dunia-v055-focused.json) — Bandes persistantes; root subresolution quarantined. Pas de répétition identique.
- TEMPORAL_ROUTE: [preuve](../audit/dunia-v051-route-evidence.json) — Bindings observés, pas sémantique temporelle; pas nouveau relevé identique de formats.
- SHADER_ASSEMBLY: [preuve](../audit/dunia-publication-semantics.json) — Sémantique producteur/post-FX et blit.
- MSAA_ASSEMBLY: [preuve](../audit/dunia-native-msaa-semantics.json) — Moyenne de deux samples; digest seul insuffisant.
- FEU_SOURCE: [preuve](../audit/feu-original-menu-evidence.json) — 20 records vérifiés; classes, dispatch script et append exact. Pas ABI.
- FEU_WIDGETS: [preuve](../audit/feu-widget-library-evidence.json) — 8 records originaux, widget/selector.
- RECEIVER_SCAN: [preuve](../audit/native-ui-receiver-original-evidence.json) — Scan complet file-backed fermé, pas de receiver vérifié.
- NAVIGATION_LUA: [preuve](../audit/native-navigation-fov-evidence.json) — Navigation et scan common Lua clos; CAPI candidat.
- AVM1_FIXTURE: [preuve](../audit/avm1-compile-evidence.json) — Compilation et VM isolée; pas Scaleform réel.

## Critères de reprise

Réouvrir uniquement si régression concrète, contrat affecté modifié ou preuve nouvelle discriminante. Expliquer différence avec campagne close et critère de réussite. CI automatique normale autorisée; pas de répétition manuelle équivalente.

Nouveau test utilisateur seulement si preuve de jeu réellement indispensable et non disponible; regrouper observations compatibles, indiquer ce qui est nouveau, comparer à la référence, prévoir restauration. Ne jamais demander un nouveau smoke générique RTX.

CI229 : 5/5, [run 47233600690](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47233600690). Le dernier état est à vérifier à chaque reprise.

## Applicabilité conditionnelle et continuité

Le plan de configuration expose désormais pour les 36 clés la valeur demandée, l'applicabilité à la demande, la valeur applicable (nulle si parent désactivé), les prérequis directs et l'absence de preuve d'effet en jeu. Sept enfants conditionnels: trois luminances HDR, facteur FOV, facteur ADS, netteté et saturation Natural. Les valeurs dormantes restent dans Enhanced.cfg; Apply profil ne les traite pas comme une demande active de fonctionnalité indisponible, les signale et n'en écrit aucune. Les conflits existants et les refus de demandes actives non supportées restent inchangés. Ce n'est pas la visibilité native du widget ni une activation moteur. Les tests couvrent l'activation par parent, la conservation des valeurs et la cohérence des trois prompts. CI suivante à vérifier; aucun test matériel supplémentaire.

## CI231 — observed real startup, campaign closed

All five CI231 jobs passed. Three original sidecars read and hashed; [audit/dunia-startup-ci231.json](../audit/dunia-startup-ci231.json) preserves the observations. 38 events, 26 device creation records and 12 observed device IDs (not simultaneous live object count). All three factory chains share device 1 (first observed device) and window 1, 3840x2160 BGRA8_UNORM, one buffer, DISCARD. The first two descriptors are fullscreen; the third is windowed, has a TEST Present on startup TID 15408, then ordinary successful Present and capture follow on render TID 4328. No combined-chain record, no absence inference. This rules out treating the first observed chain as a stable selection in this session; it does not prove the reason for replacement, actual first use, lifetime or synchronized ownership transfer. Do not choose by order, descriptor or window identity. No Streamline activation or performance claim. User confirms complete removal of the three temporary DLLs. Report absence is expected in untriggered startup mode. The empty startup_logs array preceded late available files; launcher restart is a possible explanation, not independently verified. Guided runner now inventories after explicit closure/cleanup confirmation and labels unconfirmed inventories provisional, with regression test. CI pending for this correction. Startup campaign closed; no equivalent game test requested. Remaining host evidence: actual decision before owning chain is used and quiescent transition, plus native Scaleform receiver.

## Cross-archive option dependency — DOF and Improved Graphics

CI232 passed all five jobs. Existing pinned manifests identify a candidate overlap: DOF Remover FC4.a3 `5C8CCADF9D542A47.Profile.xml` maps by hexadecimal filename to graphics delta key `5c8ccadf9d542a47` with different recorded hashes. The selected-module rebuild now correlates existing ASCII CRC paths and explicit hexadecimal filename candidates against base and enabled native modules. It refuses unresolved changed-resource overlaps before creating any output. It does not infer Mod Installer mapping or choose precedence. E3 Lighting has three shared matching audited texture digests outside both native deltas; this does not prove the remaining world-manager or material compatibility. Viewmodel indirect XML and Blood remain unresolved, unmatched paths are not proof of no conflict. Reports expose coverage and limitations. See [audit/module-overlap-evidence.json](../audit/module-overlap-evidence.json). Tests use saved manifests; next CI pending. No original game files modified, no new hardware test. Native host and UI blockers unchanged. Resolve actual XML semantics and precedence before enabling both DOF and Improved Graphics together.


## Shared configuration quarantine — 2026-12-04

CI233: gate, AVM1 et Ubuntu réussis, deux jobs Windows en cours lors du contrôle. Le candidat DOF Remover / Improved Graphics 5c8ccadf9d542a47 est maintenant refusé dans validate_settings (parse, plan, stage et apply), avant toute sortie. Le garde dynamique de rebuild est conservé. Les deux modules restent demandables séparément; ce refus est une quarantaine et non une incompatibilité moteur démontrée. Tests de régression ajoutés, nouvelle CI à vérifier. Aucun test matériel, aucune activation jeu. Cleanup CI231 confirmé; hôte D3D et récepteur Scaleform non résolus.


## Original-source DOF profile merge — 2026-12-04

CI233 5/5 confirmée, CI234 en cours. Archives Golden Path 1.48 et Improved Graphics 1.1 récupérées de Library et lues en Python; trois SHA complets FAT/DAT/BIN correspondent aux pins. Profil 5c8ccadf9d542a47 brut flags0 offset41600 taille38270; info.xml cible __UNKNOWN/misc/5C8CCADF9D542A47.Profile.xml. 136 noeuds chaque, 59 différences attributs dont 8 DOF, 51 autres; veryhigh DOF original reste actif. Fusion explicite des deux attributs DOF sur les cinq niveaux: dix octets modifiés, aucun autre octet, SHA et équivalence XML vérifiés hors jeu. Décision de corriger veryhigh dans la combinaison, pas de remplacement complet ni de package DOF séparé; garde pour toute autre collision. Constructeur privé settings/rebuild raccordé, vérifie hashes source/package et résultat; pas d'installation. Cette résolution du staging remplace la quarantaine du commit précédent pour cette seule paire; standalone veryhigh et effet moteur/precedence restent non vérifiés. Tests de régression ajoutés; CI intégrée à vérifier. Pas de nouveau test utilisateur; hôte D3D et récepteur natif inchangés.


## Selective standalone DOF — 2026-12-04

CI234 5/5 confirmée. CI235 échec deux tentatives; attempt2 cinq jobs sans runner attribué ni étapes, logs indisponibles, cause exacte non prouvée. Analyse des ressources originales common (150 noeuds) et patch (136), profil patch décodé 38251 octets, SHA 7be5a91c..., 25 différences d'attributs vs DOF original dont 8 DOF et 17 autres. Restauration exacte du profil patch depuis package épinglé via 15 plages de lignes et valeurs de paramètres, vérifiée byte-for-byte contre original; fusion stock dix octets, SHA deab932f..., cinq niveaux. Le constructeur sélectionné consomme maintenant le package DOF dans les deux modes et génère une seule ressource native; garde d'empreintes, conflits, vérification FAT/DAT, tests de régression. Aucun actif original publié. CI intégrée en attente; pas d'effet moteur, precedence, ni test utilisateur supplémentaire. Pas de nouvelle activation jeu; blocages récepteur Scaleform et hôte D3D restent.


## Actual private archive rebuild verification

Validation locale complémentaire du commit a2706eb: fonctions de native-builder/build.py retranscrites en Python, manifest réduit à partir des FAT/DAT originaux (166 base, 320 graphics, delta 154 ajouts, cardinalités et propriété de sous-ensemble vérifiées sur manifest Git); quatre SHA FAT/DAT sources et package DOF épinglé vérifiés. Restauration exacte, builds 167 ressources stock DOF et 320 graphics DOF, relu chaque payload stocké, empreintes de toutes ressources correspondent, outputs temporaires supprimés. Empreintes finales FAT/DAT dans audit/module-overlap-evidence.json. Pas exécution dépôt complet ni selected_golden end-to-end, CI intégrée non confirmée, pas preuve engine precedence/effet jeu. Ne pas répéter reconstruction équivalente sans régression.


## Blood resource integration — 2026-12-04

Blood: RAR privé lu via libarchive, .a3 486593 octets SHA identique au pin; un seul payload generated/databases/generic/decal.ndb 16515 octets, CRC64/ISO 0c897afb2f2f549b. common FAT record flags66129 offset1460510 longueur4533, LZO décodé 16532 octets, SHA différent; clé absente patch.fat et patch_hd base/graphics réels et manifest weapons. Pas de preuve de sémantique NDB ni x3. Constructeur sélectionné lit package borné, vérifie SHA/layout/ressource, ajoute payload brut à patch_hd via chemin partagé des overrides, refuse toute collision native ou autre package identifié et relit bytes; plus de .a3 Blood séparé. Constructeur historique bulk inchangé. Tests ajoutés non exécutés à ce stade; CI235 reste échec sans étapes/runner en attempt2, CI234 dernière verte; aucun run ultérieur visible au contrôle. Effet/précédence moteur, rollback et récepteur/hôte restent à valider. Aucun test utilisateur.


## Combined local archive check

Validation locale supplémentaire d1ea36e: lecteur package Blood retranscrit en Python, payload exact accepté et package modifié rejeté. Reconstruction combinée Improved Graphics + DOF + Blood (321 entrées, 166 base préservées, 154 ajouts graphics, dont DOF fusionné, 1 ajout Blood), vérification SHA de chaque payload stocké, deux overrides flags0, SHA FAT/DAT enregistrés dans audit, sortie temporaire supprimée. Pas exécution intégrale dépôt ni CI. CI236 run47242154812 pour a2706eb apparaît queued; CI234 dernière verte, CI235 échec non attribué. Aucun effet moteur/précédence ni x3 vérifié, aucun test utilisateur.


## Viewmodel FOV resource proof — 2026-12-04

Viewmodel: package original privé SHA épinglé 922823 octets; info et info_replace hash conformes. 240 RequiredFile distincts, 480 champs Float32/BinHex; 237 cibles paramétrées, 3 fixes 90/100. CRC64 comparé aux FAT: common 0, patch 194, base/graphics 0, weapons 60, union patch/weapons 198, 42 non localisées. Weapons FAT et DAT SHA vérifiés intégralement. Les 60 entrées flags0 FCbn v2, counts exacts, pas de référence, deux champs uniques; prototype Python local 600 modifications (10 valeurs chacune) structure/bytes étrangers préservés. Nouveau lecteur restreint indépendant selon format Gibbed, rejette références/ambiguïtés, parse package épinglé et bloque atomiquement rebuild sur conflits natifs. Pas de fusion partielle ni activation; standalone reste candidat externe. Tests dépôt ajoutés non exécutés ici. CI236/237/238 toutes échecs avec cinq jobs sans runner/étapes, cause non prouvée; CI234 dernière verte. Restent couverture complète, sources stock, précédence/effet caméra, récepteur/hôte. Aucun test utilisateur.


## Viewmodel stock compact FCB correction — 2026-12-04

Correctif Viewmodel: trois exceptions BinHex possèdent value-Float32 90/100, ancien parseur les rejetait; vérification conjointe texte/attribut. Lecture réelle prefix patch.dat 22848408 octets, FAT SHA épinglé (DAT complet non rehashé), 194 ressources LZO décodées. Toutes compactes avec références arrière, premier count = nombre de noeuds, second sens inconnu conservé/borné. Deux champs uniques, aucune valeur partagée, aucun objet cible ni ancêtre référencé. Prototype Python 194 modifications à 95 (3 fixes 90/100), structure/autres octets préservés, empreintes agrégées dans audit. Lecteur corrigé, tests synthétiques ajoutés, locator FAT 46 clés stock absent (42 union +4 Weapons only) sans lecture DAT ni écriture jeu; déterminer présence/optionalité avant fusion complète. CI239/240 échec; CI240 5 jobs sans runner/étapes, une annotation chacun inaccessible endpoint via connecteur; cause non prouvée. CI234 dernière verte. Pas validation CI ni effet jeu; aucun réglage activé.


## Local validation and final Viewmodel archive locations — 2026-12-04

Rapport locator utilisateur FC4-viewmodel-archives.json: 46/46 clés multicommon.fat, 240/240 stock localisées, 97 index acceptés (893249 entrées), fcc_main.fat format non supporté; pas preuve précédence. 306814 octets compressés, 546940 décodés attendus. Décodeur LZO1X borné prototype identique liblzo2 pour 194 patch réels, ajouté avec tests et probe local 46 ressources/460 edits, JSON sans payload, aucune écriture jeu. Propriétaire confirme quota Actions épuisé; workflow native manuel uniquement, validation locale audit/local_validate.py (Python, Node/Lua si disponibles, probe; CMake native/adapter en options). Pas de CI complète ni test jeu. CI234 dernière verte, CI235-241 échec; aucun nouveau run demandé. Fusion complète encore bloquée jusqu'à preuve payload et précédence.


## Windows local validation and Viewmodel staging — 2026-12-04

Validation locale Windows utilisateur 4aeb5f0: audit 174/178, quatre erreurs import scan_patch charge liblzo2.so.2 Linux, settings 44/44, probe 46/46 et 460/460 edits; 546940 octets décodés, agrégats SHA dans audit. Node/Lua/native/adapter/AVM1 non exécutés. Campagne multicommon clôturée. Correction scan_patch réutilise décodeur Python et conserve limite 128 MiB. Rebuild sélectionné Viewmodel consomme package épinglé, vérifie 194 patch/46 multicommon via SHA FAT et agrégats payloads, édite exactement 240 ressources et préfère 60 payloads Weapons vérifiés si sélectionnés; garde conflits externes, vérification sortie commune. Pas d'installation ni preuve précédence/effet. Nouveaux tests ajoutés, exécution intégrée pas encore validée. Quota Actions épuisé, [skip ci].


## Windows regression 02 and standalone Viewmodel map

Validation utilisateur locale Windows 02 commit 9bedf0d : 179/179 audit, 45/45 settings, 224/224 Python, zéro erreur; LZO Windows corrigé. Node/Lua/C++/AVM1 non exécutés; fichier audit MSAA non suivi conservé. Package Viewmodel privé SHA et deux metadata SHA conformes, carte 240 CRC64 dérivée et canonique SHA fd6f9bdb..., 3 exceptions fixes. Carte épinglée sans payload permet Viewmodel seul sans Golden Path; si package fourni, comparaison exacte. Constructeur source FAT/agrégats inchangé. Nouveau outil audit/viewmodel_rebuild_verify.py effectue vraie reconstruction temporaire et relit chaque ressource, 480 valeurs FOV et agrégat, nettoyage; option Weapons. Pas encore exécuté sur installation, aucun effet moteur/précédence ni CI hébergée.


## Viewmodel verifier decoded digest correction

Rebuild utilisateur 78d0ea0 : FAIL Non-FOV resource mismatch 008a61e1bbc971c6 après retour du constructeur; le vérificateur comparait SHA stocké compressé et SHA décodé du manifeste. Source privée FAT/DAT hash épinglés: flags25313 offset68833988, 1575 octets SHA 420de690503dadd749e754c8d7c0a6b6bf29abb68ecd1fcb3f6ff663afb7e23a; LZO décodé 6328 SHA bf0a7e94e882fb59e9787ff9a7cf5be9820e65621af80f774add880dccf59221 identique manifeste. 166 ressources originales relues avec prototype Python (153 LZO/13 raw), empreinte FNV64 canonique identique manifeste, SHA détaillé dans audit. Correctif indépendant vérifie identité stockée/flags/longueur source authentifiée puis SHA décodé; nettoyage enregistré même en échec. Régression synthétique ajoutée; nouvelle exécution Windows nécessaire, pas de preuve complète ni moteur. Pas de CI hébergée.


## Playable trial priority — 2026-12-04

Stock rebuild user 1a53c6b PASS 406 resources, 166 unchanged (153 LZO/13 raw), 240 targets/480 fields, 3 fixed, cleanup, exact FAT/DAT SHA in audit. User prioritizes playable FOV/DLSS in original Options > Enhanced; stop secondary work. Experimental 95-degree stock archive trial with exact pinned output, closed game, backup receipt, per-file atomic replacement and recovery, no DLL/no DLSS/no menu, fixture added not executed. Actual menu receiver, camera safe live context, primary chain/temporal contract remain blockers. FC4Hook trusted native dump if available separate session as name lead, no F8 substitute or co-loaded diagnostics. No hosted CI.


## Local-only vehicle and mount FOV

2026-12-04 — Développement LOCAL exclusivement demandé par propriétaire. GitHub documentation seulement, aucun code/DLL/asset/CI. Lot local FC4-local-fov-vehicle-01.zip SHA256 a571d0145b9d9204df6239074dc836108b1ec980c0d40c2ac63de5b9428afe6b. Référence privée mod 110/120 ZIP SHA 8c951f185ca830a7273bbf53e9f4857398669c39c591732e210ea361b8e442e1 : 573 ressources décodées, 166 stock HD identiques, 278 paires near-FOV (240 existantes +38); remplacement FC64 non utilisé. Comparaison 312 FCB stock/mod (194 existantes +118 autres), trois paires candidates 120 déjà stock; deux paires réellement modifiées dans 105 archétypes, objet D0558B01 champs D2412148 et 34218EA9 (104 changements dans le second, une valeur déjà 120). 95 véhicules et 10 éléphants identifiés par noms d'archétypes. Noms sémantiques précis des champs et effet jeu inconnus. 105/105 modifiables sans altérer autres octets, 1050 essais de niveaux 75–120 réussis. Outil local vehicle_fov_stage.py + manifeste SHA 2ece29a3ef2ef7155b97b8d742cf1ad45408a6608de3fea8169fff8251ba14ae, lecture originale FAT et SHA compressé/décodé de chaque cible. Reconstruction réelle hors jeu sur patch.fat complet, préfixe réel DAT 22848408 octets avec fichier creux complété à taille d'origine (pas de validation DAT entier), HD original complet épinglé : 271 ressources, 166 inchangées, 210 champs, FAT SHA 039fcea899839c110a8504c4b287df50b3d1d17fd819c524cdf6b24b9dbcedba DAT SHA b728f1b8aaea1b90b5593712b2b0f1bf843282711675d3da7ce6ca3bd6e59063. Aucun effet moteur/précédence/installation. Ne pas superposer à Viewmodel 95; fusion et native menu/DLSS restent à réaliser. Priorité native Options > Enhanced, pas F8, pas de scan répétitif. Les prochaines modifications de code sont livrées localement uniquement, sans push ni Actions.


## Exact-build startup safety gate

2026-12-04 — Runtime startup build gate: packaged diagnostic proxy checks SHA256 of process FarCry4.exe and adjacent FC64.dll once at first opted-in D3D11 call, outside DllMain and before FC4BridgeArm. Bounded CNG streaming, reject reparse file, missing/oversized/mismatched file and other loaded FC64 path if mapped. INIT_ONCE caches rejection, pass-through native D3D result; guard trace/debug reason. Separate fixture-only proxy for existing active WARP/static-import tests; diagnostic kit path unchanged. Added CNG known digest/negative tests, actual packaged proxy unknown-process passive test, Python pin synchronization. This authenticates disk files, not memory, loader race or future FC64 path if not mapped. No release crash classification, selected engine chain or actual gameplay proof; no new hardware test. CI pending. CI247 gate/windows/full-adapter 4/5 success, AVM1 pending at inspection.


## Startup guard trace and CI247 confirmation

2026-12-04 — CI247 (47260511386) completed success, all five jobs, combined FOV synthetic rollback regression validated by gate. Native exact-build guard commit 66659f7 CI248 (47260871512) pending. Include .guard.log in trace reservation and final inventory, extend late-log test; no existing logs overwritten. Actual game authentication and archive rollback still unverified. Keep CI fixture proxy separate from packaged diagnostic DLL. No game capture, runtime activation or hardware requested.


## Native build gate CI regression correction

2026-12-04 — CI248 four jobs success, gate failed only test_native_build_pins_match (200 audit tests, 1 fail, 1 skip): assertion omitted [] in C++ declaration, not a hash mismatch. Windows log confirms 41/41 tests, including new CNG SHA test, packaged proxy unknown-build passive and fixture active/static imports. CI249 gate repeats failure before this fix; other jobs pending at inspection. Fixed assertion to include [] and independently compared both 64-digit pins from Python and C++ sources. CI250 pending; no game or hardware proof.


## Second DLSS architecture proposal — review

2026-12-04 — CI250 4/5 success, remaining not confirmed on 387858b. Google second DLSS proposal reviewed against pinned Streamline 625db07d4bca5abc67d781c42af7e7fb0761f1b6 and OptiScaler 9e0e8b718349e7bf2ea01540db07bc8a1043e744 (GPL-3.0). No code reuse or runtime change. Retain existing Streamline backend and native menu target. Motion normalization: mvecScale (1,1) for already compatible normalized values, (1/W,1/H) for pixel values; raw NDC-to-UV displacement may require (0.5,-0.5), conditional on producer convention and direction, not (W/2,-H/2). Existing CPU comparator implements these distinctions; actual producer and SDK submission unverified. Native jitter first, unjittered SDK matrices, pixel jitterOffset; no blind CB mutation. No blanket RT resize, RGBA8 HUD heuristic or MSAA sample-count rewrite. CI220 exact resolve reads Texture2DMS twice; changing only texture descriptor breaks that shader contract. v0.55 bands observed even with spatial preview off; root subresolution remains quarantined. SDK optimal dimensions, not hardcoded ratios; distinguish rounded extents from exact aspect in future engine mapping, do not relax readiness gates without evidence. DLAA first; SR only after resource provenance, effective viewport/scissor/UV/texel-size dependencies and native-output coverage established. OptiScaler D3D11 NGX source is reference only: existing input API routing does not supply Dunia geometry, motion or native menu. No new hardware test.

References: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideDLSS.md ; https://github.com/optiscaler/OptiScaler/blob/9e0e8b718349e7bf2ea01540db07bc8a1043e744/OptiScaler/upscalers/dlss/DLSSFeature_Dx11.cpp ; https://github.com/optiscaler/OptiScaler/blob/9e0e8b718349e7bf2ea01540db07bc8a1043e744/LICENSE .


## Primary-chain callsite provenance

2026-12-04 — CI250 4/5 success at inspection. Primary-chain discriminating evidence: extend existing opt-in startup CSV with caller_module and return_rva for factory_create and first observed Present entry/success (only executable image addresses in process EXE or FC64; other/null/stack unknown, no raw pointer/path/stack). Split TEST entry from non-TEST entry to avoid masking first ordinary Present on the same chain/thread. No new hook or selection heuristic, no SDK activation, bounded 64-event trace unchanged. Existing WARP alternate-chain fixture now checks caller provenance and TEST/non-TEST separation. Need exact private binary to resolve observed return RVA to a real callsite and analyze owning-pointer decisions; Library title search for FC64.dll, FarCry4.exe and GFSDK_TXAA.win64.dll returned no results, not proof of absence elsewhere. Caller is a lead, not lifetime/quiescence or selection proof. No new user session requested before grouped prerequisites. New CI pending.


## Exact-build linkage and return RVA

2026-12-04 — New static engine linkage mode in existing audit/game_preflight.py: --engine-linkage authenticates FarCry4.exe, FC64.dll and GFSDK_TXAA.win64.dll using existing exact SHA pins, parses named/ordinal exports, distinguishes forwarders from executable section candidates, correlates normal/delay TXAA imports by name or ordinal; optional --startup-csv maps bounded caller return RVAs to x64 PE exception-table runtime-function ranges using return RVA minus one. No guessed CALL start, bytecode, disassembly, SDK hook, game write or execution; real ABI/ownership remain unknown. Tests cover export/forwarder, malformed ordinal, range boundaries, exact-pin refusal and CSV provenance. Existing preflight default unchanged; script already part of diagnostic kit. Real three binaries and new startup CSV unavailable here; no request for hardware until grouped prerequisites. CI251 gate/Windows/full-adapter 4/5 passed at last check; AVM1 pending. New CI pending.


## P1 availability and next offline evidence

2026-12-04 — CI252 (47262704454) 5/5 success on 59d2b7b; CI251 Windows 41/41 and gate/full-adapter passed. P1 availability: existing settings/stage.py plan now emits setting_availability for all 36 keys from canonical dependency register, separate requested value, applicability, diagnostic evidence and native-menu availability. Only requested fps is marked experimental (actual diagnostic observation); fps_latency, DLSS/DLAA, profile/archive backend results remain unavailable in target menu. No native option selectable, no activation, preserve all requested values. Native-size DLAA does not require smaller render geometry; SR does. Regression checks 36-key coverage, inactive child, all defaults, diagnostic-vs-native scope, and DLAA/SR dependency difference. No change to settings schema, profile edits, Lua or native game code. P1 native UI binding remains open. Crash recovery cannot count launcher exit or missing report; actual main-chain stable boundary and confirmed process termination source still absent, no fake implementation. Next necessary offline input: run python audit/game_preflight.py <bin> --engine-linkage on local exact files and return JSON only; no launch, no proprietary binaries published, no new hardware test. New CI pending.


## Actual TXAA static linkage

2026-12-04 — Actual user FC4-engine-linkage.json read and SHA256 df564be4605c503bbc908162e3ce2fdf271871f0935c41ef426fd9e65b3ac4cd, 2308 bytes. All three reported hashes match pins (no independent original binary read). FC64 normal import TxaaResolveDX; direct executable export ordinal 5 RVA 0x3820, not newer GFSDK_TXAA_DX11_ResolveFromMotionVectors. NVIDIA historical GameWorks presentation page 13 confirms name/resolve role, not ABI: https://developer.nvidia.com/sites/default/files/akamai/gameworks/CN/GameWorks_en.pdf#page=13 . Archived metadata only in audit/dunia-engine-linkage-2026-12-04.json. Corrected filter, contract review now proves static linkage only, six actual SDK rules remain unknown. New optional --txaa-callsites under --engine-linkage maps normal IAT slot and bounded executable-section FF15/FF25 RIP-relative reference candidates to unwind ranges; byte-pattern matches, not decoded instruction boundaries or ABI. No raw bytes, no hook, no game execution. Tests verify matching, wrong slot, non-executable region, old report scope. Next offline report: --engine-linkage --txaa-callsites, no repeat of original-only inventory; exact ABI/header or independently verified callsite dataflow still required. CI253 4/5 passed at inspection, AVM1 pending; new CI pending.


## Bounded TXAA stack provenance

2026-12-04 — User FC4-txaa-callsites.json read (2660 bytes, SHA256 557380d99f658530aced76996bc409863ba14a00ff7583511cd3f62548b5bc13). Exact reported pins and TxaaResolveDX linkage unchanged; FC64 normal IAT RVA 0x470e070, no FF15/FF25 RIP-relative encoding candidates. Negative limited scan, not absence of calls. Archived metadata in audit/dunia-txaa-callsites-2026-12-04.json; contract records slot/count while actual call and ABI remain unknown. CI254 4/5 success; gate failed only test_export_and_return_location (204 audit tests, 1 error, 1 skip); local variable shadowing overwrote candidate list during exception-table mapping. Fixed and added combined IAT/range regression. New distinct opt-in --startup-identity --txaa-provenance diagnostic captures up to eight call stacks of 24 frames at exact known TXAA shader binding/draw, one verified actual bound PS per matching episode, up to 1M bind attempts; no new detour or call to unknown ABI. Both loaded FC64 and TXAA disk hashes checked once at diagnostic initialization, no in-memory attestation; CaptureStackBackTrace records only executable-image FC64/TXAA return RVAs, no argument dereference, raw pointers or code bytes. Unknown/missing stack not negative proof. Same startup session, no manual trigger, no DLSS, no shader/geometry change; normal diagnostic mode unchanged; test helper WARP and env regression. Need actual grouped session only once prerequisites met, no repeat of static scan or CI231 unchanged. CI pending, actual primary chain, real call ABI, raster jitter and native menu remain blocked.


## TXAA stack provenance post-processing

2026-12-04 — CI255 (47264639494) all five jobs success on 6d6f64d, including fixed PE regression and Windows diagnostic stack helper; no actual game stack capture. Extend existing game_preflight --engine-linkage with --txaa-stack-csv: strict 8x24 bounded CSV parser, per-sample identity/order/depth checks, reject mixed process logs, map both FC64 and TXAA return RVAs on SHA-pinned disk images to unwind ranges, flag candidate range containing TxaaResolveDX export, correlate startup event sequences by PID/TID only. No direct call, ABI, frame, chain, or activation attestation. Empty header yields zero samples, no absence claim. Tests for exact mocked linkage, resolve range, thread correlation, process mismatch, malformed CSV. No runtime change. Prior zero FF15/FF25 result archived, not rerun. Next discriminating real evidence is grouped phase-A native startup + TXAA shader stack with unchanged native rendering; no SDK activation, no repeated static campaign. Other phases remain blocked and must be skipped until their prerequisites; actual native selection, raster jitter, ABI, crash classification, menu receiver unresolved. New CI pending.


## Actual CI255 startup provenance

2026-12-04 — CI256 (47265073807) all five jobs successful on e2025cb. Actual user FC4-Provenance-255.zip inspected, 1489 bytes SHA256 d6d98643d4f766557011f38eacd86f1577b220a4e3ff28d6e52261dd3bab1a11; five files, normalized summary audit/dunia-provenance-ci255.json with per-file hashes, no raw game code. Guard game_build_verified, txaa_provenance_ready and draw_hooks_ready observed. 38 startup events, 11 observed device IDs, 3 chains same device/window, 3840x2160 format 87. Factory return RVAs 0x1931CB (chain1), 0x193488 (chain2/3); normal Present return RVA 0x196B8F for all three on diagnostic render thread; test Present chain3 return RVA 0x185FC5 on startup thread. Thus normal Present caller alone is not a unique selector. Success recorded chain1/3, chain3 diagnostic followed, not engine ownership. TXAA CSV header only, zero stack rows despite ready; no actual TXAA profile, known shader creation/bind/draw coverage, or cleanup receipt in archive. No negative inference about public resolve or successful Present chain2. Contract review adds scoped counterexample and empty trace facts, all actual SDK rules still unknown. No runtime changes, no new game run. Next offline analysis of already captured four return RVAs using CI256 game_preflight --engine-linkage --startup-csv --txaa-stack-csv (no --txaa-callsites); original pinned images only local, return JSON only. Must determine actual function ranges and owner dataflow, not select by return address. No repeat CI255 capture without improved discriminating evidence. Crash recovery, ABI, menu receiver and actual temporal contract remain blocked. New CI pending.


## Disk mapping evidence and scoped section classification

2026-12-04 — CI257 (47266044637) completed success on fb5af5d. User FC4-engine-functions.json inspected locally, 5858 bytes SHA256 d619834cb2e3cac86a9db22cb575b705b24f589d35a29e9aa29368cc8d4b682a. All three reported pins match; four FC64 return RVAs from CI255 all executable=false and runtime_functions empty under previous file-backed PE parser, TXAA stack remains 0. Archived metadata audit/dunia-engine-functions-2026-12-04.json; contract records scoped 0/4 mapping, not proof of absent runtime code, packing, protection mechanism or actual call. game_preflight now distinguishes virtual extent, physical raw coverage, execute flag, ambiguous/no section, exception-directory metadata and separately scoped unwind candidates without file-backed code. Existing activation gates unchanged. Regression covers virtual-only tail, missing section, non-executable raw data, raw padding and separate unwind lead. No runtime change or memory dump, no request to repeat CI255 or IAT scan. Need discriminating section metadata before concluding static route unavailable; no owner or ABI inferred. Native menu, crash recovery, temporal and primary-chain proofs remain blocked. New CI pending.


## Virtual-only section evidence and TXAA coverage

2026-12-04 — CI258 (47266739303) five jobs successful on 8613c48. User FC4-engine-sections.json read directly, 7923 bytes SHA256 dd52ea9232fae943ffadf384cde77643677a3801e2c4deef4aacc62c9622953a. All pins reported matching. Four FC64 return RVAs in section 0, RVA 0x1000, VirtualSize 39724948, SizeOfRawData 0, execute flag true; exception directory 114930784/2857872 bytes (238156 entries) parsed. Unique unwind candidate ranges: TEST 0x185FA3–0x186008, factory1 0x193100–0x193314, factory2/3 0x193348–0x193648, normal Present 0x196AB0–0x196FBD. Metadata only, no code mapping, no mechanism inferred. Archive audit/dunia-engine-sections-2026-12-04.json; contract records scoped virtual-only 4/4 and unwind leads 4/4, file-backed mapping still 0/4. Close direct static instruction scan at these sites; do not repeat or attempt to reconstruct absent code. To discriminate CI255 header-only stack, existing opt-in TXAA trace now emits .txaa-coverage.csv with up to 8 cumulative snapshots on successful selected diagnostic-chain Present (1/30/120/600/1800/3600/7200/14400), existing shader creation/drop and context bind/draw counters, examined/matched binds, checked/mismatched draws, stack attempts, budget and chain changes. No new hooks, no argument or memory dump, no changes to normal rendering, no claim of ownership or actual GPU execution. Missing snapshots do not prove absence; context conflict may stop selected checkpoints. Tests schedule and final inventory; no new game test requested. Next review CI, then distinct grouped evidence only after prerequisites; actual ABI, primary chain, crash recovery, menu and temporal contract still blocked. New CI pending.


## Coverage interpretation and cleanup summary

2026-12-04 — CI259 (47267400553) at inspection 4/5 jobs successful (gate, AVM1, both full adapters), Windows still in progress; do not call green. Re-read actual CI255 hooks.log: ready, render_thread_selected, alternate_present_candidate, present_chain_followed; no logged context_used_by_second_thread, but absence not proof. Fix TXAA coverage checkpoint ordering: after original successful selected diagnostic-chain Present, on selected thread, CPU-only checkpoint before conflict early return; no D3D work after conflict. Stack file failure or module identity change closes stack handle independently, retains coverage for discrimination. Add strict bounded Python coverage parser and scope-only classifier, validates schedule/identity/cumulative counters/budget/match bounds; correlation only, no game activation. Guided startup session now reserves all output paths before install and writes exclusive .session-summary.json after completion/interruption with cleanup status, case-insensitive temporary DLL/receipt absence, provisional/final log inventory, initial process exit not crash classification, optional coverage interpretation. No original profile/path contents in summary. Existing tests extended for coverage malformed rows, correlation, summary and cleanup scope; no new game capture. New CI pending; exact ABI, primary engine ownership, menu and temporal remain unproven. Static FC64 instruction route closed; no repeated scans or proprietary code reconstruction. Need next real discriminating grouped session only after CI and explicit criteria; no activation.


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


## CI265 — validation scope and next discriminating evidence

2026-12-04 — CI264 (47277631083) and CI265 (47278139398) verified completed, 5/5 jobs each; CI263 cancelled, superseded for integrated build coverage, not retrospectively passed. CI265 exact source 078999de8392b8984d2d01b5359368a5f0911aa4, all gate audit/settings/generated checks, Windows native build/tests and guided fixture, both full adapters and AVM1 succeeded. Artifact fc4-experimental-diagnostic-v0.55-windows-x64 id 15813748317, 340122 bytes, not expired at inspection. These are CI/fixture results only, not actual game activation. CI262 mode0-only and offline unwind campaigns closed within scope; no repeat. Next discriminating real capture: use exact CI265 artifact, fresh directory, native TXAA x2 (not x4 for comparability), native resolution, same offline solo save, --startup-identity --txaa-provenance; press Enter only after loading, return to active camera movement, close normally and confirm complete cleanup. Require marker requested/observed, positive examined-bind delta after baseline in same diagnostic epoch, no context conflict, exact stack/descriptor join, report all sampled modes and quota/budget scope; seek mode 8–11 three-input candidate, expected t0 2x/4x according to variant, t1/t2/RTV0 single sample and equal extent. A missing candidate is inconclusive, not evidence of absence. No texture identity, last writer, temporal encoding, primary ownership, actual ABI or SDK activation inferred from descriptors. Independent menu receiver and crash classification lack new discriminating source evidence; no repeat of closed scans, no speculative hooks. Combined FOV archive game trial remains separate (real effect and rollback pending). No runtime changes in this verification.


## Combined FOV trial safety

2026-12-04 — Independent FOV safety track: user CI262 ZIP matches archived SHA256 643eca9795b3362d10f7ac611c1cc6bcf5b9af2ddeb7ea7c7a9def5dbbcca076, eight files, no reopen. Add explicit opt-in install --combined --rehearse-rollback to existing audit/viewmodel_game_trial.py: reuse one pinned 511-resource reconstruction, existing verified backups and replacement/recovery path; deliberately interrupt after first real archive replacement, restore and verify both original SHA256 values, recheck game closed and receipt before final pair installation. Recovery failure stops final installation and retains receipt; no auto game launch or activation. Two synthetic regression tests cover exact transition order and recovery failure. CI pending, local full repository unavailable; no actual game archives modified or hardware test repeated. Real combined rollback and observed FOV effect still pending. Keep CI265 TXAA artifact and capture criteria unchanged; group future user interventions when practical. No new SDK or hooks.


## Shared process closure safety

2026-12-04 — CI266 (47279388270) on 0df4a07 completed 5/5 success; gate 11/11 CTest, 215 audit tests (214 passed, 1 skipped), 49 settings tests. Combined FOV rollback rehearsal fixture passed; real pinned archive rollback/effects still unknown. Shared process closure guard previously accepted empty or malformed successful tasklist output. Require nonempty strict five-column CSV, ASCII numeric PID and session, no stderr, 20-second timeout, fail closed on invocation/parse failure. Preserve known game/editor process matching; no claim of exhaustive launcher detection or exclusive lock. Guided diagnostic rechecks after consent; archive replacement rechecks immediately before os.replace, including restoration. Four new regression cases cover valid/running process, invalid/failed inventory, guided consent race, archive mutation refusal. This reduces but cannot eliminate restart race; user must keep game/launcher closed. No rendering/SDK changes, no actual game files touched. New CI pending; existing CI265 capture remains valid for runtime evidence. No repeated hardware test.


## Minimal FPS runtime overhead

2026-12-04 — CI267 (47279856517) on 245889f completed all five jobs success; gate 11/11 CTest, 219 audit tests (218 passed, 1 skipped), 49 settings tests. Runtime: StartupTrace previously acquired an exclusive SRW lock even for already-recorded event IDs; atomic relaxed seen mask and locked recheck preserve first-event reservation while avoiding repeated locks. Explicit presentation-only FPS host skips diagnostic draw-event calls entirely; existing atomic last-result status retained, one-time startup diagnostics unchanged. No retained swapchain backbuffer, extra hooks or SDK activation. FPS overlay resets stale timing on QPC failure; portable FpsMeter resets on changed timebase and avoids signed overflow in 2*frequency threshold; extend portable regression for clock change, invalid/large frequency. Existing WARP presentation and overlay tests cover forwarding/state/resize. New CI pending, no measured FPS gain or actual game primary-chain proof. CI265 TXAA capture and combined FOV actual trial remain pending, no repeat of closed campaigns. Actual crash classification and menu receiver still blocked. No new hardware request in this batch.


## CI268 evidence gates

2026-12-04 — CI268 (47280524769) on 215b513 completed 5/5 success, portable CTest 11/11, audit 218/219 (one skipped), settings 49/49, Windows native 41/41 plus Python suites 23/13/4. Latest exact diagnostic artifact 15815281951 (341143 bytes, not expired), supersedes CI265 kit for next distinct TXAA capture: same reserved stack budgets/descriptors plus closure and trace optimizations; do not repeat CI262 or generic RTX. Reviewed archived FEU receiver/navigation, CI231 and CI262 function membership and private FOV combined proof; no new native receiver, actual ABI or pre-use primary-chain evidence. Stop peripheral work without discriminating input. Group two independent phases in one user session, not one game process: A stock native TXAA x2, original resolution and same save, CI268 guided --startup-identity --txaa-provenance, gameplay marker after load, positive coverage delta, reserved modes and view rows, complete cleanup. B only after A cleanup, current source audit/viewmodel_game_trial.py status --combined; proceed only original pair and absent receipt, then install --combined --rehearse-rollback --confirm-experimental, verify rehearsal and installed hashes, launch without diagnostic DLLs, observe weapon/vehicle/mount FOV and ADS/cutscene behavior, close, restore --combined --confirm-experimental, verify original hashes and retain backup. Stop on any foreign/partial/invalid state or failure; no automatic overwrite or co-loading. Return A ZIP and B console JSON/observations only, no proprietary archives or saves. This is a bounded intermediate evidence session, not the final multi-feature release validation. No claim of new game function or FPS gain. No code changed in this checkpoint.


## CI268 TXAA capture result

2026-12-04 — User CI268-labeled ZIP received, 3890 bytes SHA256 75fdf4d6b1e2d69dee2cf27dbc15ffcbbc7a5cf691357d37146c4346324cf34b, nine files read. Archive scope closed; no identical repeat. Marker observed, same epoch1/process/render thread, 293539 examined binds, 447 matched and checked draws, zero mismatch/conflict, no registry drop or bind budget exhaustion, checkpoints 1/30/120/600/1800. Two exact joined mode0 stack/views snapshots, same PC sequence as CI262 ignoring depth, TXAA RVA 15023 in previously mapped resolve range. All 3840x2160: t0 FP16 RGBA 2x, t1 format21 depth-compatible 2x, t2 FP16 RGBA 1x, RTV0 FP16 RGBA 1x. Mode0 declares no texture inputs; no actual access, identity, last writer, ABI, main-chain or temporal contract inferred. 447 matched draws do not establish mode distribution; resource-bearing modes not sampled, not proven absent. Cleanup complete, actual exit not classified. FOV status failed 'Invalid Far Cry 4 installation' before modification; first re-establish $game in current PowerShell and verify bin/FarCry4.exe, bin/FC64.dll and data_win32 archive pair. Only original+absent receipt permits rehearsal. No code changes, no new CI or activation. Next discriminating work: inspect exact mode selection/resolve binding path offline, not another equivalent TXAA capture.


## Combined FOV staging compatibility

2026-12-04 — User FOV status succeeded after resetting $game: exact original FAT/DAT SHA256, backup absent. Combined install then failed before backup/consent/replacement in real settings/rebuild.py because installer temporary staging was under game root. Fix audit/viewmodel_game_trial.py to stage in sibling directory under resolved game root parent, fail if no external sibling possible; preserve original rebuild guard, pinned hashes, verified receipt and same-directory atomic replacement. New regression enters actual settings.rebuild.rebuild, mocking only private native generation, asserts external path and 240/120/120 mapping, cancellation preserves original pair/no receipt and cleans stage. CI pending; actual archive reconstruction/rollback/game effects not yet tested after fix. No TXAA repeat, no runtime changes.


## Actual FOV trial outcome

2026-12-04 — CI269 (47282596440) on fd072db completed 5/5 success; gate CTest 11/11, audit 219/220 (one skipped), settings 49/49. User real 511-resource 95/120/120 trial installed, deliberate interruption/rollback verified original hashes, final restore original_restored=true backup_retained=true, final status original with both pinned SHA256 and verified receipt. User impression of no change; functional outcome inconclusive/negative subjective, no A/B telemetry. Close real installation/rollback campaign within scope; no repeat of same install. Near weapon FOV differs from world FOV; vehicle pair semantic identity uncertain. Source 194 patch +46 multicommon weapon targets and 105 patch vehicle/mount targets added to patch_hd; actual lookup priority or active camera override unknown. Add read-only --combined-baseline to existing audit/viewmodel_payload_probe.py, reusing authenticated stock readers and exact 95/120/120 map, aggregate original and delta histograms per field/group and resources changed; no rebuild, payload output, or game launch. New regression for zero/increase/decrease and malformed inputs. CI pending. Baseline comparison distinguishes unchanged/small field delta from lack of visible effect but not precedence versus runtime override. Retain verified backup, no reinstall. Next proof if substantial deltas: actual camera or resource selection; no guessed engine hooks. TXAA campaign unchanged.


## FOV baseline and engine evidence

2026-12-04 — CI270 (47283557831) on bb9ae17 completed 5/5 success; portable CTest 11/11, audit 220/221 (one skipped), settings 49/49. User baseline JSON 3795 bytes SHA256 bde35ed75d63b980fa9a9e255d53941e9059d120c1e51eb046c9826d3c61e2e3 directly inspected. All 345 resources have at least one changed field; 689/690 fields increase, one vehicle field already 120, zero decreases. Mean deltas viewmodel near +27.9375 / drive-and-shoot +28.08333; vehicle candidate pair +35.26316 / +9.02106; mount +45.00001 / +30. Original modal values 65/65, approximately 85/110, 75/90; requested modal 95/95, 120/120, 120/120. This rules out generally unchanged or tiny archive field edits, not visual sensitivity or camera interpretation. User previously perceived no effect; no controlled A/B or actual resource lookup proof. Do not repeat baseline/rebuild/install/rollback campaign, keep original archives and verified receipt. World FOV not tested. Next discriminating evidence: actual script-thread camera setter binding (CAPI_Player.SetPlayerFOV / SetPlayerNearFOV as corroborated in prior pinned public source), effective projection or verified live resource selection; no guessed addresses, no FC64 mutation, no third-party F8 UI. Native receiver remains unverified. No new code or CI in this checkpoint; no new user test until concrete engine evidence path.


## Owner camera choices

2026-12-04 — Owner requests FOV choices up to 120 degrees. Policy for future native Enhanced: independent world 50..120, weapon/vehicle/mount 75..120, step 5, Original/preserve for each, ADS separate. Lower bounds and step follow existing controlled adapter/archive conventions; no engine angle-axis or limit inferred. Updated existing EnhancedFovNative.lua world maximum from 150 to 120 and validate step 5 for both world/weapon requests; release semantics unchanged (only owned override), all endpoints and step choices regression-tested in fixture code; CI pending. Existing archive vehicle/mount/viewmodel choices already 75..120 by five. Existing FOVScaleFactor percent profile schema 100..175 preserved and not interpreted as degrees. No new settings key, actual native menu binding, script host, vehicle setter or activation. Prior pinned FC4Hook source confirms candidate CAPI names and script-thread host, but not actual runtime binding or license for copying upstream implementation. No repeat of closed FOV/TXAA campaigns; retain original archives. Need actual verified script entry/receiver before calling setters in game.


## Camera resource activity evidence

2026-12-04 — CI271 (47415299252) on 562c6c0 completed 5/5 success; gate CTest 11/11, audit 220/221 (one skipped), settings 49/49, Lua FOV fixture passed. Owner 120-degree cap validated in controlled host only. Examined pinned public FC4Hook 1587cbb3b771ba9a2da4a6bfd97a281a177c7184 src/game.cpp L906–1030, L1080–1090, src/vfs.cpp L362–556/L780–795 and src/extract.cpp L169–185, src/page_file_activity.cpp L9–30. Source describes script-thread protected dispatch with VM identity checks and same-thread idle message-pump fallback; separate watcher mutates hook state, not adopted. Source comments describe globally sorted archive priorities patch_hd=0, patch=1 (lower first); this weakens reversed global priority hypothesis but is not actual player resource selection or per-world priority proof. File Activity records path-to-ID requests and nonnull resource creation once per ID, separate animation package events, loose-mod annotations not archive winner evidence. FAT ID construction agrees with project's two high/low u32 representation; no byte swapping. No upstream code/signatures/offsets copied, no license for FC4Hook implementation assumed. Add original offline audit/fov_resource_activity.py accepting existing third-party file_log.txt, bounded size/rows, exact 345-key match grouped by camera kind, unique path vs creation vs package counts and annotations, no paths, no payloads, no hooks, no claims of coverage or winner. Three synthetic tests added; CI pending. Only if a compatible FC4Hook installation already trusted/used, an existing native dump or File Activity log is useful; no instruction to install or co-load with diagnostics, no repeat of FOV trial. Actual native script host/receiver and effective camera remain blocked. No new game activation.


## TXAA mode distribution evidence

2026-12-04 — CI272 (47416006171) gate, AVM1 and both full-adapter jobs success, Windows running at inspection; last fully verified CI271. TXAA evidence gap from CI268: 447 matching direct draws but only two mode0 samples, no distribution of all matched draws. Extend existing diagnostic-only coverage CSV with 12 cumulative confirmed direct-draw counts by exact shader mode, same owner, existing 1M bind and 8-stack caps, same checkpoints, no extra GPU query, no new hook or file, legacy parser compatibility, validate sum equals checked minus mismatches and monotonic per-mode counters. Zero is scoped to recorded matched draws, not proof of absence. Add parser regression for valid mode counts and inconsistent totals/monotonicity. Integrate archived CI268 evidence into existing CPU contract review; six actual SDK rules remain unknown; no resource-consumption or ABI claim. No new test requested, no repeat of CI268; next grouped session only when other discriminating prerequisites ready. FOV 120-degree limit unchanged, original archives retained, native camera/menu still blocked. New CI pending.


## CI273 verified evidence gate

2026-12-04 — CI272 (47416006171) on 3efe375 completed 5/5 success, gate CTest 11/11, audit 223/224 (one skipped), settings 49/49. CI273 (47416465938) on 252def6 completed 5/5 success, gate CTest 11/11, audit 224/225 (one skipped), settings 49/49, Lua FOV fixture passed. Exact new diagnostic artifact 15884482077, 342716 bytes, not expired at inspection. Per-mode draw counters now CI validated, no new game capture. Re-reviewed original native receiver evidence, native-navigation evidence, and exact disk sections: observed FC64 return PCs in executable-flagged virtual-only section, no file-backed instructions; no repeat of disk scan or inference of loaded ABI. Existing v051/v055 depth/motion camera samples remain matrix candidates, not actual raster or near-camera proof. Library title search for natives.txt, file_log.txt and FC4Hook returned no results (not proof of absence). Next minimal independent input: if present already on owner's PC, existing bin/fc4hook/dumps/natives.txt and file_log.txt, optionally locally analyze with existing audit tools; no installation, no script execution, no co-loading or new FOV archive trial. A native dump can establish reported names/types only, File Activity can establish reported IDs/creation only. If unavailable, need a verified safe host/receiver route or separately justified targeted runtime session with new discriminator; do not generate more peripheral wrappers or request equivalent CI268/RTX tests. No game activation; FOV cap remains 120. This checkpoint is documentation only [skip ci].


## Third-party native names and target activity

2026-12-04 — Owner reports both local FC4Hook dumps absent and no output from requested top-level loader/ASI inventory (not exhaustive). Uploaded FC4Hook 1.24.0 RAR, 5396206 bytes SHA256 92f4535f35ddd343f07c722a53a350f1989ada163cc4eb007d7496b308a461c7. Direct bounded extraction of selected files via libarchive, no execution. Unexpectedly includes both existing third-party logs; no install necessary for this stage. Native dump 7635 unique rows (1468 C,6167 L); existing identifier grammar accepts 1871 (1468 C,403 L), ignores 5764 other Lua names, zero malformed beyond permitted ignored syntax. Reports C entries Set/GetPlayerFOV and Set/GetPlayerNearFOV under CAPI_Player, BlendAndRestoreFOV, Game.ChangeFOV, GetLocalPlayerId and UI movie/event functions including RegisterGSFUiEventListener, UILoadMovie, UISendEventToPlayer. No explicit resolution/temporal keyword match in dump; not absence proof. File log 173687 rows incl one header, 41225 path requests, 47466 creation rows, 84996 package events, zero malformed under existing grammar. Local independent Python correlation using pinned target keys, verified viewmodel canonical SHA: all 345/345 IDs requested, CEntityArchetypeRes creation for 75/240 weapon, 28/95 vehicle, 1/10 mount (104/345 total), no matched loose annotations. Another installation, no exact FC64 hash/session identity, no active-player camera or archive winner proof. Bundled startup log reports patch_hd priority 0, patch 1, patch_chn -1, loose -3 and 135 loose files, live Lua bridge; not user's build proof. Package README 1.13.5 vs changelog/log 1.24.0, bundled autorun and gun mod assets plus enabled mod entries; ASI x64 DLL lacks PE certificate table, no ASI loader included, authenticity/safety unverified. Do not install whole archive, no code copied/redistributed. Archive/log analysis closed in stated scope; next seek actual native script-host/receiver semantics for these reported names, not another archive trial or native dump of same package. FOV max 120 unchanged; no game activation; documentation only [skip ci].


## Named original Lua references

2026-12-04 — Distinct follow-up of bundled scripts, not repeat of logs: directly scanned all 24 .lua files (117657 bytes) in uploaded FC4Hook 1.24.0 RAR without executing. Only 46_cheats_world.lua references existing world/near setters and world getter; no usage of new GetPlayerNearFOV, BlendAndRestoreFOV, Game.ChangeFOV or selected UI event/movie APIs. Exact web searches found no usable examples. Pinned public Open-Source-Modding/FarCry4-File-Lists common blob cbf247be8873a18ae2ae6f771026c5ba1190ab48 names 12 Lua resources; patch blob c9f890121553d189a3664e74e0867f7ca2b0f842 names 657 (324 debug). Prior common heuristic reviewed 13 candidates, no patch Lua coverage. Add audit/lua-native-targets.json (CRC64 IDs of public paths only), audit/lua_native_references.py and three tests: authenticate original common/patch FAT and DAT SHA256 from archived source audit, read only 669 named records using existing LZO decoder, bounded decoded sizes and total, report exact 19 native name tokens, resource SHA and omissions; no script source/bytecode exported, no execution, no inferred signatures. Need user's local original archives for actual scan; no accessible matching source volumes found by Library title search. CI pending. Command: python audit/lua_native_references.py <game/data_win32> --output <new-json-outside-game>. This is a new exact-symbol inventory on patch Lua, not FEU/receiver scan repetition. Only if hits, next private inspection of selected call instructions/arguments; no guessed callbacks. FOV cap 120 unchanged, no runtime activation or FC4Hook installation.


## Actual original named Lua inventory — closed within scope

2026-12-04 — CI274 (47419171198) on 98f07ee completed 5/5 success, gate CTest 11/11, audit 227/228 (one skipped), settings 49/49. Actual owner report FC4-Lua-Natives-20261204-213053.json directly read, 2747 bytes SHA256 e8878a3a48af62de08104a593354933de2bb706fff1dc5dd38aea8713a09cca9; four reported archive hashes match audit pins, all five hit IDs in pinned patch manifest; original archives not independently read here. Common 12/12 compiled; patch 657/657 (333 compiled, 324 text candidates), 29504226 total decoded bytes, no missing/omitted. All five compiled patch hits report only CAPI_Player and GetLocalPlayerId. No reported exact FOV setters/getters or UI native tokens in the 669 named resources. Token references are not executed calls, signatures, or proof of global absence; unnamed/other archives outside scope. Close named Lua inventory; do not repeat. Evidence docs/evidence/lua-native-references-2026-12-04.json. Five hits can support targeted private instruction/argument inspection for player identity only, not setter or menu ABI. Do not request that inspection as a complete camera/menu solution. Need an independently verified script-thread dispatch and effective camera setter/getter, or actual engine resource selection; native menu needs actual Scaleform receiver registration, primary chain/temporal/startup remain independent blockers. Prior TXAA and FOV campaigns remain closed. FOV cap 120, no game writes, no installation or activation. Documentation/evidence only; no additional runtime changes or new hardware request.


## Fail-closed diagnostic configuration

2026-12-04 — Fix actual packaged diagnostic proxy configuration fail-open: previously FC4BridgeArm preceded required report validation and missing path or failed ScheduleReport left bridge Armed. Require new absolute report destination with existing parent (GetFileAttributes reports FILE_NOT_FOUND) before arm; on schedule/discovery/marker failure stop on the same owner before forwarding first graphics creation. INIT_ONCE retains rejection, no late activation. WARP fixture armed test now supplies new temporary report; four new existing-fixture cases missing/relative/existing report and invalid marker verify passive forwarding and no rearm after correcting environment. Unknown-build gate remains unchanged; no game DLL or archive writes, no new hook/SDK path. This closes a concrete configuration safety defect, not real startup crash classification or release readiness. CI pending; no Windows execution claimed locally. Native menu, primary chain, FOV, actual temporal contract and confirmed crash recovery remain blocked. FOV cap 120, no new user test.


## Post-attach diagnostic rollback

2026-12-04 — CI275 (47420579981) on d64b286 completed 5/5 success: Linux CTest 11/11, audit 227/228 (one skipped), settings 49/49; Windows native CTest 45/45 including all four invalid proxy configuration tests, Python 23/13/4. Fix post-attach initialization failure in bootstrap.cpp: previously rejected render discovery or Present observer left draw hooks installed; manual observation pause failure was ignored. On these mandatory setup failures set AttachFailed, stop on the startup owner before returning native creation result, log attach_rollback, retain failed ownership if removal fails; no automatic reattach. Existing WARP proxy fixture adds single-threaded device discovery rejection case, checks native device and context remain valid, Idle after rollback and another ordinary device stays passive. No game launch, no SDK activation; observer/pause failure paths not independently fault-injected. New CI pending. Crash classification, release guard/log, effective camera, actual Scaleform receiver, primary chain and temporal contract still blocked; FOV cap 120. No new user test.


## Positive crash-event correlation

2026-12-04 — CI276 (47421113625) on d0480d3 completed 5/5 success; Windows native CTest 46/46, including new single-threaded discovery rollback, Python 23/13/4. Positive actual-game crash evidence route: Microsoft Application Error 1000 (https://learn.microsoft.com/en-us/troubleshoot/windows-server/performance/troubleshoot-application-service-crashing-behavior) and wevtutil documented read-only XML query (https://learn.microsoft.com/en-us/windows-server/administration/windows-commands/wevtutil). Extend existing verified-build guard log only with process creation FILETIME from GetProcessTimes; old logs remain unclassified. After final complete diagnostic cleanup, query up to 256 Application Error 1000 events from last 24h via local wevtutil, match exact process PID + creation time + expected FarCry4.exe path, provider and level, unique record; export only record ID/exception code and status, no raw event log/path/dump. Missing/ambiguous/error remains unclassified; never infer normal exit, startup phase, cause, consecutive failures or enable automatic counting. Regression checks legacy/verified identity, PID reuse, wrong path/provider/level, duplicate and absent events. No crash injection, no new game test, no persistent recovery activation; real event correlation and stable primary chain remain open. CI pending. FOV 120, native menu and temporal gates unchanged.


## Guarded crash scope and query encoding

2026-12-04 — CI277 (47421675424) on 4c25e21 completed 5/5 success; Linux CTest 11/11, audit 229/230 (one skipped), settings 49/49; Windows native CTest 46/46, Python 25/13/4. Correct scope of positive crash evidence: guard log is first successful exclusive writer, not proof of actual main game process, so actual_game_exit_classified remains false even on a matched Application Error; separate guarded_process_crash_confirmed and explicit guarded_process_only scope. Preserve raw XML encoding/BOM for ElementTree instead of inconsistent UTF16-to-UTF8 re-encoding. Add empty and declared UTF16 regression, complete vs partial cleanup summary regression and real read-only Windows CI wevtutil query (no crash injection, no event contents exported, no real hit required). Query output budget checked after subprocess; missing or ambiguous match never counts. CI pending; actual main process identity, stable primary chain and crash counter remain blocked. No new game test, no change to menu/FOV/temporal backend. Next prioritize discriminating engine evidence over further diagnostic wrappers.


## Ordinary Present diagnostic boundary

2026-12-04 — CI278 (47422204884) on 6a2f068 completed 5/5 success; Linux CTest 11/11, audit 230/232 (two skipped incl Windows-only query), settings 49/49; Windows native CTest 46/46 and Python 27/13/4 including actual read-only wevtutil invocation. Reconcile saved CI231/268 startup identities, CI220 publication and original disk sections: chains 2/3 share creation caller 1651848, ordinary Present caller 1665935 also shared with chain1; FC64 sites virtual-only on disk. Cross-session evidence cannot prove engine-selected pre-use owner. Fix actual diagnostic discovery/marker callback gate: previously any successful non-TEST Present advanced selection/follow/report despite flags!=0; require flags==0, matching FPS/timing gate, separate special entry/success trace slots and preserve original HRESULT. Microsoft DXGI_PRESENT docs https://learn.microsoft.com/en-us/windows/win32/direct3ddxgi/dxgi-present note first DO_NOT_SEQUENCE may be ignored. Existing cross-thread WARP fixture now requires successful special calls not to claim owner, increment alternate 30-Present threshold or mask ordinary logs, both publication and ordinary variants. CI pending; conservative scope legacy flags==0 only, not proof of display/primary ownership; no change to actual SDK selection, no game activation, no additional hardware test. Engine pre-use ownership, actual process stability, Scaleform and FOV/temporal gates remain blocked; no repeat of CI231/268/220. Need independent engine-side owner/lifetime evidence, not another ordinal-only capture.


## Same-session publication and Present join

2026-12-04 — CI279 (47423686188) on ec55ede completed 5/5 success; Linux CTest 11/11, audit 230/232 (two skipped), settings 49/49; Windows native 46/46 incl both special-Present render-discovery variants, Python 27/13/4. Extend existing publication mode with same-session startup identity trace, no new hook or retained backbuffer. PassTrace selects only exact adjacent 4-vertex compose/2x BGRA8 native resolve pair, matching canonical producer RT0 to resolve t0, resolve destination mask==1 for selected chain; require no dropped IDs. On subsequent successful ordinary selected-chain Present on observation owner without context conflict, record publication_present row in existing startup CSV and attach its actually written sequence to matching blit JSON event (zero on missing/exhausted log); intervening observed Present on capture owner invalidates until boundary. No ordinal-based selection or SDK upgrade, no pixel coverage, last-writer or engine pre-use ownership claim; only legacy observed paths and selected-chain candidate, not proof other chains absent. Existing WARP spatial fixture adds synthetic positive adjacent pair, nonadjacent refusal, one-use and segment boundary checks; Python environment test updated. CI pending; exact game pair/join unverified. A future distinct publication capture can join .active.json and .startup.csv in one session, not a repeat of CI220/231/268; group with other necessary discriminators after CI. No user test requested yet; FOV/menu/temporal gates unchanged.


## Publication Present evidence acceptance

2026-12-04 — CI280 (47424912317) on 4e1abac completed 5/5 success; Linux CTest 11/11, audit 230/232 (two skipped), settings 49/49; Windows native 46/46 including synthetic publication-pair WARP fixture, Python 27/13/4. Existing report analyzer now consumes startup_present_seq instead of ignoring it. Active inventory includes capture PID/TID; validate exact adjacent compose and native 2x BGRA8 resolve, canonical binding identity, direct four-vertex draws, one link per segment, monotonic sequence, no dropped identities, same PID/TID and latest diagnostic selected/followed chain on ordinary publication_present CSV row. Missing identity/sidecar yields unverified status, legacy reports remain analyzable; mismatches rejected. Cross-file consistency only, not authenticated process lifetime, pre-use engine ownership, last writer, GPU completion or activation proof. Add regression for valid join and malformed/mismatched pairs/sidecars. CI pending. Future game evidence requires same-session report, .active.json and .startup.csv plus cleanup summary, no old capture repeated. This closes the offline analysis path for the new discriminator; actual engine-side selection/lifetime and temporal semantics still need independent evidence. FOV 120 and native menu remain blocked. No game launch or user hardware test yet.
