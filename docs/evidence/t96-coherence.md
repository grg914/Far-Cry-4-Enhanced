# T96–T97 · Cohérence du rendu sans essai RTX

Base [05d7c73](https://github.com/grg914/Far-Cry-4-Enhanced/commit/05d7c7300d0a5e703f8e6d302f631b03ae24fb54), [CI 1216 réussie](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49226556516). La [matrice des 45 paramètres et l’installation](t95-audit-gpt-test.md) restent applicables avec les changements suivants.

## Sélection et présentation

| DLSS | Reflex classique | Compteur | NR | Frame Warp en jeu |
|---|---|---|---|---|
| Désactivé | Off, On ou Boost explicite | Les quatre choix | Inactif | Inactif |
| DLAA | Préférence Enhanced pour le minimum Reflex | Les quatre choix | Inactif | Inactif |
| Qualité | Préférence de la méthode lancée | Les quatre choix | Sous conditions T95 | Inactif |
| Autres rapports SR | Préférence de la méthode lancée | Les quatre choix | Inactif | Inactif |

Le mode natif utilise la première chaîne présentée avec une fenêtre et le périphérique attendu. Un identifiant privé évite de retenir la chaîne. Une chaîne remplacée ou présentée par un autre thread revient au rendu d’origine. Aucun moteur NGX, jitter ou chargement de DLL NGX par cette voie. Le lanceur privé conserve ses prérequis de préparation. Un compteur FPS seul avec Reflex désactivé ne lance pas NVAPI dans ce mode. Le mode latence demande les marqueurs même avec Reflex désactivé. Les résultats dépendent du pilote. La durée mesurée exclut l’écran et le début de simulation est estimé. Les refus de niveau sont retentés après 120 images ou un changement de choix. Les erreurs de présentation et de sommeil invalident les échantillons.

L’essai Windows native_warp_without_sr vérifie les appels Present de test, les bascules du compteur, la topologie graphique et un redimensionnement. Le test distinct native_warp_directcomposition simule uniquement le refus E_ACCESSDENIED de la création HWND. Il emploie ensuite les vraies API Windows sur WARP, avec suspension, grille incorrecte, retour SDR, scRGB forcé et redimensionnement. Le code 77 signale un prérequis absent. Une sortie scRGB simulée ne qualifie pas le moniteur. Les demandes de présentation spéciales telles que DO_NOT_WAIT restent sur la chaîne du jeu.

## Synchronisation et qualité

Le transport hybride enregistre les deux listes avant la soumission. Une seule remise à zéro de l’allocateur après la fin de l’image précédente. Le GPU lit la texture intermédiaire après sa transition UAV vers SRV. Les deux appels ExecuteCommandLists sur la même file conservent l’ordre. La copie de retour attend la clôture D3D12 côté GPU et la dernière clôture D3D11 reste bornée côté CPU. La voie de contrôle lit encore les pixels. La seconde liste est créée à la demande. Le test copie 48 images de contenu variable en alternant une et deux passes et contrôle la texture intermédiaire. Le comportement des deux fonctions NGX privées reste à confirmer avec le SDK autorisé.

Le test de shader WARP compare 60 réglages sur 247 pixels chacun avec la référence CPU en FP32. Les cas comprennent le noir, les bords éclairés, les valeurs négatives, la sentinelle et l’alpha. Le coût du filtre et les halos réels restent à mesurer.

La campagne T92 existante produit maintenant aussi les écarts RGB du retour D3D11 en plus du NR brut. Elle réutilise la lecture privée de contrôle. Les images de référence 0, 3, 6 et 9 ont zéro pixel comparable. Leur empreinte RGB permet de repérer un état initial différent. Pour les déplacements, exclure les 15 colonnes découvertes en sortie et 10 en entrée. Les autres images comparent les mêmes zones avec et sans historique. Dans le JSON, temporal_comparison.differences contient 24 lignes. Les deltas signés suivent la convention continu moins réinitialisé, en millionièmes pour les erreurs par canal. bright compte les pixels ayant au moins un canal au-dessus de 1. Une variation réduite peut aussi signaler une traînée. Aucun seuil arbitraire ne valide la qualité. Les anciens rapports restent lisibles et ne satisfont pas la nouvelle campagne.

## T97 · Suivi des temps d’image et préparation privée

La [CI T96](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49229072253) du commit [00d7a85](https://github.com/grg914/Far-Cry-4-Enhanced/commit/00d7a85fbf0f54d2039224df7a8fd9f5147499c7) a exécuté les 81 tests natifs Windows avec succès. Les tests 31, 32, 35, 43 et 44 couvrent respectivement le filtre et les guides, les listes hybrides, la présentation native, DX12 et DirectComposition. Le [journal Windows](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49229072253/job/151448455667) confirme leur exécution.

Quand le journal est actif, chaque ligne pacing couvre 120 intervalles consécutifs entre retours de Present réussis. Les temps incluent les attentes du jeu et du pilote. Une interruption sans présentation réussie, une sortie différente, un changement de niveau Reflex appliqué ou une nouvelle configuration NR séparent les séries. Un intervalle lent reste dans la distribution. Le rapport affiche la dernière série complète par combinaison affichée. Les FPS proviennent du temps moyen, les centiles 95 et 99 du rang supérieur. Une série partielle ne produit aucune estimation. Les calculs n’ajoutent ni requête GPU ni lecture de texture.

- native correspond au mode sans SR, motor à SubResolution et scaled à la géométrie redimensionnée. Le champ backend distingue la voie directe, le SR D3D12 seul et les deux placements NR. bypass indique une intensité nulle sur le chemin NR. mix décrit le réglage au moment de la présentation. Les sorties game, dx12_sdr et dx12_hdr indiquent la voie employée.
- Le résumé des marqueurs sépare native et armed par niveau Reflex accepté. Il écarte les valeurs absentes ou invalides. Le niveau −1 signifie que le pilote n’a confirmé aucun réglage. Le compteur de valeurs désigne les observations du journal, dont la couverture peut se recouper. Ces données ne mesurent ni le délai du moniteur ni la latence de la souris.
- La compilation privée exécute aussi le test sans SR. Les deux tests de présentation DX12 passent par CTest pour distinguer un prérequis indisponible (77) d’un échec. Une sélection vide est une erreur. Le reçu ne certifie ni les API facultatives ni le jeu.

## Limites

Les matrices de vue doivent être rigides sans réflexion. Les deux projections doivent être identiques, centrées, adaptées aux dimensions et en profondeur inversée. Cela ne fournit pas une pose tardive indépendante. Les preuves archivées ne séparent ni le premier plan ni les quatre traits des icônes et de la carte. Conserver le HUD, les mains et la présentation du jeu. Ni le test WARP ni le compteur ne prouvent une exécution NVIDIA Frame Warp. Le HDR Latewarp en rotation, DirectComposition en jeu, les FPS et la latence réelle restent ouverts. Aucune activation de l’historique NR continu dans le jeu.
