# Installateur Far Cry 4 Enhanced (.NET 10)

Un seul `.exe` autonome (WinForms .NET 10, runtime inclus, environ 50 Mo) qui installe et désinstalle le mod.
L'interface reprend les maquettes du propriétaire (packs « Pack graphique 4K » et « Fenêtres 4K ») :
01 Emplacements, 02 Composants, 03 DLL NVIDIA, 04 Vérification, 05 Installation, puis « Installation terminée ».
Bouton « Soutenir sur Ko-fi » en haut à droite (https://ko-fi.com/grg914).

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
  Frame Generation x2 au premier lancement (`frame_gen=1`, `dx12=1`, `hdr=0`), sinon Reflex 2 (`latewarp_enhanced=1`).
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
met à jour, vérifie le refus d'un `d3d11.dll` étranger, désinstalle et rend les captures (artefact `fc4e-installer-screens`).

## Images

`assets/` est découpé des deux packs du propriétaire par `tools/cut_assets.py` (Pillow). Ce qui manquait dans les packs
(onglets d'étape vierges, cadres, champs, barre de progression, boutons texte, boutons de fenêtre, bouton Ko-fi)
est dessiné par `src/Skin.cs`.
