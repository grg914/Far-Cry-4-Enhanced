Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\private-ngx\neural_process.ps1')
# Fast child exits exercise the exact former missing-exit-code path.
$exe=(Get-Process -Id $PID).Path
$dir=[IO.Path]::GetTempPath()
foreach ($code in @(0,7,9)) {
    $result=Invoke-FC4NeuralProcess $exe @('-NoProfile','-NonInteractive','-Command',("[Console]::WriteLine('stdout marker'); [Console]::Error.WriteLine('stderr marker'); exit "+$code)) $dir 30000
    if ($null -eq $result.ExitCode -or $result.ExitCode -ne $code -or $result.TimedOut -or -not $result.Exited -or -not $result.OutputComplete -or -not $result.Stdout.Contains('stdout marker') -or -not $result.Stderr.Contains('stderr marker')) { throw "Process exit/pipe capture regression: $code" }
}
# Simultaneous large output on both streams must not block the native child.
$result=Invoke-FC4NeuralProcess $exe @('-NoProfile','-NonInteractive','-Command',"[Console]::WriteLine(('a'*131072)); [Console]::Error.WriteLine(('b'*131072)); exit 0") $dir 30000
if ($result.ExitCode -ne 0 -or -not $result.OutputComplete -or $result.Stdout.Length -lt 131072 -or $result.Stderr.Length -lt 131072) { throw 'Large pipe output regression.' }
$result=Invoke-FC4NeuralProcess $exe @('-NoProfile','-NonInteractive','-Command','Start-Sleep -Seconds 60') $dir 500
if (-not $result.TimedOut -or -not $result.Exited) { throw 'Bounded timeout/kill regression.' }
Write-Host 'Neural process: real exit codes, both pipes and timeout passed.'

