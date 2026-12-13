# SDK-free synthetic file staging regression, never execute fake DLLs.
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\private-ngx\neural_runtime_pairs.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('fc4-neural-pairs-'+[Guid]::NewGuid().ToString('N'))
$null=New-Item -ItemType Directory -Path $root
try {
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
    Write-Host 'Neural runtime pairs: synthetic selection/staging checks passed.'
} finally { Remove-Item -LiteralPath $root -Recurse -Force }
