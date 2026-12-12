# Route DLAA directe (Pass 192)

Branche : `claude/project-thread-xz761j`, créée depuis `prototype-live` à `27af405`. `main` et `prototype-live` ne sont pas modifiées.

La revue indépendante qui justifie cette route est dans la Claude Doc « Far Cry 4 Enhanced — revue critique de prototype-live et route DLAA directe ».

## Principe

Le mod **pilote** l'image au lieu de prouver ce que le moteur a fait :

1. Le jitter est un simple décalage de viewport, appliqué uniquement quand la profondeur principale de la scène est liée et que le viewport est plein écran. Les ombres, réflexions, post-traitements et l'interface ne sont jamais décalés.
2. À la passe de mouvement du moteur (PS `886924cd…`), le mod garde le SRV de profondeur et recopie **sur le GPU** le constant buffer b0 qui contient la matrice de reprojection du moteur. Il n'y a ni relecture CPU, ni contrat caméra, ni comparaison entre deux reconstructions de caméra.
3. À la première passe qui lit la scène HDR (PS `e93204fe…`, sinon la composition `130fccec…`), le mod calcule les vecteurs de mouvement et une copie R32 de la profondeur, évalue le DLAA, puis recopie le résultat dans la texture de scène du moteur **avant** le draw natif. Le reste de l'image (bloom, tone mapping, UI, `Present`, Auto HDR, overlays) n'est ni observé ni classé.
4. En cas d'échec, rien n'est recopié et le moteur compose sa propre image. L'image suivante demande un reset de l'historique.

## Machine d'état (`direct-dlaa/direct_dlaa_core.hpp`)

| Mode | Jitter | Entrée | Sortie |
|---|---|---|---|
| `learning` | non | démarrage, resize, fin du repli | 3 images consécutives avec passe de mouvement et ancrage, puis backend prêt → `armed` |
| `armed` | oui | voir ci-dessus | 3 images consécutives non publiées → `fallback` |
| `fallback` | non | ratés répétés (menus, cinématiques, chargements) | 120 Present → `learning` |
| `dead` | non | device retiré, 3 échecs d'évaluation au total, 2 échecs de préparation | aucune : tous les hooks deviennent transparents |

Un refus de classification n'est jamais terminal. Un `Present` venant d'un autre device (overlay, fenêtre annexe) est ignoré et compté (`foreign_presents`), jamais terminal.

Une image armée n'est publiée que si un viewport de la profondeur principale a réellement été décalé pendant cette image. Sinon l'évaluation est refusée, l'image reste native, le refus est compté (`unjittered`) et compte comme un raté.

## Mesures contre les gels

