# v0.30 — experimental reversible game diagnostic

**Not a playable mod. No DLSS, HDR or graphics changes are enabled.** The v0.25 synthetic ordinary-import tests passed 20/20 on Windows WARP. Real Dunia 2 behavior is not verified. This package is intended only for an explicitly accepted, offline/single-player diagnostic trial on the audited game build. Do not use with multiplayer, other graphics wrappers, or security/protection bypasses.

The package contains three project-built DLLs and a hash manifest, preflight and report tools. It is created by CI only after native tests succeed. Python 3 is required. Extract to a trusted separate folder. The manifest detects corruption, not authenticity: obtain the artifact directly from this repository's trusted workflow.

With the game and launcher closed, use the actual game bin directory:

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"
    python diagnostic_session.py install "C:\Games\Far Cry 4\bin" --confirm-experimental
    python diagnostic_session.py run "C:\Games\Far Cry 4\bin" --confirm-experimental --constants --report "C:\Temp\fc4-report.json"
    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

The report directory must exist and the file must not. Run uses the original executable and normal launch mechanism; it does not bypass the official launcher. A restarted game may not inherit the diagnostic environment. If the report is missing, do not infer compatibility. No automatic retry or deletion of logs. The default deadline is 18000 successful Present calls, with earlier output after 32 observations and optional capture completion. Menu frames may exhaust the budget before gameplay.

Install refuses existing named wrappers, hash mismatches and static preflight failures; no original file is overwritten. A receipt records intended file hashes before copying. Uninstall removes only matching files, retaining changed/partial files for inspection. Close all game and launcher processes first; the process-name check is limited and cannot prove absence of every launcher or race. Do not run concurrently with other installers. If interrupted during copying, keep the receipt and inspect retained files. No automatic removal while the game is running. No admin rights, registry changes or system DLL modification requested.

After collecting a report, use analyze_runtime_report.py. A report is evidence only, not an activation decision. The proxy covers two D3D11 exports, supports only a legacy factory/Present path and requires matching owner-thread behavior. Unknown dependencies or unsupported engine behavior may cause launch failure. Remove the three diagnostic DLLs via the uninstall command before normal play. No vendor/game binaries redistributed.


## Manual gameplay trigger (recommended)

Use the same run command with --manual and --constants. After loading a single-player save, use another terminal in the kit directory to run:

    python diagnostic_session.py trigger "C:\Temp\fc4-report.json"

The marker is an exclusive new file next to the report (report name plus .start). Before it appears, shader registration continues but draw observation and constant capture are paused. The legacy Present callback checks the marker at most once per 30 successful presentations. The 32-observation/deadline budget starts after the marker is observed. After reporting, draw observations stop. The marker is kept; choose a fresh report name for each run. No keyboard interception or background process is added. The manual trigger requires the original process to inherit the environment and use the watched owner-thread legacy Present path. If those assumptions fail, no report may be produced. No actual game trial has been performed.

The WARP test verifies that the report deadline does not expire during 31 pre-trigger presentations, then verifies export after two post-trigger presentations. Python tests cover marker creation, no overwrite and an existing report. Actual game performance remains unmeasured.


## Single-command guided session

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental

This mode verifies the preflight, asks before installation, uses a new report path in the working directory, launches the normal executable with manual capture and constants enabled, and creates the marker when the operator returns to the terminal after loading a single-player save. The report is parsed locally when available. It asks before uninstalling and checks for game processes again. Reports and marker files are preserved. A cancelled or interrupted session may leave the DLLs installed; the documented explicit uninstall command remains the recovery path. A launcher restart or unsupported Present/owner-thread behavior may prevent capture. The tool does not assume the game has stopped just because the initial process exited. Never use the diagnostic in multiplayer. No real game trial has been performed.

The workflow now tests session logic on Windows and Linux and verifies the staged manifest before uploading. Mock process tests exercise consent and cleanup without launching the game.


## Startup traces

Two unsuccessful real game trials returned process exit 0 but no frame report. v0.29 adds independent bounded startup traces, with PID/TID and status codes. The launcher sets FC4_ENHANCED_TRACE to the unique report basename. The bridge and hook DLLs independently create new .bridge.log and .hooks.log files on first instrumented call, never overwrite existing files, and record only distinct events. No DllMain work, no injection, no protection changes. The files are kept until process exit. Absent logs do not prove the DLL was not loaded: no call, missing environment, file-open failure or another process may also explain it. A bridge log without hooks-ready or a hooks log without successful owner Present narrows the failure. The WARP report test checks both files. Send all generated logs even if no JSON report exists. Do not repeat lengthy gameplay before identifying the missing stage. Close the game and uninstall the old kit before installing the new kit. No graphics changes enabled.


## Real-game evidence and cross-thread factory adoption

User traces from the same process (PID 13896) establish successful device creation, attachment, draw hook setup and factory hook setup on TID 11740, followed by successful legacy CreateSwapChain on TID 11160. The old owner-thread filter prevented adoption. This is not evidence of the Present thread or that the first device is the actual rendering device.

