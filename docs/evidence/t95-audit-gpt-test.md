# Audit de gpt-test du 14 décembre 2026

**Décision pour le jeu.** Conserver Frame Warp inactif. Les captures de caméra connues correspondent à des consommateurs du rendu. Elles ne donnent ni le producteur de la pose tardive ni une image du monde sans premier plan. Une commande GPU réussie ne suffit pas pour remplacer l’image du jeu.

Base examinée [T93](https://github.com/grg914/Far-Cry-4-Enhanced/commit/a05945737fd47b3d21caec559b1d370ce0c19769). Premier lot [T94](https://github.com/grg914/Far-Cry-4-Enhanced/commit/dcf36a5b835b0cebfaa15dec29b901e1a795aee0), [CI publique 1215 réussie, 5 tâches sur 5](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/49224930568). T95 ajoute les contrôles décrits ci-dessous. La CI publique ne contient ni jeu ni SDK NGX privé.

## Quel chemin exécute les options

Le tableau décrit les choix enregistrés du menu avec le lanceur privé en mode **Hybrid Menu**, consentement, jitter, mode Qualité et DLL exactes. Le commutateur DX12 d’affichage est indépendant de D3D12 pour le calcul. Le jeu reste D3D11. Les calculs NR ont lieu sur des surfaces FP16, même si la sortie écran est SDR.

| Méthode en Qualité | NR désactivé | Pre-SR | Post-SR |
|---|---|---|---|
| Enhanced | SR D3D11 | NR puis SR D3D12, scène HDR | SR puis NR D3D12, scène HDR |
| Moteur | SR D3D11 sur SubResolution | NR puis SR D3D12, image LDR | SR puis NR D3D12, image LDR |
| Hybride | SR D3D12 seul sur géométrie Enhanced | NR puis SR D3D12, scène HDR | SR puis NR D3D12, scène HDR |

- DLAA conserve la méthode Enhanced. Équilibré, Performance et Ultra Performance conservent les chemins D3D11. Une demande Hybride hors Qualité utilise alors la géométrie Enhanced. Les préférences NR sont conservées. Le mode désactivé garde la présentation facultative et les effets finaux, avec compteur et Reflex classique indépendants depuis [T96](t96-coherence.md).
- Sans lancement expérimental autorisé, le sélecteur Hybride ne suffit pas. Les choix forcés PreSR et PostSR du lanceur priment sur les trois préférences NR. L’INI peut remplacer le mode choisi en ligne de commande. Vérifier la méthode réellement admise dans le journal. Une fois le backend sélectionné, aucun basculement de session NGX en cas d’échec.
- La validation de la sélection ne démontre ni la compatibilité de chaque résolution avec les dimensions optimales NGX ni la qualité visuelle. Moteur peut agrandir au moment de Present avec une interface déjà incorporée. Ce cas ne donne pas une référence HDR avant interface.

## Les 45 lignes du menu

Les identifiants sont les indices stables à partir de 0, indépendamment de l’ordre visuel. Les clés de [la table de persistance](../../direct-dlaa/enhanced_menu.cpp) sont dans `%LOCALAPPDATA%\FarCry4Enhanced\fc4-enhanced-menu.ini`. Elles sont distinctes du profil historique de `settings/`. Le test Python associe chaque sélecteur à son champ, sa capacité et son index. Le test C++ exerce les 990 paires et leurs 10 104 couples de valeurs. Il vérifie le format et la relecture en mémoire, sans attester la réouverture du menu en jeu.

| ID | Clé | Effet et interactions à surveiller |
|---:|---|---|
| 0 | dlss_mode | DLAA, quatre rapports SR, désactivé. Relance. Détermine géométrie et phases de jitter. |
| 1 | dlss_preset | Auto demande K ou L en Ultra Performance. K, L, M explicites. Recréation en limite d’image. Le modèle obtenu reste à observer. |
| 2 | reflex | Off, On, Boost. La préférence Frame Warp de la méthode active relève Off vers On. Le refus du pilote conserve le dernier niveau accepté. |
| 3 | counter | FPS, latence, les deux ou aucun. Temps d’image en repli combiné. La latence des marqueurs exclut l’écran. |
| 4 | af16 | AF 16× sélectif sur les textures du décor. Relance. Éviter de cumuler d’emblée avec les biais maximaux. |
| 5 | stream | Budget terrain de 2, 6 ou 12 ms. À 120 FPS le budget total par image vaut 8,33 ms. |
| 6 | mip0 | Chargement du mip le plus fin, pression mémoire. Relance pour comparer à cache équivalent. |
| 7 | detail | Détails au sol à 200, 400 ou 600 m. Cumule le coût de terrain avec 5, 6, 8. |
| 8 | sharp | Biais terrain de 0, −1 ou −2. Vérifier le scintillement avec la netteté SR. |
| 9 | lod | Seuils d’objets à 1, 0,7 ou 0,5. KillLodScale conservé pour limiter les disparitions à grand FOV. |
| 10 | vegetation | Seuils à 1, 0,6 ou 0,3. Charge accrue avec densité et ombres. |
| 11 | shadows | Étend les cascades lointaines, conserve la plus proche. Contrôler stabilité et résolution des ombres. |
| 12 | sharpen | Accentuation à 0, 0,35 ou 0,7. Peut révéler des halos de NR. |
| 13 | vibrance | 0, 0,15 ou 0,30. Interagit avec la saturation et le rendu HDR. |
| 14 | fov | Horizontal 90 à 120° ou jeu. Vérifier bords et transitions de projection. |
| 15 | a2c | Couverture du feuillage, niveau 2 ou jeu. Rechargement possible. Ne prouve pas un MSAA actif. |
| 16 | dof | Désactivation du flou de profondeur sur les chemins DLAA et SR. |
| 17 | post_final | Sortie SR ou image avec interface. En HDR actif et avec SR ou DLAA, traitement avant composition afin de préserver la référence. |
| 18 | density | Densité végétale ×1,5 ou ×2 sur les zones chargées ensuite. |
| 19 | world | Anneaux de chargement ×1,5 ou ×2. Surveiller les à-coups et la mémoire. |
| 20 | blood | Taille ×1,5 ou ×2 et durée ×2 ou ×3 des traces visuelles. |
| 21 | hd_textures | Ressources HD locales vérifiées au lancement. Pas d’import de configuration XML. |
| 22 | weapon_fov | Projection de premier plan de 70 à 110° ou jeu. Ne fournit aucun masque de pixels. |
| 23 | ads_sens | Multiplicateur de sensibilité en visée de 0,5 à 2. Ne fournit aucune pose tardive. |
| 24 | ads_zoom | Grossissement ×1,25, ×1,5 ou ×2. Le changement de projection interdit le warp. |
| 25 | water | Résolution de l’eau ×2. Indépendante de la teinte. |
| 26 | dx12 | Présentateur alternatif à la relance. Route HWND puis DirectComposition sous conditions. |
| 27 | hdr | Sortie scRGB si DX12 et HDR Windows disponibles. Sinon conserver le traitement SDR. |
| 28 | hdr_white | Blanc Windows ou 100 à 300 nits, borné au pic retenu. |
| 29 | dlss_route | Enhanced, Moteur ou Hybride. Pas de demande de relance pour ce seul choix en DLAA ou mode désactivé. |
| 30 | contrast | +0,1, +0,2 ou −0,1. Même cible que la netteté. |
| 31 | saturation | +0,15, +0,30 ou −0,20. Éviter de forcer aussi la vibrance pour qualifier le HDR. |
| 32 | exposure | −0,5 à +0,5 IL. Laisser neutre pour distinguer la surexposition de NR de celle du post-traitement. |
| 33 | vignette | Suppression du vignettage en DLAA et SR. Comparer les coins à exposition fixe. |
| 34 | lighting | Éclairage Golden Path, au lancement. Modifie le contenu avant NR et HDR. |
| 35 | water_color | Teinte Golden Path, au lancement. Partage la fusion de patch avec 21 et 34. |
| 36 | nr_enhanced | Préférence NR Enhanced, désactivé, avant ou après SR. |
| 37 | nr_motor | Même choix pour Moteur, guides sur la grille interne. |
| 38 | latewarp_enhanced | Préférence Enhanced, également sélectionnée en DLAA. Aucun warp en jeu. |
| 39 | latewarp_motor | Préférence Moteur, sans effet sur NR. Aucun warp en jeu. |
| 40 | nr_hybrid | Préférence Hybride, désactivé conserve le calcul SR D3D12 si admis. |
| 41 | latewarp_hybrid | Préférence Hybride indépendante de NR. Aucun warp en jeu. |
| 42 | nr_strength | 0 à 100 % par pas de 25. Zéro court-circuite NR, les guides supplémentaires et la passe intermédiaire, conserve les allocations. |
| 43 | nr_limit | Borne par canal à 5, 10, 20 ou 40 % avant pondération. Les canaux noirs restent noirs. |
| 44 | nr_highlights | Protection forte, standard ou légère. Inclut les voisins directs d’une haute lumière. |

## Corrections et limites mesurables

**NR.** Le [retour T86](t86-nr-hdr-guard.md) décrit des artefacts malgré des évaluations réussies. T94 amortit la transition et protège aussi le côté sombre d’un bord lumineux. Les quatre lectures voisines ont un coût GPU à mesurer. Le mélange par défaut reste 25 % × 10 %, soit au plus 2,5 % du canal avant arrondi. Aucun filtre temporel non qualifié n’est activé. Les guides Post-SR prennent profondeur et mouvement au même texel, corrigé du décalage réel de viewport. Les mouvements restent en UV précédent moins courant. Une pause d’au moins 250 ms invalide l’historique SR à la frontière suivante. Cette heuristique ne détecte pas toutes les coupes rapides.

[T92](t92-nr-temporal-campaign.md) ne contient pas de résultat RTX. La campagne privée étendue conserve ses six images, puis ajoute trois observations avec jitter opposé sur les axes et trois avec translation de 10 pixels internes. Le comparateur corrige la translation de 10 ou 15 pixels et exclut la bande découverte. Quatre processus croisent Pre/Post et reset/continu. Le parseur exige les douze images par processus pour la nouvelle campagne. Le mode continu reste réservé à cette qualification. Il faut comparer les écarts statiques, la réponse aux coupures, les contours mobiles et les images de sortie. Le changement de SR peut aussi influer sur les résultats Post-SR.

**FPS et latence.** Les attentes CPU du producteur et du résultat hors lecture de contrôle laissent place à l’ordre des files GPU. T96 conserve seulement l’attente finale bornée hors contrôle de pixels. Aucun gain chiffré sans mesure. Le présentateur contrôle les retours de synchronisation et cesse de réutiliser les ressources en cas de doute. Les journaux DX12 distinguent durée CPU de présentation, attente, appel Present et maximum. Les marqueurs Reflex vont du début de simulation estimé à la fin GPU. Une simulation de Present ne doit modifier ni les captures ni les marqueurs.

**Frame Warp.** [T93](t93-second-camera-consumer.md) établit deux consommateurs. Le décodeur assemble les quatre matrices RH reverse-Z non jitterées et refuse une projection différente. Le chemin privé SDR accepte des guides natifs 1:1 sans SR avec une session dédiée et un monde sans premier plan attesté. Le compositeur restaure le premier plan fixe puis les couches HUD dans l’ordre. Un essai WARP utilise un backend de copie. L’absence de premier plan doit être explicite. La différence de profondeur seule confondrait les mains et les murs proches.

Aucune option distincte pour les quatre traits du viseur dans les 45 lignes. Le rôle historique `crosshair_map_icons` du [registre des shaders](../../audit/dunia-3dmigoto-original-map.json) mélange plusieurs usages. Les fichiers reticle_01 à reticle_04 ne prouvent pas l’identité de ces quatre traits. Une suppression globale risquerait de masquer carte et icônes. L’isolation doit conserver le reste du HUD, y compris pendant la visée et dans les menus. La recomposition synthétique SDR et scRGB ne démontre pas cette séparation. La [perte de hautes lumières T83](t83-hdr-isolation.md) reste à requalifier avec [T84](t84-hdr-range-bridge.md). Ni la sonde BGRA ni les lectures différées ne peuvent publier une image du jeu.

## Installation privée et retour arrière

1. Utiliser uniquement le checkout propre de gpt-test sous Windows x64 avec le SDK privé autorisé, les en-têtes Streamline épinglés et MinHook. Voir [les prérequis](../pre-dlaa-qualification.md) et [la route directe](../direct-dlaa-route.md). Ne pas placer les DLL du fournisseur dans Git.
2. Le script [build_private_proxy.ps1](../../private-ngx/build_private_proxy.ps1) construit avec les options de compilation `-DirectDlaa` et, pour Hybride, `-HybridExperiment`. Contrôler le reçu du même commit et les empreintes. L’inventaire local ne doit jamais remplacer le SR épinglé. NR temporel utilise SR + NR. HDR seul utilise SR + Latewarp.
3. Le [lanceur](../../private-ngx/run_direct_dlaa.ps1) vérifie la présence du jeu fermé, du reçu et du proxy. L’essai hybride demande Qualite, complet, jitter et consentement explicite. Les archives privées HD et Golden Path restent facultatives. Le lanceur refuse un proxy, un reçu ou un fichier de configuration déjà présent et vérifie les copies avant démarrage. La DLL du proxy est publiée en dernier.
4. À la fermeture, restauration des archives et retrait des fichiers reconnus. Après une interruption, le mode `-Uninstall` du même lanceur traite les restes. Une ancienne preuve à une seule empreinte ne permet pas de retirer automatiquement le fichier .env. Un fichier étranger ou modifié est conservé. Le fichier INI des préférences reste dans le profil.

## Critères avant activation

Conserver une seule validation privée groupée avec le jeu de base. Reprendre la même sauvegarde et comparer à exposition fixe, avec et sans NR, soleil rasant, végétation, ciel, déplacement latéral, visée et changement de scène. Vérifier les bordures, la netteté du HUD et les mains. Comparer les temps d’image médians et les centiles 95 et 99, les marqueurs Reflex et les échecs de présentation sur le même écran. Contrôler la sortie SDR, HDR Windows, perte de focus et redimensionnement. Sans source tardive indépendante, couches natives démontrées et résultat GPU valide de l’image courante, conserver le rendu existant. Aucun lancement automatique ni essai DLC à ce stade.
