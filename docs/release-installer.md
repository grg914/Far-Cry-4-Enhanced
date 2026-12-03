# Distribution finale — installateur autonome Windows x64

Exigence utilisateur 03/12/2026 (clarifiée) : projet et installateur STRICTEMENT privés, usage personnel uniquement, aucune publication publique. Un seul EXE autonome contenant toutes dépendances nécessaires, copie automatique dans les dossiers du jeu, aucun téléchargement à l'installation. L'utilisateur possède également des DLL annoncées DLSS 5 et souhaite cette fonctionnalité dans Enhanced. Leur contenu et leur provenance n'ont pas encore été inspectés.

## Acquisition au build, pas à l'installation
- Conserver par défaut les binaires hors historique Git (règles .gitignore existantes). Pour l'usage privé, préférer un payload local versionné sous vendor/nvidia/ ou un asset de dépôt strictement privé, seulement si les conditions du package autorisent ce stockage. Le build local doit pouvoir consommer ce payload sans accès réseau. Télécharger le package de production x64 officiel NVIDIA Streamline correspondant au SDK 2.14.16 (headers épinglés 625db07d4bca5abc67d781c42af7e7fb0761f1b6) depuis https://github.com/NVIDIA-RTX/Streamline/releases ; ne pas utiliser latest ni des DLL extraites d'un autre jeu.
- Avant automatisation, identifier l'asset exact et vérifier les SHA256 contre src/streamline_runtime_api.cpp et les signatures NVIDIA. Ne pas présumer que les DLL du package public concordent avec les quatre hashes déjà testés; si divergence, bloquer et revoir le pin avec validation. Conserver URL/version/digest, provenance et licences au build. Jamais modifier les signatures ni désactiver les contrôles.
- Ensemble DLSS/DLAA actuellement épinglé: sl.interposer.dll, sl.common.dll, sl.dlss.dll, nvngx_dlss.dll. Ajouter sl.reflex.dll et sl.pcl.dll si requis par l'intégration finale et après validation de leurs versions, dépendances et hashes. Ne pas inclure les plugins FG/RR, SDK de développement, symboles, DLL non utilisées. Un package NR séparé sera évalué si les dépendances officielles compatibles sont disponibles.
- Redistribution conditionnelle: vérifier les termes du package exact, notamment NVIDIA RTX/NGX SDK EULA pour nvngx_dlss.dll, licences Streamline et tiers. Distribuer seulement les composants nécessaires intégrés à l'application avec notices et conditions applicables, pas le SDK autonome. Voir https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt (sections 1,2,4), https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md . Le droit de redistribuer le package exact n'a pas encore été établi. Si indisponible ou non autorisé, bloquer la release autonome et demander une source/licence appropriée; ne pas prétendre que le dépôt privé règle cette question.

## Extension DLSS 5 (Neural Rendering)
- Le DLSS 5 3D-Guided Neural Rendering est distinct du DLSS Super Resolution et de DLAA. NVIDIA documente son intégration via Streamline, modèles et contrôles spécifiques : https://www.nvidia.com/en-gb/geforce/news/dlss-5-3d-guided-neural-rendering/ . Le support annoncé au lancement concerne GeForce RTX 50. Ne pas supposer support D3D11/Dunia 2 ou toute carte RTX.
- Demander une seule archive ZIP contenant les DLL que l'utilisateur possède, noms originaux, provenance/version et éventuels README, licences, headers et documentation NR. Inspection statique PE x64, versions, exports/imports, SHA256 et dépendances; validation Authenticode sur Windows, sans exécuter de DLL inconnue ni inventer d'ABI. Ne pas déposer les binaires bruts automatiquement dans GitHub.
- Garder le runtime DLSS SR/DLAA déjà validé intact. Pas de mélange de versions ou substitution automatique de nvngx_dlss.dll. Nouveau backend NR uniquement si SDK/ABI, API graphique, GPU et conditions d'utilisation compatibles. Aucune promesse d'intégration basée sur le seul nom de fichier; option DLSS 5 dans Enhanced uniquement lorsqu'une fonctionnalité réelle existe, sinon non disponible avec motif explicite. Le menu final doit conserver séparément qualité SR/DLAA et Neural Rendering.
- Les futures validations matérielles restent groupées; réception/inspection des DLL n'exige aucun lancement du jeu.

