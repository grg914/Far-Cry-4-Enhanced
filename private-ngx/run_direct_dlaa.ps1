# Direct DLAA route: install the private d3d11.dll, launch Far Cry 4 once,
# then ALWAYS remove the proxy (rollback), even after a crash or Ctrl+C.
# Private, non-distributable trial. See docs/direct-dlaa-route.md.
[CmdletBinding()]
param(
    [string]$GameBin = 'C:\Game\Far Cry 4\bin',  # folder containing FarCry4.exe
    [string]$Build,                                   # private build folder; default: latest direct build of HEAD
    [switch]$Uninstall,                               # only remove a leftover proxy
    [ValidateSet('complet','sans-ngx')][string]$Stage = 'complet',  # sans-ngx: whole route, NGX replaced by a copy
    [ValidateSet('Auto','M','K','L')][string]$Preset = 'Auto',       # Auto: K (Pass 239), or L in UltraPerf; M: previous default
    [ValidateSet('DLAA','Qualite','Equilibre','Performance','UltraPerf')][string]$Mode = 'DLAA',  # DLSS: scene at 2/3, 0.58, 0.52 or 1/3, upscaled to the display
    [ValidateSet('Off','On','Boost')][string]$Reflex = 'Off',      # NVIDIA Reflex low latency (+ boost)
    [string]$KeepFull,                                # DLSS bisection (Pass 230): hex mask of shrink candidates kept at full size
    [switch]$Diag,                                    # DLSS: shader bisection, F11 start, F9 defect gone, F10 still there (digit = steps left)
    [switch]$SansJitter,                              # A/B trial: DLAA with no viewport jitter
    [switch]$JitterScene,                             # default since Pass 205; kept for older command lines
    [switch]$JitterDepth,                             # old scope: jitter only while the main depth is bound
    [switch]$FlipJitterX,                             # calibration only, see docs
    [switch]$FlipJitterY,
    # Pass 238 A/B (owner's request: VadaPavMan/FarCry4_FpsFix and Steam guide 3441667695 idea, own code):
    # once the game runs, High priority and one logical CPU per physical core, core 0 left free.
    [switch]$CpuTweaks,
    [switch]$AF16,                                    # Pass 250: 16x anisotropic filtering (ChatGPT's AF16 rule; the in-game menu overrides it)
    # Pass 239 A/B: no negative mip bias in DLSS modes (tells mip shimmer from missing object motion vectors)
    [switch]$SansMipBias,
    [ValidateSet('Off','PreSR','PostSR','Menu')][string]$Hybrid = 'Off',
    [switch]$ConfirmExperimentalHybrid,
    [switch]$CaptureLatewarpInputs, # read-only developer capture, no Frame Warp evaluation
    [string]$ModDir,
    [string]$NeuralRuntimeDir
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Native Windows x64 PowerShell required.' }

function Ordinary-Directory([string]$Path) {
    $item = Get-Item -LiteralPath $Path
    if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Expected ordinary directory: $Path" }
    return $item.FullName
}
function Sha256([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function Game-Running { [bool](Get-Process -Name 'FarCry4' -ErrorAction SilentlyContinue) }

$GameBin = Ordinary-Directory $GameBin
$exe = Join-Path $GameBin 'FarCry4.exe'
if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw "FarCry4.exe introuvable dans $GameBin" }
$target = Join-Path $GameBin 'd3d11.dll'
$marker = Join-Path $GameBin 'd3d11.dll.fc4-direct-dlaa.sha256'
# Ubisoft Connect relaunches FarCry4.exe without this script's environment:
# the proxy reads its settings from this file next to the DLL instead.
$sidecar = Join-Path $GameBin 'fc4-direct-dlaa.env'

function Remove-Proxy {
    if (Test-Path -LiteralPath $sidecar) { Remove-Item -LiteralPath $sidecar -Force }
    # Remove only the file this script installed (hash recorded in the marker).
    if (-not (Test-Path -LiteralPath $target)) { if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }; Write-Host 'Rollback: aucun d3d11.dll a retirer.'; return $true }
    if (-not (Test-Path -LiteralPath $marker)) { Write-Warning "d3d11.dll present mais non installe par ce script : laisse en place ($target)."; return $false }
    $expected = (Get-Content -LiteralPath $marker -Raw).Trim()
    if ((Sha256 $target) -ne $expected) { Write-Warning 'd3d11.dll modifie depuis l''installation : laisse en place.'; return $false }
    Remove-Item -LiteralPath $target -Force
    Remove-Item -LiteralPath $marker -Force
    Write-Host 'Rollback: d3d11.dll retire, jeu revenu a l''etat d''origine.'
    return $true
}

# Pass 267: row "textures et arbres HD" of the in-game menu. fc4e_mods.ps1 and
# its pins are copied to <work>\mods, where the menu's restart helper also runs
# them; -Apply merges the textures and tree models of the owner's own Improved
# Graphics zip into data_win32\patch_hd before the game starts (hd_textures=1),
# -Restore puts the stock pair back at the end. Pass 273: same for the rows
# "eclairage E3 2014" and "eau emeraude" (owner's own Golden Path file).
function Invoke-Mods([string]$Action, [string]$LogPath) {
    $dir = Join-Path (Join-Path $env:LOCALAPPDATA 'FarCry4Enhanced') 'mods'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    foreach ($f in 'fc4e_mods.ps1', 'mod-sources.json') { Copy-Item -LiteralPath (Join-Path $PSScriptRoot $f) -Destination (Join-Path $dir $f) -Force }
    $arguments = @('-NoProfile', '-NonInteractive', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $dir 'fc4e_mods.ps1'), "-$Action", '-GameBin', $GameBin)
    if ($LogPath) { $arguments += @('-Log', $LogPath) }
    & powershell.exe @arguments | Out-Host
    if ($LASTEXITCODE -ne 0) { Write-Warning "Textures HD ($Action) : echec, voir le message ci-dessus. Le jeu garde son patch_hd actuel."; return $false }
    return $true
}

