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
