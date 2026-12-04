# Deferred output extent at early Streamline initialization
The exported FC4SlStartProjectDeferred initializes the SDK before graphics creation without a guessed desktop/backbuffer size. Same verified DLLs, explicit project GUID/version and manual hooking policy as the existing controlled-host API. BindDevice remains required. BindPresentation reads the actual single-sample backbuffer extent and validates device identity before the owning pointer is upgraded. An explicit-size session rejects a mismatch before upgrade. A deferred session fixes the first extent exactly once through Session::setInitialOutput, while still device_bound. Query/prepare and evaluation cannot proceed without valid dimensions. Existing resize transaction remains unchanged.
The new lifecycle path is tested by SDK mock calls with zero initial extent, late binding, invalid/repeated sizes and incorrect phase. The CI123 regression was a reused WARP test fixture mutated by an earlier resize; reset frame indices, render/output extents, scene size and raster jitter for the isolated test, without weakening assertions.
No automatic game startup integration yet. The proxy must initialize before graphics, bind the real device, upgrade the owning factory result before use and handle render-thread ownership and shutdown. These steps are not replaced by setting beforeGraphics=true on an already running game. No hardware session requested.
One-time explicit startup ownership transfer: FC4SlTransferStartupOwner checks the old owner, a live same-process target thread, quiescent host contract, presentation_bound/prepared phase and absence of an executor. Release/acquire publication makes earlier session writes visible on the new owner; the former owner cannot call again. This is not a thread scheduler, a graphics barrier, or automatic selection of Dunia's render thread. The host must synchronize lifetime and guarantee the target waits. After the transfer the new owner performs prepare/evaluation/resize/shutdown; no migration after first executor. Cross-platform two-thread regression and invalid DLL export tests added. NVIDIA's integration guide specifies serialized initialization/device calls and evaluation on the rendering thread: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md and ProgrammingGuideDLSS.md.

## Typed connection to the native D3D11 forwarding bridge
The bridge now accepts an explicitly opened FC4SlHandle and the three exact
FC4Streamline export pointers (FC4SlStartProjectDeferred, FC4SlBindDevice,
FC4SlBindPresentation). The host supplies its own project ID/version and
chooses the next real graphics creation; no SDK dependency in native bridge.
Start runs before the forwarded system creation, device bind after success,
combined swapchain upgrade before the caller receives its owning pointer.
Split creation still requires the explicit owning factory result via
FC4BridgeBindEarlyPresentation before first use. Native HRESULT is preserved;
the caller must inspect FC4BridgeReadEarlyStatus and use the returned pointer,
including failure (never revive a possibly obsolete COM reference).
Failure is one-shot; host manages SDK shutdown, upgraded references and close,
then explicitly clears bridge state. No concurrent graphics calls or
automatic device selection, thread migration, SDK loading or proxy
configuration. Diagnostic bridge is mutually exclusive. New WARP regression
uses typed mock callbacks and real native D3D11 creation: combined success,
each of three optional failures, and split creation. No NVIDIA runtime or
original game executed. This connection is a controlled host integration,
not proof of the actual Dunia primary device/factory route.

Follow-up: full-adapter Windows compiles three exact function-pointer type
assertions against the native bridge header. WARP adds the edge case where
an SDK error consumes the owning chain reference (returned pointer null),
and native device creation failure followed by a valid creation (no SDK
retry). In such an error, native HRESULT alone is insufficient to use the
chain; host must inspect the returned pointer and early status. Do not
wire this into an uncontrolled game caller until ownership/failure behavior
is established.

Cross-module CI test (optional FC4_NATIVE_BRIDGE_BUILD): build the native
bridge from the same commit, load the repository SDK fixture via the real
RuntimeLibrary, and drive the real Session from the native bridge callbacks
with a WARP device and actual 3840x2160 swapchain. Verify the deferred extent
and 2560x1440 SDK fixture recommendation, prepare and shutdown. This does
not call the production FC4SlOpen pins on a fixture, run DLSS evaluation or
claim RTX compatibility. The full-adapter Windows job now includes this
integration; other jobs unchanged.

## Explicit main-device selection and pre-presentation ownership transfer

