# Regroupe les dossiers locaux du projet dans %LOCALAPPDATA%\FarCry4Enhanced
# et ne garde que le plus recent. Affiche d'abord le plan, puis demande "o".
# - Le SDK NVIDIA DLSS (nvngx_dlss.dll) est deplace, jamais supprime.
# - Les dossiers retires vont dans la Corbeille (recuperables).
# - Seuls les dossiers crees par le projet sont touches; Battle.net, Epic,
#   NVIDIA, Packages, Temp, Ubisoft, etc. ne sont jamais lus ni modifies.
# - Le dossier du jeu et le depot ne sont pas touches. Sur le Bureau, seul
#   l'ancien FC4NgxProbe (build de la sonde NGX) est regroupe.
[CmdletBinding()]
param(
    [switch]$Apercu,          # affiche le plan et s'arrete
    [switch]$AvecCacheWinDbg  # retire aussi %LOCALAPPDATA%\DBG (cache de WinDbg, recree au besoin)
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT' -and -not $env:FC4_CLEAN_TEST) { throw 'Windows requis.' }
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')

$local = $env:LOCALAPPDATA
if (-not $local -or -not (Test-Path -LiteralPath $local -PathType Container)) { throw 'LOCALAPPDATA introuvable.' }
$local = (Get-Item -LiteralPath $local).FullName.TrimEnd('\', '/')
$work = Get-FC4WorkRoot
if (Get-Process -Name 'FarCry4' -ErrorAction SilentlyContinue) { throw 'Fermer Far Cry 4 avant le nettoyage.' }

function Is-Ordinary($item) { $item.PSIsContainer -and -not ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) }
function Under([string]$Path, [string]$Root) {
    $p = $Path.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    $r = $Root.TrimEnd('\', '/') + [IO.Path]::DirectorySeparatorChar
    return $p.StartsWith($r, [StringComparison]::OrdinalIgnoreCase)
}
function Size-Text([string]$Path) {
    $bytes = 0
    if (Test-Path -LiteralPath $Path -PathType Leaf) { $bytes = (Get-Item -LiteralPath $Path).Length }
    else { foreach ($f in @(Get-ChildItem -LiteralPath $Path -Recurse -File -Force -ErrorAction SilentlyContinue)) { $bytes += $f.Length } }
    $script:total += $bytes
    if ($bytes -ge 1GB) { return '{0:N1} Go' -f ($bytes / 1GB) }
    return '{0:N0} Mo' -f ($bytes / 1MB)
}
function Top-Dir([string]$Name) {
    $p = Join-Path $local $Name
    if (-not (Test-Path -LiteralPath $p -PathType Container)) { return $null }
    $item = Get-Item -LiteralPath $p -Force
    if (-not (Is-Ordinary $item)) { Write-Warning "Lien ou jonction ignore : $p"; return $null }
    return $item
}

$moves = New-Object System.Collections.ArrayList     # @{ From; To; What }
$removals = New-Object System.Collections.ArrayList  # @{ Path; What }
$keep = New-Object System.Collections.ArrayList      # paths that must survive every removal
$notes = New-Object System.Collections.ArrayList

# ------------------------------------------------------------ 1. NVIDIA DLSS SDK
$probe = Top-Dir 'FC4NgxProbe'
# Old probe build made on the Desktop (build\Release holds a staged copy of nvngx_dlss.dll).
$desktopProbe = $null
$desktop = [Environment]::GetFolderPath('Desktop')
if ($desktop -and (Test-Path -LiteralPath (Join-Path $desktop 'FC4NgxProbe') -PathType Container)) {
    $item = Get-Item -LiteralPath (Join-Path $desktop 'FC4NgxProbe') -Force
    if (Is-Ordinary $item) { $desktopProbe = $item }
}
$legacyBuilds = Top-Dir 'FC4NgxProxy'
$sdkCandidates = New-Object System.Collections.ArrayList
if ($env:FC4_NGX_SDK_ROOT) { [void]$sdkCandidates.Add($env:FC4_NGX_SDK_ROOT) }
[void]$sdkCandidates.Add((Join-Path $work 'ngx-sdk'))
$pointer = Join-Path $work 'ngx-sdk-root.txt'
if (Test-Path -LiteralPath $pointer -PathType Leaf) { [void]$sdkCandidates.Add((Get-Content -LiteralPath $pointer -Raw).Trim()) }
[void]$sdkCandidates.Add((Read-FC4CacheSdkRoot (Get-FC4ProbeCache)))
[void]$sdkCandidates.Add((Read-FC4CacheSdkRoot (Get-FC4LegacyProbeCache)))
if ($desktopProbe) { [void]$sdkCandidates.Add((Read-FC4CacheSdkRoot (Join-Path $desktopProbe.FullName 'build\CMakeCache.txt'))) }
if ($legacyBuilds) {
    Get-ChildItem -LiteralPath $legacyBuilds.FullName -Directory -Filter 'build-*' | Sort-Object LastWriteTime -Descending |
        ForEach-Object { [void]$sdkCandidates.Add((Read-FC4CacheSdkRoot (Join-Path $_.FullName 'CMakeCache.txt'))) }
}
foreach ($p in @($probe, $desktopProbe)) {
    if (-not $p) { continue }
    # Repli : le SDK range a la main sous FC4NgxProbe\SDK (ou un sous-dossier).
    $guess = Join-Path $p.FullName 'SDK'
    [void]$sdkCandidates.Add($guess)
    if (Test-Path -LiteralPath $guess -PathType Container) { Get-ChildItem -LiteralPath $guess -Directory | ForEach-Object { [void]$sdkCandidates.Add($_.FullName) } }
}
$sdk = $sdkCandidates | Where-Object { $_ -and (Test-FC4NgxSdkRoot $_) } | Select-Object -First 1
if ($sdk) { $sdk = (Get-Item -LiteralPath $sdk).FullName }
$sdkFinal = $sdk
$prototypeRe = '^FC4-?(Prototype|Offline|Test)-[0-9a-f]'
$doomed = @(@('FC4NgxProbe', 'FC4NgxProxy', 'FC4CrashCapture', 'FC4DebugSymbols', 'FC4NgxReports', 'FC4Corpus') | ForEach-Object { Join-Path $local $_ }) +
    @(Get-ChildItem -LiteralPath $local -Directory -Force | Where-Object { $_.Name -match $prototypeRe } | ForEach-Object { $_.FullName })
if ($desktopProbe) { $doomed += $desktopProbe.FullName }
if ($sdk -and ($doomed | Where-Object { Under $sdk $_ })) {
    $sdkFinal = Join-Path $work 'ngx-sdk'
    if (Test-Path -LiteralPath $sdkFinal) { throw "$sdkFinal existe deja mais ne contient pas le SDK : le verifier a la main." }
    [void]$moves.Add(@{ From = $sdk; To = $sdkFinal; What = 'SDK NVIDIA DLSS (nvngx_dlss.dll)' })
} elseif ($sdk -and -not (Under $sdk $work)) {
    [void]$notes.Add("SDK NVIDIA DLSS laisse en place : $sdk")
} else {
    [void]$notes.Add('SDK NVIDIA DLSS introuvable : FC4NgxProbe et FC4NgxProxy sont gardes par securite.')
}
if ($sdk) { [void]$keep.Add($sdk) }

# Any nvngx*.dll in the old probe folders that is NOT byte-identical to the SDK's
# copy is kept in ngx-dll-extra\ instead of going to the Recycle Bin.
if ($sdk) {
    $sdkDlls = @{}
    Get-ChildItem -LiteralPath $sdk -Recurse -File -Filter 'nvngx*.dll' | ForEach-Object { $sdkDlls[(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash] = $true }
    $n = 0
    foreach ($p in @($probe, $desktopProbe)) {
        if (-not $p) { continue }
        foreach ($f in @(Get-ChildItem -LiteralPath $p.FullName -Recurse -File -Filter 'nvngx*.dll' | Where-Object { -not (Under $_.FullName $sdk) })) {
            if ($sdkDlls.ContainsKey((Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash)) { continue }
            $n++
            [void]$moves.Add(@{ From = $f.FullName; To = (Join-Path (Join-Path $work 'ngx-dll-extra') ('{0}-{1}' -f $n, $f.Name)); What = 'DLL NVIDIA differente de celle du SDK (gardee)' })
        }
    }
}

# ------------------------------------------------------------ 2. builds and dependencies
if ($legacyBuilds) {
    $deps = Join-Path $legacyBuilds.FullName 'dependencies'
    if ((Test-Path -LiteralPath $deps -PathType Container) -and -not (Test-Path -LiteralPath (Join-Path $work 'dependencies'))) {
        [void]$moves.Add(@{ From = $deps; To = (Join-Path $work 'dependencies'); What = 'MinHook + en-tetes Streamline epingles' })
    }
    $newBuilds = @(Get-ChildItem -LiteralPath (Join-Path $work 'builds') -Directory -Filter 'build-*' -ErrorAction SilentlyContinue)
    if (-not $newBuilds.Count) {
        $latest = Get-ChildItem -LiteralPath $legacyBuilds.FullName -Directory -Filter 'build-*' |
            Where-Object { Test-Path -LiteralPath (Join-Path $_.FullName 'private-build-receipt.json') } |
            Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($latest) { [void]$moves.Add(@{ From = $latest.FullName; To = (Join-Path (Join-Path $work 'builds') $latest.Name); What = 'derniere build privee et ses journaux d''essai' }) }
    }
}

# ------------------------------------------------------------ 3. latest shader corpus run
$corpus = Top-Dir 'FC4Corpus'
if ($corpus) {
    $run = Get-ChildItem -LiteralPath $corpus.FullName -Directory | Sort-Object LastWriteTime -Descending | Select-Object -First 1
    if ($run -and -not (Test-Path -LiteralPath (Join-Path $work 'corpus'))) {
        [void]$moves.Add(@{ From = $run.FullName; To = (Join-Path (Join-Path $work 'corpus') $run.Name); What = 'dernier corpus de shaders' })
    }
}

# ------------------------------------------------------------ 4. Far Cry 4 crash dumps (Windows folder kept)
$dumpDir = Join-Path $local 'CrashDumps'
$dumps = @(Get-ChildItem -LiteralPath $dumpDir -File -Filter 'FarCry4*.dmp' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending)
if ($dumps.Count) {
    [void]$moves.Add(@{ From = $dumps[0].FullName; To = (Join-Path (Join-Path $work 'crash-dumps') $dumps[0].Name); What = 'dernier crash dump de Far Cry 4' })
    $dumps | Select-Object -Skip 1 | ForEach-Object { [void]$removals.Add(@{ Path = $_.FullName; What = 'ancien crash dump de Far Cry 4' }) }
}

# ------------------------------------------------------------ 5. old project folders
$known = [ordered]@{
    'FC4NgxProxy'     = 'anciennes builds privees'
    'FC4NgxProbe'     = 'ancienne sonde NGX (le SDK est deplace avant)'
    'FC4CrashCapture' = 'anciennes captures de crash'
    'FC4DebugSymbols' = 'anciens symboles de debogage'
    'FC4NgxReports'   = 'anciens rapports NGX'
    'FC4Corpus'       = 'anciens corpus de shaders'
}
$sdkMissing = -not $sdk
foreach ($name in $known.Keys) {
    $dir = Top-Dir $name
    if (-not $dir) { continue }
    if ($sdkMissing -and $name -in @('FC4NgxProbe', 'FC4NgxProxy')) { continue }
    [void]$removals.Add(@{ Path = $dir.FullName; What = $known[$name] })
}
if ($desktopProbe -and -not $sdkMissing) {
    [void]$removals.Add(@{ Path = $desktopProbe.FullName; What = 'ancienne sonde NGX sur le Bureau (sa nvngx_dlss.dll est une copie de celle du SDK)' })
} elseif ($desktopProbe) {
    [void]$notes.Add("Garde par securite (SDK introuvable) : $($desktopProbe.FullName)")
}
Get-ChildItem -LiteralPath $local -Directory -Force | Where-Object { $_.Name -match $prototypeRe -and (Is-Ordinary $_) } |
    Sort-Object Name | ForEach-Object { [void]$removals.Add(@{ Path = $_.FullName; What = 'ancien dossier d''essai du prototype' }) }
if ($AvecCacheWinDbg) {
    $dbg = Top-Dir 'DBG'
    if ($dbg) { [void]$removals.Add(@{ Path = $dbg.FullName; What = 'cache de WinDbg' }) }
} elseif (Top-Dir 'DBG') {
    [void]$notes.Add('DBG (cache de WinDbg) garde : ajouter -AvecCacheWinDbg pour le retirer aussi.')
}
# Anything else that looks like the project is only reported.
Get-ChildItem -LiteralPath $local -Directory -Force |
    Where-Object { $_.Name -match '^(FC4|FarCry)' -and $_.FullName -ne $work } |
    Where-Object { $p = $_.FullName; -not ($removals | Where-Object { $_.Path -eq $p }) } |
    ForEach-Object { [void]$notes.Add("Non reconnu, laisse en place : $($_.FullName)") }

# Safety: nothing kept or moved may sit inside a folder that goes to the Recycle Bin
# unless it is moved out first.
foreach ($m in $moves) { [void]$keep.Add($m.From) }
foreach ($r in $removals) {
    foreach ($k in $keep) {
        if ((Under $k $r.Path) -and -not ($moves | Where-Object { $_.From -eq $k })) { throw "Securite : $k serait retire avec $($r.Path)." }
    }
    $allowed = (Under $r.Path $local) -or ($desktopProbe -and $r.Path -eq $desktopProbe.FullName)
    if (-not $allowed -or (Under $r.Path $work) -or (Under $work $r.Path)) { throw "Securite : chemin inattendu $($r.Path)." }
}

# ------------------------------------------------------------ plan
Write-Host ''
Write-Host "Dossier unique du projet : $work"
Write-Host ''
Write-Host 'A DEPLACER dedans :'
if (-not $moves.Count) { Write-Host '  (rien)' }
foreach ($m in $moves) { Write-Host ("  {0}`n      {1}  ->  {2}" -f $m.What, $m.From, $m.To) }
$script:total = 0
Write-Host ''
Write-Host 'A METTRE A LA CORBEILLE :'
if (-not $removals.Count) { Write-Host '  (rien)' }
foreach ($r in $removals) {
    $inner = ($moves | Where-Object { Under $_.From $r.Path } | Measure-Object).Count
    $suffix = if ($inner) { ' (apres en avoir sorti ce qui est garde)' } else { '' }
    Write-Host ("  [{0,8}] {1}  - {2}{3}" -f (Size-Text $r.Path), $r.Path, $r.What, $suffix)
}
if ($removals.Count) { Write-Host ('  Total : {0:N1} Go (taille avant deplacement)' -f ($script:total / 1GB)) }
foreach ($n in $notes) { Write-Host "Note : $n" }
Write-Host ''
if (-not $moves.Count -and -not $removals.Count) { Write-Host 'Deja range : rien a faire.'; exit 0 }
if ($Apercu) { Write-Host 'Apercu seulement : rien n''a ete modifie.'; exit 0 }
if ((Read-Host 'Appliquer ce plan ? [o/N]').Trim().ToLowerInvariant() -ne 'o') { Write-Host 'Annule : rien n''a ete modifie.'; exit 0 }

# ------------------------------------------------------------ apply: moves first, then the Recycle Bin
if (-not (Test-Path -LiteralPath $work)) { New-Item -ItemType Directory -Path $work | Out-Null }
foreach ($m in $moves) {
    $parent = Split-Path -Parent $m.To
    if (-not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Path $parent | Out-Null }
    if (Test-Path -LiteralPath $m.To) { throw "Destination deja presente, arret avant toute suppression : $($m.To)" }
    if (Test-Path -LiteralPath $m.From -PathType Leaf) { [IO.File]::Move($m.From, $m.To) } else { [IO.Directory]::Move($m.From, $m.To) }
    Write-Host "Deplace : $($m.To)"
}
if ($sdk) {
    if (-not (Test-FC4NgxSdkRoot $sdkFinal)) { throw "SDK introuvable apres deplacement ($sdkFinal) : arret avant toute suppression." }
    if ($sdkFinal -ne (Join-Path $work 'ngx-sdk')) { [IO.File]::WriteAllText($pointer, $sdkFinal) }
    Write-Host "SDK NVIDIA DLSS : $sdkFinal"
}
if ($env:FC4_CLEAN_TEST) {
    foreach ($r in $removals) { Remove-Item -LiteralPath $r.Path -Recurse -Force; Write-Host "Retire (test) : $($r.Path)" }
} else {
    Add-Type -AssemblyName Microsoft.VisualBasic
    foreach ($r in $removals) {
        if (-not (Test-Path -LiteralPath $r.Path)) { continue }
        try {
            if (Test-Path -LiteralPath $r.Path -PathType Leaf) {
                [Microsoft.VisualBasic.FileIO.FileSystem]::DeleteFile($r.Path, 'OnlyErrorDialogs', 'SendToRecycleBin')
            } else {
                [Microsoft.VisualBasic.FileIO.FileSystem]::DeleteDirectory($r.Path, 'OnlyErrorDialogs', 'SendToRecycleBin')
            }
            Write-Host "Corbeille : $($r.Path)"
        } catch { Write-Warning "Non retire (fichier ouvert ?) : $($r.Path)" }
    }
}
Write-Host ''
Write-Host "Termine. Tout le projet est maintenant dans $work"
Write-Host 'Les builds suivantes y seront creees, et build_private_proxy.ps1 ne garde que les 2 dernieres.'
