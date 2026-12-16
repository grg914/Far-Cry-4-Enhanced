# Private compilation only. No game installation, launch, SDK download or upload.
[CmdletBinding()]
param(
    [string]$NgxSdkRoot,
    [string]$MinHookRoot,
    [string]$StreamlineRoot,
    [switch]$ConfirmPrivateLicense,
    # Kept for older command lines: the direct route is the only build.
    [switch]$DirectDlaa,
    [switch]$HybridExperiment,
    [string]$NeuralRuntimeDir
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $ConfirmPrivateLicense) { throw 'Review the NVIDIA/DLSS license and confirm authorized private use with -ConfirmPrivateLicense.' }
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Native Windows x64 PowerShell required.' }
Get-Command git,python -ErrorAction Stop | Out-Null
$cmakeExe = $null
$cmakeCommand = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmakeCommand -and $cmakeCommand.CommandType -eq 'Application') { $cmakeExe = $cmakeCommand.Source }
if (-not $cmakeExe) {
    $programFilesX86 = ${env:ProgramFiles(x86)}
    if ($programFilesX86) {
        $vswhere = Join-Path $programFilesX86 'Microsoft Visual Studio\Installer\vswhere.exe'
        if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
            $vsInstall = & $vswhere -latest -products '*' -property installationPath
            if ($LASTEXITCODE -eq 0 -and $vsInstall) {
                $candidate = Join-Path ($vsInstall | Select-Object -First 1) 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
                if (Test-Path -LiteralPath $candidate -PathType Leaf) { $cmakeExe = $candidate }
            }
        }
    }
}
if (-not $cmakeExe -and $env:ProgramFiles) {
    $fallbackCMake = Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe'
    if (Test-Path -LiteralPath $fallbackCMake -PathType Leaf) { $cmakeExe = $fallbackCMake }
}
if (-not $cmakeExe) { throw 'CMake not found on PATH or in Visual Studio. Install the CMake component or provide it on PATH.' }
$env:PATH = "$(Split-Path -Parent $cmakeExe);$env:PATH"
function Invoke-Checked {
    param([string]$Exe, [string[]]$ArgList)
    & $Exe @ArgList
    if ($LASTEXITCODE -ne 0) { throw "$Exe failed ($LASTEXITCODE)." }
}
Invoke-Checked $cmakeExe @('--version') | Out-Host
function Read-Git {
    param([string]$Dir, [string[]]$ArgList)
    $result = & git -C $Dir @ArgList
    if ($LASTEXITCODE -ne 0) { throw "Git failed in $Dir." }
    return ($result -join [Environment]::NewLine)
}
function Ordinary-Directory {
    param([string]$Path)
    $item = Get-Item -LiteralPath $Path
    if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Expected ordinary directory: $Path" }
    return $item.FullName
}
function Ensure-Directory {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { New-Item -ItemType Directory -Path $Path | Out-Null }
    return (Ordinary-Directory $Path)
}
# Keep only the new build and the one before it (its trial logs stay for comparison).
# Older build-* folders of this work folder go to the Recycle Bin.
function Remove-OldBuilds {
    param([string]$Root, [string]$Keep)
    $old = @(Get-ChildItem -LiteralPath $Root -Directory -Filter 'build-*' |
        Where-Object { $_.FullName -ne $Keep -and -not ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) } |
        Sort-Object LastWriteTime -Descending | Select-Object -Skip 1)
    if (-not $old.Count) { return }
    Add-Type -AssemblyName Microsoft.VisualBasic
    foreach ($dir in $old) {
        try {
            [Microsoft.VisualBasic.FileIO.FileSystem]::DeleteDirectory($dir.FullName, 'OnlyErrorDialogs', 'SendToRecycleBin')
            Write-Host "Old build moved to the Recycle Bin: $($dir.Name)"
        } catch { Write-Warning "Old build kept (in use?): $($dir.FullName)" }
    }
}
function Check-Checkout {
    param([string]$Dir, [string]$Pin)
    if ((Read-Git $Dir @('rev-parse','HEAD')) -ne $Pin) { throw "Unexpected dependency revision: $Dir" }
    if (Read-Git $Dir @('status','--porcelain','--untracked-files=all')) { throw "Dependency checkout has modifications: $Dir" }
}
function Pinned-PublicSource {
    param([string]$Dir, [string]$Url, [string]$Pin, [switch]$HeadersOnly)
    if (-not (Test-Path -LiteralPath $Dir)) {
        New-Item -ItemType Directory -Path $Dir | Out-Null
        Invoke-Checked git @('init',$Dir) | Out-Host
        Invoke-Checked git @('-C',$Dir,'remote','add','origin',$Url) | Out-Host
        if ($HeadersOnly) {
            Invoke-Checked git @('-C',$Dir,'sparse-checkout','init','--cone') | Out-Host
            Invoke-Checked git @('-C',$Dir,'sparse-checkout','set','include') | Out-Host
            Invoke-Checked git @('-C',$Dir,'fetch','--depth','1','--filter=blob:none','origin',$Pin) | Out-Host
        } else {
            Invoke-Checked git @('-C',$Dir,'fetch','--depth','1','origin',$Pin) | Out-Host
        }
        Invoke-Checked git @('-C',$Dir,'checkout','--detach','FETCH_HEAD') | Out-Host
    }
    $Dir = Ordinary-Directory $Dir
    Check-Checkout $Dir $Pin
    return $Dir
}
$repo = Ordinary-Directory (Join-Path $PSScriptRoot '..')
$commit = Read-Git $repo @('rev-parse','HEAD')
if (Read-Git $repo @('status','--porcelain','--untracked-files=no')) { throw 'Tracked repository modifications: use a clean checkout.' }
# Fail before SDK compilation or receipt generation on a private-trial regression.
Invoke-Checked python @('-m','unittest','discover','-s',(Join-Path $repo 'audit'),'-p','test_private_ngx_trial.py') | Out-Host
# Single work folder %LOCALAPPDATA%\FarCry4Enhanced (see fc4_paths.ps1).
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')
. (Join-Path $PSScriptRoot 'neural_runtime_pairs.ps1')
$explicitRuntimeSource=[bool]$NeuralRuntimeDir
if (-not $NeuralRuntimeDir) { $NeuralRuntimeDir=Get-FC4DefaultNeuralRuntimeDir }
$NgxSdkRoot = Resolve-FC4NgxSdkRoot $NgxSdkRoot
if (-not $NgxSdkRoot) { throw 'Specify -NgxSdkRoot pointing to your existing authorized pinned SDK checkout.' }
$NgxSdkRoot = Ordinary-Directory $NgxSdkRoot
# Standalone CMake checks all eight actual SDK blob hashes. No SDK fetch.
$work = Ensure-Directory (Get-FC4WorkRoot)
$deps = Ensure-Directory (Join-Path $work 'dependencies')
$builds = Ensure-Directory (Join-Path $work 'builds')
$minPin = 'c3fcafdc10146beb5919319d0683e44e3c30d537'
$slPin = '625db07d4bca5abc67d781c42af7e7fb0761f1b6'
if ($MinHookRoot) {
    $MinHookRoot = Ordinary-Directory $MinHookRoot
    Check-Checkout $MinHookRoot $minPin
} else {
    $MinHookRoot = Pinned-PublicSource (Join-Path $deps 'minhook') 'https://github.com/TsudaKageyu/minhook.git' $minPin
}
if ($StreamlineRoot) {
    $StreamlineRoot = Ordinary-Directory $StreamlineRoot
    Check-Checkout $StreamlineRoot $slPin
} else {
    $StreamlineRoot = Pinned-PublicSource (Join-Path $deps 'streamline') 'https://github.com/NVIDIA-RTX/Streamline.git' $slPin -HeadersOnly
}
$build = Join-Path $builds ('build-' + $commit.Substring(0,12) + '-' + [Guid]::NewGuid().ToString('N'))
if (Test-Path -LiteralPath $build) { throw 'Build directory already exists.' }
$hybridOption = if ($HybridExperiment) { 'ON' } else { 'OFF' }
Invoke-Checked $cmakeExe @('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
    '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON','-DFC4_NGX_FRAME_BACKEND=ON','-DFC4_DIRECT_DLAA=ON',
    "-DFC4_NGX_HYBRID_PRE_CANDIDATE=$hybridOption","-DFC4_DIRECT_HYBRID_EXPERIMENT=$hybridOption",
    "-DFC4_NGX_SDK_ROOT=$NgxSdkRoot","-DMINHOOK_SOURCE_DIR=$MinHookRoot",
    "-DSTREAMLINE_INCLUDE_DIR=$(Join-Path $StreamlineRoot 'include')")