Existing CI220 logs (see hashes in audit/dunia-publication-ci220.json) were reread locally. Startup TID 6140: D3D11CreateDevice then D3D11CreateDeviceAndSwapChain. Factory creation/adoption, Present and selected render thread TID 9508; later present-chain mismatch and alternate chain followed. This establishes a thread split and observed chain change, not distinct main devices or a safe primary-chain selector. NVIDIA ProgrammingGuide section 2.16 and manual-hooking guide sections 3/5 require explicit main device/presentation selection and early initialization: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md and https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideManualHooking.md . New opt-in bridge path `FC4BridgeStartSelectedStartup` initializes at explicit pre-graphics host boundary, leaves subsequent forwarded probe/secondary creations unchanged, requires `FC4BridgeBindSelectedDevice` with primary proof and existing `FC4BridgeBindEarlyPresentation` on the owning chain before use. `FC4BridgeTransferEarlyOwner` uses the existing runtime transfer callback, extended to initialized/device_bound, once under explicit host synchronization before presentation bind. No automatic thread/chain selection, late upgrade, change to diagnostic proxy, or vendor DLL loading. Existing ABI/enum values retained. Cross-module WARP test exercises two devices, two threads, explicit selection and transfer with real Session and SDK fixture. CI pending. Does not prove actual Dunia main-device selection, quiescence or temporal contracts. No activation, no repeat CI220.

## Explicit selected-chain lifetime and retirement

CI224 and CI225 passed 5/5. The runtime retains a COM reference to the exact upgraded swapchain from successful bind until successful SDK shutdown (no extra backbuffer reference). The host must call `FC4SlCheckPresentation` at the verified primary frame boundary and before its Present, not on unrelated secondary chains. A different interface or null primary notification cancels pending publication, invalidates temporal/Reflex history and transitions Session to failed without an SDK call; no automatic upgrade, migration or retry. The host falls back to native and shuts down with GPU quiescent, then releases all upgraded references before Close. A same-chain end-of-frame notification cancels skipped consumers without re-evaluating. Same-chain ResizeBuffers lifecycle is preserved. Ordinary evaluateFrame now checks the actual backbuffer extent like the view-based path. Session mock regression verifies terminal invalidation, native fallback, no new evaluate and failed resource release retry. Hardware smoke source exercises the API and retirement but is not executed on RTX by CI; CLI tests link the new export and reject null handles. This does not discover the primary chain or observe its replacement automatically, and the host must notify before evaluating another primary chain. Retaining the old chain requires explicit retirement/shutdown before a replacement flip-model chain is created for the same HWND. No game activation or repeated CI220 diagnostic.

## Distinct primary-chain startup evidence (opt-in)

CI230 passed all five jobs. Existing CI220 alternate-chain selection already validates same device identity in `validPresentChain`; it does not establish which chain is primary before first use. New `--startup-identity` guided mode records bounded observed COM identities at successful forwarded device/combined creation, observed factory creation, adoption, first observed legacy Present entry/success per thread and capture selection/follow. `.startup.csv` uses sequential process-local identity IDs (zero unknown/exhausted), PID/TID and descriptors; no original addresses or persistent COM references. Up to 64 events, 16 identities per type, eight Present interface addresses per thread. Identity address reuse, missed/unhooked APIs, failed or earlier unobserved operations and bounded records mean this is correlation evidence, not lifetime/first-use/quiescence proof. No auto-selection for Streamline, no SDK initialization, no new hook points, no profile edits. Guided mode keeps manual capture untriggered, constants/FPS/preview off; existing diagnostic hooks still run, not a performance test. WARP existing cross-thread fixture checks same-device two-chain correlation and selection/follow; Python tests verify independent flag. CI pending; do not request an equivalent CI220 or RTX smoke. After successful CI, if needed, use only a new startup log to identify the next discriminating evidence.

## CI231 — observed real startup, campaign closed

