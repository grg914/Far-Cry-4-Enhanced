# Parallel branch only. Exact original patch_hd pair gate; not proof of
# absence of loose resources, other archive mods or a clean installation.
function Assert-FC4EnhancedStockPair {
    param([Parameter(Mandatory=$true)][string]$DataDir,
          [Parameter(Mandatory=$true)][hashtable]$Expected)
    if ($Expected.Count -ne 2 -or -not $Expected.ContainsKey('fat') -or -not $Expected.ContainsKey('dat')) {
        throw 'Invalid stock pair identity.'
    }
    $root = Get-Item -LiteralPath $DataDir -ErrorAction Stop
    if (-not $root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw 'Expected ordinary data_win32 directory.'
    }
    foreach ($ext in @('fat','dat')) {
        $file = Get-Item -LiteralPath (Join-Path $root.FullName "patch_hd.$ext") -ErrorAction Stop
        if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw "Expected ordinary patch_hd.$ext file."
        }
        $actual = (Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
        if ($actual -cne $Expected[$ext]) {
            throw "patch_hd.$ext differs from the pinned stock pair. Restore original archives before the parallel DLAA/DLSS trial."
        }
    }
}
function Assert-FC4EnhancedTemporalBaseline([string]$GameBin) {
    Assert-FC4EnhancedStockPair -DataDir (Join-Path (Split-Path -Parent $GameBin) 'data_win32') -Expected @{
        fat='b8ac46fa7c96683475a5ec44505b2a4e99ead113dc1db2a892d0994fe657ec25'
        dat='82ad7b4befae8bebb6a340d089e13bfbfc9abff070b9985aed7ecdfbe5d6800d'
    }
}
