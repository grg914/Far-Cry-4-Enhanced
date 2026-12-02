# Validation matérielle — point d'arrêt du développement hors jeu

## Objectif

Valider séparément le runtime NVIDIA sur RTX et obtenir les ressources réellement utilisées par Far Cry 4. Aucun des deux kits n'est un mod DLSS jouable. Les tests CI utilisent WARP et des mocks pour les évaluations SDK, pas un GPU RTX.

Choisir une exécution **Native runtime validation entièrement réussie**, télécharger dans ses artefacts les deux kits ci-dessous et les extraire dans deux dossiers distincts. Ne pas mélanger des binaires de commits différents. La CI 85 (https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/46988671650) constitue un point de référence antérieur validé ; préférer la CI du commit de consolidation une fois réussie. Les artefacts sont temporaires (14 jours).

## A — runtime RTX autonome (aucune installation dans le jeu)

Artefact : fc4-rtx-smoke-windows-x64. Windows x64, Python 3, GPU NVIDIA RTX compatible, pilote fonctionnel, quatre DLL originales de l'archive streamline-runtime new.zip dans un dossier distinct et de confiance. Le lanceur vérifie les SHA-256 épinglés et s'arrête si les fichiers divergent.

Depuis le dossier du kit RTX :

    python rtx_smoke_session.py "C:\Trusted\Streamline" --output "C:\FC4-tests\rtx-resultats"

Créer le parent C:\FC4-tests au préalable ; le dossier rtx-resultats ne doit pas exister. Remplacer le chemin du runtime par celui contenant directement sl.interposer.dll, sl.common.dll, sl.dlss.dll et nvngx_dlss.dll. Garder la fenêtre de test visible. Pas de DLL NVIDIA ajoutée au jeu.

Retourner le dossier de résultats entier : summary.json et les journaux quality_k.log, balanced_k.log, performance_m.log qui existent. Le script peut sauter les modes suivants après un problème matériel, un crash ou un timeout. Ne pas contourner une erreur d'identité ou de SHA. Un PASS établit seulement la réussite du test synthétique (16 évaluations par mode, conversion mouvement/profondeur, deux replis natifs, resize et shutdown), pas la qualité du rendu FC4.

## B — diagnostic Dunia 2 en jeu

Artefact : fc4-experimental-diagnostic-v0.40-windows-x64. Utiliser uniquement une installation compatible avec les empreintes du préflight, hors ligne, solo, jeu et lanceur fermés lors de l'installation/désinstallation. Ne pas supprimer un autre mod ou remplacer un fichier d'origine pour forcer la compatibilité. Le diagnostic installe trois DLL temporaires et laisse le rendu natif. Consulter README.md du kit avant de commencer.

Depuis le dossier du kit :

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"

Si le préflight passe, et seulement après consentement à l'essai expérimental :

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental --frames 3600 --report "C:\FC4-tests\fc4-baseline.json"

Utiliser le chemin réel du jeu. Charger une sauvegarde en extérieur, hors menu, et conserver les paramètres habituels (notamment AA/FOV). Déclencher la collecte selon les invites, revenir dans le jeu, maintenir quelques instants une vue stable puis déplacer la caméra normalement. Ne pas modifier les réglages pendant la collecte. Fermer ensuite jeu et lanceur, confirmer le retrait des DLL temporaires dans le script. En cas d'interruption, après fermeture, utiliser :

    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

Retourner ensemble tous les fichiers existants avec le préfixe fc4-baseline.json : JSON, .camera.csv, .compute.csv, .shaders.csv, .bridge.log, .hooks.log. Si le JSON est absent, les journaux restent utiles ; ne pas répéter une expérience identique à l'aveugle. Une capture vide n'est pas une preuve d'absence de chemin temporel.

## Interprétation et suite

- RTX échoue : examiner le mode/étape et les logs avant tout raccordement au jeu.
- RTX réussit : runtime contrôlé validé sur cette machine seulement.
- Rapport Dunia : identifier la passe exacte active, les descripteurs de scène/mouvement/profondeur amont, les matrices, les liens de ressources et le consommateur final. Les observations de proximité et d'identité ne prouvent pas le dernier auteur ni les encodages.
- Lorsque les observations le justifient, tester les deux hypothèses de sous-résolution séparément via docs/subresolution-experiment.md ; conserver une copie du profil et restaurer l'original. Pas d'activation automatique des attributs issus de Durango.
- Une fois les conventions et la frontière pré-HUD établies, seulement alors envisager le raccordement natif avec fallback.

Le développement hors jeu a atteint le point où ces données sont indispensables. Aucune validation RTX ou capture réelle v0.40 n'est disponible au moment de cette rédaction. Aucun pourcentage arbitraire de complétion ni garantie de fonctionnement en jeu.

## Correction de la CI 86

La CI 86 a échoué lors du test WARP d3d11_warp_frame_evaluation après compilation réussie (14/15). Le scénario injectait une erreur SDK fatale avant les nouvelles vérifications de repli ; il a été réordonné sans modifier le verrouillage de la session failed. Ne pas utiliser les artefacts partiels de la CI 86. Préférer le run complet réussi du correctif ; à défaut, la CI 85 est la dernière référence validée antérieure.

## Résultat matériel obtenu : étape A réussie

Les trois modes du banc autonome ont réussi sur un GPU NVIDIA physique (vendor 0x10de, device 0x2d04) avec project_guid. Voir [les données agrégées](../audit/rtx-hardware-validation.json). Les 48 évaluations, 42 publications et 6 replis natifs sont confirmés dans les journaux ; les conversions mouvement/profondeur et le resize sont validés pour les scènes synthétiques. Le run CI exact du kit testé n'est pas établi par les fichiers. La CI 87 est entièrement réussie : https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/46989671628#artifacts . L'étape B est maintenant prioritaire. Pas de répétition du test A identique nécessaire. Ne pas confondre ce résultat avec une intégration au jeu.
