# Offline-first validation — owner-approved constraints

No game activation or new hardware capture in this batch. Reuse archived evidence; do not repeat CI220/CI231/v0.55. The owner acceptance criteria remain authoritative.

## Contract review

Run `python audit/dlss_contract_verify.py` from the repository. The validator reads ten named JSON summaries, records their SHA256, fails on missing/malformed input and emits three-valued statuses. It does not authenticate a new frame attestation, load DLLs or allow activation. The CPU comparator tests supplied numeric values separately from historical evidence. All six actual game/SDK rules remain unknown: no captured real game SDK submission. The matrix-only reversed-Z finding, CI231 selector counterexample and v0.55 root-subresolution visual failure have separate scopes.

SDK references: [pinned Streamline DLSS guide](https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideDLSS.md), [constants](https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/include/sl_consts.h), [Reflex guide](https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideReflex.md). Mip reference from NVIDIA DLSS Programming Guide, 31 March 2026: native bias + log2(render width/display width) - 1 + epsilon; reference only, material tuning/validity must be established. Do not conflate DisableLoadingMip0 with sampler bias or globally override UI, depth or post-processing samplers.

## TXAA

The pinned original DLL hash and twelve static variants are known. v0.43/v0.44 mode 0 draw episodes (232/237) and v0.46 AA-off zero do not prove a public resolve call. The saved normal-import inventory only records D3D11/DXGI/D3DReflect and its limited scope; no proof of export linkage or actual argument ABI. NVIDIA's public GDC 2016 TXAA 3.0 integration presentation describes GFSDK_TXAA_DX11_ResolveFromMotionVectors, but that does not establish the exact shipped version. First obtain read-only export and normal/delay import evidence from the exact pinned DLL and FC64.dll, or a verified dynamic linkage, plus matching public SDK header. If absent, no hook. If verified, trace only the public resolve call; record bounded frame-correlated jitter, motion scale, depth convention, motion resource descriptor/identity and actual parameter availability, no payload capture or global draw tracing. Do not guess offsets or copy a third-party ABI. xJitter/yJitter/mvScale/isZFlipped are candidate names, not confirmed shipped arguments. Verify TXAA on/off at identical extent without root-subresolution.

## Reflex and profile

Existing ReflexSession serial SDK state machine and full mock suite extended for invalid, duplicate and failing markers. Submission-only fallback is a separate local telemetry state machine, no fabricated simulation, no SDK sleep, no PCL metric or claim of Reflex activation. No pinned guide proof that submission-only is sufficient for full SDK Reflex. Profile tests check exact bytes for FOVScaleFactor, UseWidescreenFOV, DisableLoadingMip0, AlphaToCoverage, 4:3, 16:9, 16:10, 21:9-ish, 32:9 and mismatched nested extent. Widescreen flag remains unchanged; no inference of its engine meaning. HDR invariants test schema limits only.

## One grouped future hardware session — prerelease gate, not requested now

Prepare CPU/CI and verified exact-build startup guard, native camera/renderer boundary, recoverable installer and all needed capture paths first. Only then request one guided session with sequential phases; use same offline single-player save, fixed native output, stock root subresolution disabled, restore between incompatible changes. No RTX generic smoke repetition. No test until the prerequisites are satisfied; skip dependent phases when earlier evidence fails, record unknown instead of guessing.

| Phase | Acceptance | Stop or fallback |
|---|---|---|
| A Stock native startup | explicit selected chain before Streamline use, real successful Present and quiescent handoff | native passive |
| B TXAA on/off | same scene and geometry extent, actual raster projection/jitter, actual public resolve args only if ABI proved | no double jitter, no DLAA |
| C Temporal contract | same-frame color/depth/motion, actual last writer and pre-HUD, scale/direction camera + moving objects, depth near/far, exposure, sampler policy | native fallback |
| D Native DLAA | correct temporal inputs, no persistent bands, no double AA, secondary MSAA preserved, no new geometry scaling | no SR |
| E SR | only if independent internal render geometry and D passed; full viewport and HUD correct, stable history, compare texture detail | native DLAA or native |
| F Reflex/HDR | real marker boundaries/tokens and Reflex verification; HDR output/display, linear pre-tonemap and exposure attested | features off |
| G FOV + rollback | combined pinned 511-resource trial, observed weapon/vehicle/mount effects, restored original pair hashes; native menu main/pause only if actual receiver ready | restore exact original |

