Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
# Parse the owner's trial and build scripts, with messages and source locations.
foreach ($name in @('run_direct_dlaa.ps1','build_private_proxy.ps1','proxy_files.ps1','present_report.ps1','fc4_paths.ps1','neural_runtime_pairs.ps1','clean_local_folders.ps1')) {
    $tokens=$null
    $errors=$null
    $path=Join-Path $PSScriptRoot ('..\private-ngx\'+$name)
    [void][System.Management.Automation.Language.Parser]::ParseFile($path,[ref]$tokens,[ref]$errors)
    if ($errors.Count -ne 0) {
        $detail=@($errors | ForEach-Object { '{0}:{1}:{2}: {3}' -f $name,$_.Extent.StartLineNumber,$_.Extent.StartColumnNumber,$_.Message })
        throw ($detail -join [Environment]::NewLine)
    }
}
Write-Host 'Trial and build scripts parse.'

. (Join-Path $PSScriptRoot '..\private-ngx\present_report.ps1')
$trace=@(
    'tick mode=armed pc_latency_ms=10.0 reflex=2 reflex_applied=1',
    'tick mode=armed pc_latency_ms=14.0 reflex=2 reflex_applied=1',
    'native_marker mode=native pc_latency_ms=8.0 reflex_applied=1 reports=18',
    'native_marker mode=native pc_latency_ms=0.0 reflex_applied=2 reports=0',
    'tick mode=fallback pc_latency_ms=30.0 reflex_applied=2',
    'pacing path=native backend=none mix=0 output=dx12_hdr applied=1 frames=120 fps=90.00 p50_ms=10.000 p95_ms=15.000 p99_ms=16.000 max_ms=22.000',
    'pacing path=native backend=none mix=0 output=dx12_hdr applied=1 frames=120 fps=80.00 p50_ms=11.000 p95_ms=15.000 p99_ms=17.000 max_ms=25.000',
    'pacing path=scaled backend=post mix=25 output=game applied=-1 frames=120 fps=10.00 p50_ms=110.000 p95_ms=15.000 p99_ms=17.000 max_ms=25.000')
# Windows PowerShell 5.1 wraps Out-String at the host width (including
# between a number and its unit). Inspect the original information records.
$messages=@(Write-FC4PresentReport $trace 6>&1 | ForEach-Object { $_.ToString() })
if ($messages.Count -ne 3) {throw 'Expected one pacing and two latency records.'}
$msg=$messages -join [Environment]::NewLine
if ($msg -notmatch 'native / none / NR 0% / dx12_hdr / Reflex On.*80[.,]00 FPS.*P99 17[.,]00' -or
    $msg -notmatch 'armed / Reflex On, n=2.*12[.,]0 ms' -or $msg -notmatch 'native / Reflex On, n=1.*8[.,]0 ms' -or
    $msg -match '90[.,]00 FPS|Boost|scaled') { throw "Presentation grouping regression: $msg" }
Write-Host 'Native, armed, applied Reflex and frame pacing groups passed.'
