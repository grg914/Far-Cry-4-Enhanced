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