if ($Uninstall) {
    if (Game-Running) { throw 'Fermer Far Cry 4 avant la desinstallation.' }
    $modsOk = Invoke-Mods 'Restore' $null
    if (-not (Remove-Proxy) -or -not $modsOk) { exit 2 }
    exit 0
}

# ---------------------------------------------------------------- build selection
$hybridRequested = $Hybrid -ne 'Off'
if ($hybridRequested -and (-not $ConfirmExperimentalHybrid -or $Mode -ne 'Qualite' -or $Stage -ne 'complet' -or $Diag -or $KeepFull -or $SansJitter)) {
    throw 'Hybrid experimental trial requires explicit consent, Qualite, complet, jitter and no diagnostics.'
}
$repo = Ordinary-Directory (Join-Path $PSScriptRoot '..')
$commit = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'git rev-parse failed.' }
# Single work folder (fc4_paths.ps1); the old FC4NgxProxy folder is still read until the cleanup.
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')
if (-not $Build) {
    $roots = @((Join-Path (Get-FC4WorkRoot) 'builds'), (Get-FC4LegacyBuildRoot))
    $candidates = $roots | ForEach-Object { Get-ChildItem -LiteralPath $_ -Directory -Filter ('build-' + $commit.Substring(0,12) + '-*') -ErrorAction SilentlyContinue } |
        Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'private-build-receipt.json') } | Sort-Object LastWriteTime -Descending
    foreach ($c in $candidates) {
        $r = Get-Content -LiteralPath (Join-Path $c.FullName 'private-build-receipt.json') -Raw | ConvertFrom-Json
        $hasHybrid = ($r.PSObject.Properties.Name -contains 'hybrid_experiment') -and $r.hybrid_experiment -eq $true
        if (($r.PSObject.Properties.Name -contains 'route') -and $r.route -eq 'direct-dlaa' -and $hasHybrid -eq $hybridRequested) { $Build = $c.FullName; break }
    }
    if (-not $Build) { throw "Aucune build privee direct-dlaa pour le commit $commit. Lancer d'abord build_private_proxy.ps1 -DirectDlaa." }
}
$Build = Ordinary-Directory $Build
$receipt = Get-Content -LiteralPath (Join-Path $Build 'private-build-receipt.json') -Raw | ConvertFrom-Json
if ($receipt.route -ne 'direct-dlaa' -or $receipt.source_commit -ne $commit) { throw 'Recu de build incompatible avec le commit courant.' }
$hasHybrid = ($receipt.PSObject.Properties.Name -contains 'hybrid_experiment') -and $receipt.hybrid_experiment -eq $true
if ($hybridRequested -and -not $hasHybrid) { throw 'Use a private build with -DirectDlaa -HybridExperiment.' }
$dll = Join-Path $Build 'direct-proxy\Release\d3d11.dll'
$dllHash = Sha256 $dll
if ($dllHash -ne $receipt.files[0].sha256) { throw 'd3d11.dll de la build ne correspond pas au recu.' }
if ($GameBin.StartsWith($Build, [StringComparison]::OrdinalIgnoreCase)) { throw 'La build doit etre hors du dossier du jeu.' }

