# Single owner-operated qualification entry point. No automatic update,
# no game launch unless explicitly requested, no experimental Frame Warp.
[CmdletBinding()]
param(
    [string]$NgxSdkRoot,
    [string]$NeuralRuntimeDir,
    [string]$StreamlineRoot,
    [string]$MinHookRoot,
    [string]$GameBin='C:\Game\Far Cry 4\bin',
    [ValidateSet('DLAA','Qualite','Equilibre','Performance','UltraPerf')][string]$Mode='Qualite',
    [switch]$CaptureGame,
    [switch]$CaptureOnly,
    [switch]$ConfirmPrivateLicense
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if (-not $ConfirmPrivateLicense) { throw 'Confirm authorized private NVIDIA SDK/runtime use.' }
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Windows x64 PowerShell required.' }
if (Get-Process -Name FarCry4 -ErrorAction SilentlyContinue) { throw 'Close Far Cry 4 first.' }
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')
. (Join-Path $PSScriptRoot 'neural_runtime_pairs.ps1')
$repo=Join-Path $PSScriptRoot '..'
$commit=(& git -C $repo rev-parse HEAD)
if ($LASTEXITCODE -ne 0 -or -not $commit) { throw 'Cannot identify checkout.' }
$commit=$commit.Trim()
$dirty=(& git -C $repo status --porcelain --untracked-files=no)
if ($LASTEXITCODE -ne 0 -or $dirty) { throw 'Use a clean tracked checkout.' }
$sdk=Resolve-FC4NgxSdkRoot $NgxSdkRoot
if (-not $sdk -or -not (Test-FC4NgxSdkRoot $sdk)) { throw 'Existing pinned NGX SDK required.' }
if (-not $NeuralRuntimeDir) { $NeuralRuntimeDir=Get-FC4DefaultNeuralRuntimeDir }
$runtime=Join-Path $sdk 'lib\Windows_x86_64\rel'
$srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
if (-not (Test-FC4PinnedRuntime (Join-Path $runtime 'nvngx_dlss.dll') 58956912 $srHash)) { throw 'SDK SR DLL does not match the reviewed pin.' }
if (-not (Test-Path -LiteralPath $NeuralRuntimeDir -PathType Container)) { throw 'Local neural runtime folder missing.' }
if ($CaptureGame) {
    if ($Mode -ne 'Qualite') { throw 'Hybrid Menu capture requires Qualite.' }
    . (Join-Path $PSScriptRoot 'proxy_files.ps1')
    Assert-FC4ProxyVacant $GameBin
    if (-not (Test-Path -LiteralPath (Join-Path $GameBin 'FarCry4.exe') -PathType Leaf)) { throw 'FarCry4.exe not found.' }
}
# Separate processes retain the original scripts' exit/rollback behavior.
# No project GUID on the command line, in a sidecar or in this wrapper.
$ps=Join-Path $PSHOME 'powershell.exe'
if (-not (Test-Path -LiteralPath $ps -PathType Leaf)) { $ps=(Get-Command powershell.exe -ErrorAction Stop).Source }
function Invoke-Step([string]$Script,[string[]]$ArgsList) {
    $current=(& git -C $repo rev-parse HEAD)
    if ($LASTEXITCODE -ne 0 -or -not $current -or $current.Trim() -ne $commit) { throw 'Checkout changed; stop.' }
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot $Script) @ArgsList
    if ($LASTEXITCODE -ne 0) { throw "$Script failed; preserve the original report. No later stage will run." }
}
$common=@('-NgxSdkRoot',$sdk,'-NeuralRuntimeDir',$NeuralRuntimeDir,'-ConfirmPrivateLicense')
if ($StreamlineRoot) { $common+=@('-StreamlineRoot',$StreamlineRoot) }
if ($CaptureOnly) {
    if (-not $CaptureGame) { throw '-CaptureOnly requires -CaptureGame.' }
    Write-Host '[1/3] RTX qualification skipped by explicit request; no HDR or live warp certification.'
} else {
    Write-Host '[1/3] Four-case private RTX qualification; return the existing ZIP even on failure.'
    Invoke-Step 'run_neural_execution.ps1' ($common+@('-HybridLatewarpCampaign','-HybridLatewarpFp16'))
}
Write-Host '[2/3] Compile the exact hybrid direct proxy and copy runtime inventory to the existing SDK folder.'
$buildArgs=$common+@('-DirectDlaa','-HybridExperiment')
if ($MinHookRoot) { $buildArgs+=@('-MinHookRoot',$MinHookRoot) }
Invoke-Step 'build_private_proxy.ps1' $buildArgs
if ($CaptureGame) {
    Write-Host '[3/3] Capture-only game trial. Frame Warp is NOT enabled.'
    Write-Host 'Use SDR first, with DLSS Quality. Move camera, aim and release, switch weapon, toggle HUD; quit normally.'
    Write-Host 'If desired enable the existing HDR option for a separate observation during the same session; this is not HDR warp.'
    Invoke-Step 'run_direct_dlaa.ps1' @('-GameBin',$GameBin,'-Mode',$Mode,'-Hybrid','Menu','-ConfirmExperimentalHybrid','-CaptureLatewarpInputs','-NeuralRuntimeDir',$NeuralRuntimeDir)
    Write-Host 'Return the direct-dlaa.log from this trial, if created; a cancelled trial is not a validation.'
} else {
    Write-Host '[3/3] Game capture skipped (explicit -CaptureGame required).'
}
Write-Host 'No game Frame Warp capability was enabled or certified by this procedure.'
