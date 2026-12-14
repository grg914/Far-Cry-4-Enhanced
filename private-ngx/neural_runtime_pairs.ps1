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

# Copy-only inventory: hashes here attest byte-for-byte copying, NOT an
# approved NGX ABI or execution version. Never load this mixed directory.
function Get-FC4DefaultNeuralRuntimeDir {
    $desktop=[Environment]::GetFolderPath([Environment+SpecialFolder]::DesktopDirectory)
    if ($desktop) { Join-Path $desktop 'GAME\app\dlss\streamline-runtime new' }
}
function Copy-FC4LocalRuntimeInventory([string]$Source,[string]$Destination) {
    $dir=Get-Item -LiteralPath $Source -Force
    if (-not $dir.PSIsContainer -or ($dir.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $dir.FullName.Length -le 3) {
        throw 'Expected ordinary local runtime source directory.'
    }
    if (Test-Path -LiteralPath $Destination) { throw 'Runtime inventory directory already exists.' }
    $rows=@()
    foreach ($name in 'nvngx_dlss.dll','nvngx_latewarp.dll','sl.dlss_nr.dll','nvngx_dlssnr.dll') {
        $path=Join-Path $dir.FullName $name
        $item=Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
        if (-not $item -and $name -eq 'nvngx_dlssnr.dll') { continue }
        if (-not $item -or $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
            $item.Length -le 0 -or $item.Length -gt 536870912) { throw "Missing or invalid runtime source: $name" }
        $rows += [ordered]@{ name=$name; bytes=$item.Length; sha256=(Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLowerInvariant() }
    }
    $null=New-Item -ItemType Directory -Path $Destination
    foreach ($row in $rows) {
        Copy-FC4PinnedRuntime (Join-Path $dir.FullName $row.name) (Join-Path $Destination $row.name) $row.bytes $row.sha256
    }
    if (@(Get-ChildItem -LiteralPath $Destination -Force).Count -ne $rows.Count) { throw 'Unexpected files in copied inventory.' }
    return $rows
}
