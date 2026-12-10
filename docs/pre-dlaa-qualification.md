# A61/A62 — private pre-DLAA qualification

**Scope notice (2026-12-10):** this is the strict qualification procedure, deferred while the explicitly authorized `prototype-live` base-campaign experiment pursues first joined DLAA publication. CI842 is green at `cb254b3bd44d76f1f3725c7fc6843260223835c1`; private compilation and five targeted fixtures remain prerequisites to that short trial. Consult [current handoff](session-handoff.md) for the actual next step. Do not run the 14-session campaign or DLC now; all strict thresholds below remain unchanged.

This is an owner-operated diagnostic, not a release or activation gate. Build the matched private Windows DLLs with the authorized SDK and the current source commit, using the existing private build procedure. Do not install unverified artifacts. No NGX evaluation or publication occurs in this campaign.

One command, after preparing the existing private build:

```powershell
python audit/private_ngx_trial.py run "<GAME_BIN>" --build "<PRIVATE_BUILD>" --confirm-experimental --pre-dlaa-qualification
```

The program requests your own authorized project GUID and the existing per-launch safety confirmations. It runs seven active 3D base-campaign scenes (day, night/weather, interiors, vehicles, water, combat, active 3D minigames) in coverage-only mode first, then the same seven in jitter-only mode, only after all coverage gates pass. Fourteen separate processes, no DLC. Owner labels are not inferred from game state. Stop immediately on anomalies; a requested numeric scene with no observable main-depth activity is not a pass. Menus/map and cinematics are explicitly deferred visual/stability checks for A63, not numeric passes or waived acceptance. DLC qualification must follow actual stable base DLAA, in a distinct later campaign. The historical census retains all twelve labels.

A61: at least 594/600 sealed selected Presents in a contiguous window AND at least 99% cumulative sampled selected coverage, observed nonzero CPU patch without modified submission. A62: existing 600+600 native/shifted completion marker and counters; nonzero preflight and submitted patch evidence in increasing interval/ordinal order; no NGX evaluation. Both require same build identity, clean exit, complete rollback, no matching crash event, no lost query proof or raster abort, no captured camera mismatch, and owner visual confirmation. A failed stage stops the sequence and produces a partial report. The older 95% experimental base runner is unchanged and cannot establish A61/A62 acceptance. A63 still requires a dedicated nonredundant functional handoff; do not launch the historical grouped DLC runner as a substitute.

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

## Corpus collection (historical — already completed)

The owner scan and compact summary have already been received; do not repeat. Historical command for a future justified collection only (Windows x64 MSVC/CMake/Python; no MinHook or NVIDIA SDK required):

```powershell
.\audit\run_shader_corpus.ps1 -GameRoot "<GAME_ROOT>" -MaxEntryMiB 256
```

Optional `-Previous` and `-Blockers` accept the previous private JSON reports. Use 512 MiB only if the machine has enough available RAM; this is a per-resource budget, not a process memory bound. A nonzero exit can indicate an incomplete archive scan with valid partial reports. Return the compact summary first; do not commit game data. The wrapper has been exercised on the owner PC; two incomplete archives remain. Boundary hashes and self-test are not binary-to-source attestation.

## Deliberate pauses and resumption (pass 44)

After a successful numeric gate, complete rollback and your visual confirmation, answer `n` to the next-scene prompt to save a schema-3 base-only paused report. Keep all original `trial-*/trial-report.json` files under that same private build. Resume only on the same unchanged source/build/game installation, PC, driver, DLC and graphics settings:

```powershell
python audit/private_ngx_trial.py run "<GAME_BIN>" --build "<PRIVATE_BUILD>" --confirm-experimental --pre-dlaa-qualification --resume "<PAUSED_REPORT_JSON>"
```

Resume rereads the original reports and recomputes the numeric gates for the ordered prefix, before continuing with the next scene. No reuse of failed, cancelled, unconfirmed or previous-schema campaigns. A different source commit requires a fresh build and campaign. This checks local consistency, not authenticity of human observations or all game assets. No NGX evaluation or release permission is introduced.

Pass 45: runtime and host marker records require complete line framing. Any existing NGX evaluation or compose log is contradictory to qualification-only mode, including unreadable logs. Coverage-only rejects explicit modified-submission markers. These checks supplement numeric and owner-observation gates, never grant DLAA activation.

Pass 46: the wrapper configures FC4_CORPUS_ONLY, builds only offline_shader_corpus.exe, and does not fetch or build MinHook. The private runtime compilation still requires the authorized SDK and pinned dependencies. Use the game root containing data_win32. Start with the updated corpus summary before launching any private trial.

