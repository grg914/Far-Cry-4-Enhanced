# Local file selection/staging only. Never load a DLL or search the whole drive.
function Test-FC4PinnedRuntime([string]$Path,[long]$Length,[string]$Sha256) {
    if (-not $Path) { return $false }
    $item = Get-Item -LiteralPath $Path -Force -ErrorAction SilentlyContinue
    if (-not $item -or $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -ne $Length) { return $false }
    return (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash -eq $Sha256
}
function Find-FC4PinnedRuntime([string[]]$Roots,[string]$Name,[long]$Length,[string]$Sha256,[int]$MaxDepth=0) {
    # Each root is searched in preference order. Only ordinary directories;
    # do not recurse into .git, junctions or symbolic links.
    foreach ($root in $Roots) {
        if (-not $root) { continue }
        $item = Get-Item -LiteralPath $root -Force -ErrorAction SilentlyContinue
        if (-not $item -or -not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.FullName.Length -le 3) { continue }
        $queue = [Collections.Generic.Queue[object]]::new()
        $queue.Enqueue(@{ path=$item.FullName; depth=0 })
        $visited=0
        while ($queue.Count -gt 0 -and $visited -lt 4096) {
            $entry=$queue.Dequeue()
            ++$visited
            $candidate=Join-Path $entry.path $Name
            if (Test-FC4PinnedRuntime $candidate $Length $Sha256) { return $candidate }
            if ($entry.depth -ge $MaxDepth) { continue }
            foreach ($child in @(Get-ChildItem -LiteralPath $entry.path -Directory -Force -ErrorAction SilentlyContinue | Sort-Object Name)) {
                if ($child.Name -eq '.git' -or ($child.Attributes -band [IO.FileAttributes]::ReparsePoint)) { continue }
                $queue.Enqueue(@{ path=$child.FullName; depth=($entry.depth+1) })
            }
        }
    }
    return $null
}
function Copy-FC4PinnedRuntime([string]$Source,[string]$Destination,[long]$Length,[string]$Sha256) {
    if (-not (Test-FC4PinnedRuntime $Source $Length $Sha256)) { throw ('Pinned runtime missing or mismatched: ' + [IO.Path]::GetFileName($Source)) }
    if (Test-Path -LiteralPath $Destination) { throw 'Refusing to overwrite an existing staged runtime.' }
    Copy-Item -LiteralPath $Source -Destination $Destination
    if (-not (Test-FC4PinnedRuntime $Destination $Length $Sha256)) { throw 'Staged runtime digest mismatch; no execution allowed.' }
}
function New-FC4RuntimePair([string]$Destination,[string]$Sr,[string]$Other,[string]$OtherName,
    [long]$SrLength,[string]$SrHash,[long]$OtherLength,[string]$OtherHash) {
    if (Test-Path -LiteralPath $Destination) { throw 'Runtime pair directory already exists.' }
    if (-not (Test-FC4PinnedRuntime $Sr $SrLength $SrHash) -or -not (Test-FC4PinnedRuntime $Other $OtherLength $OtherHash)) {
        throw "Runtime input digest mismatch: $OtherName"
    }
    $null=New-Item -ItemType Directory -Path $Destination
    Copy-FC4PinnedRuntime $Sr (Join-Path $Destination 'nvngx_dlss.dll') $SrLength $SrHash
    Copy-FC4PinnedRuntime $Other (Join-Path $Destination $OtherName) $OtherLength $OtherHash
    if (@(Get-ChildItem -LiteralPath $Destination -Force).Count -ne 2) { throw 'Unexpected files in isolated runtime pair.' }
}
