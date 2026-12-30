# Installateur Far Cry 4 Enhanced (.NET 10)

Un seul `.exe` autonome (WinForms .NET 10, runtime inclus, environ 50 Mo) qui installe et désinstalle le mod.
L'interface reprend les maquettes du propriétaire (packs « Pack graphique 4K » et « Fenêtres 4K ») :
01 Emplacements, 02 Composants, 03 DLL NVIDIA, 04 Vérification, 05 Installation, puis « Installation terminée ».
Bouton « Soutenir sur Ko-fi » en haut à droite (https://ko-fi.com/grg914).
Quand le mod est déjà installé, un bouton « Désinstaller » sous Ko-fi ouvre directement la page de désinstallation
(et « Installation » pour revenir).
Mise à jour : au démarrage, l'installateur compare son commit avec `main` sur GitHub (API publique, 8 s max,
rien si hors ligne ; `--no-update-check` pour l'éviter). S'il y a du nouveau, un bouton vert « Mise à jour (N) »
montre la liste des changements. « Mettre à jour » ouvre PowerShell dans le clone local (chemin gardé dans
`build.json`, sinon `Bureau\far cry 4 test\Far-Cry-4-Enhanced`) : `git pull`, `build_installer.ps1
-ConfirmPrivateLicense`, puis ouvre le nouvel installateur (les réglages restent dans `install.json`).
Langue : boutons FR / EN dans l'en-tête, à gauche de Ko-fi. Au premier lancement, la langue de Windows
(français si Windows est en français, sinon anglais), ensuite le dernier choix (gardé dans `install.json`,
repris par la désinstallation). `--lang fr|en` force la langue ; en mode silencieux, champ `Language` du fichier `--config`.
Le menu Enhanced en jeu suit déjà la langue du jeu (Pass 292), il n'a pas besoin de ce choix.

## Construire l'exe (PC du propriétaire)

```powershell
& .\installer\build_installer.ps1 -ConfirmPrivateLicense
```

- Demande le SDK .NET 10 (`winget install --id Microsoft.DotNet.SDK.10 -e`).
- Compile le `d3d11.dll` privé si besoin (`build_private_proxy.ps1 -DirectDlaa -HybridExperiment`) et l'embarque.
- Sortie : `%LOCALAPPDATA%\FarCry4Enhanced\installer\FarCry4Enhanced-Setup-<commit>.exe` (les deux plus récents sont gardés).
- Usage privé : l'exe contient le proxy compilé avec le SDK NVIDIA local. Ne pas le publier.

## Ce que fait l'installation

- Aucune DLL NVIDIA ni aucun fichier de mod tiers dans l'exe. L'utilisateur choisit son dossier NVIDIA ;
  l'installateur y cherche (6 niveaux) les fichiers exacts attendus par le proxy, mêmes règles que `run_direct_dlaa.ps1` :
  `nvngx_dlss.dll` exact (obligatoire), `nvngx_dlssnr.dll` et `nvngx_latewarp.dll` exacts,
  Streamline (`sl.interposer/common/dlss_g/reflex/pcl`) du dossier du `sl.interposer.dll` le plus récent
  + `nvngx_dlssg.dll` le plus récent, tous signés NVIDIA.
- Copie vers `%LOCALAPPDATA%\FarCry4Enhanced\app\` (`runtime`, `runtime-nr`, `runtime-framegen`, `ngx-data`).
- Dossier du jeu : `d3d11.dll`, `fc4-direct-dlaa.env`, `d3d11.dll.fc4-direct-dlaa.sha256` (même format que
  `private-ngx/proxy_files.ps1`). Le proxy lit le `.env`, donc il marche quel que soit le lancement (Ubisoft Connect compris).
  Un autre `d3d11.dll` (ReShade...) bloque l'installation.
- Golden Path / Improved Graphics : `fc4e_mods.ps1 -Import` depuis les fichiers choisis, puis `-Apply`
  (textures et modèles seulement, patch_hd d'origine gardé dans `mods\stock`).
- Méthodes DLSS : Enhanced, Moteur, Hybride cochables ensemble ou séparément ; la première cochée est écrite dans
  `fc4-enhanced-menu.ini` (`dlss_route`) pour le premier lancement, le menu en jeu change ensuite.
  Hybride ou NR active `FC4_DIRECT_HYBRID=menu` (build Hybride).
- Frame Generation (6 fichiers Streamline signés) et Reflex 2 (`nvngx_latewarp.dll`) ne marchent qu'avec la méthode
  Enhanced et jamais ensemble (le menu verrouille ces lignes sinon). Si Enhanced est la méthode de départ :
  Frame Generation x2 au premier lancement (`frame_gen=1`, `dx12=1`, `hdr=0`). Reflex 2 est expérimental : la DLL est
  copiée mais la ligne reste sur off (`latewarp_enhanced=0`, Pass 309), à activer dans le menu.
- Page 03 : les DLL des composants décochés à la page 02 sont marquées « Non utilisée » et ne sont pas copiées
  (Frame Generation et Reflex 2 aussi quand la méthode Enhanced est décochée).
  Reflex Boost (NVAPI) ne demande aucune DLL.
- Entrée « Far Cry 4 Enhanced » dans Applications Windows (HKCU), désinstallateur copié dans `app\`.

## Désinstallation

Applications Windows > Far Cry 4 Enhanced, ou `FarCry4Enhanced-Setup.exe --uninstall`.
Remet le patch_hd d'origine, retire les trois fichiers du jeu (seulement s'ils correspondent au reçu),
supprime `app\`. Option : supprimer aussi réglages du menu, journaux et copies de mods importées.

Note : tant que le mod est installé, `run_direct_dlaa.ps1` refuse de lancer un essai (dossier du jeu occupé) :
désinstaller d'abord, ou `run_direct_dlaa.ps1 -Uninstall`.

## Mode silencieux (tests, CI)

```
FarCry4Enhanced-Setup.exe --install --quiet --config options.json [--report r.txt]
FarCry4Enhanced-Setup.exe --uninstall --quiet [--purge]
FarCry4Enhanced-Setup.exe --screenshots <dossier>   (rend les 7 pages en PNG 1920x1080)
```

`audit/test_installer.ps1` (CI Windows, job `installer`) publie l'exe avec un faux payload, installe dans un faux jeu,
met à jour, vérifie le refus d'un `d3d11.dll` étranger, désinstalle et rend les captures en français et en anglais (`en-*.png`, artefact `fc4e-installer-screens`).

## Images

`assets/` est découpé des deux packs du propriétaire par `tools/cut_assets.py` (Pillow). Ce qui manquait dans les packs
(onglets d'étape vierges, cadres, champs, barre de progression, boutons texte, boutons de fenêtre, bouton Ko-fi)
est dessiné par `src/Skin.cs`.
En anglais, les images qui portent du texte français (Retour, Suivant, Installer, Parcourir, sous-titre de l'en-tête,
panneau NVIDIA) sont remplacées par des copies sans texte faites par `tools/english_assets.py`
(`python3 -I installer/tools/english_assets.py installer/assets`), et le texte anglais est dessiné par-dessus.

## Dépannage bêta (stabilité)

- Steam : l'installateur recherche les bibliothèques et le manifeste de Far Cry 4 (298110).
  La présence du jeu ne prouve pas que cette version est qualifiée : les deux SHA-256 doivent correspondre
  au garde natif. En cas d'avertissement de version, le proxy reste en passthrough et ne charge pas le menu.
  Pour qualifier Steam, fournir les SHA-256 de FarCry4.exe et FC64.dll, la version du jeu et le journal,
  sans transmettre les fichiers propriétaires. Ne pas modifier les exécutables ni contourner le garde.
- RTSS : si la fréquence tombe à 1 FPS, régler Application Detection Level sur None pour FarCry4.exe,
  puis relancer le jeu. L'installateur avertit si RTSS est lancé ; le proxy note sa DLL si déjà chargée.
- Écran noir après activation DX12 : jeu fermé, ouvrir %LOCALAPPDATA%\\FarCry4Enhanced\\fc4-enhanced-menu.ini
  et mettre dx12=0, hdr=0, frame_gen=0 (conserver les autres réglages). Ce retour DX11 ne désactive pas DLSS.
- Saccades de streaming : comparer le jeu d'origine et Enhanced dans la même sauvegarde et le même trajet,
  avec les mêmes réglages de textures et sans FG ; conserver les lignes pacing (p95/p99/max) du journal.
  Ne pas augmenter systématiquement le budget de texture : cela peut aggraver le temps par image.
