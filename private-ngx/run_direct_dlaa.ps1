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
    [switch]$MotionProbe,                             # raw motion census only; does not change NGX inputs
    [switch]$MotionHybrid,                            # experimental native object vectors + camera zero-sentinel fallback; OFF by default
    [switch]$MotionValidity,                          # optional R32_UINT provenance mask; requires MotionHybrid
    [switch]$MotionJitterCorrection,                  # experimental +J/extent correction; requires MotionHybrid
    [switch]$MotionZeroValid,                         # experimental native zero acceptance; requires MotionHybrid
    [switch]$AF16,                                    # experimental scoped anisotropy upgrade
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
    # Pass 239 A/B: no negative mip bias in DLSS modes (tells mip shimmer from missing object motion vectors)
    [switch]$SansMipBias
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'direct_dlaa_sidecar.ps1')
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Native Windows x64 PowerShell required.' }
if ($MotionValidity -and -not $MotionHybrid) { throw '-MotionValidity requires -MotionHybrid.' }
if ($MotionJitterCorrection -and -not $MotionHybrid) { throw '-MotionJitterCorrection requires -MotionHybrid.' }
if ($MotionZeroValid -and -not $MotionHybrid) { throw '-MotionZeroValid requires -MotionHybrid.' }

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
$sidecarMarker = Join-Path $GameBin 'fc4-direct-dlaa.env.fc4-sha256'

function Remove-Proxy {
    # The DLL marker proves ownership of the installation. Never delete an
    # unowned sidecar merely because it has the expected filename.
    $owned = $false
    if (Test-Path -LiteralPath $target) {
        if (-not (Test-Path -LiteralPath $marker)) { Write-Warning "d3d11.dll present mais non installe par ce script : laisse en place ($target)."; return $false }
        $expected = (Get-Content -LiteralPath $marker -Raw).Trim()
        if ((Sha256 $target) -ne $expected) { Write-Warning 'd3d11.dll modifie depuis l''installation : laisse en place.'; return $false }
        Remove-Item -LiteralPath $target -Force
        $owned = $true
    } elseif (Test-Path -LiteralPath $marker) {
        # Handles interruption after writing the ownership marker but before
        # the DLL copy completed.
        $owned = $true
    }
    if ($owned) {
        # Keep the DLL marker until sidecar cleanup succeeds. A later -Uninstall
        # can then retry if the sidecar was changed or temporarily inaccessible.
        if (-not (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $sidecarMarker)) {
            Write-Warning 'Sidecar absent de son marqueur, modifie ou non possede : laisse en place.'
            return $false
        }
        if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker -Force }
        Write-Host 'Rollback: proxy et sidecar possedes retires.'
        return $true
    }
    if ((Test-Path -LiteralPath $sidecar) -or (Test-Path -LiteralPath $sidecarMarker)) {
        Write-Warning 'Sidecar sans preuve de propriete du proxy : fichiers laisses intacts.'
        return $false
    }
    Write-Host 'Rollback: aucun proxy ou sidecar appartenant au projet.'
    return $true
}

if ($Uninstall) {
    if (Game-Running) { throw 'Fermer Far Cry 4 avant la desinstallation.' }
    if (-not (Remove-Proxy)) { exit 2 }
    exit 0
}

# Parallel branch: do not launch with unqualified staged asset archives.
# Uninstall remains available even if the game data is modified.
. (Join-Path $PSScriptRoot 'enhanced_stock_guard.ps1')
Assert-FC4EnhancedTemporalBaseline $GameBin

# ---------------------------------------------------------------- build selection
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
        if (($r.PSObject.Properties.Name -contains 'route') -and $r.route -eq 'direct-dlaa') { $Build = $c.FullName; break }
    }
    if (-not $Build) { throw "Aucune build privee direct-dlaa pour le commit $commit. Lancer d'abord build_private_proxy.ps1 -DirectDlaa." }
}
$Build = Ordinary-Directory $Build
$receipt = Get-Content -LiteralPath (Join-Path $Build 'private-build-receipt.json') -Raw | ConvertFrom-Json
if ($receipt.route -ne 'direct-dlaa' -or $receipt.source_commit -ne $commit) { throw 'Recu de build incompatible avec le commit courant.' }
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
if (Test-Path -LiteralPath $marker) { throw "Un marqueur de proxy existe deja dans $GameBin. Lancer d'abord ce script avec -Uninstall." }
if ((Test-Path -LiteralPath $sidecar) -or (Test-Path -LiteralPath $sidecarMarker)) {
    throw "Un sidecar ou son marqueur existe deja dans $GameBin. Aucun fichier preexistant ne sera ecrase; verifier puis lancer -Uninstall si ces fichiers appartiennent au projet."
}
$guidText = (Read-Host 'GUID de projet NGX autorise (le meme que pour les essais precedents)').Trim()
$guid = [Guid]::Empty
if (-not [Guid]::TryParse($guidText, [ref]$guid) -or $guid -eq [Guid]::Empty) { throw 'GUID invalide.' }
Write-Host ''
Write-Host "ESSAI PRIVE DLAA DIRECT ($Stage) - campagne principale, solo hors ligne."
Write-Host 'Avant de continuer : Auto HDR Windows desactive pour FC4, jeu en plein ecran fenetre (borderless),'
Write-Host 'overlays coupes, anticrenelage Off, flou de mouvement et profondeur de champ desactives.'
Write-Host 'Fermer le jeu au moindre probleme ; le rollback est automatique a la fermeture.'
if ((Read-Host 'Continuer ? [o/N]').Trim().ToLowerInvariant() -ne 'o') { Write-Host 'Annule.'; exit 0 }

