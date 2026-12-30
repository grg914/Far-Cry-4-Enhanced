# CI test of the .NET 10 installer (installer/), Windows only. Publishes the
# setup with a FAKE payload (random d3d11.dll and nvngx_dlss.dll pinned in
# build.json), then installs into a fake game folder in quiet mode, reinstalls
# over it, checks the refusal of a foreign d3d11.dll, uninstalls, and renders
# the pages to PNG (installer-screens\) for review. No NVIDIA or game file.
param([string]$Screens = (Join-Path $PWD 'installer-screens'))
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$root = Join-Path ([IO.Path]::GetTempPath()) ('fc4e-installer-test-' + [Guid]::NewGuid().ToString('N'))
$payload = Join-Path $root 'payload'; $game = Join-Path $root 'Far Cry 4'; $bin = Join-Path $game 'bin'; $nv = Join-Path $root 'nvidia\deep\er'
New-Item -ItemType Directory -Path $payload, $bin, $nv, (Join-Path $game 'data_win32') -Force | Out-Null
function Fail([string]$m) { throw "TEST INSTALLATEUR : $m" }
function Sha([string]$p) { (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash.ToLowerInvariant() }
function RandomFile([string]$p, [int]$n) { $b = New-Object byte[] $n; [Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($b); [IO.File]::WriteAllBytes($p, $b) }

RandomFile (Join-Path $payload 'd3d11.dll') 4096
RandomFile (Join-Path $nv 'nvngx_dlss.dll') 8192
RandomFile (Join-Path $nv 'nvngx_latewarp.dll') 100      # wrong size: must be reported, not copied
RandomFile (Join-Path $bin 'FarCry4.exe') 64
@{ commit = '0123456789abcdef0123456789abcdef01234567'; hybrid = $true; d3d11_sha256 = (Sha (Join-Path $payload 'd3d11.dll'))
   sr_sha256 = (Sha (Join-Path $nv 'nvngx_dlss.dll')); sr_bytes = 8192; built_utc = 'test' } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $payload 'build.json') -Encoding UTF8

$out = Join-Path $root 'publish'
dotnet publish (Join-Path $repo 'installer\FC4Enhanced.Setup.csproj') -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true `
    -p:IncludeNativeLibrariesForSelfExtract=true -p:EnableCompressionInSingleFile=true "-p:PayloadDir=$payload" -o $out -nologo
if ($LASTEXITCODE -ne 0) { Fail 'dotnet publish' }
$exe = Join-Path $out 'FarCry4Enhanced-Setup.exe'
Write-Host ("setup {0:N1} Mo" -f ((Get-Item $exe).Length / 1MB))

function Run([string[]]$ArgList, [int]$Expect = 0, [string]$ExpectedReportPattern = '') {
    $report = Join-Path $root ('report-' + [Guid]::NewGuid().ToString('N') + '.txt')
    $p = Start-Process -FilePath $exe -ArgumentList ($ArgList + @('--report', "`"$report`"")) -Wait -PassThru
    if (Test-Path $report) { Get-Content $report | ForEach-Object { Write-Host "  | $_" } }
    if ($ExpectedReportPattern -and (-not (Test-Path $report) -or -not (Select-String -LiteralPath $report -Pattern $ExpectedReportPattern -Quiet))) { Fail "rapport attendu absent : $ExpectedReportPattern" }
    if ($p.ExitCode -ne $Expect) { Fail "exit $($p.ExitCode) (attendu $Expect) pour $($ArgList -join ' ')" }
}
$work = Join-Path $env:LOCALAPPDATA 'FarCry4Enhanced'
$guid = [Guid]::NewGuid().ToString()
$config = Join-Path $root 'options.json'
@{ GameBin = $game; NvidiaDir = (Join-Path $root 'nvidia'); ProjectGuid = $guid; FrameGeneration = $true; NeuralRendering = $true; Reflex2 = $true
   HdTextures = $false; GoldenLighting = $false; MethodEnhanced = $false; MethodMoteur = $true; MethodHybride = $true; DiagnosticLog = $true } |
    ConvertTo-Json | Set-Content -LiteralPath $config -Encoding UTF8

