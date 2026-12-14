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
function Get-FC4HybridLatewarpEvidence([string]$Text) {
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
    return [ordered]@{marker=$marker;sr_before=$before;sr_after_async=$after;sr_return_pixels=$srPixels;identity=$identity;rotation=$rotation;all_required=($marker -and $before -and $after -and $srPixels -and $identity -and $rotation)}
}