Assert-FC4EnhancedTemporalBaseline $GameBin
$session = Join-Path $Build ('direct-trial-' + [DateTime]::Now.ToString('yyyyMMdd-HHmmss'))
$data = Join-Path $session 'ngx-data'
New-Item -ItemType Directory -Path $data -Force | Out-Null
$log = Join-Path $session 'direct-dlaa.log'

# ---------------------------------------------------------------- install, launch, rollback
$exitCode = $null
$saved = @{}
$vars = [ordered]@{
    FC4_DIRECT_DLAA = '1'; FC4_DIRECT_DLAA_LOG = $log
    FC4_DIRECT_DLAA_STAGE = $(if ($Stage -eq 'sans-ngx') { 'copy' } else { $null })
    FC4_DIRECT_DLAA_PRESET = $(if ($Preset -ne 'Auto') { $Preset } else { $null })
    FC4_ENHANCED_NGX_RUNTIME = $runtime; FC4_ENHANCED_NGX_DATA = $data; FC4_ENHANCED_NGX_PROJECT_GUID = $guid.ToString()
    FC4_DIRECT_DLAA_JITTER_SIGN_X = $(if ($FlipJitterX) { '-1' } else { $null })
    FC4_DIRECT_DLAA_JITTER_SIGN_Y = $(if ($FlipJitterY) { '-1' } else { $null })
    FC4_DIRECT_DLAA_JITTER = $(if ($SansJitter) { '0' } else { $null })
    FC4_DIRECT_DLSS_MODE = $(if ($Mode -ne 'DLAA') { $Mode.ToLowerInvariant() } else { $null })
    FC4_DIRECT_DLSS_DIAG = $(if ($Diag) { '1' } else { $null })
    FC4_DIRECT_AF16 = $(if ($AF16) { '1' } else { $null })
    FC4_DIRECT_MOTION_PROBE = $(if ($MotionProbe) { '1' } else { $null })
    FC4_DIRECT_MOTION_HYBRID = $(if ($MotionHybrid) { '1' } else { $null })
    FC4_DIRECT_MOTION_VALIDITY = $(if ($MotionValidity) { '1' } else { $null })
    FC4_DIRECT_MOTION_JITTER_CORRECTION = $(if ($MotionJitterCorrection) { '1' } else { $null })
    FC4_DIRECT_MOTION_ZERO_VALID = $(if ($MotionZeroValid) { '1' } else { $null })
    FC4_DIRECT_DLSS_KEEP = $(if ($KeepFull) { $KeepFull } else { $null })
    FC4_DIRECT_REFLEX = $(switch ($Reflex) { 'On' { '1' } 'Boost' { '2' } default { $null } })
    FC4_DIRECT_DLAA_JITTER_SCOPE = $(if ($JitterDepth) { 'depth' } else { $null })
    FC4_DIRECT_DLSS_MIPBIAS = $(if ($SansMipBias) { '0' } else { $null })
}
try {
    $lines = foreach ($k in $vars.Keys) { if ($null -ne $vars[$k]) { "$k=$($vars[$k])" } }
    $sidecarText = (($lines -join "`r`n") + "`r`n")
    # Write the DLL ownership marker first so finally/-Uninstall can recover
    # even if sidecar or DLL installation is interrupted.
    Set-Content -LiteralPath $marker -Value $dllHash -Encoding ASCII
    Write-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $sidecarMarker -Content $sidecarText | Out-Null
    Copy-Item -LiteralPath $dll -Destination $target
    if ((Sha256 $target) -ne $dllHash) { throw 'Copie de d3d11.dll alteree.' }
    foreach ($k in $vars.Keys) { $saved[$k] = [Environment]::GetEnvironmentVariable($k, 'Process'); [Environment]::SetEnvironmentVariable($k, $vars[$k], 'Process') }
    Write-Host "Lancement de Far Cry 4 (journal : $log)"
    $process = Start-Process -FilePath $exe -WorkingDirectory $GameBin -PassThru
    $process.WaitForExit()
    $exitCode = $process.ExitCode
    # Ubisoft Connect: the first FarCry4.exe exits at once and the store
    # relaunches the game. Wait for it to appear (up to 3 min), then until no
    # instance has run for 15 s in a row.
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
    $idle = 0
    while ($idle -lt 15) { if (Game-Running) { $idle = 0 } else { $idle++ }; Start-Sleep -Seconds 1 }
} finally {
    foreach ($k in $saved.Keys) { [Environment]::SetEnvironmentVariable($k, $saved[$k], 'Process') }
    while (Game-Running) { Start-Sleep -Seconds 1 }
    $removed = Remove-Proxy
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
