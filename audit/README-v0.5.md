# FC4 Enhanced DLSS v0.5 — développement uniquement

**Ne pas installer dans Far Cry 4.** Aucun DLSS actif, aucune DLL livrée, aucun changement des fichiers originaux. Cette version continue la v0.4 (documentation historique dans `audit/README-v0.4.md`).

## Nouveauté vérifiée sur la DLL originale

L'empreinte SHA-256 de GFSDK_TXAA.win64.dll est `6294d6526860737890b1688eeadb428af0660e256ea76978f0e26a6bed2b83ee`. Le désassemblage de `TxaaResolveDX`, RVA 0x3820, montre à 0x393d une sélection de shader via `[r13+rbp*8+8]`, où EBP provient de l'argument 7. Les douze appels de création de pixel shaders de la fonction à RVA 0x3af0 correspondent à douze DXBC de taille et d'offset vérifiés, stockés dans les champs +0x08 à +0x60. Les trois SRV sont passées aux slots t0, t1, t2 dans cet ordre. En parallèle, treize chaînes GLSL (un vertex shader, douze pixel shaders) présentes dans la même DLL ont été inspectées. Leur ordre et leurs signatures de ressources correspondent au tableau DXBC; cela fournit des indices sémantiques, pas une preuve d'équivalence des instructions DXBC.

| Sélecteur | DXBC offset fichier | Ressources | Indice sémantique GLSL |
|---|---|---|---|
| 0–3 | 0xee40 / 0xf060 / 0xf280 / 0xf4e0 | aucune | marqueurs de diagnostic |
| 4 | 0xf740 | t1 | profondeur et reprojection caméra |
| 5 | 0xfe50 | t1 | vecteurs de mouvement |
| 6 | 0x10130 | t0 MSAA 2x | moyenne de couleur |
| 7 | 0x10450 | t0 MSAA 4x | moyenne de couleur |
| 8 | 0x10800 | t0 MSAA 2x, t1, t2 | profondeur, référence reprojetée, visualisation d'écart |
| 9 | 0x11160 | t0 MSAA 4x, t1, t2 | idem |
| 10 | 0x11b50 | t0 MSAA 2x, t1, t2 | mouvement, référence reprojetée, visualisation d'écart |
| 11 | 0x12050 | t0 MSAA 4x, t1, t2 | idem |

Les quatre variantes GLSL 8–11 calculent notamment un écart absolu entre un maximum de composantes couleur actuelles et l'alpha d'une texture reprojetée. Elles ne doivent donc pas être assimilées automatiquement à une passe de rendu HDR finale. Dans les variantes GLSL 10–11, le mouvement lu est ajouté aux coordonnées UV et son axe Y est inversé. Ne pas réutiliser cette convention OpenGL dans D3D11 sans validation. La ressource t1 ne fournit pas simultanément profondeur et motion vectors dans ces variantes. Le mode sélectionné par Far Cry 4 n'est pas connu et aucune constante caméra ou jitter du jeu n'a été récupérée. Un remplacement aveugle de TXAA serait prématuré. La piste du pipeline temporel natif HRAA reste prioritaire pour une intégration sans MSAA forcé.

## Code ajouté

- `audit/txaa_modes.py`: analyse reproductible limitée au hash exact, reconstruction des douze entrées à partir des instructions machine et des conteneurs DXBC; vérification croisée avec les signatures GLSL. Rapport `audit/txaa-modes.json`. Aucun shader propriétaire recopié, seulement empreintes, métadonnées et inférences.
- `src/txaa_evidence.*`: validation de métadonnées pour le futur hôte, distinguant modes, multisampling et ressources candidates. Ne positionne jamais `semanticsVerified` et ne lance jamais DLSS. L'hôte doit vérifier séparément le hash et les objets COM réels. La contrainte de tailles égales t0/destination est volontairement conservatrice.
- `audit/read_probe.py`: lecture hors jeu des journaux du diagnostic v0.1, classification et signalement des ressources manquantes ou incompatibles. Les journaux ne prouvent pas le hash de la bibliothèque. Aucun journal réel n'a été obtenu ou analysé à cette étape. Tests sur données synthétiques.
- Adaptateur Streamline, session, temporal math, bridge D3D11 de la v0.4 conservés. Le code Windows n'a pas été compilé ou exécuté. La v0.5 ne raccorde pas encore la session aux véritables ressources Dunia.

## Reproduction des tests

```sh
python audit/txaa_modes.py /chemin/GFSDK_TXAA.win64.dll
python audit/test_v05.py
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/chemin/sdk/include -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

Le SDK utilisateur NVIDIA Streamline 2.14.16 est utilisé pour les tests mais non redistribué. Pas d'exécution du jeu, de DLL NVIDIA ou de binaire tiers. Les tests CPU/mocks ne prouvent pas un fonctionnement du rendu. Voir les journaux `audit/v0.5-*-tests.txt`, `audit/v0.5-tests.txt` et `audit/v0.5-sanitizers.txt`.

## Sources techniques

- Ubisoft GDC 2015: https://www.gdcvault.com/play/1022235/Rendering-the-World-of-Far — confirme la stabilisation temporelle et l'usage de vecteurs de mouvement du moteur, pas le mode TXAA sélectionné.
- NVIDIA guide Far Cry 4: https://www.nvidia.com/en-us/geforce/news/far-cry-4-graphics-performance-and-tweaking-guide/ — coût MSAA/TXAA.
- NVIDIA Streamline manual hooking: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideManualHooking.md — en manual hooking, périphérique avant ou après slInit; swapchain à traiter immédiatement après création; gestion complète des hooks de présentation. Notre session impose volontairement une initialisation précoce (plus stricte que le minimum manuel).
- DLSS: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md — couleur, profondeur, vecteurs de mouvement, constantes temporelles. Les headers et guide 2.14.16 fournis localement sont la référence de compilation.

## Prochain verrou

Identification du véritable producteur de profondeur et mouvement HRAA, du point pré-tonemapping et pré-HUD, du jitter, de l'exposition et du changement de résolution interne. Les fichiers shadersobj.dat/fat manquent toujours. Rien à faire sur le PC utilisateur pour cette version. Aucun FPS ni résultat GPU mesuré; ni protection du jeu contournée, ni garantie antivirus. L'intégration en 4K DLSS Quality, preset M expérimental, sans frame generation et avec paramètres Ultra demeure un objectif, pas une fonctionnalité disponible.
