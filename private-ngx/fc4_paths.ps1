# Single private work folder of the project, outside the game and the repository:
#   %LOCALAPPDATA%\FarCry4Enhanced\
#     builds\        private builds (build-<commit>-<guid>, each with its trial logs)
#     dependencies\  pinned MinHook and Streamline headers
#     ngx-sdk\       the authorized pinned NVIDIA DLSS SDK (moved here by clean_local_folders.ps1)
#     ngx-sdk-root.txt  path of the SDK when it lives elsewhere
#     corpus\        shader corpus runs (audit/run_shader_corpus.ps1)
#     probe\         isolated NGX probe build (private-ngx/README.md)
#     crash-dumps\   latest Far Cry 4 crash dump kept by the cleanup
#     ngx-dll-extra\ nvngx DLLs from old probe folders that differ from the SDK's
# Dot-source only; defines functions, changes nothing.

function Get-FC4WorkRoot {
    $local = [Environment]::GetFolderPath([Environment+SpecialFolder]::LocalApplicationData)
    if (-not $local) { throw 'Dossier Windows LocalApplicationData introuvable.' }
    Join-Path $local 'FarCry4Enhanced'
}

# Folders used before the single work folder existed (read only, for compatibility).
function Get-FC4LegacyBuildRoot { Join-Path $env:LOCALAPPDATA 'FC4NgxProxy' }
function Get-FC4LegacyProbeCache { Join-Path $env:LOCALAPPDATA 'FC4NgxProbe\build\CMakeCache.txt' }
function Get-FC4ProbeCache { Join-Path (Get-FC4WorkRoot) 'probe\build\CMakeCache.txt' }

function Test-FC4NgxSdkRoot([string]$Path) {
    if (-not $Path) { return $false }
    return (Test-Path -LiteralPath (Join-Path $Path 'lib\Windows_x86_64\rel\nvngx_dlss.dll') -PathType Leaf)
}

function Read-FC4CacheSdkRoot([string]$Cache) {
    if (-not (Test-Path -LiteralPath $Cache -PathType Leaf)) { return $null }
    $match = Get-Content -LiteralPath $Cache | Where-Object { $_ -match '^FC4_NGX_SDK_ROOT:PATH=' } | Select-Object -First 1
    if ($match) { return $match.Substring('FC4_NGX_SDK_ROOT:PATH='.Length) }
    return $null
}

# Order: explicit value, FC4_NGX_SDK_ROOT, <work>\ngx-sdk, <work>\ngx-sdk-root.txt,
# then the probe build cache (new folder, then old one). Returns $null when nothing valid is found.
function Resolve-FC4NgxSdkRoot([string]$Explicit) {
    if ($Explicit) { return $Explicit }
    if ($env:FC4_NGX_SDK_ROOT) { return $env:FC4_NGX_SDK_ROOT }
    $work = Get-FC4WorkRoot
    $local = Join-Path $work 'ngx-sdk'
    if (Test-FC4NgxSdkRoot $local) { return $local }
    $pointer = Join-Path $work 'ngx-sdk-root.txt'
    if (Test-Path -LiteralPath $pointer -PathType Leaf) {
        $recorded = (Get-Content -LiteralPath $pointer -Raw).Trim()
        if (Test-FC4NgxSdkRoot $recorded) { return $recorded }
    }
    foreach ($cache in @((Get-FC4ProbeCache), (Get-FC4LegacyProbeCache))) {
        $recorded = Read-FC4CacheSdkRoot $cache
        if (Test-FC4NgxSdkRoot $recorded) { return $recorded }
    }
    return $null
}