All five CI231 jobs passed. Three original sidecars read and hashed; [audit/dunia-startup-ci231.json](../audit/dunia-startup-ci231.json) preserves the observations. 38 events, 26 device creation records and 12 observed device IDs (not simultaneous live object count). All three factory chains share device 1 (first observed device) and window 1, 3840x2160 BGRA8_UNORM, one buffer, DISCARD. The first two descriptors are fullscreen; the third is windowed, has a TEST Present on startup TID 15408, then ordinary successful Present and capture follow on render TID 4328. No combined-chain record, no absence inference. This rules out treating the first observed chain as a stable selection in this session; it does not prove the reason for replacement, actual first use, lifetime or synchronized ownership transfer. Do not choose by order, descriptor or window identity. No Streamline activation or performance claim. User confirms complete removal of the three temporary DLLs. Report absence is expected in untriggered startup mode. The empty startup_logs array preceded late available files; launcher restart is a possible explanation, not independently verified. Guided runner now inventories after explicit closure/cleanup confirmation and labels unconfirmed inventories provisional, with regression test. CI pending for this correction. Startup campaign closed; no equivalent game test requested. Remaining host evidence: actual decision before owning chain is used and quiescent transition, plus native Scaleform receiver.


## Primary-chain callsite provenance

2026-12-04 — CI250 4/5 success at inspection. Primary-chain discriminating evidence: extend existing opt-in startup CSV with caller_module and return_rva for factory_create and first observed Present entry/success (only executable image addresses in process EXE or FC64; other/null/stack unknown, no raw pointer/path/stack). Split TEST entry from non-TEST entry to avoid masking first ordinary Present on the same chain/thread. No new hook or selection heuristic, no SDK activation, bounded 64-event trace unchanged. Existing WARP alternate-chain fixture now checks caller provenance and TEST/non-TEST separation. Need exact private binary to resolve observed return RVA to a real callsite and analyze owning-pointer decisions; Library title search for FC64.dll, FarCry4.exe and GFSDK_TXAA.win64.dll returned no results, not proof of absence elsewhere. Caller is a lead, not lifetime/quiescence or selection proof. No new user session requested before grouped prerequisites. New CI pending.


## Exact-build linkage and return RVA

2026-12-04 — New static engine linkage mode in existing audit/game_preflight.py: --engine-linkage authenticates FarCry4.exe, FC64.dll and GFSDK_TXAA.win64.dll using existing exact SHA pins, parses named/ordinal exports, distinguishes forwarders from executable section candidates, correlates normal/delay TXAA imports by name or ordinal; optional --startup-csv maps bounded caller return RVAs to x64 PE exception-table runtime-function ranges using return RVA minus one. No guessed CALL start, bytecode, disassembly, SDK hook, game write or execution; real ABI/ownership remain unknown. Tests cover export/forwarder, malformed ordinal, range boundaries, exact-pin refusal and CSV provenance. Existing preflight default unchanged; script already part of diagnostic kit. Real three binaries and new startup CSV unavailable here; no request for hardware until grouped prerequisites. CI251 gate/Windows/full-adapter 4/5 passed at last check; AVM1 pending. New CI pending.


## Actual CI255 startup provenance

2026-12-04 — CI256 (47265073807) all five jobs successful on e2025cb. Actual user FC4-Provenance-255.zip inspected, 1489 bytes SHA256 d6d98643d4f766557011f38eacd86f1577b220a4e3ff28d6e52261dd3bab1a11; five files, normalized summary audit/dunia-provenance-ci255.json with per-file hashes, no raw game code. Guard game_build_verified, txaa_provenance_ready and draw_hooks_ready observed. 38 startup events, 11 observed device IDs, 3 chains same device/window, 3840x2160 format 87. Factory return RVAs 0x1931CB (chain1), 0x193488 (chain2/3); normal Present return RVA 0x196B8F for all three on diagnostic render thread; test Present chain3 return RVA 0x185FC5 on startup thread. Thus normal Present caller alone is not a unique selector. Success recorded chain1/3, chain3 diagnostic followed, not engine ownership. TXAA CSV header only, zero stack rows despite ready; no actual TXAA profile, known shader creation/bind/draw coverage, or cleanup receipt in archive. No negative inference about public resolve or successful Present chain2. Contract review adds scoped counterexample and empty trace facts, all actual SDK rules still unknown. No runtime changes, no new game run. Next offline analysis of already captured four return RVAs using CI256 game_preflight --engine-linkage --startup-csv --txaa-stack-csv (no --txaa-callsites); original pinned images only local, return JSON only. Must determine actual function ranges and owner dataflow, not select by return address. No repeat CI255 capture without improved discriminating evidence. Crash recovery, ABI, menu receiver and actual temporal contract remain blocked. New CI pending.