Write-Host '--- install'
Run @('--install', '--quiet', '--config', "`"$config`"") -ExpectedReportPattern 'check Warning .*version non qualifi|check Warning .*Unqualified game build'
foreach ($f in 'd3d11.dll', 'fc4-direct-dlaa.env', 'd3d11.dll.fc4-direct-dlaa.sha256') { if (-not (Test-Path (Join-Path $bin $f))) { Fail "$f absent du jeu" } }
if ((Sha (Join-Path $bin 'd3d11.dll')) -ne (Sha (Join-Path $payload 'd3d11.dll'))) { Fail 'd3d11.dll differe du payload' }
$envLines = Get-Content (Join-Path $bin 'fc4-direct-dlaa.env')
foreach ($line in @('FC4_DIRECT_DLAA=1', "FC4_ENHANCED_NGX_PROJECT_GUID=$guid", "FC4_ENHANCED_NGX_RUNTIME=$work\app\runtime", 'FC4_DIRECT_HYBRID=menu', 'FC4_DIRECT_HYBRID_CONSENT=1', "FC4_DIRECT_DLAA_LOG=$work\logs\fc4-enhanced.log")) {
    if ($envLines -notcontains $line) { Fail "ligne env absente : $line" }
}
if ($envLines -match '^FC4_DIRECT_FRAMEGEN_DIR=') { Fail 'frame gen active sans fichiers Streamline signes' }
$receipt = Get-Content (Join-Path $bin 'd3d11.dll.fc4-direct-dlaa.sha256')
if ($receipt[0] -ne (Sha (Join-Path $bin 'd3d11.dll')) -or $receipt[1] -ne (Sha (Join-Path $bin 'fc4-direct-dlaa.env'))) { Fail 'recu incoherent' }
if ((Sha "$work\app\runtime\nvngx_dlss.dll") -ne (Sha (Join-Path $nv 'nvngx_dlss.dll'))) { Fail 'SR non copie' }
if (Test-Path "$work\app\runtime\nvngx_latewarp.dll") { Fail 'latewarp inexacte copiee' }
if (-not (Test-Path "$work\app\runtime-nr\nvngx_dlss.dll")) { Fail 'runtime hybride absent' }
$ini = Get-Content "$work\fc4-enhanced-menu.ini"
foreach ($line in 'dlss_route=1', 'frame_gen=0', 'latewarp_enhanced=0') { if ($ini -notcontains $line) { Fail "menu : $line absent" } }
if (-not (Test-Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\FarCry4Enhanced')) { Fail 'entree Applications absente' }
if (-not (Test-Path "$work\app\install.json")) { Fail 'manifeste absent' }

# The trial launcher's rollback reads the same receipt.
. (Join-Path $repo 'private-ngx\proxy_files.ps1')
Write-Host '--- reinstall (mise a jour)'
Run @('--install', '--quiet', '--config', "`"$config`"")

Write-Host '--- uninstall'
Run @('--uninstall', '--quiet', '--purge')
foreach ($f in 'd3d11.dll', 'fc4-direct-dlaa.env', 'd3d11.dll.fc4-direct-dlaa.sha256') { if (Test-Path (Join-Path $bin $f)) { Fail "$f reste dans le jeu" } }
if (Test-Path "$work\app\runtime") { Fail 'runtime reste' }
if (Test-Path "$work\fc4-enhanced-menu.ini") { Fail 'ini reste apres --purge' }
if (Test-Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\FarCry4Enhanced') { Fail 'entree Applications reste' }
if (Test-Path "$work\app\FarCry4Enhanced-Setup.exe") { Fail 'copie du desinstallateur reste' }

Write-Host '--- refus d''un autre d3d11.dll'
RandomFile (Join-Path $bin 'd3d11.dll') 2048
Run @('--install', '--quiet', '--config', "`"$config`"") 1
if (-not (Test-Path (Join-Path $bin 'd3d11.dll'))) { Fail 'd3d11.dll etranger supprime' }
if (Remove-FC4ProxyFiles $bin) { Fail 'le rollback du lanceur aurait retire un fichier etranger' }
Remove-Item (Join-Path $bin 'd3d11.dll')

Write-Host '--- captures'
Run @('--screenshots', "`"$Screens`"")
$shots = @(Get-ChildItem -LiteralPath $Screens -Filter '*.png')
if ($shots.Count -ne 16) { Fail "captures : $($shots.Count) au lieu de 16 (8 FR + 8 EN)" }
Remove-Item -LiteralPath $root -Recurse -Force -ErrorAction SilentlyContinue
Write-Host 'TEST INSTALLATEUR OK'
