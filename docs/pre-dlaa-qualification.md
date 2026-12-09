# A61/A62 — private pre-DLAA qualification

This is an owner-operated diagnostic, not a release or activation gate. Build the matched private Windows DLLs with the authorized SDK and the current source commit, using the existing private build procedure. Do not install unverified artifacts. No NGX evaluation or publication occurs in this campaign.

One command, after preparing the existing private build:

```powershell
python audit/private_ngx_trial.py run "<GAME_BIN>" --build "<PRIVATE_BUILD>" --confirm-experimental --pre-dlaa-qualification
```

The program requests your own authorized project GUID and the existing per-launch safety confirmations. It runs the 12 labelled scenes in `coverage_campaign_audit.SCENES` in coverage-only mode first, then the same scenes in jitter-only mode, only after all coverage gates pass. Each scene is a separate process so owner labels are not inferred from game state. Stop immediately on anomalies. Missing DLC or a scene with no observable main-depth activity is not a pass.

A61: at least 594/600 sealed selected Presents in a contiguous window AND at least 99% cumulative sampled selected coverage, observed nonzero CPU patch without modified submission. A62: existing 600+600 native/shifted completion marker and counters; nonzero preflight and submitted patch evidence in increasing interval/ordinal order; no NGX evaluation. Both require same build identity, clean exit, complete rollback, no matching crash event, no lost query proof or raster abort, no captured camera mismatch, and owner visual confirmation. A failed stage stops the sequence and produces a partial report. The older 95% experimental base runner is unchanged.

Return only the generated private qualification JSON. Keep outside repository and game folder; never commit original game data. This does not prove GPU raster equivalence, motion semantics, all scene paths, or DLAA/DLSS readiness. A61 and A62 remain unverified until actual game sessions pass.

Evidence integrity: native streak resets before arming are permitted only within physically possible Present deltas. Once armed, resets are invalid. Patch witnesses must match the process/thread of the native coverage or jitter-completion marker. Existing unreadable camera evidence is not treated as absent. A61 also requires zero copy joins. These checks do not certify actual GPU rasterization.

Since pass 38, A61/A62 directly attach the existing combined geometry route with rejecting temporal sinks, without starting NGX or creating the native session's private textures. The existing trusted SDK runtime and receipt are still required by the launcher. A fresh report must include a same-process/thread `host_qualification_no_sdk` marker; any SDK-start or unexpected temporal-callback marker is a refusal. Previous qualification reports cannot satisfy this new gate. Private compilation and actual game execution remain required.

Pass 41 adds optional cumulative CPU callback timing to A61/A62 reports. One in 128 projection callbacks per phase is measured, separately for preflight and submission; submission includes the original synchronous Draw CPU call if issued. First eight 600-Present milestones only. No new GPU queries, no per-draw logging, no qualification criterion based on timing. These are sampled wall times, not full hook overhead, GPU time or an FPS benchmark.

## Windows PowerShell prerequisites

Owner instruction (2026-12-09): always include the session-only execution-policy bypass and CMake detection in complete PowerShell command blocks supplied to the owner. Do not assume the standard standalone CMake installation exists. The owner's shell previously failed with PSSecurityException and then CommandNotFoundException. Visual Studio's bundled CMake can be discovered using vswhere.

```powershell
Set-ExecutionPolicy -Scope Process -ExecutionPolicy Bypass -Force
$cmake = Get-Command cmake.exe -ErrorAction SilentlyContinue
if (-not $cmake) {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    $cmakePath = $null
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $cmakePath = & $vswhere -latest -products '*' -find '**\CMake\bin\cmake.exe' | Select-Object -First 1
    }
    if (-not $cmakePath) {
        $standard = Join-Path $env:ProgramFiles 'CMake\bin\cmake.exe'
        if (Test-Path -LiteralPath $standard -PathType Leaf) { $cmakePath = $standard }
    }
    if (-not $cmakePath -or -not (Test-Path -LiteralPath $cmakePath -PathType Leaf)) { throw "CMake introuvable : verifier Visual Studio / CMake." }
    $env:Path = "$(Split-Path -Parent $cmakePath);$env:Path"
}
cmake --version
if ($LASTEXITCODE -ne 0) { throw "CMake failed." }
```

Run only trusted project scripts from a clean checkout. The bypass and PATH changes apply only to the current PowerShell session. Repeat this preamble in new sessions, including before private builds. The user's exact CMake executable location is not yet confirmed.

## Collect the updated corpus first

From the clean repository, on the game PC (Windows x64 MSVC/CMake/Python; no MinHook or NVIDIA SDK required for the corpus-only build):

```powershell
.\audit\run_shader_corpus.ps1 -GameRoot "<GAME_ROOT>" -MaxEntryMiB 256
```

Optional `-Previous` and `-Blockers` accept the previous private JSON reports. Use 512 MiB only if the machine has enough available RAM; this is a per-resource budget, not a process memory bound. A nonzero exit can indicate an incomplete archive scan with valid partial reports. Return the compact summary first; do not commit game data. The wrapper has not been exercised on the owner PC. Boundary hashes and self-test are not binary-to-source attestation.

## Deliberate pauses and resumption (pass 44)

After a successful numeric gate, complete rollback and your visual confirmation, answer `n` to the next-scene prompt to save a schema-2 paused report. Keep all original `trial-*/trial-report.json` files under that same private build. Resume only on the same unchanged source/build/game installation, PC, driver, DLC and graphics settings:

```powershell
python audit/private_ngx_trial.py run "<GAME_BIN>" --build "<PRIVATE_BUILD>" --confirm-experimental --pre-dlaa-qualification --resume "<PAUSED_REPORT_JSON>"
```

Resume rereads the original reports and recomputes the numeric gates for the ordered prefix, before continuing with the next scene. No reuse of failed, cancelled, unconfirmed or previous-schema campaigns. A different source commit requires a fresh build and campaign. This checks local consistency, not authenticity of human observations or all game assets. No NGX evaluation or release permission is introduced.

Pass 45: runtime and host marker records require complete line framing. Any existing NGX evaluation or compose log is contradictory to qualification-only mode, including unreadable logs. Coverage-only rejects explicit modified-submission markers. These checks supplement numeric and owner-observation gates, never grant DLAA activation.

Pass 46: the wrapper configures FC4_CORPUS_ONLY, builds only offline_shader_corpus.exe, and does not fetch or build MinHook. The private runtime compilation still requires the authorized SDK and pinned dependencies. Use the game root containing data_win32. Start with the updated corpus summary before launching any private trial.
