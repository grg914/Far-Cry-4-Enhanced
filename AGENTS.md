# Far Cry 4 Enhanced — règles de travail

- Le produit est la route directe : `direct-dlaa/` + `native-runtime/` + `private-ngx/` (backend NGX et Hybride) + `installer/`. L'ancienne version complète (routes, diagnostics et rapports historiques) reste dans l'historique de main au commit `08c1551` (Pass 300, juste avant le nettoyage du 16/12/2026).
- Aucun fichier propriétaire dans Git : SDK NVIDIA, DLL NVIDIA, fichiers du jeu, fichiers de mods tiers. Les mods tiers servent d'idées seulement (code et valeurs propres), sauf FarCry4-DLSS (MIT, créditée).
- Chaque nouveau réglage du menu doit marcher avec tous les autres et avec DLSS/DLAA ; un réglage incompatible est verrouillé avec sa raison. Toute nouvelle chaîne du menu a sa traduction dans `direct-dlaa/enhanced_menu_text.hpp`.
- Les constructions privées demandent `-ConfirmPrivateLicense`. Les essais en jeu se font avec un bloc PowerShell complet collé par le propriétaire.
- Journal des passes : `docs/native-enhanced-menu.md`.
