$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '..\private-ngx\direct_dlaa_sidecar.ps1')

function Assert-FC4([bool]$Condition, [string]$Message) {
    if (-not $Condition) { throw "FAIL: $Message" }
}

$root = Join-Path ([IO.Path]::GetTempPath()) ('fc4-sidecar-test-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
$sidecar = Join-Path $root 'fc4-direct-dlaa.env'
$marker = Join-Path $root 'fc4-direct-dlaa.env.fc4-sha256'
$content = "FC4_DIRECT_DLAA=1`r`nFC4_DIRECT_DLSS_MIPBIAS=0`r`n"
$utf8 = New-Object System.Text.UTF8Encoding($false)
try {
    Assert-FC4 (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker) 'empty cleanup should succeed'

    [IO.File]::WriteAllText($sidecar, 'user-owned-sidecar', $utf8)
    Assert-FC4 (-not (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker)) 'unowned sidecar must not be removed'
    Assert-FC4 ([IO.File]::ReadAllText($sidecar) -eq 'user-owned-sidecar') 'unowned sidecar bytes must be preserved'
    $refused = $false
    try { Write-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker -Content $content | Out-Null } catch { $refused = $true }
    Assert-FC4 $refused 'writer must refuse to overwrite a pre-existing sidecar'
    Remove-Item -LiteralPath $sidecar -Force

    $hash = Write-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker -Content $content
    Assert-FC4 (Test-Path -LiteralPath $sidecar) 'owned sidecar should be created'
    Assert-FC4 (Test-Path -LiteralPath $marker) 'ownership marker should be created'
    Assert-FC4 ((Get-FileHash -LiteralPath $sidecar -Algorithm SHA256).Hash.ToLowerInvariant() -eq $hash) 'marker hash must cover exact sidecar bytes'
    Assert-FC4 (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker) 'owned sidecar should be removed'
    Assert-FC4 (-not (Test-Path -LiteralPath $sidecar) -and -not (Test-Path -LiteralPath $marker)) 'owned sidecar and marker should both be gone'

    $null = Write-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker -Content $content
    [IO.File]::AppendAllText($sidecar, 'tampered')
    Assert-FC4 (-not (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker)) 'modified sidecar must be preserved'
    Assert-FC4 ((Test-Path -LiteralPath $sidecar) -and (Test-Path -LiteralPath $marker)) 'modified sidecar and marker must remain for inspection'
    Remove-Item -LiteralPath $sidecar -Force
    Remove-Item -LiteralPath $marker -Force

    $null = Write-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker -Content $content
    Remove-Item -LiteralPath $sidecar -Force
    Assert-FC4 (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker) 'orphaned valid marker should be cleaned'
    Assert-FC4 (-not (Test-Path -LiteralPath $marker)) 'orphaned marker should be removed'

    [IO.File]::WriteAllText($sidecar, 'keep-me', $utf8)
    [IO.File]::WriteAllText($marker, 'invalid-marker', [Text.Encoding]::ASCII)
    Assert-FC4 (-not (Remove-FC4DirectDlaaSidecar -Path $sidecar -MarkerPath $marker)) 'invalid marker must fail closed'
    Assert-FC4 ((Test-Path -LiteralPath $sidecar) -and (Test-Path -LiteralPath $marker)) 'invalid marker and sidecar must remain'
    Write-Host 'PASS: direct DLAA sidecar ownership and rollback'
} finally {
    Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
}