# NGX runtime: the pinned SDK recorded by the private CMake configuration.
$cache = Get-Content -LiteralPath (Join-Path $Build 'CMakeCache.txt') | Where-Object { $_ -match '^FC4_NGX_SDK_ROOT:PATH=' } | Select-Object -First 1
if (-not $cache) { throw 'SDK NGX introuvable dans CMakeCache.txt.' }
$sdk = $cache.Substring('FC4_NGX_SDK_ROOT:PATH='.Length)
# clean_local_folders.ps1 may have moved the SDK since this build was configured.
if (-not (Test-FC4NgxSdkRoot $sdk)) { $sdk = Resolve-FC4NgxSdkRoot; if (-not $sdk) { throw 'SDK NGX introuvable (deplace ?). Relancer build_private_proxy.ps1 -DirectDlaa.' } }
$runtime = Ordinary-Directory (Join-Path $sdk 'lib\Windows_x86_64\rel')
if (-not (Test-Path -LiteralPath (Join-Path $runtime 'nvngx_dlss.dll') -PathType Leaf)) { throw 'nvngx_dlss.dll introuvable dans le SDK.' }

# ---------------------------------------------------------------- confirmation
if (Game-Running) { throw 'Fermer Far Cry 4 avant l''essai.' }
if (Test-Path -LiteralPath $target) { throw "Un d3d11.dll existe deja dans $GameBin. Lancer d'abord ce script avec -Uninstall, ou le retirer manuellement s'il ne vient pas de ce projet." }
$guidText = (Read-Host 'GUID de projet NGX autorise (le meme que pour les essais precedents)').Trim()
$guid = [Guid]::Empty
if (-not [Guid]::TryParse($guidText, [ref]$guid) -or $guid -eq [Guid]::Empty) { throw 'GUID invalide.' }
Write-Host ''
Write-Host "ESSAI PRIVE DLAA DIRECT ($Stage, Hybrid=$Hybrid) - campagne principale, solo hors ligne."
Write-Host 'Avant de continuer : Auto HDR Windows desactive pour FC4, jeu en plein ecran fenetre (borderless),'
Write-Host 'overlays coupes, anticrenelage Off, flou de mouvement et profondeur de champ desactives.'
Write-Host 'Fermer le jeu au moindre probleme ; le rollback est automatique a la fermeture.'
if ((Read-Host 'Continuer ? [o/N]').Trim().ToLowerInvariant() -ne 'o') { Write-Host 'Annule.'; exit 0 }

