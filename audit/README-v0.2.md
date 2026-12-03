# FC4 Enhanced DLSS — développement v0.2

**Bibliothèque de développement, non installable dans le jeu.** Aucun DLSS réel exécuté. Aucun fichier de Far Cry 4 modifié, aucun binaire tiers exécuté, aucun téléchargement automatique. Le SDK et le runtime NVIDIA ne sont pas redistribués.

## Nouveautés
- Audit reproductible des conteneurs DXBC de la bibliothèque TXAA fournie, avec métadonnées RDEF des shaders et empreintes SHA-256.
- Vérification des quatre bibliothèques Streamline/DLSS de production dans les deux ZIP fournis : toutes identiques entre ces deux sources. Ce n'est ni une vérification Authenticode ni un antivirus.
- Adaptateur C++ basé sur les en-têtes **Streamline 2.14.16** : options Quality K et M expérimental, interrogation de la résolution optimale, tagging des ressources par frame, constantes caméra, appel d'évaluation, propagation des erreurs, libération des ressources. Pas de frame generation.
- Activation désactivée par défaut. Pas d'OTA ni de chargement des plugins téléchargés dans les préférences Streamline générées. Cela ne certifie pas le comportement réseau du runtime NVIDIA.
- Tests sur API simulée. Les pointeurs de test ne sont jamais déréférencés et ne représentent pas des ressources GPU.

## Analyse du jeu
`GFSDK_TXAA.win64.dll` contient 13 blobs DXBC valides au sens structurel : 1 vertex shader et 12 pixel shaders. Les quatre variantes à trois textures déclarent t0 en Texture2DMS (2 ou 4 échantillons), t1 et t2 en Texture2D. Le désassemblage de TxaaResolveDX (RVA 0x3820) montre que la fonction lie une RTV, trois SRV et un viewport, puis dessine un quad. Les deux textures t1/t2 ne sont pas identifiées sémantiquement avec certitude. Il n'y a pas de preuve qu'une profondeur et des vecteurs de mouvement complets puissent être récupérés depuis cette seule fonction. Le viewport du TXAA ne prouve pas que le moteur peut rendre à 1440p en conservant sa swapchain et son HUD en 4K.

Il faut une étape de résolution MSAA adaptée pour fournir des ressources à un seul échantillon. Une résolution moyenne des vecteurs ou de la profondeur ne doit pas être supposée correcte. La solution finale doit de préférence remplacer le passage AA en amont, sans calculer inutilement TXAA et DLSS. Ne pas forcer une simple modification de la taille de toutes les textures D3D11 (risque sur les ombres, caches et UI).

## Contrat d'intégration restant
Le futur hôte Windows doit initialiser Streamline avant DXGI/D3D11 (jamais sous DllMain), utiliser une identité d'application valide, sélectionner le périphérique réel, vérifier le support DLSS, obtenir les pointeurs de fonctions officiels, et raccorder la présentation au plugin commun (slUpgradeInterface selon la documentation). Le module fourni n'effectue pas ces opérations. Il construit les préférences, options et appels d'évaluation via des pointeurs de fonction injectés par l'hôte. Il ne faut pas appeler `prepare` avant la réussite de ces étapes.

Le futur hôte doit établir la sémantique et la provenance des ressources, la résolution distincte, les formats DXGI, le mouvement caméra/objet, le jitter, l'exposition, la séparation du HUD, les durées de vie, la restauration de l'état D3D11 et le fallback natif. Les drapeaux de vérification du Frame ne doivent être vrais qu'après validation réelle. Le validateur est une barrière conservatrice, pas une preuve de validité GPU ni un mécanisme de restauration. Il accepte seulement un cas simple : ressources 2D mono-échantillon à taille exacte, mouvement et profondeur à la résolution interne, exposition 1x1 ou automatique, rendu 4K par défaut. Les dimensions et formats effectifs devront être interrogés sur le GPU par le futur hôte. Le fallback doit être assuré par l'hôte même après une erreur de l'évaluation. `Outcome::rendered` signifie que l'appel d'évaluation a retourné eOk, pas une preuve visuelle.

## Tests reproductibles (développeur, pas nécessaires pour l'utilisateur)
Depuis ce dossier, avec les en-têtes du SDK 2.14.16 déjà extraits :
```
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/path/to/sdk/include
cmake --build build
ctest --test-dir build --output-on-failure
```
Audit statique :
```
python audit/fc4_shader_inspect.py /path/to/GFSDK_TXAA.win64.dll /path/to/sdk.zip /path/to/runtime.zip
```
Aucun accès réseau ni installation de DLL. Les tests exécutés dans l'environnement Linux ont utilisé g++ et les vrais en-têtes NVIDIA, mais uniquement une API simulée. Pas de compilation Windows, de test NGX, de test de pilote RTX ni de benchmark en jeu. Cette version ne doit pas être copiée dans le dossier bin de Far Cry 4.

## Références
- SDK fourni : docs/ProgrammingGuide.md, docs/ProgrammingGuideDLSS.md, include/sl_dlss.h.
- https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md
- https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideManualHooking.md
