# T99 · Stabilité, présentation et séparation des couches

Sur grg914/gpt-test, base [T98](https://github.com/grg914/Far-Cry-4-Enhanced/commit/73bf74d5ff5063c734a43872d7dd26e06a132e7d) vérifiée par la [CI 1219](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49288560838). Les [45 réglages](t95-audit-gpt-test.md), les [méthodes et le mode sans SR](t96-coherence.md) restent identiques. Aucune DLL ajoutée.

| Sujet | Travail dans cette révision | Limite pour le jeu |
|---|---|---|
| NR | Le filtre protège les huit voisins d’un point lumineux. Chaque groupe 8×8 lit 100 références avec bordure, contre 320 au maximum pour les quatre voisins auparavant. Le filtre garde l’alpha et ne réinjecte aucune sortie NR. | Le coût de la barrière locale et les effets sur halos, scintillement et exposition restent à mesurer sur RTX. |
| T92 | Les quatre parcours de 12 images produisent huit comparaisons par route et séquence. Une référence de départ différente invalide la comparaison concernée. Le rapport distingue hausse des erreurs, nombre de pixels modifiés et écart de hautes lumières. | Une hausse de l’écart temporel peut aussi refléter un détail restitué. Aucun seuil visuel inventé. Réinitialisation conservée en jeu. |
| DX12 et HDR | Atténuation progressive du gain entre 0,5 et 3,5 niveaux sur 255, respect du pic par canal et retour au blanc papier si les vues sont incompatibles. Test de lecture du rouge FP16 après la clôture DX12 sur DirectComposition. | Le test force le mode HDR par logiciel. Il ne mesure ni la luminance du moniteur ni la latence entrée-écran. |
| Matrices Dunia | Les quatre matrices sont comparées aux deux vues et projections courantes après transposition. Une paire rigide appartenant à une autre caméra est refusée. | Le contrôle ne prouve ni la provenance ni la fraîcheur de la pose. |
| Pose tardive | Les contrôles d’identité, de séquence et de consommation d’entrée restent obligatoires. | Les [deux consommateurs T93](t93-second-camera-consumer.md) reçoivent les mêmes données. Aucun producteur indépendant établi. |
| Premier plan et HUD | Le témoin SDR compare scène, copie du premier plan, couches HUD dans l’ordre et résultat natif. Accord CPU, GPU et alpha requis, avec contribution des couches. Essai avec ou sans HUD, source réutilisée et premier plan transparent. | Les entrées synthétiques sont séparées au départ. Extraire le monde, ses guides et les couches natives reste à prouver. Le témoin SDR ne qualifie pas le HDR. |
| Quatre traits | Piste FEU distincte et aperçu réversible décrit ci-dessous. | Noms et comportement des instances en jeu inconnus. Aucun changement de menu ou suppression du shader commun à la carte. |
| Reflex 2 | La publication privée refuse une texture étrangère, même de même format, et les captures non vérifiées. Le test sans SR ni NR utilise un moteur de copie. | Frame Warp reste inactif en jeu. La correction affine T84 a qualifié la conservation des hautes lumières sur RTX en synthétique; le raccordement HDR natif et la requalification après T99 restent ouverts. Reflex classique demeure indépendant. |

## Viseur et fichiers privés

[FarCry4-File-Lists à la révision 8a39b1c](https://github.com/Open-Source-Modding/FarCry4-File-Lists/blob/8a39b1cf2ef5cd430ca72d0728a3e06efd64ed64/common.filelist) contient le chemin exact `ui\singleplayer\hud\mainhud\h_reticule.feu`. La clé CRC-64 est 95366a52efbcfdcd. Une liste de chemins ne décrit pas le contenu du fichier. Les quatre textures reticle_01 à reticle_04 ne suffisent pas à attribuer les quatre traits.

Outil local facultatif sur une copie privée existante, sans extraction vers le dépôt. Les archives compressées nécessitent liblzo2. Les lignes suivantes illustrent deux entrées possibles.

~~~text
python audit/reticule_preview.py --data-dir <dossier_des_archives>
python audit/reticule_preview.py --movie <chemin_vers_h_reticule.feu> --private-preview <nouveau_dossier_privé>
~~~

Le premier mode ne produit que des métadonnées. Le second fournit une copie .preview si un seul ensemble de quatre placements simples et nommés est reconnu sur une même image. Les noms reticule, reticle et crosshair avec directions sont des hypothèses. Les profondeurs doivent être distinctes. Seul le multiplicateur alpha des quatre instances change. Les scripts peuvent modifier le résultat à l’exécution. Le code de retour 2 signale une absence ou une ambiguïté. L’outil ne modifie ni les archives ni les ressources partagées et ne propose aucune installation. Conserver toute copie dérivée hors de Git.

## Contrôles

Validation locale Linux par audit/local_validate.py avec option --native, 408 tests d’audit réussis et deux réservés à Windows, 49 tests de réglages, Lua 5.1, ActionScript et 26 tests natifs. Vérifications séparées sous ASan et UBSan, 10 tests d’adaptateur et audit/test_neural_process.ps1 sous PowerShell 7. Contrôler la CI du commit pour D3D11 WARP, les 60 configurations du filtre NR sur 19×13, DirectComposition et le présentateur. Les lectures de pixels de test ne sont pas ajoutées à la boucle de présentation du jeu. Aucune qualification du SDK privé ou du rendu RTX dans cette révision.