$session = Join-Path $Build ('direct-trial-' + [DateTime]::Now.ToString('yyyyMMdd-HHmmss') + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8))
$data = Join-Path $session 'ngx-data'
New-Item -ItemType Directory -Path $data -Force | Out-Null
$log = Join-Path $session 'direct-dlaa.log'
$hybridRuntime = $null
. (Join-Path $PSScriptRoot 'neural_runtime_pairs.ps1')
if (-not $NeuralRuntimeDir) {
    # Default to Claude's SDK runtime folder, now populated by the build.
    $NeuralRuntimeDir=$runtime
}
if ($hybridRequested) {
    $srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
    $nrHash='2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f'
    $srSource=if ($ModDir) { Find-FC4PinnedRuntime @($ModDir) 'nvngx_dlss.dll' 58956912 $srHash 6 } else {
        $fromLocal=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_dlss.dll' 58956912 $srHash
        if ($fromLocal) { $fromLocal } else {
            Find-FC4PinnedRuntime @($repo,$GameBin,$runtime,(Join-Path (Get-FC4WorkRoot) 'ngx-dll-extra'),(Join-Path (Get-FC4WorkRoot) 'builds'),(Get-FC4LegacyBuildRoot)) 'nvngx_dlss.dll' 58956912 $srHash 6
        }
    }
    $nrSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_dlssnr.dll' 266424944 $nrHash
    if (-not $nrSource -and $NeuralRuntimeDir -eq $runtime) {
        $nrSource=Find-FC4PinnedRuntime @((Get-FC4DefaultNeuralRuntimeDir)) 'nvngx_dlssnr.dll' 266424944 $nrHash
    }
    if (-not $srSource) { throw 'Exact reviewed SR runtime not found.' }
    if (-not $nrSource -and $Hybrid -ne 'Menu') { throw 'Native nvngx_dlssnr.dll is required for PreSR/PostSR; sl.dlss_nr.dll is not a substitute.' }
    $rows=@(@{name='nvngx_dlss.dll';source=$srSource;bytes=58956912;sha256=$srHash})
    if ($nrSource) { $rows+=@{name='nvngx_dlssnr.dll';source=$nrSource;bytes=266424944;sha256=$nrHash} }
    else { Write-Warning 'No exact native NR DLL: only NR-disabled Hybrid is admissible; NR-on will refuse in the backend.' }
    if ($CaptureLatewarpInputs) {
        $warpHash='4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2'
        $warpSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_latewarp.dll' 931952 $warpHash
        if (-not $warpSource -and $NeuralRuntimeDir -eq $runtime) {
            $warpSource=Find-FC4PinnedRuntime @((Get-FC4DefaultNeuralRuntimeDir)) 'nvngx_latewarp.dll' 931952 $warpHash
        }
        if ($warpSource) { $rows+=@{name='nvngx_latewarp.dll';source=$warpSource;bytes=931952;sha256=$warpHash} }
        else { Write-Warning 'No exact Latewarp DLL; no hybrid Latewarp discovery.' }
    }
    $hybridRuntime=Join-Path $session 'runtime-nr'
    New-FC4HybridRuntimeSet $hybridRuntime $rows
    Write-Host 'Hybrid experimental runtime set staged. Saved menu must be Qualite; NR optional in Menu. Latewarp discovery only, no evaluation.'
}

