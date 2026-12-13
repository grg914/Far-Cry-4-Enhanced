# Read-only reference inventory of an owner-installed Metro Redux game.
# No injection, process-memory reads, execution of game binaries, or SDK import.
[CmdletBinding()]
param(
    [Parameter(Mandatory=$true)][string]$GameDir,
    [string]$Output = (Join-Path ([Environment]::GetFolderPath('Desktop')) 'Metro-NR-Inventory.json'),
    [int]$GameProcessId = 0
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT') { throw 'Windows required.' }
$root = Get-Item -LiteralPath $GameDir
if (-not $root.PSIsContainer -or ($root.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Select the ordinary Metro Redux installation directory.'
}
$prefix = $root.FullName.TrimEnd('\') + '\'
$match = '^(metro.*\.exe|nvngx.*\.dll|sl\..*\.dll|streamline.*\.dll|d3d11\.dll|d3d12.*\.dll|dxgi\.dll|dxcompiler\.dll|dxil\.dll|nvapi64\.dll)$'
$pending = New-Object 'System.Collections.Generic.Queue[System.IO.DirectoryInfo]'
$pending.Enqueue($root)
$rows = @()
$dirs = 0
$errors = 0
while ($pending.Count -gt 0) {
    if (++$dirs -gt 2048) { throw 'Directory limit exceeded; select a narrower game directory.' }
    $dir = $pending.Dequeue()
    try { $items = @(Get-ChildItem -LiteralPath $dir.FullName -Force -ErrorAction Stop) }
    catch { ++$errors; continue }
    foreach ($item in $items) {
        if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) { continue }
        if ($item.PSIsContainer) { $pending.Enqueue($item); continue }
        if ($item.Name -notmatch $match) { continue }
        if ($rows.Count -ge 128) { throw 'File limit exceeded; select a narrower game directory.' }
        $sig = Get-AuthenticodeSignature -LiteralPath $item.FullName
        $v = $item.VersionInfo
        $rows += [ordered]@{
            file = $item.FullName.Substring($prefix.Length)
            bytes = $item.Length
            sha256 = (Get-FileHash -LiteralPath $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
            file_version = $v.FileVersion
            product_version = $v.ProductVersion
            signature = [string]$sig.Status
            signer = $(if ($sig.SignerCertificate) { $sig.SignerCertificate.Subject } else { $null })
        }
    }
}
$modules = @()
$moduleStatus = 'not_requested'
if ($GameProcessId -gt 0) {
    try {
        $p = Get-Process -Id $GameProcessId -ErrorAction Stop
        $exe = $p.MainModule.FileName
        if (-not $exe.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase) -or
            [IO.Path]::GetFileName($exe) -notmatch '^metro.*\.exe$') {
            throw 'Selected process does not belong to this Metro installation.'
        }
        $modules = @($p.Modules | Where-Object { $_.ModuleName -match $match } | ForEach-Object {
            [ordered]@{
                name = $_.ModuleName
                file_version = $_.FileVersionInfo.FileVersion
                from_game_directory = $_.FileName.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)
            }
        })
        $moduleStatus = 'observed'
    } catch { $moduleStatus = 'unavailable_or_wrong_process' }
}
# Optional static import/export inspection using an already available trusted
# Visual Studio dumpbin. Filter output to relevant API names only; never ship
# executable bytes, raw disassembly, absolute paths or license data.
$imports = @()
$exports = @()
$dumpStatus = 'dumpbin_not_on_path'
$dumpbin = Get-Command dumpbin.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
if ($dumpbin) {
    $dumpStatus = 'attempted'
    foreach ($row in $rows) {
        $path = Join-Path $root.FullName $row.file
        if ($row.file -match '(?i)(metro[^\\]*\.exe|nvngx[^\\]*\.dll|sl\.[^\\]*\.dll)
            $lines = @(& $dumpbin.Source /nologo /imports $path 2>$null)
            $imports += [ordered]@{ file = $row.file; exit_code = $LASTEXITCODE;
                modules = @($lines | Where-Object { $_ -match '(?i)^\s+[A-Za-z0-9_.-]+\.dll\s*$' } | ForEach-Object { $_.Trim() } | Sort-Object -Unique);
                matches = @($lines | Where-Object { $_ -match '(?i)(D3D11|D3D12|DXGI|NVSDK_NGX|nvngx|slInit|slEvaluateFeature|slSetTag|GetProcAddress|LoadLibrary)' } | ForEach-Object { $_.Trim() } | Select-Object -First 200) }
        }
        if ($row.file -match '(?i)nvngx[^\\]*\.dll$') {
            $lines = @(& $dumpbin.Source /nologo /exports $path 2>$null)
            $exports += [ordered]@{ file = $row.file; exit_code = $LASTEXITCODE;
                matches = @($lines | Where-Object { $_ -match '(?i)(D3D11|D3D12|NVSDK_NGX|Neural|Uplift)' } | ForEach-Object { $_.Trim() } | Select-Object -First 200) }
        }
    }
}
$report = [ordered]@{
    schema = 2; purpose = 'Metro Redux NR reference, read-only'
    files = $rows; directory_errors = $errors
    loaded_modules_status = $moduleStatus; loaded_modules = $modules
    static_pe_status = $dumpStatus; static_imports = $imports; static_exports = $exports
    limitation = 'Files, imports and loaded modules do not establish which API evaluates NR or its ABI. Dynamically resolved symbols may be absent.'
}
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Output -Encoding UTF8
Write-Host "Inventory written: $Output"
) {
            $lines = @(& $dumpbin.Source /nologo /imports $path 2>$null)
            $imports += [ordered]@{ file = $row.file; exit_code = $LASTEXITCODE;
                matches = @($lines | Where-Object { $_ -match '(?i)(D3D11|D3D12|DXGI|NVSDK_NGX|nvngx|slInit|slEvaluateFeature|slSetTag|GetProcAddress|LoadLibrary)' } | ForEach-Object { $_.Trim() } | Select-Object -First 200) }
        }
        if ($row.file -match '(?i)nvngx[^\\]*\.dll$') {
            $lines = @(& $dumpbin.Source /nologo /exports $path 2>$null)
            $exports += [ordered]@{ file = $row.file; exit_code = $LASTEXITCODE;
                matches = @($lines | Where-Object { $_ -match '(?i)(D3D11|D3D12|NVSDK_NGX|Neural|Uplift)' } | ForEach-Object { $_.Trim() } | Select-Object -First 200) }
        }
    }
}
$report = [ordered]@{
    schema = 1; purpose = 'Metro Redux NR reference, read-only'
    files = $rows; directory_errors = $errors
    loaded_modules_status = $moduleStatus; loaded_modules = $modules
    static_pe_status = $dumpStatus; static_imports = $imports; static_exports = $exports
    limitation = 'Files, imports and loaded modules do not establish which API evaluates NR or its ABI. Dynamically resolved symbols may be absent.'
}
$report | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $Output -Encoding UTF8
Write-Host "Inventory written: $Output"
