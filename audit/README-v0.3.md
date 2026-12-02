# FC4 Enhanced DLSS v0.3 — session Streamline

**Code de développement, pas un mod installable.** Aucun DLL du jeu ni runtime NVIDIA exécuté, aucun fichier d'origine modifié. Cette archive ne contient que du code source, des tests, des rapports et des références. Aucun téléchargement automatique. Aucun travail requis sur le PC de l'utilisateur pour cette étape.

## Travail réalisé depuis la v0.2

- Nouveau `src/session.hpp/.cpp` : cycle de vie explicite Streamline (init avant DirectX, sélection D3D11, contrôle du LUID et du support DLSS, passage de la swapchain via slUpgradeInterface avant sa première utilisation, résolution des deux fonctions DLSS via slGetFeatureFunction, préparation, évaluation et libération).
- Gestion de l'échec : le contrôleur fait appel au rendu natif fourni par l'hôte si les ressources ou constantes sont invalides, si la sauvegarde de l'état échoue ou si l'évaluation échoue. Il appelle la restauration après une tentative d'évaluation et n'autorise la publication du résultat qu'après succès. Une erreur d'évaluation ou de publication désactive la session ; pas de nouvelle tentative automatique. Après un frame natif, le prochain frame DLSS doit demander le reset de l'historique temporel. L'arrêt libère d'abord les ressources puis ferme Streamline ; un échec de libération interdit le shutdown et peut être retenté.
- L'activation reste désactivée par défaut. Presets K (Quality) et M (Quality expérimental), aucune frame generation. OTA désactivée par préférences. Identité d'application NVIDIA non nulle exigée : aucune identité de production n'est fournie. Les valeurs d'identité et pointeurs dans les tests sont simulés uniquement.
- Deux suites CTest réussies avec les vrais en-têtes Streamline 2.14.16. Deux suites également réussies sous Clang avec AddressSanitizer et UndefinedBehaviorSanitizer. Résultats dans `audit/session-tests.txt` et `audit/session-sanitizers.txt`. Ce ne sont pas des tests de GPU, des DLL ou de Windows. Les rapports de v0.2 sont conservés sous audit.

## Contrat restant — ne pas connecter à Far Cry 4 sans ces préconditions

L'hôte Windows n'est pas implémenté. La classe Session **n'intercepte pas** le moteur et ne charge aucune DLL. Elle attend des pointeurs d'API déjà résolus, des chemins absolus de plugins provenant d'une source approuvée, des objets COM appartenant au GPU réel et une identité d'application valide. La signature et l'origine du runtime doivent être vérifiées avant chargement. Le thread de rendu doit être unique, le cycle de vie explicite (shutdown avant déchargement) et les callbacks noexcept. Le callback `save` doit laisser l'état intact s'il échoue ; `restore` doit restaurer entièrement l'état modifié ; `publish` doit publier atomiquement ou ne rien modifier ; la sortie DLSS doit rester isolée avant publication ; `native` doit réellement reproduire le rendu du jeu. Ces callbacks ne sont **pas** implémentés pour D3D11. Les tests vérifient seulement leur ordre. Le drapeau upgraded ne prouve pas que le moteur utilise la nouvelle interface ou que presentCommon s'exécute : cela doit être vérifié par l'hôte. La session suppose une swapchain stable et une seule résolution ; redimensionnement, recreation, reset de périphérique et gestion des transitions doivent être raccordés au moteur. Aucune promesse d'absence de crash en jeu.

Le blocage spécifique à Dunia 2 n'a pas été levé : le rôle des SRV TXAA t1/t2, les vecteurs par objet, le jitter, la profondeur, l'exposition et la résolution interne distincte de la sortie restent inconnus. Le SDK Streamline ne peut pas les inventer. Remplacer TXAA seul ne prouve pas qu'un rendu 1440p et un HUD 4K sont possibles. Ne pas supposer que les callbacks ou drapeaux de validation fournissent ces données. Aucun gain FPS mesuré ; DLSS peut ne pas résoudre une limitation liée au streaming des textures.

## Reproduction des tests (développeur)

```
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/path/to/sdk/include
cmake --build build
ctest --test-dir build --output-on-failure
```

L'archive ne redistribue pas le SDK NVIDIA. Pour le contexte de l'analyse TXAA et les références SDK voir `audit/README-v0.2.md` et `audit/static-report.json`. Référence primaire pour la v0.3 : SDK fourni `docs/ProgrammingGuide.md` sections 2.2, 2.5, 2.15–2.16 et `docs/ProgrammingGuideManualHooking.md` sections 1–3 ; signatures de `include/sl_core_api.h` et `include/sl_dlss.h`.