# Capture-only trials may stage a separate exact SR/Latewarp pair. This
# does NOT enable Frame Warp. Preserve the SDK-pinned SR identity and never
# pass a Streamline plugin as a native NR backend. Experimental pairs
# remain isolated; ordinary SR retains Claude's existing SDK path.
if ($CaptureLatewarpInputs -and -not $hybridRequested -and $Stage -eq 'complet') {
    $srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
    $warpHash='4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2'
    $warpSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_latewarp.dll' 931952 $warpHash
    if (-not $warpSource -and $NeuralRuntimeDir -eq $runtime) {
        $warpSource=Find-FC4PinnedRuntime @((Get-FC4DefaultNeuralRuntimeDir)) 'nvngx_latewarp.dll' 931952 $warpHash
    }
    $sdkSr=Join-Path $runtime 'nvngx_dlss.dll'
    if ($warpSource -and (Test-FC4PinnedRuntime $sdkSr 58956912 $srHash)) {
        $warpSr=Find-FC4PinnedRuntime @($NeuralRuntimeDir,$runtime) 'nvngx_dlss.dll' 58956912 $srHash
        $warpRuntime=Join-Path $session 'runtime-latewarp'
        New-FC4RuntimePair $warpRuntime $warpSr $warpSource 'nvngx_latewarp.dll' 58956912 $srHash 931952 $warpHash
        $runtime=$warpRuntime
        Write-Host 'Exact SR/Latewarp pair staged; capture only, evaluation disabled.'
    } else { Write-Warning 'Exact SDK-compatible Latewarp pair unavailable; capture only with original SR runtime.' }
}
# ---------------------------------------------------------------- install, launch, rollback
$exitCode = $null
$saved = @{}
$vars = [ordered]@{
    FC4_DIRECT_DLAA = '1'; FC4_DIRECT_DLAA_LOG = $log
    FC4_DIRECT_HYBRID = $(switch ($Hybrid) { 'PreSR' { 'pre' } 'PostSR' { 'post' } 'Menu' { 'menu' } default { 'off' } })
    FC4_DIRECT_HYBRID_CONSENT = $(if ($hybridRequested) { '1' } else { '0' })
    FC4_DIRECT_LATEWARP_CAPTURE = $(if ($CaptureLatewarpInputs) { '1' } else { '0' })
    FC4_ENHANCED_NGX_HYBRID_RUNTIME = $hybridRuntime
    FC4_DIRECT_DLAA_STAGE = $(if ($Stage -eq 'sans-ngx') { 'copy' } else { $null })
    FC4_DIRECT_DLAA_PRESET = $(if ($Preset -ne 'Auto') { $Preset } else { $null })
    FC4_ENHANCED_NGX_RUNTIME = $runtime; FC4_ENHANCED_NGX_DATA = $data; FC4_ENHANCED_NGX_PROJECT_GUID = $guid.ToString()
    FC4_DIRECT_DLAA_JITTER_SIGN_X = $(if ($FlipJitterX) { '-1' } else { $null })
    FC4_DIRECT_DLAA_JITTER_SIGN_Y = $(if ($FlipJitterY) { '-1' } else { $null })
    FC4_DIRECT_DLAA_JITTER = $(if ($SansJitter) { '0' } else { $null })
    FC4_DIRECT_DLSS_MODE = $(if ($Mode -ne 'DLAA') { $Mode.ToLowerInvariant() } else { $null })
    FC4_DIRECT_DLSS_DIAG = $(if ($Diag) { '1' } else { $null })
    FC4_DIRECT_DLSS_KEEP = $(if ($KeepFull) { $KeepFull } else { $null })
    FC4_DIRECT_REFLEX = $(switch ($Reflex) { 'On' { '1' } 'Boost' { '2' } default { $null } })
    FC4_DIRECT_DLAA_JITTER_SCOPE = $(if ($JitterDepth) { 'depth' } else { $null })
    FC4_DIRECT_DLSS_MIPBIAS = $(if ($SansMipBias) { '0' } else { $null })
    FC4_DIRECT_AF16 = $(if ($AF16) { '1' } else { $null })
}
$null = Invoke-Mods 'Apply' $log
try {
    $lines = foreach ($k in $vars.Keys) { if ($null -ne $vars[$k]) { "$k=$($vars[$k])" } }
    [IO.File]::WriteAllText($sidecar, (($lines -join "`r`n") + "`r`n"), (New-Object Text.UTF8Encoding($false)))
    Copy-Item -LiteralPath $dll -Destination $target
    Set-Content -LiteralPath $marker -Value $dllHash -Encoding ASCII
    if ((Sha256 $target) -ne $dllHash) { throw 'Copie de d3d11.dll alteree.' }
    foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k, 'Process'); [Environment]::SetEnvironmentVariable($k, $vars[$k], 'Process') }
    Write-Host "Lancement de Far Cry 4 (journal : $log)"
    $process = Start-Process -FilePath $exe -WorkingDirectory $GameBin -PassThru
    $process.WaitForExit()
    $exitCode = $process.ExitCode
    # Ubisoft Connect: the first FarCry4.exe exits at once and the store
    # relaunches the game. Wait for it to appear (up to 3 min), then until no
    # instance has run for 60 s in a row.
    Write-Host 'Attente du demarrage du jeu par Ubisoft Connect (3 min max)...'
    $deadline = (Get-Date).AddMinutes(3)
    while (-not (Game-Running) -and (Get-Date) -lt $deadline) { Start-Sleep -Seconds 1 }
    if (Game-Running) { Write-Host 'Jeu en cours. Le retour arriere se fera a sa fermeture.' }
    if ($CpuTweaks -and (Game-Running)) {
        # Logical CPUs 2, 4, 6...: SMT pairs are (0,1), (2,3)... on Ryzen, so one thread per core from core 1 on.
        $count = [Environment]::ProcessorCount
        $mask = [long]0
        for ($i = 2; $i -lt [Math]::Min($count, 63); $i += 2) { $mask = $mask -bor ([long]1 -shl $i) }
        foreach ($p in @(Get-Process -Name 'FarCry4' -ErrorAction SilentlyContinue)) {
            try {
                $p.PriorityClass = [Diagnostics.ProcessPriorityClass]::High
                if ($mask) { $p.ProcessorAffinity = [IntPtr]$mask }
                Write-Host ("Reglages CPU appliques : priorite haute, affinite 0x{0:X} ({1} processeurs logiques)" -f $mask, $count)
            } catch { Write-Warning "Reglages CPU refuses : $($_.Exception.Message)" }
        }
    }
    # 60 s, not 15: the in-game Enhanced menu can restart the game (new DLSS
    # mode), and Ubisoft Connect takes a while to start it again.
    $idle = 0
    while ($idle -lt 60) { if (Game-Running) { $idle = 0 } else { $idle++ }; Start-Sleep -Seconds 1 }
} finally {
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') }
    while (Game-Running) { Start-Sleep -Seconds 1 }
    $removed = Remove-Proxy
    if (-not (Invoke-Mods 'Restore' $log)) { $removed = $false }
}

