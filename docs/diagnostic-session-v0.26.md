# v0.26 — experimental reversible game diagnostic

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
