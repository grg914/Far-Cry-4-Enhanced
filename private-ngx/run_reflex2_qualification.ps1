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
    # Collect only the remaining evidence; do not repeat the four old warp probes.
    [switch]$RemainingEvidence,
    [string]$DataDir,
    [string]$ReticuleMovie,
    [switch]$ConfirmPrivateLicense
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
if ($RemainingEvidence -and $CaptureOnly) { throw 'Select RemainingEvidence or CaptureOnly, not both.' }
if (($DataDir -or $ReticuleMovie) -and -not $RemainingEvidence) { throw 'Reticule inputs require -RemainingEvidence.' }
if ($DataDir -and $ReticuleMovie) { throw 'Select DataDir or ReticuleMovie, not both.' }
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
    $tracked=(& git -C $repo status --porcelain --untracked-files=no)
    if ($LASTEXITCODE -ne 0 -or $tracked) { throw 'Tracked checkout changed; stop.' }
    & $ps -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot $Script) @ArgsList
    if ($LASTEXITCODE -ne 0) { throw "$Script failed; preserve the original report. No later stage will run." }
}
$common=@('-NgxSdkRoot',$sdk,'-NeuralRuntimeDir',$NeuralRuntimeDir,'-ConfirmPrivateLicense')
if ($StreamlineRoot) { $common+=@('-StreamlineRoot',$StreamlineRoot) }
if ($RemainingEvidence) {
    # This independent read-only inventory is useful even if the private
    # RTX campaign subsequently fails. No archive changes, no asset export.
    $desktop=[Environment]::GetFolderPath([Environment+SpecialFolder]::DesktopDirectory)
    if (-not $desktop) { $desktop=Get-FC4WorkRoot }
    $inventoryFile=Join-Path $desktop ('FC4-Reticule-'+$commit.Substring(0,12)+'-'+[Guid]::NewGuid().ToString('N').Substring(0,8)+'.json')
    try {
        if (-not $ReticuleMovie -and -not $DataDir) { $DataDir=Join-Path (Split-Path -Parent $GameBin) 'data_win32' }
        $python=(Get-Command python -CommandType Application -ErrorAction Stop).Source
        $inputArgs=if ($ReticuleMovie) { @('--movie',$ReticuleMovie) } else { @('--data-dir',$DataDir) }
        $json=(& $python (Join-Path $repo 'audit\reticule_preview.py') @inputArgs --inventory)
        if ($LASTEXITCODE -ne 0 -or -not $json) { throw 'FEU inventory incomplete; use a privately unpacked h_reticule.feu if LZO is unavailable.' }
        $body=$json -join [Environment]::NewLine
        $parsed=$body | ConvertFrom-Json
        if (-not $parsed -or -not @($parsed.PSObject.Properties).Count) { throw 'Empty FEU inventory.' }
        if (Test-Path -LiteralPath $inventoryFile) { throw 'Inventory output already exists.' }
        [IO.File]::WriteAllText($inventoryFile,$body,[Text.UTF8Encoding]::new($false))
        Write-Host "Reticule inventory: $inventoryFile"
    } catch {
        Write-Warning "Reticule inventory unavailable: $($_.Exception.Message)"
        Write-Warning 'Return the error or provide the private unpacked h_reticule.feu instead. No reticule edit installed.'
    }
    Write-Host '[1/3] NR temporal campaign: 4 cases, 12 frames each; no repeat of old Latewarp probes.'
    Invoke-Step 'run_neural_execution.ps1' ($common+@('-NrTemporalCampaign'))
} elseif ($CaptureOnly) {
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
    if ($RemainingEvidence) {
        Write-Host 'Use DLSS Quality, hybrid, NR Pre-SR, existing HDR + DX12 settings; do not wait in menus.'
        Write-Host 'In the world: rotate camera, aim and release, switch weapon, then move past a bright light.'
        Write-Host 'Compare NR intensity 0% and 25% in the same scene; return to 25% with strong highlight protection. Note any flicker.'
        Write-Host 'If practical, toggle the native HUD and then HDR during the session; quit normally. No live warp.'
    } else {
        Write-Host 'Use SDR first, with DLSS Quality. Move camera, aim and release, switch weapon, toggle HUD; quit normally.'
        Write-Host 'If desired enable the existing HDR option for a separate observation during the same session; this is not HDR warp.'
    }
    Invoke-Step 'run_direct_dlaa.ps1' @('-GameBin',$GameBin,'-Mode',$Mode,'-Hybrid','Menu','-ConfirmExperimentalHybrid','-CaptureLatewarpInputs','-NeuralRuntimeDir',$NeuralRuntimeDir)
    Write-Host 'Return the direct-dlaa.log from this trial, if created; a cancelled trial is not a validation.'
} else {
    Write-Host '[3/3] Game capture skipped (explicit -CaptureGame required).'
}
Write-Host 'No game Frame Warp capability was enabled or certified by this procedure.'
