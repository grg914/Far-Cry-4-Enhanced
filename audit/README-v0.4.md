# FC4 Enhanced DLSS — v0.4 (development only)

**Ne pas installer dans Far Cry 4.** Bibliothèque de développement, pas de DLSS actif, pas de DLL exécutable. Aucun binaire du jeu ou runtime NVIDIA exécuté; aucun fichier original modifié. Aucun travail sur le PC de l'utilisateur effectué ou demandé.

## Travaux nouveaux

1. Inventaire des deux archives originales Dunia FAT v9, décompression LZO1X bornée, recherche DXBC et chaînes candidates. 73 052 + 166 ressources décodées, zéro erreur. 2 819 402 765 octets décodés. Aucun conteneur DXBC reconnu et aucune chaîne ciblée dans les ressources admissibles au test de chaînes. Ce résultat ne signifie pas qu'aucun shader n'existe sous un autre format. Rapport et outil dans `audit/patch-shaders.json` / `audit/scan_patch.py`. Le scan s'appuie sur liblzo2 du système, et non sur un exécutable fourni par un mod. L'archive distincte `shadersobj.dat` / `.fat` n'est pas dans les données originales transmises.
2. `src/temporal.*`: inversion matricielle avec contrôle d'échec, calcul de reprojection clip courant vers clip précédent et inverse, normalisation des unités/signes de motion vectors, séquence Halton de référence. Tests de mathématiques sur CPU; aucun signal réel de Dunia. Les entrées doivent être des matrices non jitterées, au format row-vector / row-major. La séquence Halton ne doit jamais être substituée au jitter réel sans modifier effectivement la projection du moteur. La convention de motion vectors doit être confirmée pour ce moteur. Aucun calcul de caméra ne peut recréer le mouvement d'objets indépendants sans données réelles.
3. `src/d3d11_bridge.*`: couche Windows optionnelle pour des objets COM valides fournis par l'hôte, lecture des descripteurs D3D11, résolution MSAA de couleur typée vers texture single-sample indépendante, isolement de l'état du contexte immédiat via D3D11.1. Ce code **n'a pas été compilé ni exécuté sous Windows**. Il ne détecte pas la sémantique des ressources, ne charge pas Streamline, ne remplace aucun render target et n'implémente pas le hook. L'état isolé ne restaure pas les écritures de ressources GPU et ne convient pas à tous les points du pipeline. La création d'une texture et d'un contexte d'état à chaque invocation est un prototype, à mettre en cache lors de l'intégration. Le resolve matériel ne remplace pas la validation du sampling, des valeurs HDR et du jitter.
4. Adaptateur et session v0.3 conservés. 3/3 suites CTest en Release Linux avec en-têtes Streamline 2.14.16, 3/3 sous Clang ASan/UBSan. Les deux suites d'intégration NVIDIA utilisent des mocks; la troisième teste des calculs CPU. Aucun test de rendu, de pilote, de DLL NVIDIA ou de performance. Logs `audit/v0.4-tests.txt` et `audit/v0.4-sanitizers.txt`.

## Sources publiques consultées

- Ubisoft, Stephen McAuley, GDC 2015, Rendering the World of Far Cry 4: https://www.gdcvault.com/play/1022235/Rendering-the-World-of-Far — plusieurs buffers stabilisés temporellement, dont motion vectors. La conférence ne documente pas l'ABI de la DLL PC, ni le format précis de ses ressources. Texte PDF consultable par recherche, capture de page indisponible: https://media.gdcvault.com/gdc2015/presentations/McAuley_Stephen_Rendering_the_World.pdf#page=107
- Ubisoft, Ka Chen, Adaptive Virtual Texture Rendering in Far Cry 4: https://www.gdcvault.com/play/1021761/ — architecture de textures virtuelles; ne prouve pas la cause de la chute de FPS rapportée.
- NVIDIA Streamline : https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md et https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideManualHooking.md — préconditions, matrices et tags, état graphique, hooks de présentation. En-têtes locaux 2.14.16 utilisés pour la compilation.
- NVIDIA checklist : https://github.com/NVIDIA-RTX/Streamline/blob/main/plugins/streamline-agent-skills/skills/integrate-dlss-sr/references/integration-checklist.md — entrée HDR avant HUD/tonemapping, sortie native, données temporelles.
- Microsoft D3D11.1 : https://learn.microsoft.com/en-us/windows/win32/api/d3d11_1/nf-d3d11_1-id3d11device1-createdevicecontextstate et https://learn.microsoft.com/en-us/windows/win32/api/d3d11_1/nf-d3d11_1-id3d11devicecontext1-swapdevicecontextstate — base de StateScope, sous réserve de validation.
- Luma Framework : https://github.com/Filoppi/Luma-Framework/blob/main/Source/Core/dlss/DLSS.cpp — exemple d'intégration DLSS sur DX11, pas une implémentation FC4. Aucun code tiers copié.
- FC modding : https://mods.farcry.info/fc4 — archive shadersobj; corroboration des noms de fichiers https://steamdb.info/depot/298111/apps/.
- NVIDIA presets : https://www.nvidia.com/en-gb/geforce/news/dlss-4-5-super-resolution-available-now/ — K recommandé pour Quality, M pour Performance; M en Quality reste expérimental dans notre code.

## Blocages réels

- Le véritable producteur des motion vectors et leur encodage, la profondeur, l'exposition et le jitter de Dunia 2 ne sont pas identifiés avec certitude. Les conférences ne fournissent pas les signatures ni les offsets du moteur PC. Le point TXAA ne garantit pas que ces données soient accessibles ni que son entrée soit la bonne couleur HDR pré-tonemapping. Une alternative possible est le pipeline temporel natif du moteur plutôt que TXAA MSAA.
- Aucun mécanisme validé pour créer la scène en 1440p tout en composant l'interface en 4K. Modifier la swapchain ou les tailles de toutes les textures aveuglément n'est pas une solution. La résolution 4K avec DLSS n'est pas disponible.
- Pas d'exécution Windows ni de GPU RTX dans cet environnement; pas de validation du bridge Windows, du runtime, du retour natif ou du rendu réel. L'adaptateur n'est pas un mod prêt à installer. Le test de l'API réelle est indispensable avant publication. Pas de certification antivirus. Ne pas contourner les protections du jeu.
- Un autre artefact utile pour approfondir l'analyse statique serait `data_win32/shadersobj.dat` et `shadersobj.fat` (absents ici). Ceci n'est pas une demande d'intervention immédiate; même avec ces fichiers, une validation dynamique resterait indispensable.
- Les 40 FPS à textures Ultra peuvent dépendre du streaming, de la mémoire ou du CPU; DLSS ne garantit pas une amélioration si le coût ne dépend pas de la résolution. Pas de benchmark inventé.

## Tests reproductibles pour développement

```
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/path/to/sdk/include
cmake --build build
ctest --test-dir build --output-on-failure
```

Les en-têtes et DLL NVIDIA ne sont pas redistribués; utiliser le SDK 2.14.16 déjà fourni. Le bridge est compilé uniquement avec MSVC sous Windows. Aucun téléchargement automatique ni script d'installation. L'activation reste désactivée par défaut; conserver les réglages Ultra, Mip0 et Frame Generation OFF comme objectifs de conception, non comme fonctionnalités exécutées.