Pass 48: STATUS-02 numeric scope corrected. Schema 3 binds the exact seven-scene plan and explicit unverified deferred visual/DLC fields. Schema 2 global checkpoints are incompatible. No numerical threshold changed, no new runtime code, no game launch. A63 same-build functional handoff and separate visual/stability acceptance are still to implement before owner trial.

## A63 explicit same-build functional handoff (pass 49)

After all fourteen base numeric sessions pass, use the completed schema-3 report as input to `--base-functional-from <COMPLETED_REPORT_JSON>` (mutually exclusive with `--pre-dlaa-qualification`). This is an experimental route, not a release. Do not run it until A60 offline blockers have been resolved. The preflight revalidates every original local session, requires matching clean source, DLL/runtime identity and installation, original game hashes and no conflicts; owner must confirm unchanged conditions and audit readiness. The launch uses projection DLAA only, no repeat of A61/A62 and no DLC. Inspect all seven base 3D scenes, menus/map/HUD, an actual cinematic and return to gameplay for the final 600 joined Presents. A clean rollback, no matching crash, strict correlated geometry/compose/Present witnesses, no lost query/raster evidence or camera mismatch, and explicit visual confirmations are required. No resize or AA changes during this trial; independent resize/fallback and full stability/performance acceptance remain outstanding. No automatic activation, DLC or game_verified promotion. Old 95% or grouped experimental runners are not substitutes. Keep original local reports; do not upload private assets.


Pass 55 — Independent resize observation (not acceptance): the first actual selected resize transition now records the native HRESULT in `trial.ngx-resize.log`. After exact S_OK on the selected owner, a separate marker requires 60 subsequent successful selected ordinary Presents with permanent suspension still latched, active route and no context conflict. Failed selected Presents reset the streak. TEST/other chains do not count; foreign-thread resize cannot arm the witness. The report's `resize_observation` is recomputed from ordered, correlated bounded markers. It does not prove actual extent change, native pixels, absence of all temporal GPU work, subsequent resize outcomes, or clean final tail. Do not deliberately resize during A61/A62/A63. A separate same-build acceptance gate and visual test remain to be prepared; no additional launch authorized by this change.


Pass 56 — Any observed attempt at the eight instrumented temporal entrypoints after suspension invalidates the separate resize witness, including attempts after the 60-Present marker. A Present entered before resize return cannot count; reentrant draw/overlay resize cannot arm recovery. Any present/unreadable resize log refuses A61/A62/A63. These are limited observed entrypoint checks, not proof of zero GPU/SDK-internal work, changed extent or image quality. Independent same-build fallback acceptance remains to be prepared.


## Independent resize fallback acceptance after A63 (pass 57)

`--base-resize-from <COMPLETED_A63_REPORT_JSON>` is an explicit separate mode, only after actual complete A63 on the same exact source/build/runtime/installation. The original fourteen A61/A62 reports and A63 report are re-read and their gates recomputed before installation; no repetition or auto-launch. No resize during normal A63. In the independent base session, first establish observed actual projection publication; then deliberately change the game resolution once and return to active gameplay. Require ordered geometry/compose/join before the same-owner suspension, exact native S_OK, 60 subsequent selected Presents, nonzero sampled publication counters, no observed temporal attempt after suspension, clean exit/rollback/crash check and explicit visual confirmations. An owner must confirm actual extent change and stable pre/post-resize gameplay, unchanged AA, no second resize and no abnormal exit. The post-resize witness does not require another 600-frame DLAA window; the original A63 does. This is a functional fallback test, not an extra exploratory diagnostic or automatic activation. It does not attest GPU/pixel equivalence, actual extent by machine measurement, all in-flight/internal work, later unsampled faults, or hardware teardown. No launch requested until the remaining offline blockers are resolved; no DLC before actual base DLAA. Preserve all reports locally.

Pass 63: both A63 and the independent resize gate require ordered geometry/compose/join markers and physically possible cumulative joined-image counters and deltas throughout the retained progress ring. No later valid window can excuse contradictory retained evidence. Existing thresholds and visual/rollback requirements unchanged. This does not certify the unsampled tail or actual game output.

Pass 64: the new bounded `trial.ngx-fault.log` records the first observed sticky query-proof loss and the first functional shifted-raster abort immediately, including between sampled Presents. Any present or invalid fault file refuses qualification; prior sampled evidence cannot excuse it. Absence is not proof that all fault logging succeeded or that no unobserved/unsampled fault occurred. Existing jitter-only abort and periodic checks remain mandatory.