# Parse the exact production scripts before any owner campaign, and print
# actual messages with source locations rather than an Extent-only table.
foreach ($name in @('run_neural_execution.ps1','run_direct_dlaa.ps1','neural_process.ps1','proxy_files.ps1','run_reflex2_qualification.ps1')) {
    $tokens=$null
    $errors=$null
    $path=Join-Path $PSScriptRoot ('..\private-ngx\'+$name)
    $ast=[System.Management.Automation.Language.Parser]::ParseFile($path,[ref]$tokens,[ref]$errors)
    if ($errors.Count -ne 0) {
        $detail=@($errors | ForEach-Object { '{0}:{1}:{2}: {3}' -f $name,$_.Extent.StartLineNumber,$_.Extent.StartColumnNumber,$_.Message })
        throw ($detail -join [Environment]::NewLine)
    }
    if ($name -eq 'run_neural_execution.ps1') {
        # Detect a syntactically valid duplicate tail as well as T66/T67.
        $source=[IO.File]::ReadAllText($path)
        foreach ($marker in @('function ExecuteProbe(', '$built = $false', '$failure = $null',
            '$expectedCount=if (', 'Compress-Archive -Path (Join-Path $report', 'Campaign incomplete or inconclusive; preserve and return the report.')) {
            if ([regex]::Matches($source,[regex]::Escape($marker)).Count -ne 1) {
                throw "Duplicated or missing campaign marker: $marker"
            }
        }
        if ($ast.EndBlock.Statements[-1].Extent.Text -cnotmatch '\Aif \(\$results\.Count -ne \$expectedCount') {
            throw 'Unexpected statement after the final campaign gate.'
        }
    }
}
$good=@(
    'hybrid_latewarp_format=rgba8',
    'hybrid_latewarp_sr_pixels phase=before pixels=2073600 nonzero=2073600 invalid=0 varied=100000 inputs_preserved=1',
    'hybrid_latewarp_sr_before=1',
    'hybrid_latewarp_sr_pixels phase=after_async pixels=2073600 nonzero=2073600 invalid=0 varied=100000 inputs_preserved=1',
    'hybrid_latewarp_sr_after_async=1',
    'hybrid_latewarp_identity pixels=2073600 matched=2073600',
    'hybrid_latewarp_rotation eligible=100000 matched=80000',
    'hybrid_latewarp_qualification_positive'
) -join "`n"
if (-not (Get-FC4HybridLatewarpEvidence $good).all_required) { throw 'Valid hybrid report refused.' }
if (-not (Get-FC4HybridLatewarpEvidence ($good.Replace("`n","`r`n"))).all_required) { throw 'CRLF hybrid report refused.' }
foreach ($bad in @(
    $good.Replace('matched=80000','matched=79999'),
    $good.Replace('invalid=0','invalid=1'),
    $good.Replace('nonzero=2073600','nonzero=2073599'),
    $good.Replace('varied=100000','varied=20736'),
    $good.Replace('varied=100000','varied=2073601'),
    $good.Replace('inputs_preserved=1','inputs_preserved=0'),
    $good.Replace('phase=after_async','phase=before'),
    $good.Replace('hybrid_latewarp_sr_pixels phase=before','missing_sr_pixels phase=before'),
    ($good+"`nhybrid_latewarp_sr_pixels malformed"),
    $good.Replace('matched=80000','matched=100001'),
    $good.Replace('eligible=100000 matched=80000','eligible=20736 matched=20736'),
    $good.Replace('eligible=100000 matched=80000','eligible=2073601 matched=2073601'),
    $good.Replace('eligible=100000','eligible=99999999999999999999999'),
    $good.Replace('matched=80000','matched=80000 trailing'),
    $good.Replace('matched=2073600','matched=2073599'),
    $good.Replace('hybrid_latewarp_sr_after_async=1','hybrid_latewarp_sr_after_async=0'),
    $good.Replace('hybrid_latewarp_qualification_positive','prefix_hybrid_latewarp_qualification_positive'),
    ($good+"`nhybrid_latewarp_qualification_positive"),
    ($good+"`nhybrid_latewarp_rotation eligible=100000 matched=80000"),
    ($good+"`nhybrid_latewarp_rotation broken")
)) {
    if ((Get-FC4HybridLatewarpEvidence $bad).all_required) { throw "Invalid hybrid report accepted: $bad" }
}
Write-Host 'Hybrid Latewarp report: script parsing, exact markers and pixel thresholds passed.'

$hdr=$good.Replace('hybrid_latewarp_format=rgba8','hybrid_latewarp_format=fp16')+"`nhybrid_latewarp_fp16 phase=identity pixels=2073600 bright=2073600 invalid=0`nhybrid_latewarp_fp16 phase=rotation pixels=2073600 bright=1866240 invalid=0`nhybrid_latewarp_fixed_hdr phase=identity pixels=2073600 mismatches=0 inputs_preserved=1`nhybrid_latewarp_fixed_hdr phase=rotation pixels=2073600 mismatches=0 inputs_preserved=1"
$hdr+="`nhybrid_latewarp_hdr_range affine16=1 signed_fixture=1"
foreach ($transport in @('sync','async')) {
    $hdr+="`nhybrid_latewarp_hdr_cross transport=$transport phase=identity pixels=2073600 bright=2073600 eligible=2073600 matched=2073600 invalid=0"
    $hdr+="`nhybrid_latewarp_hdr_cross transport=$transport phase=rotation pixels=2073600 bright=1866240 eligible=100000 matched=80000 invalid=0"
}
if (-not (Get-FC4HybridLatewarpEvidence $hdr -RequireFp16).all_required -or (Get-FC4HybridLatewarpEvidence $hdr).all_required -or (Get-FC4HybridLatewarpEvidence $good -RequireFp16).all_required) { throw 'FP16 format isolation regression.' }
foreach ($bad in @(
    $hdr.Replace('bright=1866240','bright=1866239'),
    $hdr.Replace('bright=2073600','bright=2073599'),
    $hdr.Replace('bright=1866240','bright=2073601'),
    $hdr.Replace('bright=1866240 invalid=0','bright=1866240 invalid=1'),
    $hdr.Replace('phase=rotation pixels=','phase=identity pixels='),
    ($hdr+"`nhybrid_latewarp_format=fp16"),
    ($hdr+"`nhybrid_latewarp_fp16 malformed"),
    $hdr.Replace('hybrid_latewarp_fixed_hdr phase=identity','missing_fixed_hdr phase=identity'),
    $hdr.Replace('transport=sync phase=rotation','transport=async phase=rotation'),
    $hdr.Replace('hybrid_latewarp_hdr_range affine16=1 signed_fixture=1','missing_range'),
    $hdr.Replace('bright=1866240 eligible=100000','bright=151851 eligible=100000'),
    $hdr.Replace('mismatches=0 inputs_preserved=1','mismatches=1 inputs_preserved=1'),
    ($hdr+"`nhybrid_latewarp_fixed_hdr phase=identity pixels=2073600 mismatches=0 inputs_preserved=1")
)) { if ((Get-FC4HybridLatewarpEvidence $bad -RequireFp16).all_required) { throw 'Invalid FP16 evidence accepted.' } }
Write-Host 'Hybrid FP16 capability evidence: format, highlight counts and refusal passed.'

$temporal=@('hybrid_nr_temporal_mode route=pre policy=continuous')
foreach ($i in 0..5) {
    $reset=if ($i%3 -eq 0) {1} else {0}
    $compare=1-$reset
    $temporal+="hybrid_nr_temporal_raw frame=$i reset=$reset pixels=921600 invalid=0 nonzero=921600 bright=450000 compare=$compare changed=0 mean_micro=0 max_micro=0"
    $temporal+="hybrid_latewarp_sr_pixels phase=temporal_$i pixels=2073600 nonzero=2073600 invalid=0 varied=100000 inputs_preserved=1"
    $temporal+="hybrid_nr_temporal_frame frame=$i returned=1 inputs_preserved=1"
}
$temporal=($temporal+@('hybrid_nr_temporal_execution_positive')) -join "`n"
if (-not (Get-FC4NrTemporalEvidence $temporal pre continuous).all_required -or (Get-FC4NrTemporalEvidence $temporal pre reset).all_required) { throw 'NR temporal mode regression.' }
foreach ($bad in @(
    $temporal.Replace('frame=3 reset=1','frame=3 reset=0'),
    $temporal.Replace('invalid=0','invalid=1'),
    $temporal.Replace('changed=0','changed=921601'),
    $temporal.Replace('mean_micro=0','mean_micro=1'),
    $temporal.Replace('phase=temporal_2','phase=temporal_1'),
    $temporal.Replace('hybrid_nr_temporal_frame frame=5','missing_frame frame=5'),
    ($temporal+"`nhybrid_nr_temporal_execution_positive")
)) { if ((Get-FC4NrTemporalEvidence $bad pre continuous).all_required) { throw 'Bad temporal evidence accepted.' } }
Write-Host 'NR temporal evidence: exact schedule, raw pixels, return audits and fail-closed report passed.'

# Extended schedule, independent negative controls. Archived T92 remains readable.
$extended=@('hybrid_nr_temporal_mode route=post policy=reset')
foreach ($i in 0..11) {
    $cut=[int]($i%3 -eq 0)
    $q=@(0,0,0,0,0,0,-1,0,1,0,0,0)[$i]
    $dx=if ($i -gt 9) {-10} else {0}
    $extended+="hybrid_nr_stimulus frame=$i jitter_quarters=$q,$(-$q) motion_x=$dx cut=$cut"
    $extended+="hybrid_nr_temporal_raw frame=$i reset=1 pixels=2073600 invalid=0 nonzero=2073600 bright=450000 compare=$(1-$cut) changed=0 mean_micro=0 max_micro=0"
    $extended+="hybrid_latewarp_sr_pixels phase=temporal_$i pixels=2073600 nonzero=2073600 invalid=0 varied=100000 inputs_preserved=1"
    $extended+="hybrid_nr_temporal_frame frame=$i returned=1 inputs_preserved=1"
}
$extended=($extended+@('hybrid_nr_temporal_execution_positive')) -join [Environment]::NewLine
$checked=Get-FC4NrTemporalEvidence $extended post reset
if (-not $checked.all_required -or -not $checked.extended -or $checked.frames[10].eligible -ne 2057400) {throw 'Extended NR schedule refused'}
foreach ($bad in @($extended.Replace('motion_x=-10','motion_x=10'),$extended.Replace('quarters=-1,1','quarters=0,0'),$extended.Replace('frame=9 jitter','frame=8 jitter'))) {
    if ((Get-FC4NrTemporalEvidence $bad post reset).all_required) {throw 'Invalid NR stimulus accepted'}
}

if ($checked.output_measured) { throw 'Historical evidence confused with output readback.' }
$sample=$extended
foreach ($i in 0..11) {
    $eligible=if ($i%3 -eq 0) {0} elseif ($i -ge 10) {2057400} else {2073600}
    $sample+="`nhybrid_nr_output frame=$i eligible=$eligible bright=100 changed=0 mean_micro=0 max_micro=0 rgb=abcde12345678900"
}
$trials=@()
foreach ($route in @('pre','post')) {
    foreach ($policy in @('reset','continuous')) {
        $data=$sample.Replace('route=post policy=reset',"route=$route policy=$policy")
        if ($route -eq 'pre') {
            $data=$data.Replace('reset=1 pixels=2073600 invalid=0 nonzero=2073600','reset=1 pixels=921600 invalid=0 nonzero=921600')
        }
        if ($policy -eq 'continuous') {
            foreach ($i in 1,2,4,5,7,8,10,11) { $data=$data.Replace("frame=$i reset=1","frame=$i reset=0") }
            $data=$data.Replace('frame=10 eligible=2057400 bright=100 changed=0 mean_micro=0 max_micro=0 rgb=abcde','frame=10 eligible=2057400 bright=99 changed=1000 mean_micro=1 max_micro=4000 rgb=bbcde')
        }
        $e=Get-FC4NrTemporalEvidence $data $route $policy
        if (-not $e.all_required -or -not $e.output_measured) { throw 'New NR readback rejected.' }
        $trials+=[ordered]@{positive=$true;name="hybrid-nr-temporal-$route-$policy";grouped_evidence=$e}
    }
}
$pair=Compare-FC4NrTemporal $trials
if (-not $pair.complete -or $pair.quality_approved -or $pair.differences.Count -ne 24 -or
    $pair.differences[10].bright_delta -ne -1 -or $pair.differences[22].mean_delta_micro -ne 1 -or
    $pair.differences[22].same_rgb -or $pair.differences[10].group -ne 'motion') { throw 'NR pair comparison broken.' }
if (-not $pair.comparable -or -not $pair.regression_detected -or $pair.groups.Count -ne 8 -or
    $pair.groups[3].max_abs_bright_delta -ne 1 -or $pair.groups[7].increased_error_frames[0] -ne 10) {
    throw 'Motion regression missing.'
}
foreach ($i in 3,6,9) { $trials[1].grouped_evidence.frames[$i].output.rgb='0011223344556677' }
$mixed=Compare-FC4NrTemporal $trials
if ($mixed.comparable -or $mixed.groups[1].comparable -or $mixed.groups[2].comparable -or
    $mixed.groups[3].increased_error_frames.Count -or -not $mixed.groups[7].comparable) {
    throw 'Different reset baselines must not qualify a history comparison.'
}
if ((Compare-FC4NrTemporal @($trials[0],$trials[1],$trials[2],$trials[2])).complete -or
    (Compare-FC4NrTemporal @()).complete) { throw 'Partial or duplicate temporal comparison accepted.' }
foreach ($bad in @($sample.Replace('eligible=2057400','eligible=2073600'),$sample.Replace('frame=0 eligible=0 bright=100 changed=0','frame=0 eligible=0 bright=100 changed=1'),$sample.Replace('rgb=abc','rgb=xyz'))) {
    if ((Get-FC4NrTemporalEvidence $bad post reset).all_required) {throw 'Bad NR output readback accepted'}
}
Write-Host 'NR comparison of four paths passed, including cut, motion and invalid readback cases.'

# Dedicated case trace, separate from a deliberately polluted vendor stream.
$traceLines=@('hybrid_nr_temporal_mode route=post policy=reset')
foreach ($i in 0..11) {
    foreach ($pattern in @("hybrid_nr_stimulus frame=$i ","hybrid_nr_temporal_raw frame=$i ",
        "hybrid_nr_output frame=$i ","hybrid_latewarp_sr_pixels phase=temporal_$i ","hybrid_nr_temporal_frame frame=$i ")) {
        $traceLines+=@($sample -split '\r?\n' | Where-Object { $_.StartsWith($pattern,[StringComparison]::Ordinal) })
    }
}
$traceLines+='hybrid_nr_temporal_execution_positive'
$traceText=($traceLines -join "`n")+"`n"
$traceFile=Join-Path $dir ('fc4-nr-trace-test-'+[Guid]::NewGuid().ToString('N')+'.txt')
try {
    if ((Read-FC4NrTemporalTrace $traceFile).valid) {throw 'Missing trace accepted'}
    [IO.File]::WriteAllText($traceFile,$traceText,[Text.Encoding]::ASCII)
    $trace=Read-FC4NrTemporalTrace $traceFile
    if (-not $trace.valid -or -not (Get-FC4NrTemporalEvidence $trace.text post reset).all_required) {throw 'Dedicated trace refused'}
    $polluted=$traceText.Replace('rgb=abcde12345678900','rgb=abcde12345678900, using title default Preset L')
    if ((Get-FC4NrTemporalEvidence $polluted post reset).all_required) {throw 'Polluted stdout accepted'}
    foreach ($bad in @($traceText.Replace("hybrid_nr_temporal_execution_positive`n",''),
        $traceText.Replace('hybrid_nr_output frame=7 ','hybrid_nr_output frame=8 '),
        $traceText.Insert(0,"vendor noise`n"),$traceText.TrimEnd([char]10),('a'*32769))) {
        [IO.File]::WriteAllText($traceFile,$bad,[Text.Encoding]::ASCII)
        if ((Read-FC4NrTemporalTrace $traceFile).valid) {throw 'Invalid dedicated trace accepted'}
    }
} finally { Remove-Item -LiteralPath $traceFile -Force -ErrorAction SilentlyContinue }
Write-Host 'Dedicated NR evidence: strict order, missing/truncated/noisy/oversize refusal passed.'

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