Capture local JSON metadata and hashes only. End with cleanup, original archive/profile restoration and result per criterion. Unavailable prerequisites mean skip, not a claim of passed hardware. No code from RenoDX/Gibbed or other third-party repositories reused in this batch; future reuse requires verified license, compatible distribution and attribution. No new redistribution of SDK or game assets.

## CI245 correction

2026-12-04 — CI245 (47259654620) gate failed test_historical_scope on reversed-Z due to transposed coefficients in CPU review; 198 audit tests ran, one failure and one skip; settings tests skipped after gate failure. Windows and both full-adapter jobs success at last inspection, AVM1 still running. Corrected depth transform to (m[10]*z+m[11])/(m[14]*z+m[15]) for captured words; independent CPU calculation from actual v051 Float32 projection gives near=1 and far=0. Regression checks both endpoints. Matrix-only evidence, not actual bound depth or DLSS submission. New CI pending, no game test or runtime changes. NVIDIA Streamline supports D3D11 DLSS SR/DLAA; lack of generic upscaler replacement is not proof of impossibility. No claim of finished integration.

## Google architecture review and combined trial

2026-12-04 — CI246 (47260062241) 5/5 success on 32837e2. Google review: retain verified TXAA boundary, native jitter when attested, SDK mvecScale before considering conversion shader, selective MSAA only; no broad CreateTexture2D/viewport scaling or root subresolution. Exact game resources and temporal submission remain unknown. Added opt-in --combined pinned 511-resource 95/120/120 trial with distinct receipt, exact known hashes, same backup/recovery path, and synthetic second replacement failure plus interrupted-pair recovery regression. No game run or hardware request; actual archive rollback/effects and native menu still unverified. New CI pending.


## Startup guard trace and CI247 confirmation

2026-12-04 — CI247 (47260511386) completed success, all five jobs, combined FOV synthetic rollback regression validated by gate. Native exact-build guard commit 66659f7 CI248 (47260871512) pending. Include .guard.log in trace reservation and final inventory, extend late-log test; no existing logs overwritten. Actual game authentication and archive rollback still unverified. Keep CI fixture proxy separate from packaged diagnostic DLL. No game capture, runtime activation or hardware requested.


## Primary-chain callsite provenance

2026-12-04 — CI250 4/5 success at inspection. Primary-chain discriminating evidence: extend existing opt-in startup CSV with caller_module and return_rva for factory_create and first observed Present entry/success (only executable image addresses in process EXE or FC64; other/null/stack unknown, no raw pointer/path/stack). Split TEST entry from non-TEST entry to avoid masking first ordinary Present on the same chain/thread. No new hook or selection heuristic, no SDK activation, bounded 64-event trace unchanged. Existing WARP alternate-chain fixture now checks caller provenance and TEST/non-TEST separation. Need exact private binary to resolve observed return RVA to a real callsite and analyze owning-pointer decisions; Library title search for FC64.dll, FarCry4.exe and GFSDK_TXAA.win64.dll returned no results, not proof of absence elsewhere. Caller is a lead, not lifetime/quiescence or selection proof. No new user session requested before grouped prerequisites. New CI pending.


## Exact-build linkage and return RVA

2026-12-04 — New static engine linkage mode in existing audit/game_preflight.py: --engine-linkage authenticates FarCry4.exe, FC64.dll and GFSDK_TXAA.win64.dll using existing exact SHA pins, parses named/ordinal exports, distinguishes forwarders from executable section candidates, correlates normal/delay TXAA imports by name or ordinal; optional --startup-csv maps bounded caller return RVAs to x64 PE exception-table runtime-function ranges using return RVA minus one. No guessed CALL start, bytecode, disassembly, SDK hook, game write or execution; real ABI/ownership remain unknown. Tests cover export/forwarder, malformed ordinal, range boundaries, exact-pin refusal and CSV provenance. Existing preflight default unchanged; script already part of diagnostic kit. Real three binaries and new startup CSV unavailable here; no request for hardware until grouped prerequisites. CI251 gate/Windows/full-adapter 4/5 passed at last check; AVM1 pending. New CI pending.


## P1 availability and next offline evidence

2026-12-04 — CI252 (47262704454) 5/5 success on 59d2b7b; CI251 Windows 41/41 and gate/full-adapter passed. P1 availability: existing settings/stage.py plan now emits setting_availability for all 36 keys from canonical dependency register, separate requested value, applicability, diagnostic evidence and native-menu availability. Only requested fps is marked experimental (actual diagnostic observation); fps_latency, DLSS/DLAA, profile/archive backend results remain unavailable in target menu. No native option selectable, no activation, preserve all requested values. Native-size DLAA does not require smaller render geometry; SR does. Regression checks 36-key coverage, inactive child, all defaults, diagnostic-vs-native scope, and DLAA/SR dependency difference. No change to settings schema, profile edits, Lua or native game code. P1 native UI binding remains open. Crash recovery cannot count launcher exit or missing report; actual main-chain stable boundary and confirmed process termination source still absent, no fake implementation. Next necessary offline input: run python audit/game_preflight.py <bin> --engine-linkage on local exact files and return JSON only; no launch, no proprietary binaries published, no new hardware test. New CI pending.


