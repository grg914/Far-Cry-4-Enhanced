# Standalone private RTX execution campaign. No game injection, launch, download or redistribution.
[CmdletBinding()]
param(
    [string]$NgxSdkRoot,
    [string]$NrRuntimeDir,
    [string]$LatewarpRuntimeDir,
    [switch]$ConfirmPrivateLicense
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if (-not $ConfirmPrivateLicense) { throw 'Review your NVIDIA licenses and confirm authorized private use.' }
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Windows x64 PowerShell required.' }
if (Get-Process -Name FarCry4 -ErrorAction SilentlyContinue) { throw 'Close Far Cry 4 normally first.' }
Get-Command git -ErrorAction Stop | Out-Null
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')
function OrdinaryDirectory([string]$Path) {
    $item = Get-Item -LiteralPath $Path
    if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.FullName.Length -le 3) {
        throw 'Expected ordinary, non-root local directory.'
    }
    return $item.FullName.TrimEnd('\')
}
function RuntimePair([string]$Path,[string]$Other) {
    $dir = OrdinaryDirectory $Path
    if (@(Get-ChildItem -LiteralPath $dir -Force).Count -ne 2) { throw "Use the existing exact two-file directory for $Other." }
    foreach ($name in @('nvngx_dlss.dll',$Other)) {
        $file = Get-Item -LiteralPath (Join-Path $dir $name)
        if ($file.PSIsContainer -or ($file.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw "Unexpected runtime file: $name" }
    }
    return $dir
}
function GitText([string[]]$Arguments) {
    $out = & git -C $repo @Arguments
    if ($LASTEXITCODE -ne 0) { throw 'git failed.' }
    return ($out -join [Environment]::NewLine).Trim()
}
$repo = OrdinaryDirectory (Join-Path $PSScriptRoot '..')
$commit = GitText @('rev-parse','HEAD')
if (GitText @('status','--porcelain','--untracked-files=no')) { throw 'Use a clean tracked checkout.' }
$sdk = Resolve-FC4NgxSdkRoot $NgxSdkRoot
if (-not $sdk) { throw 'Existing authorized pinned NGX SDK not found; supply -NgxSdkRoot.' }
$sdk = OrdinaryDirectory $sdk
if (-not $NrRuntimeDir) { $NrRuntimeDir = (Read-Host 'Existing NR directory (nvngx_dlss.dll + nvngx_dlssnr.dll)').Trim('"') }
if (-not $LatewarpRuntimeDir) { $LatewarpRuntimeDir = (Read-Host 'Existing Latewarp directory (nvngx_dlss.dll + nvngx_latewarp.dll)').Trim('"') }
$nr = RuntimePair $NrRuntimeDir 'nvngx_dlssnr.dll'
$warp = RuntimePair $LatewarpRuntimeDir 'nvngx_latewarp.dll'
$guid = [Guid]::Empty
if (-not [Guid]::TryParse((Read-Host 'Own authorized NGX project GUID, as in previous tests'),[ref]$guid) -or $guid -eq [Guid]::Empty) {
    throw 'Invalid own project GUID.'
}
$cmake = $null
$cmd = Get-Command cmake -ErrorAction SilentlyContinue
if ($cmd -and $cmd.CommandType -eq 'Application') { $cmake = $cmd.Source }
if (-not $cmake) {
    $pf86 = [Environment]::GetEnvironmentVariable('ProgramFiles(x86)')
    if ($pf86) {
        $vswhere = Join-Path $pf86 'Microsoft Visual Studio\Installer\vswhere.exe'
        if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
            $vs = & $vswhere -latest -products '*' -property installationPath
            if ($LASTEXITCODE -eq 0 -and $vs) {
                $candidate = Join-Path ($vs | Select-Object -First 1) 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
                if (Test-Path -LiteralPath $candidate -PathType Leaf) { $cmake = $candidate }
            }
        }
    }
    if (-not $cmake -and $env:ProgramFiles) {
        $candidate = Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $candidate -PathType Leaf) { $cmake = $candidate }
    }
}
if (-not $cmake) { throw 'CMake not found on PATH or in Visual Studio.' }
$env:PATH = "$(Split-Path -Parent $cmake);$env:PATH"
& $cmake --version
if ($LASTEXITCODE -ne 0) { throw 'CMake version check failed.' }
$root = Join-Path (Get-FC4WorkRoot) ('neural-execution-' + $commit.Substring(0,12) + '-' + [Guid]::NewGuid().ToString('N'))
$build = Join-Path $root 'build'
$report = Join-Path $root 'report'
$null = New-Item -ItemType Directory -Path $report -Force
$null = New-Item -ItemType Directory -Path $build
$results = [Collections.Generic.List[object]]::new()
$privateStrings = @($guid.ToString(),$nr,$warp,$sdk,$repo,$root,$env:USERPROFILE)
function Redact([string]$Text) {
    foreach ($s in $privateStrings) {
        if ($s) {
            foreach ($variant in @($s,$s.Replace('\','/'))) {
                $Text = [regex]::Replace($Text,[regex]::Escape($variant),'[local]',[Text.RegularExpressions.RegexOptions]::IgnoreCase)
            }
        }
    }
    return $Text
}
function SaveReportText([string]$Path,[string]$Text) {
    Redact $Text | Set-Content -LiteralPath $Path -Encoding UTF8
}
function BuildChecked([string]$Stage,[string[]]$Arguments) {
    $raw = Join-Path $root "$Stage.log"
    $old = $ErrorActionPreference
    try {
        $ErrorActionPreference = 'Continue'
        & $cmake @Arguments 2>&1 | Tee-Object -FilePath $raw | Out-Host
        $code = $LASTEXITCODE
    } finally { $ErrorActionPreference = $old }
    if (Test-Path -LiteralPath $raw) {
        SaveReportText (Join-Path $report "$Stage.txt") ([string](Get-Content -LiteralPath $raw -Raw))
    }
    if ($code -ne 0) { throw "Private $Stage failed (exit $code)." }
}
function ExecuteProbe([string]$Name,[string]$Exe,[string[]]$Arguments,[string]$Expected) {
    $stdout = Join-Path $root "$Name.stdout"
    $stderr = Join-Path $root "$Name.stderr"
    $quoted = @($Arguments | ForEach-Object { '"' + $_ + '"' })
    $proc = Start-Process -FilePath $Exe -ArgumentList $quoted -WorkingDirectory (Split-Path -Parent $Exe) -RedirectStandardOutput $stdout -RedirectStandardError $stderr -PassThru
    $timeout = -not $proc.WaitForExit(240000)
    if ($timeout) {
        try { $proc.Kill() } catch { Write-Warning 'Probe termination could not be confirmed.' }
        $null = $proc.WaitForExit(5000)
    }
    $proc.Refresh()
    $code = if ($proc.HasExited) { $proc.ExitCode } else { $null }
    # Do not block on a log file still held by an unretired process.
    $out = ''; $err = ''
    if ($proc.HasExited) {
        if (Test-Path -LiteralPath $stdout) { $out = [string](Get-Content -LiteralPath $stdout -Raw) }
        if (Test-Path -LiteralPath $stderr) { $err = [string](Get-Content -LiteralPath $stderr -Raw) }
    }
    SaveReportText (Join-Path $report "$Name.txt") ($out + [Environment]::NewLine + '--- stderr ---' + [Environment]::NewLine + $err)
    $combined = $out + [Environment]::NewLine + $err
    # Exit 9 means a parameter/shutdown/ownership cleanup failure. An
    # ordinary feature refusal with a terminated process remains inconclusive
    # but does not suppress unrelated modes. Never continue on GPU reset,
    # uncertain ownership, failed GPU retirement or failed release.
    $unsafe = $combined -match 'retir(e|ement)_[^\s]*(failed|timeout|unproven)|modules?_changed|device_(removed|failure|reset|hung)|ownership_unconfirmed|refused_or_alias|refused_or_partial|release_failed|destroy(_map)?_failed|0x887a000[567]'
    $stop = $timeout -or $null -eq $code -or $code -lt 0 -or $code -eq 9 -or $unsafe
    $positive = -not $stop -and $code -eq 0 -and $out.Contains($Expected)
    $results.Add([ordered]@{ name=$Name; exit_code=$code; timed_out=$timeout; expected_marker_observed=$out.Contains($Expected); positive=$positive; stop_remaining=$stop; unsafe_marker_observed=[bool]$unsafe })
    Write-Host "$Name exit=$code positive=$positive timeout=$timeout stop_remaining=$stop"
    return [bool]$stop
}
$built = $false
$failure = $null
try {
    BuildChecked 'configure' @('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
        '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
        '-DFC4_NGX_NR_DISCOVERY=ON','-DFC4_NGX_NR_NATIVE11_ONLY=ON','-DFC4_NGX_NR_PUBLIC_EXECUTION=ON',
        '-DFC4_NGX_LATEWARP_DISCOVERY=ON','-DFC4_NGX_LATEWARP_PUBLIC_EXECUTION=ON')
    BuildChecked 'compile' @('--build',$build,'--config','Release','--target','fc4_private_nr_discovery','fc4_private_latewarp_discovery','--parallel','4')
    if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
    $nrExe = Join-Path $build 'nr-discovery\Release\fc4_private_nr_discovery.exe'
    $warpExe = Join-Path $build 'latewarp-discovery\Release\fc4_private_latewarp_discovery.exe'
    foreach ($exe in @($nrExe,$warpExe)) {
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected private executable not produced.' }
    }
    $built = $true
    $data = Join-Path $root 'data-latewarp'
    $null = New-Item -ItemType Directory -Path $data
    $stop = ExecuteProbe 'latewarp' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-public-d3d11') 'latewarp_public_synthetic_camera_response_positive_only'
    $cases = @(
        @{ name='nr-independent'; mode='--evaluate-nr-sr-public-d3d11'; marker='nr_sr_d3d11_same_session_synthetic_coexistence_observed' },
        @{ name='nr-pre-hdr'; mode='--chain-pre-hdr-d3d11'; marker='nr_sr_d3d11_chain=pre_hdr synthetic=positive' },
        @{ name='nr-post-hdr'; mode='--chain-post-hdr-d3d11'; marker='nr_sr_d3d11_chain=post_hdr synthetic=positive' },
        @{ name='nr-pre-ldr'; mode='--chain-pre-ldr-d3d11'; marker='nr_sr_d3d11_chain=pre_ldr synthetic=positive' },
        @{ name='nr-post-ldr'; mode='--chain-post-ldr-d3d11'; marker='nr_sr_d3d11_chain=post_ldr synthetic=positive' }
    )
    foreach ($case in $cases) {
        if ($stop) { $results.Add([ordered]@{ name=$case.name; skipped='previous probe unsafe or timed out'; positive=$false }); continue }
        $data = Join-Path $root ('data-' + $case.name)
        $null = New-Item -ItemType Directory -Path $data
        $stop = ExecuteProbe $case.name $nrExe @('--confirm-authorized-nr-use','d3d11',$guid.ToString(),$nr,$data,$case.mode) $case.marker
    }
} catch {
    $failure = Redact $_.Exception.Message
    Write-Warning $failure
} finally {
    $summary = [ordered]@{ schema=1; source_commit=$commit; compiled=$built; game_verified=$false;
        scope='isolated synthetic native D3D11 execution only'; failure=$failure; tests=@($results.ToArray()) }
    $summary | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $report 'neural-execution-report.json') -Encoding UTF8
    # Only text and report files; raw driver data, DLLs, executables, game
    # resources and settings remain local. Review the ZIP before sharing.
    $desktop = [Environment]::GetFolderPath([Environment+SpecialFolder]::DesktopDirectory)
    if (-not $desktop) { $desktop = $root }
    $zip = Join-Path $desktop ('FC4-NeuralExecution-' + $commit.Substring(0,12) + '-' + [Guid]::NewGuid().ToString('N').Substring(0,8) + '.zip')
    Compress-Archive -Path (Join-Path $report '*') -DestinationPath $zip
    Write-Host "Report: $zip"
    Write-Host 'No game launched or game files modified. Synthetic positives do not enable the game backend.'
}
if ($failure) { throw $failure }
if ($results.Count -ne 6 -or @($results | Where-Object { -not $_.positive }).Count) { throw 'Campaign incomplete or inconclusive; preserve and return the report.' }
