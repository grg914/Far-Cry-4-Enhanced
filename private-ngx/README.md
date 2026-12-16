# private-ngx

Backend NGX D3D11 du proxy (`direct_ngx_backend.cpp`), backend Hybride D3D12 / DLSS NR
(`hybrid_pre_backend.cpp`) et scripts du PC du propriétaire. Le SDK NVIDIA DLSS reste local
(épinglé, vérifié à la configuration) et rien de ce qui en est construit n'est publié.

| Script | Rôle |
|---|---|
| `build_private_proxy.ps1` | Construit le `d3d11.dll` privé (`-DirectDlaa`, `-HybridExperiment`, `-ConfirmPrivateLicense`) |
| `run_direct_dlaa.ps1` | Installe le proxy dans le jeu, lance un essai, range les journaux, désinstalle |
| `proxy_files.ps1` | Pose et retire les fichiers du proxy dans `bin` (reçu d'installation) |
| `fc4e_mods.ps1` | Importe les fichiers des mods de l'utilisateur (textures HD, Golden Path) |
| `fc4_paths.ps1`, `clean_local_folders.ps1` | Dossier de travail `%LOCALAPPDATA%\FarCry4Enhanced` et son nettoyage |
| `neural_process.ps1`, `neural_runtime_pairs.ps1`, `run_neural_execution.ps1` | Fichiers et exécution DLSS NR |
