# Far Cry 4 Enhanced

> [T99 · NR, pixels HDR, contrôles Frame Warp et piste du viseur](docs/evidence/t99-rendu.md)

> [T96–T97 · Reflex classique sans DLSS, NR, DX12, mesures et limites](docs/evidence/t96-coherence.md)
>
> **Branche gpt-test, 14 décembre 2026** — [Audit des 45 réglages, compatibilité, installation et limites](docs/evidence/t95-audit-gpt-test.md). Le mode Frame Warp reste inactif dans le jeu. Les badges historiques ci-dessous concernent d’autres versions.

**Modernisation du moteur Dunia 2 en Direct3D 11 : DLSS Super Resolution, DLAA, réglages graphiques natifs, latence et restauration visuelle.**

[![Main CI](https://img.shields.io/badge/main%20Pass%20268-CI%205%2F5-brightgreen)](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49132806992)
[![Experimental CI](https://img.shields.io/badge/E36%20NR-CI%205%2F5-brightgreen)](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49102544594)
![Platform](https://img.shields.io/badge/Windows-x64%20%7C%20D3D11-blue)
![Status](https://img.shields.io/badge/status-private%20development-orange)

**État vérifié au 13 décembre 2026.** Le DLAA et plusieurs modes DLSS ont déjà produit des images jouables lors d'essais privés dans Far Cry 4. Le projet n'est donc plus un simple diagnostic. Il ne s'agit toutefois pas d'une version finale qualifiée ou d'un kit public prêt à installer. Les fonctions récentes du menu, les modes et les DLC doivent encore être vérifiés sur une même version. Le Neural Rendering et le HDR natif ne sont pas disponibles en jeu.

> **English summary:** Native D3D11 DLAA and DLSS SR have been exercised in private gameplay trials. The main branch now includes 26 Enhanced menu controls. Experimental native NR and D3D11/D3D12 shared-resource paths are under development; the transport passed WARP tests but actual NVIDIA NR inference has not been demonstrated. No final public playable release is claimed.

## Sommaire

- [État des branches](#état-des-branches)
- [DLSS et performances](#dlss-et-performances)
- [Menu Enhanced — 26 réglages](#menu-enhanced--26-réglages)
- [Fonctions expérimentales](#fonctions-expérimentales)
- [DLSS Neural Rendering](#dlss-neural-rendering)
- [Validation et limites](#validation-et-limites)
- [Développement et installation](#développement-et-installation)
- [Documentation et références](#documentation-et-références)

## État des branches

| Branche | Révision de référence | Validation automatique | Rôle |
|---|---|---|---|
| [main](https://github.com/grg914/Far-Cry-4-Enhanced/tree/main) | [Pass 268 — 7919388](https://github.com/grg914/Far-Cry-4-Enhanced/commit/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb) | [5/5 jobs, 63/63 tests natifs](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49132806992) | Intégration principale : rendu, performances, menu et améliorations visuelles |
| [chatgpt/enhanced-features](https://github.com/grg914/Far-Cry-4-Enhanced/tree/chatgpt/enhanced-features) | [E36-NR — 71b8754](https://github.com/grg914/Far-Cry-4-Enhanced/commit/71b8754bbba58dcf8646654920676503ee7f0571) | [5/5 jobs, 66/66 tests natifs](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49102544594) | Développement parallèle : vecteurs de mouvement, HDR, NR natif et hybride |
| [prototype-live](https://github.com/grg914/Far-Cry-4-Enhanced/tree/prototype-live) | Historique du premier prototype | Consulter ses CI propres | Anciennes campagnes privées de qualification |

Les deux branches actives divergent : les dernières fonctions de main ne sont pas toutes présentes dans la branche expérimentale, et les prototypes de celle-ci ne sont pas automatiquement intégrés dans main. Ce README présente l'ensemble du projet, pas une promesse de disponibilité de chaque fonction dans un même binaire.

## DLSS et performances

Le chemin principal utilise NGX directement en D3D11, sans nécessiter ReShade pour le DLSS. Les textures de scène sont adaptées à la résolution interne, puis la scène est reconstruite avant les post-traitements et l'interface native. Le runtime gère le jitter, la profondeur et les vecteurs de mouvement, les changements d'ancrage de composition et le repli natif.

| Mode | Échelle de rendu nominale | Exemple pour une sortie 4K | Preset Auto demandé |
|---|---:|---:|---|
| DLAA | 100 % | 3840 × 2160 | K |
| Qualité | 2/3 | 2560 × 1440 | K |
| Équilibré | ~58 % | selon arrondi et plage NGX | K |
| Performance | 52 % | 1997 × 1123 | K |
| Ultra Performance | 1/3 | 1280 × 720 | L |
| Désactivé | Rendu d'origine | selon le jeu | aucun |

K, L ou M peuvent être demandés manuellement. Le preset demandé n'est pas une attestation indépendante du modèle effectivement exécuté. L'échelle Performance à 52 % évite la collision avec les cibles demi-résolution du moteur ; sa correction doit être vérifiée dans toutes les scènes.

### Étapes franchies en jeu (essais privés historiques)

| Étape | Observation |
|---|---|
| Pass 199 | 3 004 publications DLAA consécutives, sans gel lors de cet essai |
| Pass 205–206 | Corrections des ombres, de la barre inférieure et du flou ; essai Valley of the Yetis réussi |
| Pass 234 | HBAO+ corrigé en Qualité ; disparition des ombres fantômes rapportée |
| Pass 235 | Équilibré et Ultra Performance essayés avec succès ; bandes en Performance à 50 % identifiées |
| Pass 239 | Coût DLSS Qualité relevé : K ~3,2 ms, M ~6,3 ms dans l'essai comparatif |
| Pass 251–268 | Recherche et adoption d'ancrages alternatifs pour les tirs, l'eau et les variantes de scène ; corrections successives, validation finale commune à faire |

Les essais historiques rapportent environ 60 FPS en Qualité, 60–70 FPS en Équilibré et 90 FPS en Ultra Performance, dans des situations particulières. **Ce ne sont pas des benchmarks contrôlés sur la dernière révision ni des gains garantis.**

Optimisations implémentées : biais mip adapté à l'échelle DLSS (option de comparaison `-SansMipBias`), cache des constantes et réduction du coût CPU des hooks, restauration d'état D3D11, traitement des ressources à taille réelle pour HBAO+, correction de copies et profondeurs de tailles différentes, gestion des masques stencil, profilage CPU/GPU. La tentative de suivi d'écritures de profondeur Pass 240 a été retirée de main à la Pass 240 revert ; ne pas la présenter comme optimisation active de main.

Sources : [journal DLAA/DLSS](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/docs/pre-dlaa-progress.md), [passation main](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/docs/session-handoff.md), [route directe (description historique)](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/docs/direct-dlaa-route.md).

## Menu Enhanced — 26 réglages

Le menu natif de Far Cry 4 a été étendu dans les menus principal et pause. Les premières pages, la sauvegarde et la demande de redémarrage ont été observées en jeu. La Pass 268 contient les 26 sélecteurs suivants ; leur présence dans le code et les tests ne prouve pas l'effet visuel de chacun.

| Domaine | Réglages intégrés à main | Application prévue |
|---|---|---|
| Reconstruction (2) | Mode DLAA/DLSS/Off ; preset Auto/K/L/M | Mode au redémarrage ; preset à chaud |
| Latence et affichage (2) | Reflex Off/On/Boost ; compteur Off/FPS/latence/les deux | À chaud |
| Filtrage et textures (3) | AF16× ciblé ; budget de streaming du sol/routes 2/6/12 ms ; AlwaysMip0Loading | AF et mip0 au redémarrage ; budget à chaud |
| Terrain et distances (5) | Détails du sol 200/400/600 m ; netteté du sol/routes ; LOD objets ; distance végétation ; distance des ombres | À chaud ; coûts FPS possibles |
| Post-traitement (4) | Netteté ; vibrance ; suppression du flou de profondeur ; traitement de la scène ou de l'image finale | À chaud ; DOF dans les modes DLSS/DLAA |
| Caméra et AA (2) | FOV horizontal 90–120° ; alpha-to-coverage niveau 2 | FOV à chaud ; alpha-to-coverage peut nécessiter rechargement |
| Monde et effets (3) | Densité végétation ; distance de chargement du monde ; taille/durée des taches de sang | Nouveaux chargements ou effets selon réglage |
| Ressources HD (1) | Textures et arbres HD provenant du ZIP Improved Graphics fourni par l'utilisateur | Au redémarrage ; aucun asset inclus |
| Armes et eau (4) | FOV arme 70–110° ; sensibilité ADS ×0,5 à ×2 ; zoom ADS ×1,25 à ×2 ; reflets de l'eau ×2 | Armes à chaud ; reflets à la recréation ou au redémarrage |

Les réglages sont conservés dans `%LOCALAPPDATA%\FarCry4Enhanced\fc4-enhanced-menu.ini` (avec mécanismes de repli). Le mode Off désactive le chemin DLAA/DLSS, Reflex et son compteur tout en conservant le menu ; certaines améliorations indépendantes peuvent rester configurées. Les valeurs originales sont conservées pour les réglages réversibles selon leur implémentation.

**Limites connues :** le budget de streaming, la distance et le biais de texture virtuelle ont été essayés sur les routes, sans corriger le défaut de route observé ; ne pas annoncer une résolution garantie. Les réglages élevés augmentent potentiellement les coûts CPU/GPU et VRAM. L'indicateur de latence Reflex actuellement journalisé correspond à la mesure simulation → fin GPU rapportée par le pilote ; ce n'est pas une mesure indépendante clic → photon.

Sources : [code des 26 sélecteurs](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/direct-dlaa/enhanced_menu.cpp), [menu natif et essais](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/docs/native-enhanced-menu.md), [Pass 268](https://github.com/grg914/Far-Cry-4-Enhanced/commit/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb).

## Fonctions expérimentales

Ces travaux ne sont **pas** annoncés comme fonctions jouables ou fusionnées dans main.

| Sous-système | Avancée | Reste à valider |
|---|---|---|
| Vecteurs de mouvement hybrides | Caméra + candidat mouvement natif MRT4, identité de ressource même image, masque de provenance ; opt-in `-MotionHybrid` | Couverture dense, convention des vecteurs, jitter, ghosting sur objets mobiles, essai en jeu |
| HDR natif scRGB | Pipeline FP16 contrôlé, réglages luminance/white point, composition UI, frontière pré-tone mapping candidate et observation des requêtes | Liaison réelle producteur-consommateur, exposition/encodage, UI, espace couleur, sortie HDR réelle |
| Restauration vanilla | Analyse des cinq textures de viseurs, conflits de ressources, staging sélectif ; recherche des réglages d'arme et ADS | Effet réel et compatibilité d'archives ; ne pas confondre avec les nouveaux réglages natifs de main |
| Sécurité des essais | Repli natif, contrôle de provenance, rollback du sidecar par empreinte, quatre fixtures privées obligatoires sur la branche expérimentale | Validation de la compilation privée et du rollback sur la révision finale |

Voir [journal parallèle](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/enhanced-parallel.md), [HDR](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/native-hdr-direct-plan.md) et [restauration vanilla](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/vanilla-restoration.md).

## DLSS Neural Rendering

Deux architectures sont préparées en parallèle, afin de conserver le rendu Dunia D3D11 et de maximiser les FPS tout en limitant la latence :

```mermaid
flowchart TD
    A["Dunia D3D11 — couleur, profondeur, mouvement"] --> B{"Backend NR expérimental"}
    B --> C["A — NGX D3D11 natif"]
    B --> D["B — ressources GPU partagées"]
    D --> E["D3D12 auxiliaire sur le même adaptateur"]
    E --> F["Retour via SRV partagée"]
    C --> G["Suite du pipeline D3D11"]
    F --> G
```

Le placement **Pre-SR** (NR avant super-résolution) est un candidat de performance ; le **Post-SR** reste un contrôle. L'ordre exact dépend du contrat du modèle et des preuves de qualité temporelle. Il ne s'agit pas d'une chaîne actuellement intégrée au jeu.

| Composant | État |
|---|---|
| Contrôleur, admission exclusive et repli | Tests automatiques réussis |
| Chemin D3D11 contrôlé | Ressources privées, copie de substitution et sélection de sortie vérifiées sous WARP |
| Transport D3D11/D3D12 | Même adaptateur, deux fences, textures FP16 partagées, contrôle des pixels — WARP validé |
| Producteur UAV et consommateur SRV directs | E33 validé WARP ; aucune copie inter-API supplémentaire dans le chemin synthétique optimisé |
| Mesures CPU et submit-to-retire | Banc d'essai préparé ; pas de mesure RTX/jeu ni de timestamp GPU réel |
| Découverte NGX D3D11/D3D12 | E35 : source de sonde privée, SR en contrôle, fonctionnalité Reserved18 |
| Capacités après initialisation NGX | E36 : source optionnelle avec définitions NR NVIDIA locales, vérification du pilote et de la disponibilité |
| Création / évaluation réelle NR | Non implémentée ni validée dans FC4 |
| Menu NR et intégration en jeu | Non disponibles ; NR reste désactivé |

### Références et objectif de performance

Les audits de Metro 2033 Redux et Last Light Redux ont identifié le même runtime NVIDIA signé `310.9.16.0` et une architecture à modules D3D11/D3D12. Ils ne prouvent pas l'API réellement utilisée par l'évaluation NR. OptiScaler fournit une piste communautaire via NGX ; le code officiel RTX Remix confirme le preset léger B et les entrées couleur/profondeur/mouvement/masque, mais son implémentation étudiée est Vulkan. Le paquet NR NVIDIA n'a pas été inspecté directement ; le contrat D3D et la compilation privée restent à qualifier.

Cibles : un seul passage NR, preset léger si pris en charge, pas de lecture CPU des pixels, pas de copie inter-API supplémentaire si les ressources réelles le permettent, pas d'image de retard volontaire, pas de coût NR dans le chemin désactivé. À qualité de sortie équivalente, Pre-SR à 1440p au lieu de 4K traite théoriquement 44,4 % des pixels (25 % à 1080p), sans garantie de gain proportionnel en FPS. Les deux voies nécessitent des preuves RTX, une gestion correcte des ressources et la coexistence avec le DLSS existant.

Documentation : [plan NR](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/dlss5-neural-rendering-plan.md), [interopérabilité](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/dlss5-d3d11-d3d12-interop-feasibility.md), [voie communautaire et RTX Remix](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/dlssnr-community-core-reference.md).

## Validation et limites

| Niveau | Preuve disponible |
|---|---|
| Tests publics main Pass 268 | 5/5 jobs ; 63/63 CTest Windows |
| Tests publics E36 | 5/5 jobs ; 66/66 CTest Windows, cinq tests NR réussis (aucun ignoré) |
| RTX autonome SR/DLAA | Campagne historique contrôlée : quatre modes, 64 évaluations ; portée limitée, voir [rapport](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/audit/rtx-hardware-validation.json) |
| Gameplay privé | Essais historiques DLAA/DLSS, HBAO+, Valley of the Yetis, premières pages de menu |
| Version finale | Campagne commune non terminée ; stabilité longue durée, mouvements, scènes/tirs/eau, DLC, interactions et rollback à vérifier |
| NR et HDR en jeu | Non validés ; les tests WARP ne prouvent pas l'inférence NVIDIA ni un signal HDR |

Un test vert n'est pas un résultat visuel ni une validation matérielle générale. Le registre canonique contient aussi des jalons stricts historiques non clos ; les résultats privés de la route directe ne les clôturent pas automatiquement.

## Développement et installation

Projet source pour Windows x64, Far Cry 4 (copie locale légitime, build reconnu) et GPU NVIDIA compatible pour DLSS. Les dépendances, SDK et runtimes propriétaires ne sont pas distribués dans ce dépôt. Aucun exécutable tiers ni archive de jeu ne doit être ajouté au Git.

- **Essais privés :** utiliser uniquement le build exact et son protocole, avec les dépendances autorisées et la sauvegarde/rollback prévus. Les scripts [build_private_proxy.ps1](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/private-ngx/build_private_proxy.ps1) et [run_direct_dlaa.ps1](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/private-ngx/run_direct_dlaa.ps1) sont des outils de développement, pas un installateur public universel.
- **Tests sans SDK privé :** consulter les [workflows GitHub](https://github.com/grg914/Far-Cry-4-Enhanced/actions) et les CMake de `native-runtime/` et de la racine. WARP est un rasteriseur logiciel de validation, pas un benchmark RTX.
- **Neural Rendering :** les cibles optionnelles de `private-ngx/` nécessitent des fichiers localement autorisés. Ne pas copier de DLL modifiées, emprunter un identifiant d'application ou activer NR à partir d'un simple résultat de détection.

Aucun téléchargement ou installation automatique n'est demandé par ce README. Pour un essai, suivre le point de reprise de la branche concernée plutôt que les anciennes commandes du journal.

## Documentation et références

| Document | Usage |
|---|---|
| [AGENTS.md](AGENTS.md) | Règles de développement |
| [Passation main](https://github.com/grg914/Far-Cry-4-Enhanced/blob/7919388ab6f0861e3ee9d4e9276fd9f63088d3eb/docs/session-handoff.md) | Dernières preuves du rendu principal |
| [Passation expérimentale](https://github.com/grg914/Far-Cry-4-Enhanced/blob/chatgpt/enhanced-features/docs/session-handoff.md) | Travaux parallèles et blocages |
| [Registre du projet](docs/project-state.json) | Traçabilité et critères d'acceptation |
| [Registre des références externes](docs/external-source-registry.md) | Provenance, révisions et licences |
| [README historique du 9 décembre](https://github.com/grg914/Far-Cry-4-Enhanced/blob/71b8754bbba58dcf8646654920676503ee7f0571/README.md) | Historique complet des versions v0.x et diagnostics ; ne pas utiliser comme état actuel |

Références techniques principales : [NVIDIA DLSS](https://github.com/NVIDIA/DLSS), [NVIDIA Streamline](https://github.com/NVIDIA-RTX/Streamline), [RTX Remix](https://github.com/NVIDIAGameWorks/dxvk-remix), [Luma Framework](https://github.com/Filoppi/Luma-Framework), [FC5 DLSS](https://github.com/HenDGS/fc5-dlss), [OptiScaler](https://github.com/optiscaler/OptiScaler), [fork NR Pre-SR](https://github.com/wilsjo2/OptiScaler-DLSSNR-PreSR-Multipass), [documentation Microsoft D3D12](https://learn.microsoft.com/en-us/windows/win32/direct3d12/direct3d-12-graphics) et références de modding Dunia. Les idées et éléments repris sont documentés par révision et licence ; aucune licence de code tiers ne confère de droit sur les modèles, SDK ou assets propriétaires.

Far Cry 4, Dunia et les marques associées appartiennent à leurs titulaires respectifs. Projet communautaire indépendant, non affilié à Ubisoft ni à NVIDIA.