## Actual TXAA static linkage

2026-12-04 — Actual user FC4-engine-linkage.json read and SHA256 df564be4605c503bbc908162e3ce2fdf271871f0935c41ef426fd9e65b3ac4cd, 2308 bytes. All three reported hashes match pins (no independent original binary read). FC64 normal import TxaaResolveDX; direct executable export ordinal 5 RVA 0x3820, not newer GFSDK_TXAA_DX11_ResolveFromMotionVectors. NVIDIA historical GameWorks presentation page 13 confirms name/resolve role, not ABI: https://developer.nvidia.com/sites/default/files/akamai/gameworks/CN/GameWorks_en.pdf#page=13 . Archived metadata only in audit/dunia-engine-linkage-2026-12-04.json. Corrected filter, contract review now proves static linkage only, six actual SDK rules remain unknown. New optional --txaa-callsites under --engine-linkage maps normal IAT slot and bounded executable-section FF15/FF25 RIP-relative reference candidates to unwind ranges; byte-pattern matches, not decoded instruction boundaries or ABI. No raw bytes, no hook, no game execution. Tests verify matching, wrong slot, non-executable region, old report scope. Next offline report: --engine-linkage --txaa-callsites, no repeat of original-only inventory; exact ABI/header or independently verified callsite dataflow still required. CI253 4/5 passed at inspection, AVM1 pending; new CI pending.


## Bounded TXAA stack provenance

2026-12-04 — User FC4-txaa-callsites.json read (2660 bytes, SHA256 557380d99f658530aced76996bc409863ba14a00ff7583511cd3f62548b5bc13). Exact reported pins and TxaaResolveDX linkage unchanged; FC64 normal IAT RVA 0x470e070, no FF15/FF25 RIP-relative encoding candidates. Negative limited scan, not absence of calls. Archived metadata in audit/dunia-txaa-callsites-2026-12-04.json; contract records slot/count while actual call and ABI remain unknown. CI254 4/5 success; gate failed only test_export_and_return_location (204 audit tests, 1 error, 1 skip); local variable shadowing overwrote candidate list during exception-table mapping. Fixed and added combined IAT/range regression. New distinct opt-in --startup-identity --txaa-provenance diagnostic captures up to eight call stacks of 24 frames at exact known TXAA shader binding/draw, one verified actual bound PS per matching episode, up to 1M bind attempts; no new detour or call to unknown ABI. Both loaded FC64 and TXAA disk hashes checked once at diagnostic initialization, no in-memory attestation; CaptureStackBackTrace records only executable-image FC64/TXAA return RVAs, no argument dereference, raw pointers or code bytes. Unknown/missing stack not negative proof. Same startup session, no manual trigger, no DLSS, no shader/geometry change; normal diagnostic mode unchanged; test helper WARP and env regression. Need actual grouped session only once prerequisites met, no repeat of static scan or CI231 unchanged. CI pending, actual primary chain, real call ABI, raster jitter and native menu remain blocked.


## TXAA stack provenance post-processing

2026-12-04 — CI255 (47264639494) all five jobs success on 6d6f64d, including fixed PE regression and Windows diagnostic stack helper; no actual game stack capture. Extend existing game_preflight --engine-linkage with --txaa-stack-csv: strict 8x24 bounded CSV parser, per-sample identity/order/depth checks, reject mixed process logs, map both FC64 and TXAA return RVAs on SHA-pinned disk images to unwind ranges, flag candidate range containing TxaaResolveDX export, correlate startup event sequences by PID/TID only. No direct call, ABI, frame, chain, or activation attestation. Empty header yields zero samples, no absence claim. Tests for exact mocked linkage, resolve range, thread correlation, process mismatch, malformed CSV. No runtime change. Prior zero FF15/FF25 result archived, not rerun. Next discriminating real evidence is grouped phase-A native startup + TXAA shader stack with unchanged native rendering; no SDK activation, no repeated static campaign. Other phases remain blocked and must be skipped until their prerequisites; actual native selection, raster jitter, ABI, crash classification, menu receiver unresolved. New CI pending.
