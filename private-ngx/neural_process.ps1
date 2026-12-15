# Owned .NET process handle, asynchronous pipe drains, bounded wait.
# Unlike Start-Process -PassThru, this Process owns the handle from Start().
function Invoke-FC4NeuralProcess([string]$Exe,[string[]]$Arguments,[string]$WorkingDirectory,[int]$TimeoutMs=240000) {
    $si=[Diagnostics.ProcessStartInfo]::new()
    $si.FileName=$Exe
    $si.WorkingDirectory=$WorkingDirectory
    # Windows argv quoting for these known arguments: no embedded quotes or
    # trailing backslashes (all probe directory paths are normalized).
    foreach ($arg in $Arguments) {
        if ($arg.Contains('"') -or $arg.EndsWith('\')) { throw 'Unsupported native argument quoting.' }
    }
    $si.Arguments=(@($Arguments | ForEach-Object { '"' + $_ + '"' }) -join ' ')
    $si.UseShellExecute=$false
    $si.CreateNoWindow=$true
    $si.RedirectStandardOutput=$true
    $si.RedirectStandardError=$true
    $proc=[Diagnostics.Process]::new()
    $proc.StartInfo=$si
    try {
        if (-not $proc.Start()) { throw 'Native process failed to start.' }
        $outTask=$proc.StandardOutput.ReadToEndAsync()
        $errTask=$proc.StandardError.ReadToEndAsync()
        $timeout=-not $proc.WaitForExit($TimeoutMs)
        if ($timeout) {
            try { $proc.Kill() } catch { Write-Warning 'Probe termination could not be confirmed.' }
            $null=$proc.WaitForExit(5000)
        }
        $exited=$proc.HasExited
        $code=$null
        if ($exited) { $code=$proc.ExitCode }
        # Child inherited pipe handles can keep a reader open after exit.
        # Never use an unbounded WaitForExit() or block reading these tasks.
        $outDone=$outTask.Wait(5000)
        $errDone=$errTask.Wait(5000)
        $out=if ($outDone) { $outTask.Result } else { '' }
        $err=if ($errDone) { $errTask.Result } else { '' }
        return [pscustomobject]@{ ExitCode=$code; TimedOut=$timeout; Exited=$exited; OutputComplete=($outDone -and $errDone); Stdout=$out; Stderr=$err }
    } finally { $proc.Dispose() }
}

# Pure report parser: no process creation, SDK calls or file access.
# A positive run needs one exact terminal marker and all required evidence.
function Get-FC4HybridLatewarpEvidence([string]$Text,[switch]$RequireFp16) {
    $lines=@($Text -split '\r?\n')
    $marker=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_qualification_positive' }).Count -eq 1
    $before=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_sr_before=1' }).Count -eq 1
    $after=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_sr_after_async=1' }).Count -eq 1
    $identity=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_identity pixels=2073600 matched=2073600' }).Count -eq 1
    $rows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_rotation*' })
    $rotation=$false
    if ($rows.Count -eq 1) {
        $m=[regex]::Match($rows[0], '\Ahybrid_latewarp_rotation eligible=([0-9]{1,7}) matched=([0-9]{1,7})\z')
        if ($m.Success) {
            $eligible=[long]$m.Groups[1].Value
            $matched=[long]$m.Groups[2].Value
            $rotation=$eligible -gt 20736 -and $eligible -le 2073600 -and $matched -le $eligible -and $matched*100 -ge $eligible*80
        }
    }
    $srRows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_sr_pixels*' })
    $srPixels=$srRows.Count -eq 2
    foreach ($phase in @('before','after_async')) {
        $p=@($srRows | Where-Object { $_ -clike "hybrid_latewarp_sr_pixels phase=$phase *" })
        if ($p.Count -ne 1) { $srPixels=$false; continue }
        $m=[regex]::Match($p[0], ('\Ahybrid_latewarp_sr_pixels phase='+$phase+' pixels=2073600 nonzero=2073600 invalid=0 varied=([0-9]{1,7}) inputs_preserved=1\z'))
        if (-not $m.Success) { $srPixels=$false; continue }
        $varied=[long]$m.Groups[1].Value
        if ($varied -le 20736 -or $varied -gt 2073600) { $srPixels=$false }
    }
    $format=if ($RequireFp16) { 'hybrid_latewarp_format=fp16' } else { 'hybrid_latewarp_format=rgba8' }
    $formats=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_format=*' })
    $formatOk=$formats.Count -eq 1 -and $formats[0] -ceq $format
    $fpRows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_fp16*' })
    $fpOk=$fpRows.Count -eq 0
    if ($RequireFp16) {
        $fpOk=$fpRows.Count -eq 2
        foreach ($phase in @('identity','rotation')) {
            $p=@($fpRows | Where-Object { $_ -clike "hybrid_latewarp_fp16 phase=$phase *" })
            if ($p.Count -ne 1) { $fpOk=$false; continue }
            $m=[regex]::Match($p[0], ('\Ahybrid_latewarp_fp16 phase='+$phase+' pixels=2073600 bright=([0-9]{1,7}) invalid=0\z'))
            if (-not $m.Success) { $fpOk=$false; continue }
            $bright=[long]$m.Groups[1].Value
            if ($bright -gt 2073600 -or $bright -lt 1866240 -or ($phase -eq 'identity' -and $bright -ne 2073600)) { $fpOk=$false }
        }
    }
    $rangeRows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_hdr_range*' })
    $rangeOk=$rangeRows.Count -eq 0
    if ($RequireFp16) { $rangeOk=$rangeRows.Count -eq 1 -and $rangeRows[0] -ceq 'hybrid_latewarp_hdr_range affine16=1 signed_fixture=1' }
    $crossRows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_hdr_cross*' })
    $crossOk=$crossRows.Count -eq 0
    if ($RequireFp16) {
        $crossOk=$crossRows.Count -eq 4
        foreach ($transport in @('sync','async')) {
            foreach ($phase in @('identity','rotation')) {
                $p=@($crossRows | Where-Object { $_ -clike "hybrid_latewarp_hdr_cross transport=$transport phase=$phase *" })
                if ($p.Count -ne 1) { $crossOk=$false; continue }
                $m=[regex]::Match($p[0], ('\Ahybrid_latewarp_hdr_cross transport='+$transport+' phase='+$phase+' pixels=2073600 bright=([0-9]{1,7}) eligible=([0-9]{1,7}) matched=([0-9]{1,7}) invalid=0\z'))
                if (-not $m.Success) { $crossOk=$false; continue }
                $bright=[long]$m.Groups[1].Value; $eligible=[long]$m.Groups[2].Value; $matched=[long]$m.Groups[3].Value
                if ($bright -gt 2073600 -or $eligible -gt 2073600 -or $matched -gt $eligible) { $crossOk=$false }
                if ($phase -eq 'identity') {
                    if ($bright -ne 2073600 -or $eligible -ne 2073600 -or $matched -ne 2073600) { $crossOk=$false }
                } elseif ($bright -lt 1866240 -or $eligible -le 20736 -or $matched*100 -lt $eligible*80) { $crossOk=$false }
            }
        }
    }
    $fixedRows=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_fixed_hdr*' })
    $fixedOk=$fixedRows.Count -eq 0
    if ($RequireFp16) {
        $fixedOk=$fixedRows.Count -eq 2
        foreach ($phase in @('identity','rotation')) {
            if (@($fixedRows | Where-Object { $_ -ceq "hybrid_latewarp_fixed_hdr phase=$phase pixels=2073600 mismatches=0 inputs_preserved=1" }).Count -ne 1) { $fixedOk=$false }
        }
    }
    return [ordered]@{marker=$marker;sr_before=$before;sr_after_async=$after;sr_return_pixels=$srPixels;identity=$identity;rotation=$rotation;format=$formatOk;fp16_pixels=$fpOk;fixed_hdr=$fixedOk;hdr_cross=$crossOk;hdr_range=$rangeOk;all_required=($rangeOk -and $marker -and $before -and $after -and $srPixels -and $identity -and $rotation -and $formatOk -and $fpOk -and $fixedOk -and $crossOk)}
}

# Twelve raw frames and twelve independent D3D11 return audits per case.
# Independent evidence file: bounded ASCII, exact ordering and terminal
# marker. Return the readable partial trace for diagnosis but never admit
# partial or injected lines. The process exit/safety gate remains separate.
function Read-FC4NrTemporalTrace([string]$Path) {
    $r=[ordered]@{valid=$false;text=''}
    try {
        $item=Get-Item -LiteralPath $Path -ErrorAction Stop
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.Length -lt 1 -or $item.Length -gt 32768) { return $r }
        $bytes=[IO.File]::ReadAllBytes($item.FullName)
        if ($bytes.Length -ne $item.Length -or $bytes.Length -gt 32768) { return $r }
        foreach ($b in $bytes) { if ($b -ne 10 -and ($b -lt 32 -or $b -gt 126)) { return $r } }
        $r.text=[Text.Encoding]::ASCII.GetString($bytes)
        if (-not $r.text.EndsWith("`n")) { return $r }
        $lines=@($r.text.Substring(0,$r.text.Length-1) -split "`n")
        if ($lines.Count -ne 62 -or $lines[0] -cnotmatch '^hybrid_nr_temporal_mode ' -or
            $lines[61] -cne 'hybrid_nr_temporal_execution_positive') { return $r }
        foreach ($i in 0..11) {
            $j=1+5*$i
            if ($lines[$j] -cnotmatch ('^hybrid_nr_stimulus frame='+$i+' ') -or
                $lines[$j+1] -cnotmatch ('^hybrid_nr_temporal_raw frame='+$i+' ') -or
                $lines[$j+2] -cnotmatch ('^hybrid_nr_output frame='+$i+' ') -or
                $lines[$j+3] -cnotmatch ('^hybrid_latewarp_sr_pixels phase=temporal_'+$i+' ') -or
                $lines[$j+4] -cnotmatch ('^hybrid_nr_temporal_frame frame='+$i+' ')) { return $r }
        }
        $r.valid=$true
    } catch { return $r }
    return $r
}

function Get-FC4NrTemporalEvidence([string]$Text,[string]$Route,[string]$Policy) {
    $lines=@($Text -split '\r?\n')
    $marker=@($lines | Where-Object { $_ -ceq 'hybrid_nr_temporal_execution_positive' }).Count -eq 1
    $mode=@($lines | Where-Object { $_ -clike 'hybrid_nr_temporal_mode*' })
    $valid=$Route -cin @('pre','post') -and $Policy -cin @('reset','continuous') -and
        $mode.Count -eq 1 -and $mode[0] -ceq "hybrid_nr_temporal_mode route=$Route policy=$Policy"
    $raw=@($lines | Where-Object { $_ -clike 'hybrid_nr_temporal_raw*' })
    $returns=@($lines | Where-Object { $_ -clike 'hybrid_nr_temporal_frame*' })
    $sr=@($lines | Where-Object { $_ -clike 'hybrid_latewarp_sr_pixels*' })
    $stimuli=@($lines | Where-Object { $_ -clike 'hybrid_nr_stimulus*' })
    $outputs=@($lines | Where-Object { $_ -clike 'hybrid_nr_output*' })
    $extended=$stimuli.Count -gt 0
    $measured=$extended -and $outputs.Count -eq 12
    if ($outputs.Count -and -not $measured) { $valid=$false }
    $frames=if ($extended) {12} else {6}
    $valid=$valid -and (-not $extended -or $stimuli.Count -eq $frames) -and $raw.Count -eq $frames -and $returns.Count -eq $frames -and $sr.Count -eq $frames
    $pixels=if ($Route -ceq 'pre') { 921600 } else { 2073600 }
    $metrics=@()
    if ($valid) {
        foreach ($i in 0..($frames-1)) {
            $reset=if ($Policy -ceq 'reset' -or $i%3 -eq 0) { 1 } else { 0 }
            $compare=if ($i%3 -eq 0) { 0 } else { 1 }
            $eligible=$pixels
            if ($extended) {
                $q=if ($i -ge 6 -and $i -le 8) {$i-7} else {0}
                $mx=if ($i -ge 10) {-10} else {0}
                if ($mx) { $eligible=$pixels-$pixels/128 }
                if ($stimuli[$i] -cne "hybrid_nr_stimulus frame=$i jitter_quarters=$q,$(-$q) motion_x=$mx cut=$(1-$compare)") { $valid=$false }
            }
            $m=[regex]::Match($raw[$i],('\Ahybrid_nr_temporal_raw frame='+$i+' reset='+$reset+' pixels='+$pixels+' invalid=0 nonzero=([0-9]{1,7}) bright=([0-9]{1,7}) compare='+$compare+' changed=([0-9]{1,7}) mean_micro=([0-9]{1,12}) max_micro=([0-9]{1,12})\z'))
            $sm=[regex]::Match($sr[$i],('\Ahybrid_latewarp_sr_pixels phase=temporal_'+$i+' pixels=2073600 nonzero=2073600 invalid=0 varied=([0-9]{1,7}) inputs_preserved=1\z'))
            if (-not $m.Success -or -not $sm.Success -or $returns[$i] -cne "hybrid_nr_temporal_frame frame=$i returned=1 inputs_preserved=1") { $valid=$false; continue }
            $lit=[long]$m.Groups[1].Value;$bright=[long]$m.Groups[2].Value;$changed=[long]$m.Groups[3].Value
            $mean=[long]$m.Groups[4].Value;$max=[long]$m.Groups[5].Value;$varied=[long]$sm.Groups[1].Value
            if ($lit -lt 1 -or $lit -gt $pixels -or $bright -gt $lit -or $changed -gt $eligible -or
                $mean -gt $max -or $max -gt 131008000000 -or ($changed -eq 0 -and ($mean -ne 0 -or $max -ne 0)) -or
                ($compare -eq 0 -and $changed -ne 0) -or $varied -le 20736 -or $varied -gt 2073600) { $valid=$false }
            $final=$null
            if ($measured) {
                $usable=if (-not $compare) {0} elseif ($i -ge 10) {2057400} else {2073600}
                $om=[regex]::Match($outputs[$i],('\Ahybrid_nr_output frame='+$i+' eligible='+$usable+' bright=([0-9]{1,7}) changed=([0-9]{1,7}) mean_micro=([0-9]{1,12}) max_micro=([0-9]{1,12}) rgb=([0-9a-f]{16})\z'))
                if (-not $om.Success) { $valid=$false; continue }
                $final=[ordered]@{eligible=$usable;bright=[long]$om.Groups[1].Value;changed=[long]$om.Groups[2].Value;mean_micro=[long]$om.Groups[3].Value;max_micro=[long]$om.Groups[4].Value;rgb=$om.Groups[5].Value}
                if ($final.bright -gt 2073600 -or $final.changed -gt $usable -or $final.mean_micro -gt $final.max_micro -or
                    $final.max_micro -gt 131008000000 -or ($final.changed -eq 0 -and $final.max_micro -ne 0)) { $valid=$false }
            }
            $metrics+= [ordered]@{output=$final;frame=$i;reset=$reset;pixels=$pixels;eligible=$eligible;bright=$bright;changed=$changed;mean_micro=$mean;max_micro=$max}
        }
    }
    return [ordered]@{marker=$marker;route=$Route;policy=$Policy;frames=$metrics;extended=$extended;output_measured=$measured;quality_approved=$false;all_required=($marker -and $valid -and $metrics.Count -eq $frames)}
}

# Compare the final D3D11 return at equal motion, resolution and phase.
# Positive errors mean more temporal change with continuous history.
# Different RGB fingerprints on reset frames flag non-identical baselines.
function Compare-FC4NrTemporal([object[]]$Tests) {
    $report=[ordered]@{complete=$false;quality_approved=$false;differences=@();groups=@();comparable=$false;regression_detected=$false}
    if ($Tests.Count -ne 4) { return $report }
    $pairs=@{}
    foreach ($test in $Tests) {
        if (-not $test.positive) { return $report }
        $e=$test.grouped_evidence
        if (-not $e -or -not $e.all_required -or -not $e.output_measured -or $e.frames.Count -ne 12) { return $report }
        $key=$e.route+'-'+$e.policy
        if ($pairs.ContainsKey($key) -or $test.name -cne ('hybrid-nr-temporal-'+$key)) { return $report }
        $pairs[$key]=$e
    }
    foreach ($route in @('pre','post')) {
        if (-not $pairs.ContainsKey($route+'-reset') -or -not $pairs.ContainsKey($route+'-continuous')) { return $report }
        foreach ($i in 0..11) {
            $a=$pairs[$route+'-reset'].frames[$i].output
            $b=$pairs[$route+'-continuous'].frames[$i].output
            if ($a.eligible -ne $b.eligible) { return $report }
            $group=@('static','after_cut','jitter','motion')[[int][Math]::Floor($i/3)]
            $report.differences+=[ordered]@{route=$route;frame=$i;group=$group;baseline=($i%3 -eq 0);
                same_rgb=($a.rgb -ceq $b.rgb);bright_delta=($b.bright-$a.bright);changed_delta=($b.changed-$a.changed);
                mean_delta_micro=($b.mean_micro-$a.mean_micro);max_delta_micro=($b.max_micro-$a.max_micro)}
        }
    }
    # Each first frame is independently reset. Do not attribute an
    # unmatched starting image to history, even on the post-cut sequence.
    $report.comparable=$true
    foreach ($start in 0,3,6,9,12,15,18,21) {
        $base=$report.differences[$start]
        $same=$base.same_rgb -and $base.bright_delta -eq 0
        $worse=@()
        $drift=0
        foreach ($index in ($start+1),($start+2)) {
            $d=$report.differences[$index]
            if ($d.mean_delta_micro -gt 0 -or $d.max_delta_micro -gt 0 -or $d.changed_delta -gt 0) {
                $worse+=$d.frame
            }
            $drift=[Math]::Max([long]$drift,[Math]::Abs([long]$d.bright_delta))
        }
        if (-not $same) { $report.comparable=$false }
        elseif ($worse.Count) { $report.regression_detected=$true }
        $report.groups+=[ordered]@{route=$base.route;group=$base.group;comparable=$same
            increased_error_frames=@($worse | Where-Object { $same })
            max_abs_bright_delta=$drift}
    }
    $report.complete=$true
    return $report
}
