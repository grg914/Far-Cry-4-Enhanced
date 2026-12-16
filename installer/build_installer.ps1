# Builds FarCry4Enhanced-Setup-<commit>.exe on the owner's PC (.NET 10, one
# self-contained file). The private d3d11.dll is compiled here with the local
# NVIDIA SDK (build_private_proxy.ps1 -DirectDlaa -HybridExperiment) and
# embedded; no NVIDIA DLL and no third-party mod file goes into the exe (the
# setup copies them from the player's own folders). Output:
# %LOCALAPPDATA%\FarCry4Enhanced\installer\ (the two newest setups are kept).
[CmdletBinding()]
param(
    [switch]$ConfirmPrivateLicense,   # same confirmation as build_private_proxy.ps1
    [string]$Build,                   # private build folder; default: latest hybrid build of HEAD (built if missing)
    [string]$Output
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'PowerShell Windows x64 requis.' }
if (-not $ConfirmPrivateLicense) { throw 'Confirmer l''usage prive du SDK NVIDIA avec -ConfirmPrivateLicense.' }

$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
. (Join-Path $repo 'private-ngx\fc4_paths.ps1')
$work = Get-FC4WorkRoot
if (-not $Output) { $Output = Join-Path $work 'installer' }

# ---------------------------------------------------------------- .NET 10 SDK
$dotnet = (Get-Command dotnet -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty Source)
if (-not $dotnet -and $env:ProgramFiles) { $p = Join-Path $env:ProgramFiles 'dotnet\dotnet.exe'; if (Test-Path -LiteralPath $p) { $dotnet = $p } }
if (-not $dotnet -or -not (& $dotnet --list-sdks | Where-Object { $_ -match '^10\.' })) {
    throw 'SDK .NET 10 introuvable. Installer : winget install --id Microsoft.DotNet.SDK.10 -e   puis relancer.'
}

# ---------------------------------------------------------------- private d3d11.dll
$commit = (& git -C $repo rev-parse HEAD).Trim()
if ($LASTEXITCODE -ne 0) { throw 'git rev-parse a echoue.' }
function Find-HybridBuild {
    $dirs = @(Get-ChildItem -LiteralPath (Join-Path $work 'builds') -Directory -Filter ('build-' + $commit.Substring(0,12) + '-*') -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending)
    foreach ($d in $dirs) {
        $rc = Join-Path $d.FullName 'private-build-receipt.json'
        if (-not (Test-Path -LiteralPath $rc)) { continue }
        $r = Get-Content -LiteralPath $rc -Raw | ConvertFrom-Json
        if (($r.PSObject.Properties.Name -contains 'hybrid_experiment') -and $r.hybrid_experiment -eq $true -and $r.route -eq 'direct-dlaa') { return $d.FullName }
    }
    return $null
}
if (-not $Build) {
    $Build = Find-HybridBuild
    if (-not $Build) {
        & (Join-Path $repo 'private-ngx\build_private_proxy.ps1') -DirectDlaa -HybridExperiment -ConfirmPrivateLicense
        if (-not $?) { throw 'Build privee du proxy echouee.' }
        $Build = Find-HybridBuild
        if (-not $Build) { throw 'Build privee introuvable apres compilation.' }
    }
}
$receipt = Get-Content -LiteralPath (Join-Path $Build 'private-build-receipt.json') -Raw | ConvertFrom-Json
if ($receipt.route -ne 'direct-dlaa' -or $receipt.source_commit -ne $commit) { throw 'Recu de build incompatible avec le commit courant.' }
$dll = Join-Path $Build 'direct-proxy\Release\d3d11.dll'
$dllHash = (Get-FileHash -LiteralPath $dll -Algorithm SHA256).Hash.ToLowerInvariant()
if ($dllHash -ne $receipt.files[0].sha256) { throw 'd3d11.dll ne correspond pas au recu de build.' }

# The exact nvngx_dlss.dll the proxy was compiled against (it refuses any other).
$cache = Get-Content -LiteralPath (Join-Path $Build 'CMakeCache.txt') | Where-Object { $_ -match '^FC4_NGX_SDK_ROOT:PATH=' } | Select-Object -First 1
$sdk = if ($cache) { $cache.Substring('FC4_NGX_SDK_ROOT:PATH='.Length) } else { $null }
if (-not (Test-FC4NgxSdkRoot $sdk)) { $sdk = Resolve-FC4NgxSdkRoot $null }
if (-not $sdk) { throw 'SDK NGX introuvable : relancer build_private_proxy.ps1.' }
$sr = Get-Item -LiteralPath (Join-Path $sdk 'lib\Windows_x86_64\rel\nvngx_dlss.dll')
$srHash = (Get-FileHash -LiteralPath $sr.FullName -Algorithm SHA256).Hash.ToLowerInvariant()

# ---------------------------------------------------------------- publish
$stage = Join-Path ([IO.Path]::GetTempPath()) ('fc4e-setup-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path (Join-Path $stage 'payload') -Force | Out-Null
try {
    Copy-Item -LiteralPath $dll -Destination (Join-Path $stage 'payload\d3d11.dll')
    $info = [ordered]@{ commit = $commit; hybrid = $true; d3d11_sha256 = $dllHash; sr_sha256 = $srHash; sr_bytes = $sr.Length; built_utc = [DateTime]::UtcNow.ToString('o'); repo = $repo }
    $info | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $stage 'payload\build.json') -Encoding UTF8
    $publish = Join-Path $stage 'publish'
    & $dotnet publish (Join-Path $PSScriptRoot 'FC4Enhanced.Setup.csproj') -c Release -r win-x64 --self-contained true `
        -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true `
        "-p:PayloadDir=$(Join-Path $stage 'payload')" -o $publish -nologo
    if ($LASTEXITCODE -ne 0) { throw 'dotnet publish a echoue.' }
    New-Item -ItemType Directory -Path $Output -Force | Out-Null
    $exe = Join-Path $Output ('FarCry4Enhanced-Setup-' + $commit.Substring(0,7) + '.exe')
    Copy-Item -LiteralPath (Join-Path $publish 'FarCry4Enhanced-Setup.exe') -Destination $exe -Force
} finally { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }

Get-ChildItem -LiteralPath $Output -Filter 'FarCry4Enhanced-Setup-*.exe' | Sort-Object LastWriteTime -Descending | Select-Object -Skip 2 |
    ForEach-Object { Remove-Item -LiteralPath $_.FullName -Force }
$item = Get-Item -LiteralPath $exe
Write-Host ("INSTALLATEUR PRET : {0} ({1:N0} Mo, SHA256 {2})" -f $item.FullName, ($item.Length / 1MB), (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash)
Write-Host 'Usage prive : il contient votre d3d11.dll compile avec le SDK NVIDIA. Ne pas le publier.'
$item.FullName
