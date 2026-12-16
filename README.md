# Far Cry 4 Enhanced

Mod graphique et de performances pour Far Cry 4 (PC, Ubisoft Connect) : DLSS / DLAA,
NVIDIA Reflex, génération d'images DLSS, Reflex 2 (Frame Warp, expérimental), HDR
natif et des dizaines de réglages dans le menu Options du jeu (tuile « Paramètres
avancés », menu principal et menu pause). Le menu est en français si le jeu est en
français, en anglais sinon.

Projet privé : le `d3d11.dll` se compile avec le SDK NVIDIA DLSS sur le PC du
propriétaire et ne doit pas être publié. Aucun fichier NVIDIA, aucun fichier du jeu
et aucun fichier de mod tiers n'est dans ce dépôt.

## Contenu du dépôt

| Dossier | Rôle |
|---|---|
| `direct-dlaa/` | Proxy `d3d11.dll`, runtime de rendu (DLSS/DLAA, Frame Warp, génération d'images), menu Enhanced et leurs tests |
| `native-runtime/` | Compteur FPS, présentation DX12 / HDR, génération d'images (Streamline), post-traitement final, tests WARP |
| `private-ngx/` | Backend NGX (D3D11) et backend Hybride (NR), scripts de construction et de lancement des essais |
| `neural-rendering/` | Règles de sélection DLSS NR |
| `src/` | Code partagé des backends privés : vérification SHA-256 des DLL NVIDIA, matrices caméra de Reflex 2 |
| `installer/` | Installateur .exe (.NET 10) avec désinstallation |
| `third_party/fc5-dlss/` | En-têtes repris de fc5-dlss (licence dans le dossier) |
| `audit/` | Tests de dépôt, du menu, des scripts et de l'installateur (lancés par la CI) |
| `docs/` | Journal des passes (`native-enhanced-menu.md`), route directe, références externes |

## Construire et essayer (PC du propriétaire)

```powershell
& .\private-ngx\build_private_proxy.ps1 -DirectDlaa -HybridExperiment -ConfirmPrivateLicense
& .\private-ngx\run_direct_dlaa.ps1 -Hybrid Menu -ConfirmExperimentalHybrid -Reflex Boost
```

Les réglages viennent du menu en jeu (`%LOCALAPPDATA%\FarCry4Enhanced\fc4-enhanced-menu.ini`).
Les journaux de chaque essai sont dans `%LOCALAPPDATA%\FarCry4Enhanced\builds\...\direct-trial-*`.
L'installateur : `installer\build_installer.ps1 -ConfirmPrivateLicense` (voir `installer/README.md`).

## Remerciements

- [FarCry4-DLSS](https://github.com/s1910238061/FarCry4-DLSS) de Flauxhol (MIT) : idées et
  recette de la génération d'images, de la méthode Moteur et de l'affichage DX12 (code propre au projet).
- [fc5-dlss](https://github.com/HenDGS/fc5-dlss) : en-têtes repris dans `third_party/fc5-dlss`.
- Auteurs du pack Golden Path et d'Improved Graphics : leurs fichiers ne sont pas inclus,
  le mod les lit dans les archives de l'utilisateur.
- NVIDIA : DLSS, Reflex, Streamline (fichiers non inclus).
- Autres références : `docs/external-source-registry.md`.
