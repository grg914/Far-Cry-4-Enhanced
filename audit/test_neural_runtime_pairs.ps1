# SDK-free synthetic file staging regression, never execute fake DLLs.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\private-ngx\neural_runtime_pairs.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('fc4-neural-pairs-'+[Guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $root
try {
    . (Join-Path $PSScriptRoot '..\private-ngx\proxy_files.ps1')
    $bin=Join-Path $root 'mock bin'
    $null=New-Item -ItemType Directory -Path $bin
    $source=Join-Path $root 'synthetic'
    [IO.File]::WriteAllBytes($source,[byte[]](1,3,5))
    $digest=(Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
    $config=Join-Path $bin 'fc4-direct-dlaa.env'
    $target=Join-Path $bin 'd3d11.dll'
    [IO.File]::WriteAllText($config,'external')
    $blocked=$false
    try { Install-FC4ProxyFiles $bin $source $digest 'trial' } catch { $blocked=$true }
    if (-not $blocked -or (Remove-FC4ProxyFiles $bin) -or [IO.File]::ReadAllText($config) -ne 'external') {throw 'Foreign environment lost'}
    Remove-Item -LiteralPath $config
    Install-FC4ProxyFiles $bin $source $digest 'trial'
    if (-not (Test-FC4ProxyFile $target $digest) -or -not (Remove-FC4ProxyFiles $bin) -or @(Get-ChildItem -LiteralPath $bin -Force).Count) {throw 'Incomplete rollback'}
    Install-FC4ProxyFiles $bin $source $digest 'trial'
    [IO.File]::WriteAllText($target,'changed')
    if ((Remove-FC4ProxyFiles $bin) -or -not (Test-Path -LiteralPath $target)) {throw 'Modified DLL removed'}
    [IO.File]::WriteAllText($config,'changed')
    [IO.File]::Copy($source,$target,$true)
    if ((Remove-FC4ProxyFiles $bin) -or (Test-Path -LiteralPath $target) -or [IO.File]::ReadAllText($config) -ne 'changed') {throw 'Modified config removed'}
    $mod=Join-Path $root 'mod'
    $nested=Join-Path $mod 'runtime'
    $external=Join-Path $root 'external'
    $null=New-Item -ItemType Directory -Path $nested,$external -Force
    $sr=Join-Path $nested 'nvngx_dlss.dll'
    $nr=Join-Path $external 'nvngx_dlssnr.dll'
    $warp=Join-Path $external 'nvngx_latewarp.dll'
    [IO.File]::WriteAllBytes($sr,[byte[]](1,2,3,4))
    [IO.File]::WriteAllBytes($nr,[byte[]](5,6,7))
    [IO.File]::WriteAllBytes($warp,[byte[]](8,9))
    [IO.File]::WriteAllBytes((Join-Path $mod 'nvngx_dlss.dll'),[byte[]](4,3,2,1))
    [IO.File]::WriteAllBytes((Join-Path $external 'unrelated.dll'),[byte[]](10))
    $s=(Get-FileHash -LiteralPath $sr -Algorithm SHA256).Hash
    $n=(Get-FileHash -LiteralPath $nr -Algorithm SHA256).Hash
    $w=(Get-FileHash -LiteralPath $warp -Algorithm SHA256).Hash
    if (Find-FC4PinnedRuntime @($mod) 'nvngx_dlss.dll' 4 $s) { throw 'Mismatched direct file accepted.' }
    if ((Find-FC4PinnedRuntime @($mod) 'nvngx_dlss.dll' 4 $s 2) -ne $sr) { throw 'Nested mod runtime not found.' }
    if ((Find-FC4PinnedRuntime @($external) 'nvngx_dlssnr.dll' 3 $n) -ne $nr) { throw 'Mixed runtime folder not accepted.' }
    $pair1=Join-Path $root 'nr'
    $pair2=Join-Path $root 'warp'
    New-FC4RuntimePair $pair1 $sr $nr 'nvngx_dlssnr.dll' 4 $s 3 $n
    New-FC4RuntimePair $pair2 $sr $warp 'nvngx_latewarp.dll' 4 $s 2 $w
    if (-not (Test-FC4PinnedRuntime (Join-Path $pair1 'nvngx_dlss.dll') 4 $s) -or -not (Test-FC4PinnedRuntime (Join-Path $pair2 'nvngx_latewarp.dll') 2 $w)) { throw 'Staging mismatch.' }
    if (@(Get-ChildItem -LiteralPath $external).Count -ne 3 -or -not (Test-FC4PinnedRuntime $sr 4 $s)) { throw 'Source mutated.' }
    $bad=Join-Path $root 'bad'
    $refused=$false
    try { New-FC4RuntimePair $bad $sr $nr 'nvngx_dlssnr.dll' 4 $s 3 $w } catch { $refused=$true }
    if (-not $refused -or (Test-Path -LiteralPath $bad)) { throw 'Incorrect hash accepted.' }
    $refused=$false
    try { New-FC4RuntimePair $pair1 $sr $nr 'nvngx_dlssnr.dll' 4 $s 3 $n } catch { $refused=$true }
    if (-not $refused) { throw 'Existing directory overwritten.' }
    # Mixed local inventory copies all named files but never qualifies them
    # for execution. Optional native NR is not inferred from SL plugin.
    $stash=Join-Path $root 'stash'
    $null=New-Item -ItemType Directory -Path $stash
    Copy-Item -LiteralPath $sr,$warp -Destination $stash
    [IO.File]::WriteAllBytes((Join-Path $stash 'sl.dlss_nr.dll'),[byte[]](7,6,5))
    [IO.File]::WriteAllBytes((Join-Path $stash 'ignored.dll'),[byte[]](11))
    $inventory=Join-Path $root 'inventory'
    $null=New-Item -ItemType Directory -Path $inventory
    Copy-Item -LiteralPath $sr -Destination $inventory
    $rows=@(Copy-FC4LocalRuntimeInventory $stash $inventory)
    if ($rows.Count -ne 3 -or @(Get-ChildItem -LiteralPath $inventory -Force).Count -ne 3 -or
        (Test-Path -LiteralPath (Join-Path $inventory 'nvngx_dlssnr.dll'))) { throw 'Mixed inventory incorrectly inferred native NR.' }
    foreach ($row in $rows) {
        if (-not (Test-FC4PinnedRuntime (Join-Path $stash $row.name) $row.source_bytes $row.source_sha256) -or
            -not (Test-FC4PinnedRuntime (Join-Path $inventory $row.name) $row.bytes $row.sha256)) { throw 'Inventory copy mismatch.' }
    }
    $rows=@(Copy-FC4LocalRuntimeInventory $stash $inventory)
    if (@($rows | Where-Object { $_.status -ne 'already_identical' }).Count) { throw 'Identical files not reused.' }
    Copy-Item -LiteralPath $nr -Destination $stash
    $rows=@(Copy-FC4LocalRuntimeInventory $stash $inventory)
    if ($rows.Count -ne 4 -or -not (Test-FC4PinnedRuntime (Join-Path $inventory 'nvngx_dlssnr.dll') 3 $n)) { throw 'Native NR not copied independently.' }
    # Different source SR must not replace the pinned SDK SR.
    [IO.File]::WriteAllBytes((Join-Path $stash 'nvngx_dlss.dll'),[byte[]](4,3,2,1))
    $rows=@(Copy-FC4LocalRuntimeInventory $stash $inventory)
    if ($rows[0].status -ne 'sdk_sr_preserved' -or -not (Test-FC4PinnedRuntime (Join-Path $inventory 'nvngx_dlss.dll') 4 $s)) { throw 'SDK SR overwritten.' }
    # Conflicting existing extra fails before copying another missing extra.
    [IO.File]::WriteAllBytes((Join-Path $inventory 'sl.dlss_nr.dll'),[byte[]](1,1,1))
    Remove-Item -LiteralPath (Join-Path $inventory 'nvngx_latewarp.dll')
    $refused=$false
    try { Copy-FC4LocalRuntimeInventory $stash $inventory } catch { $refused=$true }
    if (-not $refused -or (Test-Path -LiteralPath (Join-Path $inventory 'nvngx_latewarp.dll'))) { throw 'Conflict did not stop copy preflight.' }
    Remove-Item -LiteralPath (Join-Path $stash 'sl.dlss_nr.dll')
    $refused=$false
    try { Copy-FC4LocalRuntimeInventory $stash $inventory } catch { $refused=$true }
    if (-not $refused -or (Test-Path -LiteralPath (Join-Path $inventory 'nvngx_latewarp.dll'))) { throw 'Incomplete inventory accepted.' }
    $srRow=@{name='nvngx_dlss.dll';source=$sr;bytes=4;sha256=$s}
    $nrRow=@{name='nvngx_dlssnr.dll';source=$nr;bytes=3;sha256=$n}
    $warpRow=@{name='nvngx_latewarp.dll';source=$warp;bytes=2;sha256=$w}
    $sets=@(@{rows=@($srRow)},@{rows=@($srRow,$warpRow)},@{rows=@($srRow,$nrRow,$warpRow)})
    $index=0
    foreach ($set in $sets) {
        $dest=Join-Path $root ('hybrid-'+(++$index))
        New-FC4HybridRuntimeSet $dest $set.rows
        if (@(Get-ChildItem -LiteralPath $dest).Count -ne $set.rows.Count) { throw 'Hybrid runtime set mismatch.' }
    }
    $invalid=Join-Path $root 'hybrid-invalid'
    $refused=$false
    try { New-FC4HybridRuntimeSet $invalid @($warpRow) } catch { $refused=$true }
    if (-not $refused -or (Test-Path -LiteralPath $invalid)) { throw 'Missing SR accepted.' }
    Write-Host 'Neural runtime pairs and local copy inventory: synthetic checks passed.'
} finally { Remove-Item -LiteralPath $root -Recurse -Force }
