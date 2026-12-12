$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
. (Join-Path $PSScriptRoot '../private-ngx/enhanced_stock_guard.ps1')
$root=Join-Path ([IO.Path]::GetTempPath()) ('fc4-stock-fixture-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
function Must-Refuse([scriptblock]$Action) {
    $failed=$false
    try { & $Action } catch { $failed=$true }
    if (-not $failed) { throw 'Expected stock guard refusal.' }
}
try {
    $fat=Join-Path $root 'patch_hd.fat'
    $dat=Join-Path $root 'patch_hd.dat'
    [IO.File]::WriteAllBytes($fat,[byte[]]@(1,2,3))
    [IO.File]::WriteAllBytes($dat,[byte[]]@(4,5,6))
    $pins=@{fat=(Get-FileHash $fat).Hash.ToLowerInvariant();dat=(Get-FileHash $dat).Hash.ToLowerInvariant()}
    Assert-FC4EnhancedStockPair $root $pins
    [IO.File]::WriteAllBytes($dat,[byte[]]@(4,5,7))
    Must-Refuse { Assert-FC4EnhancedStockPair $root $pins }
    Remove-Item -LiteralPath $dat
    Must-Refuse { Assert-FC4EnhancedStockPair $root $pins }
    Must-Refuse { Assert-FC4EnhancedStockPair $root @{fat=$pins.fat} }
    Write-Host 'Enhanced stock archive guard fixture passed'
} finally { Remove-Item -LiteralPath $root -Recurse -Force }