- **Garde de réentrance `thread_local`** : pendant l'appel original de `Present` (composition DXGI, Auto HDR, overlays) et pendant tout travail du mod (NGX compris), chaque hook appelle directement l'original.
- **Aucun verrou** sur le thread de rendu. Les identités de shaders sont des pointeurs atomiques écrits par `CreatePixelShader` (jusqu'à 4 instances par rôle si le jeu crée plusieurs fois le même bytecode). Le rôle du shader est calculé une fois au `PSSetShader`, pas à chaque draw.
- **Aucun travail lourd au milieu d'une image** : le compute shader est compilé et les textures privées sont allouées pendant la préparation du backend, au `Present`. Le journal reste ouvert pour toute la session (aucun appel au système de fichiers par seconde sur le thread de rendu).
- **Hooks réduits** : `Present`, `ResizeBuffers`, `CreateSwapChain`, `CreatePixelShader`, `PSSetShader`, `OMSetRenderTargets`, `OMSetRenderTargetsAndUnorderedAccessViews`, `RSSetViewports`, `ClearState` et les quatre `Draw*`. Le chemin courant est une comparaison de pointeur. Il n'y a ni Map/Unmap, ni copie hookée, ni requête GPU, ni attente GPU.
- **État D3D11 préservé à la main** : seules les liaisons touchées par le calcul mouvement/profondeur (shader CS, t0, b0-b1, u0-u1, cibles OM) sont sauvegardées puis restaurées ; plus aucun `SwapDeviceContextState` au milieu de l'image (voir Pass 198). NGX préserve lui-même l'état du contexte immédiat D3D11 (guide DLSS 5.2.5).
- **`GetDeviceRemovedReason()` à chaque Present** : en cas de perte du device, le mod passe en `dead` et le motif est écrit dans le journal.
- **Resize** : toutes les références privées et la feature NGX sont libérées avant l'appel original.

## Hypothèses explicites (non vérifiées en jeu)

- La passe `886924cd…` lit en t0 la profondeur principale (R32_FLOAT_X8X24) et en b0, à l'offset 0, la matrice « clip courant non jitteré → clip précédent », stockée colonne par colonne. C'est la même convention que le shader caméra existant (`src/d3d11_frame.cpp`).
- La profondeur lue par cette passe est la ressource liée comme DSV pendant la géométrie de scène.
- Les passes de rendu sont émises sur le thread qui appelle `Present`. Sinon, le mod reste en `learning` et le jeu rend nativement.
- Le signe du jitter attendu par NGX est celui du décalage de viewport. Référence (pas une preuve en jeu) : `NVIDIA-RTX/Streamline_Sample` 94da85b passe `jitterOffset = GetPixelOffset()`, et Donut décale la projection de +x pixel vers la droite et +y vers le bas pour ce même offset, soit un décalage de viewport de (+x, +y) ; Streamline 625db07 transmet `jitterOffset` tel quel à `NVSDK_NGX_Parameter_Jitter_Offset_X/Y` (`sl.dlss/dlssEntry.cpp`). Le signe +1 par défaut est donc cohérent avec NVIDIA. Il peut être inversé sans recompiler avec `FC4_DIRECT_DLAA_JITTER_SIGN_X=-1` ou `FC4_DIRECT_DLAA_JITTER_SIGN_Y=-1`.
- Les passes plein écran qui gardent la profondeur principale liée (éclairage différé, brouillard) sont décalées avec la géométrie. Si elles échantillonnent par UV interpolées, un léger flou est possible : à observer.
- Le backend NGX refuse de s'armer si le `nvngx_dlss.dll` chargé n'est pas le fichier épinglé du dossier `FC4_ENHANCED_NGX_RUNTIME` (journal `ngx_runtime_not_pinned_path`).
- Phase 1 : mouvement caméra seul. Les objets en mouvement peuvent laisser des traînées. Le flou de mouvement et la profondeur de champ doivent être désactivés pour le premier essai.

## Fichiers

| Fichier | Rôle |
|---|---|
| `direct-dlaa/direct_dlaa_core.hpp` | Halton, politique de viewport, machine d'état (portable) |
| `direct-dlaa/direct_dlaa_core_test.cpp` | tests portables (CI Linux et Windows) |
| `direct-dlaa/direct_dlaa_runtime.{hpp,cpp}` | hooks, capture, compute shader, évaluation, recopie |
| `direct-dlaa/warp_direct_dlaa_test.cpp` | test WARP complet avec backend simulé |
| `direct-dlaa/direct_proxy.cpp`, `.def` | `d3d11.dll` proxy, activé seulement si `FC4_DIRECT_DLAA=1` (environnement, ou fichier `fc4-direct-dlaa.env` à côté du DLL car Ubisoft Connect relance le jeu sans l'environnement) et build FC4 vérifié ; chaque raison de non-activation est journalisée |
| `direct-dlaa/direct_null_backend.cpp` | backend sans SDK pour la CI : ne s'arme jamais |
| `private-ngx/direct_ngx_backend.cpp` | backend NGX privé : DLAA, preset M demandé, HDR, AutoExposure, profondeur inversée |

## Compilation privée (le jeu n'est ni installé ni lancé)

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $cmakePath = $null
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $cmakePath = & $vswhere -latest -products '*' -find '**\CMake\bin\cmake.exe' | Select-Object -First 1
    }
    if (-not $cmakePath) {
        $standard = Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $standard -PathType Leaf) { $cmakePath = $standard }
    }
    if (-not $cmakePath -or -not (Test-Path -LiteralPath $cmakePath -PathType Leaf)) { throw "CMake introuvable : verifier Visual Studio / CMake." }
    $env:Path = "$(Split-Path -Parent $cmakePath);$env:Path"
}
cmake --version
if ($LASTEXITCODE -ne 0) { throw "CMake failed." }
# Depuis un clone propre de la branche, au commit exact a tester :
.\private-ngx\build_private_proxy.ps1 -ConfirmPrivateLicense -DirectDlaa -NgxSdkRoot "<SDK_NGX_EPINGLE>"
```

Le script compile un seul `d3d11.dll` dans `…\direct-proxy\Release\`, exécute `direct_dlaa_core_test` et `warp_direct_dlaa_test`, puis écrit un reçu `route=direct-dlaa`. Il s'arrête au premier échec.

## Essai en jeu (étape 3 — suspendu, autorisation distincte requise)

Préparation :

- Auto HDR de Windows désactivé pour FC4.
- Plein écran fenêtré, pour qu'un éventuel blocage reste fermable.
- Overlays désactivés.
- Anticrénelage Off, flou de mouvement et profondeur de champ désactivés.
- Indicateur NGX activé (`ShowDlssIndicator`) pour lire le preset et le modèle effectifs.

Variables d'environnement : `FC4_DIRECT_DLAA=1`, `FC4_ENHANCED_NGX_RUNTIME`, `FC4_ENHANCED_NGX_DATA`, `FC4_ENHANCED_NGX_PROJECT_GUID` (identiques à la route privée existante) et `FC4_DIRECT_DLAA_LOG=<chemin absolu>`. Le journal contient une ligne par seconde (`mode`, `published`, `consecutive`, `max_consecutive`, `misses`, `fallbacks`, `unjittered`, `foreign_presents`, `last_backend`, `device_removed`) et une ligne à chaque changement de mode.

Critères de l'étape 3 :

- aucun gel ni crash pendant 10 minutes à Kyrat ;
- `device_removed=0x00000000` ;
- `max_consecutive >= 600` ;
- indicateur NGX montrant DLAA, preset M et le modèle ;
- image fixe stable : un mauvais signe de jitter produit un flou ou un scintillement net ;
- fermeture normale.

Rollback : `private-ngx/run_direct_dlaa.ps1` le fait automatiquement à la fermeture du jeu relancé par Ubisoft Connect ; à la main, supprimer `d3d11.dll` et `fc4-direct-dlaa.env` du dossier du jeu.

## Couverture actuelle

- Tests portables exécutés localement : OK.
- Compilation et édition de liens du runtime, du proxy et du test WARP contrôlées localement avec MinGW-w64. C'est une vérification de types et de symboles, pas une exécution.
- CI 879 (run 48903431089, commit `18c1fcd`) : 5/5 réussis ; `direct_dlaa_core` et `native_warp_direct_dlaa` passent sous MSVC/WARP. La CI 878 avait échoué sur des valeurs attendues erronées du test lui-même.
- Le backend NGX n'est compilé que dans la build privée, avec le SDK.
- Aucune exécution en jeu.

- Pass 202 — jitter classé par état de profondeur — Essai sans-ngx de f5a169e : 87 i/s, 3465 publications d'affilée, aucun gel, mais les ombres clignotent toujours, donc la cause est notre jitter et non NGX ni Auto HDR (le jeu de base, AA coupé et Auto HDR coupé, ne clignote pas). Le temps d'image du journal est l'intervalle entre deux Present : 1 à 3 ms en « learning » correspond aux menus et chargements, 9,5 ms en « armed » au monde 3D ; l'écart vient de la scène, pas d'un surcoût du mod. Changement : comme le prévoyait docs/viewport-jitter-pivot.md, seuls les draws dont l'état depth-stencil active le test de profondeur reçoivent le viewport décalé ; les passes sans test de profondeur (éclairage plein écran, masques d'ombre, composition) gardent le viewport du jeu. Les quads testés en profondeur restent décalés, ce qui évite la barre du bas du Pass 200. L'état est mis en cache par identité (référence conservée). À tester en jeu : ombres et barre du bas.
- Pass 203 — retour au jitter du Pass 201, essai A/B sans jitter — Essai de 61db5c4 (main après la PR #1) : les ombres clignotent toujours, la barre claire en bas de l'écran est revenue (photo : liseré d'un pixel sur le bord bas), 44 i/s ; le journal confirme le bon build (fullscreen_unshifted ≈ 35 par image). Le classement par état de profondeur ne corrige pas les ombres et ramène la barre : il est désactivé (constante gUnshiftDepthDisabled), on revient au comportement de f5a169e. Correction du Pass 202 : l'essai sans-ngx affiche l'image jitterée brute, sans accumulation, donc un clignotement y est attendu ; il ne prouve pas que le jitter cause le clignotement avec NGX. Ajout : `-SansJitter` dans le lanceur (FC4_DIRECT_DLAA_JITTER=0, note proxy_jitter_off) évalue DLAA sans décalage de viewport et avec un jitter nul transmis à NGX. Si les ombres restent stables sans jitter, la cause est l'interaction du jitter avec les passes d'ombre (piste suivante : passes à résolution réduite non jitterées) ; sinon elle est du côté des entrées NGX (vecteurs de mouvement, profondeur, position de l'ancre). Les 44 i/s correspondent au coût de NGX en DLAA 4K (environ 11 ms), inchangé par ces réglages.
- Pass 204 — jitter étendu à toute la scène (option) — Essai -SansJitter (e342386 sur main) : ombres stables et plus de barre en bas, mais image plus floue à l'arrêt sur les arbres et feuillages et plus nette en mouvement (DLAA sans jitter n'a pas d'information sous-pixel). Le jitter est donc bien la cause des deux défauts. Hypothèse : les passes plein écran d'éclairage et d'ombres différées tournent sans la profondeur principale liée en DSV, donc sans décalage, alors qu'elles lisent la profondeur jitterée ; la position reconstruite change à chaque image et le test d'ombre bascule. Ajout : `-JitterScene` (FC4_DIRECT_DLAA_JITTER_SCOPE=scene, note proxy_jitter_scope_scene) décale toutes les passes à viewport plein écran depuis la première liaison de la profondeur principale jusqu'à l'ancre. Le comportement par défaut ne change pas ; il deviendra le défaut si l'essai règle les ombres sans flou.
- Pass 205 — jitter « scène » par défaut — Essai -JitterScene (20817ee) : le propriétaire confirme que les ombres ne clignotent plus, que la barre du bas a disparu et que les feuillages sont nets ; journal stable (proxy_jitter_scope_scene, 1351 publications d'affilée, aucun device_removed), temps d'image armé moyen 19,5 ms. La portée « scène » devient le défaut ; l'ancienne portée reste disponible avec `-JitterDepth` (FC4_DIRECT_DLAA_JITTER_SCOPE=depth). Le test WARP fixe la portée « profondeur », car sa passe d'ombre utilise un viewport plein écran. Coût : le mod seul coûte environ 0,4 ms (sans-ngx 87 i/s contre 90 sans mod) ; le reste vient de NGX DLAA en 4K (environ 11 ms sur RTX 5060 Ti). Les options de création (HDR, AutoExposure, MVLowRes, DepthInverted) sont celles recommandées ; il n'y a plus de gain notable à attendre côté DLAA. Étape suivante : DLSS Qualité.
- Pass 206 — Valley of the Yetis validé, sonde des passes de scène pour DLSS Qualité — Essai du propriétaire dans Valley of the Yetis : DLAA actif, 1679 publications d'affilée, aucun device_removed ni échec NGX ; le pipeline commun couvre ce DLC (Durgesh et Hurk restent optionnels, non débloqués). DLSS Qualité demande que la scène soit calculée en 2560×1440. Piste retenue : réduire les viewports plein écran de la portée « scène » pour rendre dans un coin des textures 4K, puis évaluer NGX avec un sous-rectangle d'entrée ; l'interface et le post-traitement restent en 4K. Les passes plein écran qui lisent leurs entrées par coordonnées normalisées (sample) ne suivraient pas ce coin, contrairement à celles qui lisent par position de pixel (ld) ; c'est la cause probable des traînées de bord de la sous-résolution native du jeu (docs/subresolution-experiment.md). Ajout, en lecture seule : à la création de chaque pixel shader, le runtime compte dans le flux DXBC les instructions sample/gather et ld et repère une entrée SV_Position ; pendant une image armée, chaque passe de scène sans test de profondeur écrit une ligne `scene_pass` (identifiant court du shader, compteurs, profondeur principale liée, taille et format de la cible), au plus 96. Aucun changement de rendu.
- Pass 207 — nettoyage du code actif en jeu — Revue de tout ce qui s'exécute dans le d3d11.dll privé (direct_proxy, runtime, backend NGX, compteur FPS). Retiré : le chemin mort de « plein écran non décalé » (constante gUnshiftDepthDisabled, copie des viewports décalés, cache d'état de profondeur, compteur fullscreen_unshifted et son champ de journal). Borné : la sonde des passes de scène (Pass 206) se ferme après 1200 images armées ou 96 shaders relevés ; ensuite plus aucune requête d'état par draw, plus d'analyse DXBC à la création des shaders, et ses tables sont libérées (ligne `scene_probe_closed`). Conservé après examen : l'appel par draw au hook se limite à un test de pointeur hors des trois shaders connus ; une seule lecture de GetDeviceRemovedReason par image ; le compteur FPS (quelques microsecondes au Present, état restauré par SwapDeviceContextState au Present, sûr) ; la copie privée de la couleur (environ 0,15 ms en 4K FP16, gardée car le DLAA validé en dépend et le gain serait inférieur à 1 %). Le code hérité du dépôt (src/, native-runtime hors runtime direct, menu/, settings/, audit/) n'est pas compilé dans ce d3d11.dll et ne peut pas le ralentir.
- Pass 208 — NVIDIA Reflex et Boost — Choix du propriétaire en attente (Reflex d'abord ou avec DLSS Qualité) ; Reflex avancé en premier car indépendant. Le d3d11.dll charge nvapi64.dll depuis System32, active le mode faible latence (NvAPI_D3D_SetSleepMode, Boost en option) au premier Present du thread de rendu, puis à chaque image : marqueur PRESENT_START, Present, PRESENT_END, NvAPI_D3D_Sleep, SIMULATION_START. Le jeu n'ayant pas de marqueurs, l'attente se place juste après le Present, au plus près du début de l'image suivante. Réglage : FC4_DIRECT_REFLEX=1 (On) ou 2 (On + Boost), lanceur `-Reflex Off|On|Boost` (Off par défaut). Journal : `proxy_reflex_requested`, puis `reflex_on boost=… status=…` ou `reflex_unavailable …`. Indépendant du DLAA : Reflex reste actif même si le DLAA passe en repli. DLSS Qualité : la sonde (Pass 206) montre 35 passes plein écran de scène, toutes en lecture par coordonnées normalisées (sample) et aucune par SV_Position ; le rendu dans un sous-rectangle des textures 4K est abandonné. Piste suivante : jeu réglé en 2560×1440, fenêtre 4K tenue par le proxy, DLSS à l'ancre vers une sortie 4K substituée pour le post-traitement, interface dessinée en 4K.
- Pass 209 — DLSS Qualité, étape 1 : relevé des textures de la scène — Ordre du propriétaire : DLSS Qualité d'abord, Reflex ensuite (Reflex reste désactivé par défaut). Méthode retenue : le jeu reste en 4K ; seules les textures que la scène écrit seront créées en 2560×1440, les viewports de scène réduits d'autant, puis NGX en mode Qualité remontera la scène en 4K pour le post-traitement et l'interface. Les passes plein écran lisant en coordonnées normalisées (Pass 206), une texture plus petite leur convient. Ajout, en lecture seule pendant la fenêtre de sonde (1200 images armées) : hooks CreateTexture2D (ordinal de création des textures d'au moins 1920×1080 avec liaison cible, profondeur ou UAV), CopyResource, CopySubresourceRegion, ResolveSubresource et CSSetUnorderedAccessViews ; chaque écriture ou copie est classée par phase de l'image (avant la profondeur principale, scène jusqu'à l'ancre, post-traitement). À la fermeture de la sonde, une ligne `tex` par texture utilisée. Après la fenêtre, ces hooks ne font qu'un test atomique. Aucun changement de rendu.
- Pass 210 — DLSS Qualité expérimental (-Mode Qualite) — Relevé du Pass 209 : environ 40 textures écrites par la scène, toutes en 3840×2160 ou 1920×1080 (ombres en 2048×2048 avant la scène), aucune copie entre tailles différentes ; la profondeur principale et quelques cibles sont aussi écrites après l'ancre dans environ un tiers des images. Mode Qualité (FC4_DIRECT_DLSS_MODE=qualite, lanceur `-Mode Qualite`, DLAA reste le défaut) : à leur création, les textures du jeu de la taille de l'affichage ou de sa moitié, liées en cible ou en profondeur, sans UAV, sans mip ni données initiales, sont créées aux 2/3 (2560×1440, 1280×720) et marquées par une donnée privée ; les textures avec UAV gardent leur taille (un compute shader peut adresser ses texels par identifiant de thread). Quand une cible marquée est liée, les viewports et rectangles de ciseau qui dépassent sa taille réelle sont réduits aux 2/3 (hook RSSetScissorRects ajouté), puis le jitter s'applique en pixels de rendu sur 18 phases (8 × 1,5²). NGX : mode MaxQuality, entrée 2560×1440 dans la plage dynamique NGX, sortie à la taille de l'affichage, préréglage M demandé pour Qualité ; journal `ngx_create … mode=quality`. Publication : la sortie 4K remplace, pendant les draws d'ancre et de composition, chaque vue du shader de pixels sur la texture de scène réduite ; les vues d'origine sont rétablies après chaque draw. Ligne `quality_first_publish` (tailles de rendu, de sortie et de la cible de l'ancre) et compteur `shrunk_textures` dans le journal. Risques connus : effets qui calculent des coordonnées à partir de SV_Position et d'une taille d'écran constante (eau, décalcomanies, particules), passes postérieures à l'ancre qui lisent encore la scène réduite et jitterée (bloom).
- Pass 214 — DLSS Qualité : fin d'image en pleine taille (jumeaux) — Essai -Mode Qualite de a475a9d : menus et options normaux ; en jeu, la scène n'occupe que le quart haut-gauche (2/3 × 2/3 de l'écran), le reste est rempli par le ciel, l'interface est en pleine taille, 77 i/s (13 ms), trame en grille sur les textures. Lecture : les passes finales lisent la scène et sa profondeur par position de pixel (Load à SV_Position) ; sur une texture réduite elles voient toute l'image dans les 2/3 de l'écran, puis une profondeur « lointaine » au-delà (d'où le ciel). Correction : de l'ancre jusqu'au Present, chaque texture réduite que le jeu lie (cible, profondeur, vue du shader de pixels, copie) est remplacée par un jumeau privé pleine taille ; un jumeau est rempli depuis sa texture (mise à l'échelle, SV_Depth pour la profondeur) à sa première utilisation de l'image ; le jumeau de la scène publiée reçoit directement la sortie DLSS 4K (remplace la substitution de vue du Pass 210) ; les jumeaux écrits après l'ancre sont réduits dans leur texture au Present pour les lecteurs de l'image suivante. Journal : jusqu'à 48 lignes `quality_twin`. Non traité : la trame en grille (à revoir avec ce nouvel essai) et les compute shaders d'après l'ancre.
- Pass 213 — DLSS Qualité : profondeur pleine taille pour l'image finale — Essai -Mode Qualite de 447f917 : toujours noir, aucune ligne `quality_copy` (le jeu ne copie pas son image finale). Relevé des textures : après l'ancre, la seule texture suivie écrite est la profondeur principale (réduite), une fois par image. Cause probable : le jeu dessine son image finale et l'interface dans l'image d'échange 4K avec la profondeur de scène liée ; D3D11 refuse une cible et une profondeur de tailles différentes, la liaison entière est ignorée et tous les draws suivants sont perdus (le compteur FPS, dessiné par le mod au Present, reste visible). Correction : en mode Qualité, OMSetRenderTargets(AndUAVs) remplace une profondeur réduite liée avec une cible pleine taille par une profondeur privée pleine taille, remplie depuis la profondeur de scène (draw plein écran, SV_Depth, échantillonnage ponctuel, stencil remis à 0) chaque fois que la profondeur de scène a été liée normalement depuis ; si impossible, la cible est liée sans profondeur plutôt que pas du tout. Journal : jusqu'à 8 lignes `quality_depth_standin target=… depth=… dsv_fmt=… usable=…`. La conversion des copies (Pass 212) reste en place.
- Pass 212 — DLSS Qualité : écran noir (copies entre tailles différentes) — Essai -Mode Qualite de e22df74 : écran noir dès le lancement (menus compris), compteur FPS actif. Le journal montre pourtant DLSS Qualité en marche : ngx_create 2560x1440 -> 3840x2160, 3 699 publications consécutives, frame_ms_avg 9,33 (environ 107 i/s contre 44 en DLAA), 31 textures réduites, aucune perte de périphérique ; la cible de l'ancre est elle-même réduite. Cause probable : le jeu copie son image finale (et d'autres) par CopyResource / CopySubresourceRegion d'une texture réduite vers une texture pleine taille (dont l'image d'échange) ; avec des tailles différentes, la copie est ignorée par le GPU. Correction : en mode Qualité, une copie entre une texture réduite et une texture pleine taille devient un draw mis à l'échelle (triangle plein écran, échantillonnage linéaire, liaisons graphiques sauvegardées et restaurées à la main, jamais SwapDeviceContextState), via des textures privées si la source n'est pas lisible ou la destination pas une cible ; entre deux textures réduites, la boîte et les décalages sont convertis en texels réels. Profondeur, formats entiers et sous-ressources : copie du jeu inchangée. Journal : jusqu'à 16 lignes `quality_copy kind=… src=… dst=…`.
- Pass 211 — DLSS Qualité : plantage au lancement corrigé — Essai -Mode Qualite de 983bcf6 : plantage dès le lancement, aucune ancre ni évaluation (menus), `shrunk_textures` passe de 29 à 58 069 en 3 660 images, soit 16 textures recréées à chaque image. Cause probable : le gestionnaire de cibles du jeu compare la description des textures ; la taille réduite renvoyée par GetDesc ne correspondait plus et il les recréait sans fin jusqu'à épuisement de la mémoire. Correction : en mode Qualité, ID3D11Texture2D::GetDesc (vtable 10) est accroché et renvoie au jeu la taille qu'il a demandée pour les textures marquées ; le runtime lit les tailles réelles par realDesc(). Arrêt de sécurité : au-delà de 512 textures réduites, les suivantes gardent la taille du jeu.