# ---------------------------------------------------------------- summary
Write-Host ''
Write-Host "Code de sortie du jeu : $exitCode"
if (Test-Path -LiteralPath $log) {
    Write-Host 'Dernieres lignes du journal :'
    Get-Content -LiteralPath $log -Tail 8 | ForEach-Object { Write-Host "  $_" }
    $last = Get-Content -LiteralPath $log | Where-Object { $_ -match 'max_consecutive=' } | Select-Object -Last 1
    if ($last -match 'max_consecutive=(\d+)') { Write-Host "Publications DLAA consecutives max : $($Matches[1]) (critere : >= 600)" }
    if ($last -match 'device_removed=0x([0-9a-f]{8})' -and $Matches[1] -ne '00000000') { Write-Warning "Device retire : 0x$($Matches[1])" }
} else {
    Write-Warning 'Aucun journal : le jeu n''a pas charge le proxy (d3d11.dll), ou il n''a pas demarre pendant l''essai.'
}
$ngxLogs = @(Get-ChildItem -LiteralPath $data -Recurse -File -Filter '*.log' -ErrorAction SilentlyContinue)
if ($ngxLogs.Count) { Write-Host "Journaux NGX : $($ngxLogs.Count) fichier(s) dans $data" }
Write-Host "Etape : $Stage, mode : $Mode, preset : $Preset, Reflex : $Reflex, CPU : $(if ($CpuTweaks) { 'reglages' } else { 'normal' }), mip bias : $(if ($SansMipBias) { 'non' } else { 'oui' }), jitter : $(if ($SansJitter) { 'non' } elseif ($JitterDepth) { 'profondeur' } else { 'scene' })"
$rows = @(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue | Where-Object { $_ -match 'mode=(\w+).*frame_ms_avg=([0-9.]+)' } | ForEach-Object { [pscustomobject]@{ Mode = $Matches[1]; Ms = [double]$Matches[2] } } | Where-Object { $_.Ms -gt 0 })
foreach ($g in ($rows | Group-Object Mode)) { Write-Host ("Temps d'image moyen ({0}) : {1:N2} ms" -f $g.Name, (($g.Group | Measure-Object Ms -Average).Average)) }
$lat = @(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue | Where-Object { $_ -match 'mode=armed.*pc_latency_ms=([0-9.]+)' } | ForEach-Object { [double]$Matches[1] } | Where-Object { $_ -gt 0 })
if ($lat.Count) { Write-Host ("Latence PC moyenne (Reflex {0}) : {1:N1} ms" -f $Reflex, ($lat | Measure-Object -Average).Average) }
$gpu = @(Get-Content -LiteralPath $log -ErrorAction SilentlyContinue | Where-Object { $_ -match '^gpu_ms frame=([0-9.]+) scene=([0-9.]+) dlss=([0-9.]+) after=([0-9.]+)' } | ForEach-Object { [pscustomobject]@{ F = [double]$Matches[1]; S = [double]$Matches[2]; D = [double]$Matches[3]; A = [double]$Matches[4] } })
if ($gpu.Count) { Write-Host ("Temps GPU moyen ({0} mesures) : image {1:N2} ms = scene {2:N2} + fin {3:N2} (DLSS compris dans fin)" -f $gpu.Count, ($gpu | Measure-Object F -Average).Average, ($gpu | Measure-Object S -Average).Average, ($gpu | Measure-Object A -Average).Average) }
Write-Host "Dossier de l'essai : $session"
Write-Host 'Renvoyer direct-dlaa.log et vos observations (image, gel, crash, indicateur NGX).'
if (-not $removed) { exit 2 }