## Contrat installateur
- Windows x64, choix/détection du dossier racine Far Cry 4 (exemple C:\Game\Far Cry 4). Valider bin/FarCry4.exe et FC64.dll/build compatible, jeu/launcher arrêtés. Fichiers mod et runtime dans bin et sous-dossier privé dédié (emplacement final dépend du loader); ressources modifiées uniquement si nécessaires dans data_win32. Aucun fichier système, pilote, binaire original Ubisoft redistribué.
- Installation transactionnelle: vérification de tous fichiers du payload, conflits avec autres mods, sauvegarde exacte des originaux concernés, journal/manifest et SHA256, rollback en cas d'erreur, mise à jour et désinstallation qui restaurent uniquement les fichiers gérés. Ne pas écraser un fichier inconnu. Respecter les sauvegardes du joueur.
- Le menu natif Options > Enhanced est le seul panneau final. Matériel non compatible : options NVIDIA indisponibles et rendu original préservé. Pas de console Python, pas de diagnostic temporaire, pas de connexion réseau nécessaire pour installer la release complète.
- Préparer le paquet uniquement après validation du vrai runtime en jeu et de la licence. Build privé de release distinct avec vérification du payload, test installation/désinstallation et hash d'un exécutable versionné. Aucune publication publique ni changement de visibilité du dépôt. Aucun installateur de production construit actuellement ; CI native actuelle ne produit que des artefacts diagnostiques/host sans NVIDIA.

Ce document est une exigence de livraison et une stratégie de packaging, pas une autorisation NVIDIA ni une implémentation existante.

## Uploaded private NVIDIA payload audit
See audit/nvidia-private-runtime-2026-12-03.json. Both archive volumes are complete; 16 x64 DLLs, four pinned SR files match the tested hashes exactly. NR component sl.dlss_nr.dll is 2.13.0.0 while other Streamline plugins are 2.14.16.0; the NGX NR library is 310.9.16.0. D3D11 export names are present but do not demonstrate support or correct SDK ABI. No headers, documentation or license files in this archive. Certificate tables exist but Authenticode trust was not verified. Do not mix versions, load NR, or label it operational yet. Reflex and PCL files available and versioned; actual PC latency needs validated markers and reports. Final installer must include only proven required dependencies, still private; no DLL committed.

## Private local payload selection (not release packaging)
New audit/stage_private_runtime.py consumes the user's existing private flat
runtime directory and creates a separate new local folder. Explicit
--confirm-private attests permission to copy, private storage and exclusive
access; --with-reflex selects six pinned files instead of four. The exact
recorded byte lengths and SHA256 values agree with the original inventory
and current C++ loader. Unknown files, including NR/RR/FG, are not copied.
Selected missing, ambiguous, linked, changed or mismatched files fail the
operation. Staging uses bounded copies and an independent destination hash;
report includes no absolute source paths. No execution, downloading,
installation, upload, or distribution. Authenticode, license, actual
dependency closure and game runtime remain unverified; deployable=false.
Tests use original synthetic fixtures and compare pins with runtime source.
This prepares one prerequisite of the future private EXE, not the installer.

## Exact private runtime import audit (CI174 green)
The original Library ZIP (248720284 bytes) matches the audited SHA256.
All six pinned SR/DLAA and Reflex/PCL DLLs were read privately, rehashed
and inspected as AMD64 PE32+ without execution. Ordinary imports were
cross-checked with GNU objdump and delay-load descriptors read separately
using bounded section-backed RVA mapping. See static_dependency_audit in
 audit/nvidia-private-runtime-2026-12-03.json. The five Streamline DLLs
import MSVCP140.dll, VCRUNTIME140.dll, VCRUNTIME140_1.dll and UCRT API sets;
these are external Microsoft x64 runtime prerequisites, not present in the
six-file selection. sl.common also has ordinary D3D12/DXGI imports despite
the target game using D3D11. Its delay-import table names NvLowLatencyVk.dll,
which exists in the private ZIP but is excluded by the current selection.
Do not assume it is needed for the D3D11 path, and do not add it blindly.
No ordinary imports between the selected six DLLs were observed; Streamline
can dynamically load plugins/NGX and therefore this does not prove closure.
The final offline EXE needs a verified, legally redistributable Microsoft
runtime strategy and actual target-Windows/dynamic-load checks before release.
No Authenticode trust, licensing, dependency closure or game runtime is
asserted. No DLLs copied into Git. No new hardware test requested.

## Windows x64 read-only prerequisite inventory (CI175 green)
New audit/private_runtime_preflight.py accepts only a previously staged
four- or six-DLL directory and verifies exact pinned bytes again. On native
Windows x64 it uses GetSystemDirectoryW rather than PATH or user-selected
locations, checks bounded PE headers of the observed ordinary system DLLs
and UCRT host candidate, and reports missing/invalid/unreadable files.
API-set contracts and the optional Vulkan delay import remain explicitly
unresolved. It does not load NVIDIA DLLs, write files, install prerequisites,
check Authenticode, or certify loader availability or dependency closure.
A successful exit is a file-header inventory only, deployable remains false.
Portable synthetic fixtures and native Windows system-directory smoke are
included in CI; no actual NVIDIA payload uploaded to runners. This is a
build/installer prerequisite check, not a new required user game test.
