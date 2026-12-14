# Standalone private RTX execution campaign. No game injection, launch, download or redistribution.
[CmdletBinding()]
param(
    [string]$NgxSdkRoot,
    [string]$ModDir,
    [string]$NeuralRuntimeDir,
    [string]$NrRuntimeDir,
    [string]$LatewarpRuntimeDir,
    [string]$StreamlineRoot,
    [switch]$HybridLatewarpCampaign,
    [switch]$NrOnly,
    [switch]$LatewarpDuniaOnly,
    [switch]$LatewarpDuniaCampaign,
    [switch]$LatewarpExternalHud,
    [switch]$NrD3D12,
    [switch]$NrSharedReturn,
    [switch]$NrSharedRoundTrip,
    [switch]$NrHybridCampaign,
    [switch]$ConfirmPrivateLicense
)
Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
if ($HybridLatewarpCampaign -and ($NrOnly -or $LatewarpDuniaOnly -or $LatewarpDuniaCampaign -or $LatewarpExternalHud -or
    $NrD3D12 -or $NrSharedReturn -or $NrSharedRoundTrip -or $NrHybridCampaign)) { throw 'HybridLatewarpCampaign is a distinct qualification; do not combine it with prior campaigns.' }
if ($NrHybridCampaign) { $NrD3D12=$true }
if ($NrSharedRoundTrip) { $NrSharedReturn=$true }
if ($NrSharedReturn) { $NrD3D12=$true }
if ($NrD3D12) { $NrOnly=$true }
if ($LatewarpDuniaCampaign -and $LatewarpExternalHud) { throw 'Select only one Latewarp campaign.' }
if ($LatewarpDuniaCampaign -or $LatewarpExternalHud) { $LatewarpDuniaOnly=$true }
if ($LatewarpDuniaOnly -and $NrOnly) { throw 'LatewarpDuniaOnly is independent of NR campaigns.' }
if (-not $ConfirmPrivateLicense) { throw 'Review your NVIDIA licenses and confirm authorized private use.' }
if ($env:OS -ne 'Windows_NT' -or -not [Environment]::Is64BitProcess) { throw 'Windows x64 PowerShell required.' }
if (Get-Process -Name FarCry4 -ErrorAction SilentlyContinue) { throw 'Close Far Cry 4 normally first.' }
Get-Command git -ErrorAction Stop | Out-Null
. (Join-Path $PSScriptRoot 'fc4_paths.ps1')
. (Join-Path $PSScriptRoot 'neural_runtime_pairs.ps1')
. (Join-Path $PSScriptRoot 'neural_process.ps1')
function OrdinaryDirectory([string]$Path) {
    $item = Get-Item -LiteralPath $Path
    if (-not $item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -or $item.FullName.Length -le 3) {
        throw 'Expected ordinary, non-root local directory.'
    }
    return $item.FullName.TrimEnd('\')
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
# Owner's separate local Streamline runtime directory. Existing per-feature
# directory overrides remain supported, including folders with extra files.
if (-not $NeuralRuntimeDir) {
    $NeuralRuntimeDir=Get-FC4DefaultNeuralRuntimeDir
}
if (-not $NrRuntimeDir) { $NrRuntimeDir=$NeuralRuntimeDir }
if (-not $LatewarpRuntimeDir) { $LatewarpRuntimeDir=$NeuralRuntimeDir }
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
$nr=Join-Path $root 'runtime-nr'
$warp=Join-Path $root 'runtime-latewarp'
$privateStrings = @($guid.ToString(),$guid.ToString('N'),$nr,$warp,$sdk,$repo,$root,$ModDir,$NeuralRuntimeDir,$NrRuntimeDir,$LatewarpRuntimeDir,$env:USERPROFILE)
$runtimeStaged=$false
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
    if ($code -ne 0) {
        # Keep the actionable compiler/linker diagnostics visible at the
        # final failure, without exposing private paths or rerunning a build.
        if (Test-Path -LiteralPath $raw -PathType Leaf) {
            $diagnostics=@(Get-Content -LiteralPath $raw | Where-Object {
                $_ -match '(?i)(?:\berror\s+(?:C|LNK|MSB)\d+\b|\bfatal error\b|\bCMake Error\b|\berreur\s+(?:C|LNK|MSB)\d+\b)'
            } | Select-Object -First 12)
            foreach ($line in $diagnostics) { Write-Warning (Redact ([string]$line)) }
        }
        throw "Private $Stage failed (exit $code). See $Stage.txt in the generated report ZIP."
    }
}
function ExecuteProbe([string]$Name,[string]$Exe,[string[]]$Arguments,[string]$Expected) {
    $stdout = Join-Path $root "$Name.stdout"
    $stderr = Join-Path $root "$Name.stderr"
    $result=Invoke-FC4NeuralProcess $Exe $Arguments (Split-Path -Parent $Exe)
    $timeout=$result.TimedOut
    $code=$result.ExitCode
    $out=$result.Stdout
    $err=$result.Stderr
    # Preserve the raw captured text privately as well as the redacted report.
    $out | Set-Content -LiteralPath $stdout -Encoding UTF8
    $err | Set-Content -LiteralPath $stderr -Encoding UTF8
    SaveReportText (Join-Path $report "$Name.txt") ($out + [Environment]::NewLine + '--- stderr ---' + [Environment]::NewLine + $err)
    $combined = $out + [Environment]::NewLine + $err
    # Exit 9 or 13 means a cleanup/ownership or explicit fail-stop. An
    # ordinary feature refusal with a terminated process remains inconclusive
    # but does not suppress unrelated modes. Never continue on GPU reset,
    # uncertain ownership, failed GPU retirement or failed release.
    $unsafe = $combined -match 'retir(e|ement)_[^\s]*(failed|timeout|unproven)|modules?_changed|device_(removed|failure|reset|hung)|ownership_unconfirmed|refused_or_alias|refused_or_partial|release_failed|destroy(_map)?_failed|0x887a000[567]'
    $stop = $timeout -or -not $result.Exited -or -not $result.OutputComplete -or $null -eq $code -or $code -lt 0 -or $code -in @(9,13) -or $unsafe
    $markerObserved=$out.Contains($Expected)
    $groupedEvidence=$null
    if ($Name -eq 'latewarp-dunia-grouped') {
        $lines=@($out -split '\r?\n')
        $markerObserved=@($lines | Where-Object { $_ -ceq $Expected }).Count -eq 1
        $passed=@()
        foreach ($i in 0..4) {
            if (@($lines | Where-Object { $_ -ceq "latewarp_grouped_case frame=$i passed=1" }).Count -eq 1) { $passed+=$i }
        }
        $srPassed=@()
        foreach ($i in 0..1) {
            if (@($lines | Where-Object { $_ -ceq "latewarp_grouped_sr phase=$i passed=1" }).Count -eq 1) { $srPassed+=$i }
        }
        $retired=@($lines | Where-Object { $_ -ceq 'latewarp_dunia_grouped_retired_candidate' }).Count -eq 1
        $groupedEvidence=[ordered]@{ passed_warp_frames=$passed; passed_sr_phases=$srPassed; retired_marker=$retired; all_required=($passed.Count -eq 5 -and $srPassed.Count -eq 2 -and $retired) }
    }
    if ($Name -eq 'latewarp-dunia-external-hud') {
        $lines=@($out -split '\r?\n')
        $markerObserved=@($lines | Where-Object { $_ -ceq $Expected }).Count -eq 1
        $caseOk=@($lines | Where-Object { $_ -ceq 'latewarp_external_hud_case passed=1' }).Count -eq 1
        $retired=@($lines | Where-Object { $_ -ceq 'latewarp_external_hud_retired_candidate' }).Count -eq 1
        $groupedEvidence=[ordered]@{ external_hud_case=$caseOk; retired_marker=$retired; all_required=($caseOk -and $retired) }
    }
    if ($Name -like 'hybrid-latewarp-*') {
        $lines=@($out -split '\r?\n')
        $markerObserved=@($lines | Where-Object { $_ -ceq $Expected }).Count -eq 1
        $before=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_sr_before=1' }).Count -eq 1
        $after=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_sr_after_async=1' }).Count -eq 1
        $identity=@($lines | Where-Object { $_ -ceq 'hybrid_latewarp_identity pixels=2073600 matched=2073600' }).Count -eq 1
        $rotations=@($lines | Where-Object { $_ -cmatch '^hybrid_latewarp_rotation eligible=([0-9]+) matched=([0-9]+) -and $markerObserved -and ($null -eq $groupedEvidence -or $groupedEvidence.all_required)
    $results.Add([ordered]@{ name=$Name; exit_code=$code; timed_out=$timeout; process_exited=$result.Exited; output_complete=$result.OutputComplete; expected_marker_observed=$markerObserved; positive=$positive; stop_remaining=$stop; unsafe_marker_observed=[bool]$unsafe; grouped_evidence=$groupedEvidence })
    Write-Host "$Name exit=$code positive=$positive timeout=$timeout stop_remaining=$stop"
    return [bool]$stop
}
$built = $false
$failure = $null
try {
    # Match the exact previously reviewed runtime inventory. Do not substitute
    # a different version simply because the DLL name is correct.
    $srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
    $nrHash='2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f'
    $warpHash='4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2'
    $srSource=$null
    if ($ModDir) {
        $srSource=Find-FC4PinnedRuntime @($ModDir) 'nvngx_dlss.dll' 58956912 $srHash 6
    } else {
        $srSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_dlss.dll' 58956912 $srHash
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @($repo,'C:\Game\Far Cry 4\bin') 'nvngx_dlss.dll' 58956912 $srHash 6
        }
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @((Join-Path $sdk 'lib\Windows_x86_64\rel'),(Join-Path (Get-FC4WorkRoot) 'ngx-dll-extra'),(Join-Path (Get-FC4WorkRoot) 'builds'),(Get-FC4LegacyBuildRoot)) 'nvngx_dlss.dll' 58956912 $srHash 6
        }
    }
    if (-not $srSource) { throw 'Exact reviewed nvngx_dlss.dll not found in mod/SDK. Specify -ModDir containing the original reviewed SR DLL.' }
    $privateStrings+=@($srSource)
    if (-not $LatewarpDuniaOnly) {
    $nrSource=Find-FC4PinnedRuntime @($NrRuntimeDir) 'nvngx_dlssnr.dll' 266424944 $nrHash
    if (-not $nrSource) { throw 'Exact reviewed nvngx_dlssnr.dll not found. sl.dlss_nr.dll is not a substitute. Specify -NrRuntimeDir.' }
    $privateStrings+=@($srSource,$nrSource)
    if (-not $HybridLatewarpCampaign) {
        New-FC4RuntimePair $nr $srSource $nrSource 'nvngx_dlssnr.dll' 58956912 $srHash 266424944 $nrHash
    }
    }
    if (-not $NrOnly) {
        $warpSource=Find-FC4PinnedRuntime @($LatewarpRuntimeDir) 'nvngx_latewarp.dll' 931952 $warpHash
        if (-not $warpSource) { throw 'Exact reviewed Latewarp DLL not found. Specify -NeuralRuntimeDir.' }
        $privateStrings+=@($warpSource)
        New-FC4RuntimePair $warp $srSource $warpSource 'nvngx_latewarp.dll' 58956912 $srHash 931952 $warpHash
    }
    if ($HybridLatewarpCampaign) {
        $triple=Join-Path $root 'runtime-hybrid-warp'
        $privateStrings+=@($triple)
        New-FC4HybridRuntimeSet $triple @(
            @{name='nvngx_dlss.dll';source=$srSource;bytes=58956912;sha256=$srHash},
            @{name='nvngx_dlssnr.dll';source=$nrSource;bytes=266424944;sha256=$nrHash},
            @{name='nvngx_latewarp.dll';source=$warpSource;bytes=931952;sha256=$warpHash}
        )
        $runtimeStaged=$true
        if (-not $StreamlineRoot) { $StreamlineRoot=Join-Path (Get-FC4WorkRoot) 'dependencies\streamline' }
        $StreamlineRoot=OrdinaryDirectory $StreamlineRoot
        $privateStrings+=@($StreamlineRoot)
        $slHead=& git -C $StreamlineRoot rev-parse HEAD
        if ($LASTEXITCODE -ne 0 -or ($slHead -join '').Trim() -ne '625db07d4bca5abc67d781c42af7e7fb0761f1b6') { throw 'Existing pinned Streamline headers required (same checkout as build_private_proxy.ps1).' }
        $slStatus=& git -C $StreamlineRoot status --porcelain --untracked-files=no
        if ($LASTEXITCODE -ne 0 -or $slStatus) { throw 'Streamline tracked headers must be clean.' }
        BuildChecked 'configure' @('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
            '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
            '-DFC4_NGX_FRAME_BACKEND=ON','-DFC4_NGX_HYBRID_PRE_CANDIDATE=ON',
            "-DSTREAMLINE_INCLUDE_DIR=$(Join-Path $StreamlineRoot 'include')")
        BuildChecked 'compile' @('--build',$build,'--config','Release','--target','fc4_ngx_hybrid_warp_qualification','--parallel','4')
        if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
        $exe=Join-Path $build 'hybrid-warp\Release\fc4_ngx_hybrid_warp_qualification.exe'
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected Hybrid qualification executable not produced.' }
        $built=$true
        $stop=$false
        foreach ($mode in @('sr','pre','post')) {
            $name="hybrid-latewarp-$mode"
            if ($stop) { $results.Add([ordered]@{name=$name;skipped='previous probe unsafe or timed out';positive=$false}); continue }
            $data=Join-Path $root "data-$name"
            $null=New-Item -ItemType Directory -Path $data
            $runtime=if ($mode -eq 'sr') { $warp } else { $triple }
            $stop=ExecuteProbe $name $exe @('--confirm-authorized-hybrid-warp-use',$mode,$guid.ToString(),$runtime,$data) 'hybrid_latewarp_qualification_positive'
        }
    } else {
    $runtimeStaged=$true
    Write-Host 'Requested pinned runtime pairs prepared.'
    $nrOptions=if ($NrD3D12) {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=OFF','-DFC4_NGX_NR_PUBLIC_EXECUTION=OFF','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=ON')
    } else {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=ON','-DFC4_NGX_NR_PUBLIC_EXECUTION=ON','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=OFF')
    }
    $nrDiscovery=if ($LatewarpDuniaOnly) { '-DFC4_NGX_NR_DISCOVERY=OFF' } else { '-DFC4_NGX_NR_DISCOVERY=ON' }
    if ($LatewarpDuniaOnly) { $nrOptions=@() }
    BuildChecked 'configure' (@('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
        '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
        $nrDiscovery,'-DFC4_NGX_LATEWARP_DISCOVERY=ON','-DFC4_NGX_LATEWARP_PUBLIC_EXECUTION=ON')+$nrOptions)
    $targets=@()
    if (-not $LatewarpDuniaOnly) { $targets+='fc4_private_nr_discovery' }
    if (-not $NrOnly) { $targets+= 'fc4_private_latewarp_discovery' }
    BuildChecked 'compile' (@('--build',$build,'--config','Release','--target')+$targets+@('--parallel','4'))
    if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
    $nrExe = Join-Path $build 'nr-discovery\Release\fc4_private_nr_discovery.exe'
    $warpExe = Join-Path $build 'latewarp-discovery\Release\fc4_private_latewarp_discovery.exe'
    $executables=@()
    if (-not $LatewarpDuniaOnly) { $executables+=$nrExe }
    if (-not $NrOnly) { $executables+=$warpExe }
    foreach ($exe in $executables) {
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected private executable not produced.' }
    }
    $built = $true
    $stop=$false
    if (-not $NrOnly) {
        $data = Join-Path $root 'data-latewarp'
        $null = New-Item -ItemType Directory -Path $data
        if ($LatewarpExternalHud) {
            $stop = ExecuteProbe 'latewarp-dunia-external-hud' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-external-hud') 'latewarp_dunia_external_hud_positive_only'
        } elseif ($LatewarpDuniaCampaign) {
            $stop = ExecuteProbe 'latewarp-dunia-grouped' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-grouped') 'latewarp_dunia_grouped_synthetic_positive_only'
        } elseif ($LatewarpDuniaOnly) {
            $stop = ExecuteProbe 'latewarp-dunia-reverse-z' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-reverse-z') 'latewarp_dunia_reverse_z_rotation_positive_only'
        } else {
            $stop = ExecuteProbe 'latewarp' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-public-d3d11') 'latewarp_public_synthetic_camera_response_positive_only'
        }
    } else { Write-Host 'NR-only continuation: Latewarp not repeated.' }
    $cases = if ($LatewarpDuniaOnly) { @() } elseif ($NrHybridCampaign) {
        @(
            @{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' },
            @{ name='nr12-pre-hdr'; mode='--hybrid-pre-hdr'; marker='nr_sr_hybrid_chain=pre_hdr synthetic=positive' },
            @{ name='nr12-post-hdr'; mode='--hybrid-post-hdr'; marker='nr_sr_hybrid_chain=post_hdr synthetic=positive' },
            @{ name='nr12-pre-ldr'; mode='--hybrid-pre-ldr'; marker='nr_sr_hybrid_chain=pre_ldr synthetic=positive' },
            @{ name='nr12-post-ldr'; mode='--hybrid-post-ldr'; marker='nr_sr_hybrid_chain=post_ldr synthetic=positive' }
        )
    } elseif ($NrSharedRoundTrip) {
        @(@{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' })
    } elseif ($NrSharedReturn) {
        @(@{ name='nr-shared-return'; mode='--nr-shared-return-d3d12'; marker='nr_d3d12_shared_return_positive_only' })
    } elseif ($NrD3D12) {
        @(@{ name='nr-d3d12-comparison'; mode='--compare-nr-public-d3d12'; marker='nr_d3d12_public_comparison_positive_only' })
    } else { @(
        @{ name='nr-independent'; mode='--evaluate-nr-sr-public-d3d11'; marker='nr_sr_d3d11_same_session_synthetic_coexistence_observed' },
        @{ name='nr-pre-hdr'; mode='--chain-pre-hdr-d3d11'; marker='nr_sr_d3d11_chain=pre_hdr synthetic=positive' },
        @{ name='nr-post-hdr'; mode='--chain-post-hdr-d3d11'; marker='nr_sr_d3d11_chain=post_hdr synthetic=positive' },
        @{ name='nr-pre-ldr'; mode='--chain-pre-ldr-d3d11'; marker='nr_sr_d3d11_chain=pre_ldr synthetic=positive' },
        @{ name='nr-post-ldr'; mode='--chain-post-ldr-d3d11'; marker='nr_sr_d3d11_chain=post_ldr synthetic=positive' }
    ) }
    $api=if ($NrD3D12) { 'd3d12' } else { 'd3d11' }
    foreach ($case in $cases) {
        if ($stop) { $results.Add([ordered]@{ name=$case.name; skipped='previous probe unsafe or timed out'; positive=$false }); continue }
        $data = Join-Path $root ('data-' + $case.name)
        $null = New-Item -ItemType Directory -Path $data
        $stop = ExecuteProbe $case.name $nrExe @('--confirm-authorized-nr-use',$api,$guid.ToString(),$nr,$data,$case.mode) $case.marker
    }
    } # original campaigns
} catch {
    $failure = Redact $_.Exception.Message
    Write-Warning $failure
} finally {
    $summary = [ordered]@{ schema=1; source_commit=$commit; runtime_pairs_staged=$runtimeStaged; hybrid_latewarp_campaign=[bool]$HybridLatewarpCampaign; nr_only=[bool]$NrOnly; latewarp_dunia_only=[bool]$LatewarpDuniaOnly; latewarp_dunia_campaign=[bool]$LatewarpDuniaCampaign; latewarp_external_hud=[bool]$LatewarpExternalHud; nr_d3d12_comparison=[bool]($NrD3D12 -and -not $NrSharedReturn -and -not $NrHybridCampaign); nr_hybrid_campaign=[bool]$NrHybridCampaign; nr_shared_return=[bool]($NrSharedReturn -and -not $NrSharedRoundTrip); nr_shared_roundtrip=[bool]$NrSharedRoundTrip; compiled=$built; game_verified=$false;
        scope=$(if ($HybridLatewarpCampaign) { 'actual hybrid backend SR-only/NR-pre/NR-post same D3D12 session with independent synthetic SDR identity and async rotation warp, next SR evaluation before readback, input preservation and shutdown; no game or actual SR-to-warp scene proof' } elseif ($LatewarpExternalHud) { 'isolated transparent-UI NGX Latewarp output -> original T41 SDR GPU compositor; no SR/NR execution or game proof' } elseif ($LatewarpDuniaCampaign) { 'same-session independent SR before/after Latewarp RH reverse-Z rotation/translation, fixed HUD, nonzero motion execution only; no game or late input proof' } elseif ($LatewarpDuniaOnly) { 'synthetic native D3D11 RH reverse-Z rotation reference; no NR, HUD, game or late input proof' } elseif ($NrHybridCampaign) { 'grouped synthetic shared roundtrip and combined D3D11/D3D12 NR/SR chains; no game or temporal proof' } elseif ($NrSharedRoundTrip) { 'synthetic D3D11 inputs -> D3D12 NR -> D3D11 shared readback; no SR or game' } elseif ($NrSharedReturn) { 'synthetic NR D3D12 direct shared output readback under D3D11; no SR or game' } elseif ($NrD3D12) { 'isolated synthetic D3D12 comparison only; no interop' } else { 'isolated synthetic native D3D11 execution only' }); failure=$failure; tests=@($results.ToArray()) }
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
$expectedCount=if ($HybridLatewarpCampaign) { 3 } elseif ($LatewarpDuniaOnly) { 1 } elseif ($NrHybridCampaign) { 5 } elseif ($NrD3D12) { 1 } elseif ($NrOnly) { 5 } else { 6 }
if ($results.Count -ne $expectedCount -or @($results | Where-Object { -not $_.positive }).Count) { throw 'Campaign incomplete or inconclusive; preserve and return the report.' }
 })
        $rotation=$false
        if ($rotations.Count -eq 1 -and $rotations[0] -cmatch '^hybrid_latewarp_rotation eligible=([0-9]+) matched=([0-9]+) -and $markerObserved -and ($null -eq $groupedEvidence -or $groupedEvidence.all_required)
    $results.Add([ordered]@{ name=$Name; exit_code=$code; timed_out=$timeout; process_exited=$result.Exited; output_complete=$result.OutputComplete; expected_marker_observed=$markerObserved; positive=$positive; stop_remaining=$stop; unsafe_marker_observed=[bool]$unsafe; grouped_evidence=$groupedEvidence })
    Write-Host "$Name exit=$code positive=$positive timeout=$timeout stop_remaining=$stop"
    return [bool]$stop
}
$built = $false
$failure = $null
try {
    # Match the exact previously reviewed runtime inventory. Do not substitute
    # a different version simply because the DLL name is correct.
    $srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
    $nrHash='2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f'
    $warpHash='4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2'
    $srSource=$null
    if ($ModDir) {
        $srSource=Find-FC4PinnedRuntime @($ModDir) 'nvngx_dlss.dll' 58956912 $srHash 6
    } else {
        $srSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_dlss.dll' 58956912 $srHash
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @($repo,'C:\Game\Far Cry 4\bin') 'nvngx_dlss.dll' 58956912 $srHash 6
        }
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @((Join-Path $sdk 'lib\Windows_x86_64\rel'),(Join-Path (Get-FC4WorkRoot) 'ngx-dll-extra'),(Join-Path (Get-FC4WorkRoot) 'builds'),(Get-FC4LegacyBuildRoot)) 'nvngx_dlss.dll' 58956912 $srHash 6
        }
    }
    if (-not $srSource) { throw 'Exact reviewed nvngx_dlss.dll not found in mod/SDK. Specify -ModDir containing the original reviewed SR DLL.' }
    $privateStrings+=@($srSource)
    if (-not $LatewarpDuniaOnly) {
    $nrSource=Find-FC4PinnedRuntime @($NrRuntimeDir) 'nvngx_dlssnr.dll' 266424944 $nrHash
    if (-not $nrSource) { throw 'Exact reviewed nvngx_dlssnr.dll not found. sl.dlss_nr.dll is not a substitute. Specify -NrRuntimeDir.' }
    $privateStrings+=@($srSource,$nrSource)
    if (-not $HybridLatewarpCampaign) {
        New-FC4RuntimePair $nr $srSource $nrSource 'nvngx_dlssnr.dll' 58956912 $srHash 266424944 $nrHash
    }
    }
    if (-not $NrOnly) {
        $warpSource=Find-FC4PinnedRuntime @($LatewarpRuntimeDir) 'nvngx_latewarp.dll' 931952 $warpHash
        if (-not $warpSource) { throw 'Exact reviewed Latewarp DLL not found. Specify -NeuralRuntimeDir.' }
        $privateStrings+=@($warpSource)
        New-FC4RuntimePair $warp $srSource $warpSource 'nvngx_latewarp.dll' 58956912 $srHash 931952 $warpHash
    }
    if ($HybridLatewarpCampaign) {
        $triple=Join-Path $root 'runtime-hybrid-warp'
        $privateStrings+=@($triple)
        New-FC4HybridRuntimeSet $triple @(
            @{name='nvngx_dlss.dll';source=$srSource;bytes=58956912;sha256=$srHash},
            @{name='nvngx_dlssnr.dll';source=$nrSource;bytes=266424944;sha256=$nrHash},
            @{name='nvngx_latewarp.dll';source=$warpSource;bytes=931952;sha256=$warpHash}
        )
        $runtimeStaged=$true
        if (-not $StreamlineRoot) { $StreamlineRoot=Join-Path (Get-FC4WorkRoot) 'dependencies\streamline' }
        $StreamlineRoot=OrdinaryDirectory $StreamlineRoot
        $privateStrings+=@($StreamlineRoot)
        $slHead=& git -C $StreamlineRoot rev-parse HEAD
        if ($LASTEXITCODE -ne 0 -or ($slHead -join '').Trim() -ne '625db07d4bca5abc67d781c42af7e7fb0761f1b6') { throw 'Existing pinned Streamline headers required (same checkout as build_private_proxy.ps1).' }
        $slStatus=& git -C $StreamlineRoot status --porcelain --untracked-files=no
        if ($LASTEXITCODE -ne 0 -or $slStatus) { throw 'Streamline tracked headers must be clean.' }
        BuildChecked 'configure' @('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
            '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
            '-DFC4_NGX_FRAME_BACKEND=ON','-DFC4_NGX_HYBRID_PRE_CANDIDATE=ON',
            "-DSTREAMLINE_INCLUDE_DIR=$(Join-Path $StreamlineRoot 'include')")
        BuildChecked 'compile' @('--build',$build,'--config','Release','--target','fc4_ngx_hybrid_warp_qualification','--parallel','4')
        if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
        $exe=Join-Path $build 'hybrid-warp\Release\fc4_ngx_hybrid_warp_qualification.exe'
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected Hybrid qualification executable not produced.' }
        $built=$true
        $stop=$false
        foreach ($mode in @('sr','pre','post')) {
            $name="hybrid-latewarp-$mode"
            if ($stop) { $results.Add([ordered]@{name=$name;skipped='previous probe unsafe or timed out';positive=$false}); continue }
            $data=Join-Path $root "data-$name"
            $null=New-Item -ItemType Directory -Path $data
            $runtime=if ($mode -eq 'sr') { $warp } else { $triple }
            $stop=ExecuteProbe $name $exe @('--confirm-authorized-hybrid-warp-use',$mode,$guid.ToString(),$runtime,$data) 'hybrid_latewarp_qualification_positive'
        }
    } else {
    $runtimeStaged=$true
    Write-Host 'Requested pinned runtime pairs prepared.'
    $nrOptions=if ($NrD3D12) {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=OFF','-DFC4_NGX_NR_PUBLIC_EXECUTION=OFF','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=ON')
    } else {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=ON','-DFC4_NGX_NR_PUBLIC_EXECUTION=ON','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=OFF')
    }
    $nrDiscovery=if ($LatewarpDuniaOnly) { '-DFC4_NGX_NR_DISCOVERY=OFF' } else { '-DFC4_NGX_NR_DISCOVERY=ON' }
    if ($LatewarpDuniaOnly) { $nrOptions=@() }
    BuildChecked 'configure' (@('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
        '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
        $nrDiscovery,'-DFC4_NGX_LATEWARP_DISCOVERY=ON','-DFC4_NGX_LATEWARP_PUBLIC_EXECUTION=ON')+$nrOptions)
    $targets=@()
    if (-not $LatewarpDuniaOnly) { $targets+='fc4_private_nr_discovery' }
    if (-not $NrOnly) { $targets+= 'fc4_private_latewarp_discovery' }
    BuildChecked 'compile' (@('--build',$build,'--config','Release','--target')+$targets+@('--parallel','4'))
    if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
    $nrExe = Join-Path $build 'nr-discovery\Release\fc4_private_nr_discovery.exe'
    $warpExe = Join-Path $build 'latewarp-discovery\Release\fc4_private_latewarp_discovery.exe'
    $executables=@()
    if (-not $LatewarpDuniaOnly) { $executables+=$nrExe }
    if (-not $NrOnly) { $executables+=$warpExe }
    foreach ($exe in $executables) {
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected private executable not produced.' }
    }
    $built = $true
    $stop=$false
    if (-not $NrOnly) {
        $data = Join-Path $root 'data-latewarp'
        $null = New-Item -ItemType Directory -Path $data
        if ($LatewarpExternalHud) {
            $stop = ExecuteProbe 'latewarp-dunia-external-hud' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-external-hud') 'latewarp_dunia_external_hud_positive_only'
        } elseif ($LatewarpDuniaCampaign) {
            $stop = ExecuteProbe 'latewarp-dunia-grouped' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-grouped') 'latewarp_dunia_grouped_synthetic_positive_only'
        } elseif ($LatewarpDuniaOnly) {
            $stop = ExecuteProbe 'latewarp-dunia-reverse-z' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-reverse-z') 'latewarp_dunia_reverse_z_rotation_positive_only'
        } else {
            $stop = ExecuteProbe 'latewarp' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-public-d3d11') 'latewarp_public_synthetic_camera_response_positive_only'
        }
    } else { Write-Host 'NR-only continuation: Latewarp not repeated.' }
    $cases = if ($LatewarpDuniaOnly) { @() } elseif ($NrHybridCampaign) {
        @(
            @{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' },
            @{ name='nr12-pre-hdr'; mode='--hybrid-pre-hdr'; marker='nr_sr_hybrid_chain=pre_hdr synthetic=positive' },
            @{ name='nr12-post-hdr'; mode='--hybrid-post-hdr'; marker='nr_sr_hybrid_chain=post_hdr synthetic=positive' },
            @{ name='nr12-pre-ldr'; mode='--hybrid-pre-ldr'; marker='nr_sr_hybrid_chain=pre_ldr synthetic=positive' },
            @{ name='nr12-post-ldr'; mode='--hybrid-post-ldr'; marker='nr_sr_hybrid_chain=post_ldr synthetic=positive' }
        )
    } elseif ($NrSharedRoundTrip) {
        @(@{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' })
    } elseif ($NrSharedReturn) {
        @(@{ name='nr-shared-return'; mode='--nr-shared-return-d3d12'; marker='nr_d3d12_shared_return_positive_only' })
    } elseif ($NrD3D12) {
        @(@{ name='nr-d3d12-comparison'; mode='--compare-nr-public-d3d12'; marker='nr_d3d12_public_comparison_positive_only' })
    } else { @(
        @{ name='nr-independent'; mode='--evaluate-nr-sr-public-d3d11'; marker='nr_sr_d3d11_same_session_synthetic_coexistence_observed' },
        @{ name='nr-pre-hdr'; mode='--chain-pre-hdr-d3d11'; marker='nr_sr_d3d11_chain=pre_hdr synthetic=positive' },
        @{ name='nr-post-hdr'; mode='--chain-post-hdr-d3d11'; marker='nr_sr_d3d11_chain=post_hdr synthetic=positive' },
        @{ name='nr-pre-ldr'; mode='--chain-pre-ldr-d3d11'; marker='nr_sr_d3d11_chain=pre_ldr synthetic=positive' },
        @{ name='nr-post-ldr'; mode='--chain-post-ldr-d3d11'; marker='nr_sr_d3d11_chain=post_ldr synthetic=positive' }
    ) }
    $api=if ($NrD3D12) { 'd3d12' } else { 'd3d11' }
    foreach ($case in $cases) {
        if ($stop) { $results.Add([ordered]@{ name=$case.name; skipped='previous probe unsafe or timed out'; positive=$false }); continue }
        $data = Join-Path $root ('data-' + $case.name)
        $null = New-Item -ItemType Directory -Path $data
        $stop = ExecuteProbe $case.name $nrExe @('--confirm-authorized-nr-use',$api,$guid.ToString(),$nr,$data,$case.mode) $case.marker
    }
    } # original campaigns
} catch {
    $failure = Redact $_.Exception.Message
    Write-Warning $failure
} finally {
    $summary = [ordered]@{ schema=1; source_commit=$commit; runtime_pairs_staged=$runtimeStaged; hybrid_latewarp_campaign=[bool]$HybridLatewarpCampaign; nr_only=[bool]$NrOnly; latewarp_dunia_only=[bool]$LatewarpDuniaOnly; latewarp_dunia_campaign=[bool]$LatewarpDuniaCampaign; latewarp_external_hud=[bool]$LatewarpExternalHud; nr_d3d12_comparison=[bool]($NrD3D12 -and -not $NrSharedReturn -and -not $NrHybridCampaign); nr_hybrid_campaign=[bool]$NrHybridCampaign; nr_shared_return=[bool]($NrSharedReturn -and -not $NrSharedRoundTrip); nr_shared_roundtrip=[bool]$NrSharedRoundTrip; compiled=$built; game_verified=$false;
        scope=$(if ($HybridLatewarpCampaign) { 'actual hybrid backend SR-only/NR-pre/NR-post same D3D12 session with independent synthetic SDR identity and async rotation warp, next SR evaluation before readback, input preservation and shutdown; no game or actual SR-to-warp scene proof' } elseif ($LatewarpExternalHud) { 'isolated transparent-UI NGX Latewarp output -> original T41 SDR GPU compositor; no SR/NR execution or game proof' } elseif ($LatewarpDuniaCampaign) { 'same-session independent SR before/after Latewarp RH reverse-Z rotation/translation, fixed HUD, nonzero motion execution only; no game or late input proof' } elseif ($LatewarpDuniaOnly) { 'synthetic native D3D11 RH reverse-Z rotation reference; no NR, HUD, game or late input proof' } elseif ($NrHybridCampaign) { 'grouped synthetic shared roundtrip and combined D3D11/D3D12 NR/SR chains; no game or temporal proof' } elseif ($NrSharedRoundTrip) { 'synthetic D3D11 inputs -> D3D12 NR -> D3D11 shared readback; no SR or game' } elseif ($NrSharedReturn) { 'synthetic NR D3D12 direct shared output readback under D3D11; no SR or game' } elseif ($NrD3D12) { 'isolated synthetic D3D12 comparison only; no interop' } else { 'isolated synthetic native D3D11 execution only' }); failure=$failure; tests=@($results.ToArray()) }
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
$expectedCount=if ($HybridLatewarpCampaign) { 3 } elseif ($LatewarpDuniaOnly) { 1 } elseif ($NrHybridCampaign) { 5 } elseif ($NrD3D12) { 1 } elseif ($NrOnly) { 5 } else { 6 }
if ($results.Count -ne $expectedCount -or @($results | Where-Object { -not $_.positive }).Count) { throw 'Campaign incomplete or inconclusive; preserve and return the report.' }
) {
            $eligible=[long]$Matches[1];$matched=[long]$Matches[2]
            $rotation=$eligible -gt 20736 -and $eligible -le 2073600 -and $matched -le $eligible -and $matched*100 -ge $eligible*80
        }
        $groupedEvidence=[ordered]@{sr_before=$before;sr_after_async=$after;identity=$identity;rotation=$rotation;all_required=($before -and $after -and $identity -and $rotation)}
    }
    $positive = -not $stop -and $code -eq 0 -and $markerObserved -and ($null -eq $groupedEvidence -or $groupedEvidence.all_required)
    $results.Add([ordered]@{ name=$Name; exit_code=$code; timed_out=$timeout; process_exited=$result.Exited; output_complete=$result.OutputComplete; expected_marker_observed=$markerObserved; positive=$positive; stop_remaining=$stop; unsafe_marker_observed=[bool]$unsafe; grouped_evidence=$groupedEvidence })
    Write-Host "$Name exit=$code positive=$positive timeout=$timeout stop_remaining=$stop"
    return [bool]$stop
}
$built = $false
$failure = $null
try {
    # Match the exact previously reviewed runtime inventory. Do not substitute
    # a different version simply because the DLL name is correct.
    $srHash='d00b5b0ab29c3ca101b70c3a5ecb3a01b7ef33766a3383a28a18623083e6123e'
    $nrHash='2bc19bc09a7b89dd44f73e2ac0108fcc586e2154bdd0830f242f4f040e28789f'
    $warpHash='4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2'
    $srSource=$null
    if ($ModDir) {
        $srSource=Find-FC4PinnedRuntime @($ModDir) 'nvngx_dlss.dll' 58956912 $srHash 6
    } else {
        $srSource=Find-FC4PinnedRuntime @($NeuralRuntimeDir) 'nvngx_dlss.dll' 58956912 $srHash
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @($repo,'C:\Game\Far Cry 4\bin') 'nvngx_dlss.dll' 58956912 $srHash 6
        }
        if (-not $srSource) {
            $srSource=Find-FC4PinnedRuntime @((Join-Path $sdk 'lib\Windows_x86_64\rel'),(Join-Path (Get-FC4WorkRoot) 'ngx-dll-extra'),(Join-Path (Get-FC4WorkRoot) 'builds'),(Get-FC4LegacyBuildRoot)) 'nvngx_dlss.dll' 58956912 $srHash 6
        }
    }
    if (-not $srSource) { throw 'Exact reviewed nvngx_dlss.dll not found in mod/SDK. Specify -ModDir containing the original reviewed SR DLL.' }
    $privateStrings+=@($srSource)
    if (-not $LatewarpDuniaOnly) {
    $nrSource=Find-FC4PinnedRuntime @($NrRuntimeDir) 'nvngx_dlssnr.dll' 266424944 $nrHash
    if (-not $nrSource) { throw 'Exact reviewed nvngx_dlssnr.dll not found. sl.dlss_nr.dll is not a substitute. Specify -NrRuntimeDir.' }
    $privateStrings+=@($srSource,$nrSource)
    if (-not $HybridLatewarpCampaign) {
        New-FC4RuntimePair $nr $srSource $nrSource 'nvngx_dlssnr.dll' 58956912 $srHash 266424944 $nrHash
    }
    }
    if (-not $NrOnly) {
        $warpSource=Find-FC4PinnedRuntime @($LatewarpRuntimeDir) 'nvngx_latewarp.dll' 931952 $warpHash
        if (-not $warpSource) { throw 'Exact reviewed Latewarp DLL not found. Specify -NeuralRuntimeDir.' }
        $privateStrings+=@($warpSource)
        New-FC4RuntimePair $warp $srSource $warpSource 'nvngx_latewarp.dll' 58956912 $srHash 931952 $warpHash
    }
    if ($HybridLatewarpCampaign) {
        $triple=Join-Path $root 'runtime-hybrid-warp'
        $privateStrings+=@($triple)
        New-FC4HybridRuntimeSet $triple @(
            @{name='nvngx_dlss.dll';source=$srSource;bytes=58956912;sha256=$srHash},
            @{name='nvngx_dlssnr.dll';source=$nrSource;bytes=266424944;sha256=$nrHash},
            @{name='nvngx_latewarp.dll';source=$warpSource;bytes=931952;sha256=$warpHash}
        )
        $runtimeStaged=$true
        if (-not $StreamlineRoot) { $StreamlineRoot=Join-Path (Get-FC4WorkRoot) 'dependencies\streamline' }
        $StreamlineRoot=OrdinaryDirectory $StreamlineRoot
        $privateStrings+=@($StreamlineRoot)
        $slHead=& git -C $StreamlineRoot rev-parse HEAD
        if ($LASTEXITCODE -ne 0 -or ($slHead -join '').Trim() -ne '625db07d4bca5abc67d781c42af7e7fb0761f1b6') { throw 'Existing pinned Streamline headers required (same checkout as build_private_proxy.ps1).' }
        $slStatus=& git -C $StreamlineRoot status --porcelain --untracked-files=no
        if ($LASTEXITCODE -ne 0 -or $slStatus) { throw 'Streamline tracked headers must be clean.' }
        BuildChecked 'configure' @('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
            '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
            '-DFC4_NGX_FRAME_BACKEND=ON','-DFC4_NGX_HYBRID_PRE_CANDIDATE=ON',
            "-DSTREAMLINE_INCLUDE_DIR=$(Join-Path $StreamlineRoot 'include')")
        BuildChecked 'compile' @('--build',$build,'--config','Release','--target','fc4_ngx_hybrid_warp_qualification','--parallel','4')
        if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
        $exe=Join-Path $build 'hybrid-warp\Release\fc4_ngx_hybrid_warp_qualification.exe'
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected Hybrid qualification executable not produced.' }
        $built=$true
        $stop=$false
        foreach ($mode in @('sr','pre','post')) {
            $name="hybrid-latewarp-$mode"
            if ($stop) { $results.Add([ordered]@{name=$name;skipped='previous probe unsafe or timed out';positive=$false}); continue }
            $data=Join-Path $root "data-$name"
            $null=New-Item -ItemType Directory -Path $data
            $runtime=if ($mode -eq 'sr') { $warp } else { $triple }
            $stop=ExecuteProbe $name $exe @('--confirm-authorized-hybrid-warp-use',$mode,$guid.ToString(),$runtime,$data) 'hybrid_latewarp_qualification_positive'
        }
    } else {
    $runtimeStaged=$true
    Write-Host 'Requested pinned runtime pairs prepared.'
    $nrOptions=if ($NrD3D12) {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=OFF','-DFC4_NGX_NR_PUBLIC_EXECUTION=OFF','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=ON')
    } else {
        @('-DFC4_NGX_NR_NATIVE11_ONLY=ON','-DFC4_NGX_NR_PUBLIC_EXECUTION=ON','-DFC4_NGX_NR_PUBLIC_D3D12_COMPARISON=OFF')
    }
    $nrDiscovery=if ($LatewarpDuniaOnly) { '-DFC4_NGX_NR_DISCOVERY=OFF' } else { '-DFC4_NGX_NR_DISCOVERY=ON' }
    if ($LatewarpDuniaOnly) { $nrOptions=@() }
    BuildChecked 'configure' (@('-S',(Join-Path $repo 'private-ngx'),'-B',$build,'-A','x64',
        '-DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON',"-DFC4_NGX_SDK_ROOT=$sdk",
        $nrDiscovery,'-DFC4_NGX_LATEWARP_DISCOVERY=ON','-DFC4_NGX_LATEWARP_PUBLIC_EXECUTION=ON')+$nrOptions)
    $targets=@()
    if (-not $LatewarpDuniaOnly) { $targets+='fc4_private_nr_discovery' }
    if (-not $NrOnly) { $targets+= 'fc4_private_latewarp_discovery' }
    BuildChecked 'compile' (@('--build',$build,'--config','Release','--target')+$targets+@('--parallel','4'))
    if ((GitText @('rev-parse','HEAD')) -ne $commit -or (GitText @('status','--porcelain','--untracked-files=no'))) { throw 'Source changed during build.' }
    $nrExe = Join-Path $build 'nr-discovery\Release\fc4_private_nr_discovery.exe'
    $warpExe = Join-Path $build 'latewarp-discovery\Release\fc4_private_latewarp_discovery.exe'
    $executables=@()
    if (-not $LatewarpDuniaOnly) { $executables+=$nrExe }
    if (-not $NrOnly) { $executables+=$warpExe }
    foreach ($exe in $executables) {
        if (-not (Test-Path -LiteralPath $exe -PathType Leaf)) { throw 'Expected private executable not produced.' }
    }
    $built = $true
    $stop=$false
    if (-not $NrOnly) {
        $data = Join-Path $root 'data-latewarp'
        $null = New-Item -ItemType Directory -Path $data
        if ($LatewarpExternalHud) {
            $stop = ExecuteProbe 'latewarp-dunia-external-hud' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-external-hud') 'latewarp_dunia_external_hud_positive_only'
        } elseif ($LatewarpDuniaCampaign) {
            $stop = ExecuteProbe 'latewarp-dunia-grouped' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-grouped') 'latewarp_dunia_grouped_synthetic_positive_only'
        } elseif ($LatewarpDuniaOnly) {
            $stop = ExecuteProbe 'latewarp-dunia-reverse-z' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-dunia-reverse-z') 'latewarp_dunia_reverse_z_rotation_positive_only'
        } else {
            $stop = ExecuteProbe 'latewarp' $warpExe @('--confirm-authorized-latewarp-use',$guid.ToString(),$warp,$data,'--evaluate-public-d3d11') 'latewarp_public_synthetic_camera_response_positive_only'
        }
    } else { Write-Host 'NR-only continuation: Latewarp not repeated.' }
    $cases = if ($LatewarpDuniaOnly) { @() } elseif ($NrHybridCampaign) {
        @(
            @{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' },
            @{ name='nr12-pre-hdr'; mode='--hybrid-pre-hdr'; marker='nr_sr_hybrid_chain=pre_hdr synthetic=positive' },
            @{ name='nr12-post-hdr'; mode='--hybrid-post-hdr'; marker='nr_sr_hybrid_chain=post_hdr synthetic=positive' },
            @{ name='nr12-pre-ldr'; mode='--hybrid-pre-ldr'; marker='nr_sr_hybrid_chain=pre_ldr synthetic=positive' },
            @{ name='nr12-post-ldr'; mode='--hybrid-post-ldr'; marker='nr_sr_hybrid_chain=post_ldr synthetic=positive' }
        )
    } elseif ($NrSharedRoundTrip) {
        @(@{ name='nr-shared-roundtrip'; mode='--nr-shared-roundtrip-d3d12'; marker='nr_d3d12_shared_roundtrip_positive_only' })
    } elseif ($NrSharedReturn) {
        @(@{ name='nr-shared-return'; mode='--nr-shared-return-d3d12'; marker='nr_d3d12_shared_return_positive_only' })
    } elseif ($NrD3D12) {
        @(@{ name='nr-d3d12-comparison'; mode='--compare-nr-public-d3d12'; marker='nr_d3d12_public_comparison_positive_only' })
    } else { @(
        @{ name='nr-independent'; mode='--evaluate-nr-sr-public-d3d11'; marker='nr_sr_d3d11_same_session_synthetic_coexistence_observed' },
        @{ name='nr-pre-hdr'; mode='--chain-pre-hdr-d3d11'; marker='nr_sr_d3d11_chain=pre_hdr synthetic=positive' },
        @{ name='nr-post-hdr'; mode='--chain-post-hdr-d3d11'; marker='nr_sr_d3d11_chain=post_hdr synthetic=positive' },
        @{ name='nr-pre-ldr'; mode='--chain-pre-ldr-d3d11'; marker='nr_sr_d3d11_chain=pre_ldr synthetic=positive' },
        @{ name='nr-post-ldr'; mode='--chain-post-ldr-d3d11'; marker='nr_sr_d3d11_chain=post_ldr synthetic=positive' }
    ) }
    $api=if ($NrD3D12) { 'd3d12' } else { 'd3d11' }
    foreach ($case in $cases) {
        if ($stop) { $results.Add([ordered]@{ name=$case.name; skipped='previous probe unsafe or timed out'; positive=$false }); continue }
        $data = Join-Path $root ('data-' + $case.name)
        $null = New-Item -ItemType Directory -Path $data
        $stop = ExecuteProbe $case.name $nrExe @('--confirm-authorized-nr-use',$api,$guid.ToString(),$nr,$data,$case.mode) $case.marker
    }
    } # original campaigns
} catch {
    $failure = Redact $_.Exception.Message
    Write-Warning $failure
} finally {
    $summary = [ordered]@{ schema=1; source_commit=$commit; runtime_pairs_staged=$runtimeStaged; hybrid_latewarp_campaign=[bool]$HybridLatewarpCampaign; nr_only=[bool]$NrOnly; latewarp_dunia_only=[bool]$LatewarpDuniaOnly; latewarp_dunia_campaign=[bool]$LatewarpDuniaCampaign; latewarp_external_hud=[bool]$LatewarpExternalHud; nr_d3d12_comparison=[bool]($NrD3D12 -and -not $NrSharedReturn -and -not $NrHybridCampaign); nr_hybrid_campaign=[bool]$NrHybridCampaign; nr_shared_return=[bool]($NrSharedReturn -and -not $NrSharedRoundTrip); nr_shared_roundtrip=[bool]$NrSharedRoundTrip; compiled=$built; game_verified=$false;
        scope=$(if ($HybridLatewarpCampaign) { 'actual hybrid backend SR-only/NR-pre/NR-post same D3D12 session with independent synthetic SDR identity and async rotation warp, next SR evaluation before readback, input preservation and shutdown; no game or actual SR-to-warp scene proof' } elseif ($LatewarpExternalHud) { 'isolated transparent-UI NGX Latewarp output -> original T41 SDR GPU compositor; no SR/NR execution or game proof' } elseif ($LatewarpDuniaCampaign) { 'same-session independent SR before/after Latewarp RH reverse-Z rotation/translation, fixed HUD, nonzero motion execution only; no game or late input proof' } elseif ($LatewarpDuniaOnly) { 'synthetic native D3D11 RH reverse-Z rotation reference; no NR, HUD, game or late input proof' } elseif ($NrHybridCampaign) { 'grouped synthetic shared roundtrip and combined D3D11/D3D12 NR/SR chains; no game or temporal proof' } elseif ($NrSharedRoundTrip) { 'synthetic D3D11 inputs -> D3D12 NR -> D3D11 shared readback; no SR or game' } elseif ($NrSharedReturn) { 'synthetic NR D3D12 direct shared output readback under D3D11; no SR or game' } elseif ($NrD3D12) { 'isolated synthetic D3D12 comparison only; no interop' } else { 'isolated synthetic native D3D11 execution only' }); failure=$failure; tests=@($results.ToArray()) }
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
$expectedCount=if ($HybridLatewarpCampaign) { 3 } elseif ($LatewarpDuniaOnly) { 1 } elseif ($NrHybridCampaign) { 5 } elseif ($NrD3D12) { 1 } elseif ($NrOnly) { 5 } else { 6 }
if ($results.Count -ne $expectedCount -or @($results | Where-Object { -not $_.positive }).Count) { throw 'Campaign incomplete or inconclusive; preserve and return the report.' }