v0.30 allows factory adoption on another thread for a device not created with D3D11_CREATE_DEVICE_SINGLETHREADED. It checks COM device identity, serializes chain adoption and hook installation, publishes a retained chain pointer atomically and records mismatches. No immediate-context calls are issued by the foreign factory callback. Existing owner-only observation and Present report callbacks remain unchanged. A new WARP test creates a chain and presents on a separate thread, verifies installation and verifies no owner callback on that foreign thread. Real game render-thread ownership is still unverified; if Present or draw calls occur elsewhere, the next logs identify that and no full report may be produced. Stop remains restricted to a quiescent owner. No DLSS/HDR activation.


## v0.31: render-thread discovery

Real game v0.30 trace: device initialization TID 8092, exact immediate context activity and successful factory/Present on TID 6392, plus at least one mismatching Present chain pointer. The experimental session now opts into single-selection discovery. An actual successful non-test Present must occur on a thread previously observed using the exact immediate context, with a valid window descriptor and matching COM device identity. The actual presenting chain is retained independently from the factory candidate. The bridge starts its report budget and arms constants on the selected thread, never on an arbitrary worker. Other threads do not access the diagnostic context state. If another thread uses the tracked context after selection, capture stops rather than migrating. This does not prove absence of concurrent unhooked game context operations; no DLSS/HDR activation. The existing explicit host mode remains unchanged. A WARP regression exercises selection after worker context activity and no selection before it. A different pointer is not necessarily a different COM object; no identity conclusion inferred solely from the prior trace.


## v0.32: distinguish empty observation causes

Two v0.31 real-game reports each showed 1427 shader creations, no observations and armed constants. This is not proof that any temporal shader was created, bound or drawn. The new report adds shader_stats: exact and reflected matches, registry saturation, immediate vs other-context bind/draw invocations, selected-thread binds/draws, candidate draws and rejected changed shaders. The separate bounded .shaders.csv lists up to 4096 creation hashes, match classification and byte lengths, never bytecode. Existing report schema and analyzer remain compatible. The inventory describes only intercepted creation calls on the selected device, not every game shader. The new --delay-seconds option creates the existing manual marker automatically after a bounded wall-clock delay, so the user need not switch windows. If the initial launcher exits before the report, collection asks for Enter only after the game is closed. For a loaded save use --delay-seconds 120 --frames 3600 --constants, adjusting delay for actual load time. No rendering changes.


## v0.33: follow a sustained replacement chain before capture

The real v0.32 short startup run produced 153 shader creation records (148 unique hashes), 7,125 binds and 10,602 draws, zero recognized temporal candidates, and no secondary-context calls on the intercepted methods. Offline comparison with the user's original shadersobj archive found 33 exact unique hash matches, four depth candidates including one multisampled motion/depth candidate; none of the 12 temporal-scene signatures appeared. This early startup sample cannot establish what gameplay uses. In the delayed run the marker existed but marker_seen/report_write were absent. This is compatible with (but does not prove) a presentation-chain change.

While waiting for the marker, the selected render thread may follow a validated alternate presenting chain on the same COM device after 30 consecutive successful non-test presents; at most four replacements, and only before sampling or arming constants. Nested Present forwarding is excluded. Once capture is enabled no chain migration occurs, to avoid mixed observations. The regression test exercises a second WARP swapchain on the same device and thread, verifies adoption and backbuffer geometry and verifies no switching after observation is enabled. This does not hook Present1 or establish game compatibility. Logs distinguish alternate candidate, followed chain, and alternate present during active capture. No DLSS or HDR activation.


## v0.34: observe an exact partial temporal pass

The v0.33 gameplay run produced 1499 shader creation records, 1490 unique hashes, 3259918 immediate-context binds, 5993523 draws, one full temporal signature created (ab6ab73c...ecc003), no matches bound during enabled observation, and zero observations. No other-context binds/draws were recorded. Both marker_seen and present_chain_followed were recorded. Matching the inventory against the existing static audit yielded 54 candidate entries, including the partial pass 91ae2cd5bba4515b3f24525ae046e20b6361213012783f4c10f3c593880bfb20 (archive key bc2fe2af8d2a1d24). Its RDEF was independently re-extracted from the original archive and verified: MotionVectorsTexture t0, SceneColorTexture t1, SceneColorAccumulationTexture t2; CTemporalEffectsProvider b0 is 112 bytes with offsets 0/64/80/96 and lengths 64/16/16/16. No history SRVs are claimed. The partial pass has an independent exact digest allowlist and is classified as an exact signature for observation only. The full registry remains unchanged and full temporal assessment explicitly rejects absent history slots. The constant registry/extractor now includes the verified partial layout. Runtime report analysis may decode its raw constants but geometry must be missing when histories are absent, and activation remains false. Whether the partial shader is bound during gameplay is not yet known. No new rendering hooks, shader replacement, DLSS, HDR, or changes to game settings.
