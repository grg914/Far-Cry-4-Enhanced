# Ownership-safe sidecar IO for run_direct_dlaa.ps1.
# The marker hashes the exact UTF-8 (no BOM) bytes written to the game folder.
function Test-FC4DirectDlaaOrdinaryFile([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $true }
    try {
        $item = Get-Item -LiteralPath $Path -Force -ErrorAction Stop
        return (-not $item.PSIsContainer -and (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0))
    } catch { return $false }
}

function Write-FC4DirectDlaaSidecar {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$MarkerPath,
        [Parameter(Mandatory=$true)][string]$Content
    )
    if (-not (Test-FC4DirectDlaaOrdinaryFile $Path) -or -not (Test-FC4DirectDlaaOrdinaryFile $MarkerPath)) {
        throw 'Sidecar path or ownership marker is not an ordinary file.'
    }
    if ((Test-Path -LiteralPath $Path) -or (Test-Path -LiteralPath $MarkerPath)) {
        throw 'Refusing to overwrite a pre-existing sidecar or ownership marker.'
    }

    $utf8 = New-Object System.Text.UTF8Encoding($false)
    $bytes = $utf8.GetBytes($Content)
    $sha = [Security.Cryptography.SHA256]::Create()
    try { $hash = [BitConverter]::ToString($sha.ComputeHash($bytes)).Replace('-', '').ToLowerInvariant() }
    finally { $sha.Dispose() }
    $markerText = "FC4_DIRECT_DLAA_SIDECAR_SHA256=$hash`r`n"
    $markerBytes = [Text.Encoding]::ASCII.GetBytes($markerText)

    $markerStream = [IO.File]::Open($MarkerPath, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
    try { $markerStream.Write($markerBytes, 0, $markerBytes.Length) }
    finally { $markerStream.Dispose() }

    try {
        $stream = [IO.File]::Open($Path, [IO.FileMode]::CreateNew, [IO.FileAccess]::Write, [IO.FileShare]::None)
        try { $stream.Write($bytes, 0, $bytes.Length) }
        finally { $stream.Dispose() }
    } catch {
        if (-not (Test-Path -LiteralPath $Path)) { Remove-Item -LiteralPath $MarkerPath -Force -ErrorAction SilentlyContinue }
        throw
    }
    return $hash
}

function Remove-FC4DirectDlaaSidecar {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)][string]$Path,
        [Parameter(Mandatory=$true)][string]$MarkerPath
    )
    if (-not (Test-Path -LiteralPath $MarkerPath)) {
        if (Test-Path -LiteralPath $Path) {
            Write-Warning 'Unowned sidecar has no ownership marker; leaving it untouched.'
            return $false
        }
        return $true
    }
    if (-not (Test-FC4DirectDlaaOrdinaryFile $MarkerPath)) {
        Write-Warning 'Sidecar ownership marker is not an ordinary file; leaving both paths untouched.'
        return $false
    }
    $markerText = [IO.File]::ReadAllText($MarkerPath, [Text.Encoding]::ASCII).Trim()
    if ($markerText -notmatch '^FC4_DIRECT_DLAA_SIDECAR_SHA256=([0-9a-f]{64})$') {
        Write-Warning 'Sidecar ownership marker is invalid; leaving both paths untouched.'
        return $false
    }
    $expected = $Matches[1]
    if (-not (Test-Path -LiteralPath $Path)) {
        Remove-Item -LiteralPath $MarkerPath -Force
        return $true
    }
    if (-not (Test-FC4DirectDlaaOrdinaryFile $Path)) {
        Write-Warning 'Sidecar is not an ordinary file; leaving both paths untouched.'
        return $false
    }
    $actual = (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
    if ($actual -ne $expected) {
        Write-Warning 'Sidecar changed after installation; leaving both paths untouched.'
        return $false
    }
    Remove-Item -LiteralPath $Path -Force
    Remove-Item -LiteralPath $MarkerPath -Force
    return $true
}