# Builds the proxy, then runs the portable and WARP regressions; a failure stops here.
if ($HybridExperiment) {
    Invoke-Checked $cmakeExe @('--build',$build,'--config','Release','--target','FC4HybridProxyChecks','--parallel','4')
} else {
    Invoke-Checked $cmakeExe @('--build',$build,'--config','Release','--target','FC4DirectDlaaChecks','--parallel','4')
}
if ((Read-Git $repo @('rev-parse','HEAD')) -ne $commit -or (Read-Git $repo @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during private build; do not install.' }
$direct = Get-Item -LiteralPath (Join-Path $build 'direct-proxy\Release\d3d11.dll')
if ($direct.PSIsContainer -or ($direct.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $direct.Length -le 0) { throw 'Invalid output: d3d11.dll' }
# Same SDK runtime directory as Claude's original launcher.
# The pinned SR blob stays intact; add only the owner's extra DLLs.
$runtimeInventory=@()
$runtimeDirectory=Join-Path $NgxSdkRoot 'lib\Windows_x86_64\rel'
if ($NeuralRuntimeDir -and (Test-Path -LiteralPath $NeuralRuntimeDir)) {
    if (Get-Process -Name FarCry4 -ErrorAction SilentlyContinue) { throw 'Close Far Cry 4 before copying runtime DLLs.' }
    if ((Read-Git $NgxSdkRoot @('hash-object','--no-filters',(Join-Path $runtimeDirectory 'nvngx_dlss.dll'))) -ne '23c4672e4a31ef303e8f98ff4f0d146bd1718ccf') { throw 'SDK SR blob changed after build.' }
    $runtimeInventory=@(Copy-FC4LocalRuntimeInventory $NeuralRuntimeDir $runtimeDirectory)
    Write-Host "Local runtime copies: $runtimeDirectory"
} elseif ($explicitRuntimeSource) { throw 'Explicit -NeuralRuntimeDir not found.' }
else { Write-Warning 'Default local neural runtime source absent; legacy SR build only, no copied extras.' }
$directReceipt = [ordered]@{ schema=1; scope='private compilation only'; route='direct-dlaa'; source_commit=$commit; hybrid_experiment=[bool]$HybridExperiment;
    minhook_commit=$minPin; streamline_headers_commit=$slPin; configuration='Release x64';
    files=@([ordered]@{ name='d3d11.dll'; bytes=$direct.Length; sha256=(Get-FileHash -LiteralPath $direct.FullName -Algorithm SHA256).Hash.ToLowerInvariant() });
    compiled=$true; game_verified=$false; deployable=$false; checks=@('direct_dlaa_core_test','warp_direct_dlaa_test','warp_direct_dlaa_test native','enhanced_menu_test','neural_rendering_menu_test','native_warp_dx12_present and native_warp_directcomposition (CTest, optional API preflight may skip)','warp_subres_color_test') }
$directReceipt['local_runtime_inventory']=$runtimeInventory
$directReceipt['local_runtime_directory']=$(if ($runtimeInventory.Count) { $runtimeDirectory } else { $null })
$directReceipt['local_runtime_execution_qualified']=$false
if ($HybridExperiment) { $directReceipt.checks += @('hybrid_launch_policy_test','hybrid_guide_policy_test','warp_hybrid_guides_test','native_warp_hybrid_backend_inputs (CTest; unsupported preflight may skip)') }
$directReceipt | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $build 'private-build-receipt.json') -Encoding UTF8
Remove-OldBuilds $builds $build
Write-Host "PRIVATE DIRECT DLAA BUILD SUCCEEDED: $($direct.FullName)"
Write-Host "Receipt: $(Join-Path $build 'private-build-receipt.json')"
Write-Host 'No game installed or launched. Do not distribute these private binaries.'
