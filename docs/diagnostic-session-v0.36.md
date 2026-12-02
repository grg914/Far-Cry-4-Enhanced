# v0.36 — targeted candidate usage diagnostic

**Diagnostic only. DLSS/HDR remain inactive.** This revision builds on the [v0.35 procedure](diagnostic-session-v0.35.md) and adds a separate register of 68 unique pixel-shader SHA-256 digests from the motion/temporal-scene/depth/SMAA static audit. It records creation, selected-context bindings and verified nonempty direct draw submissions within a one-million binding-episode window. The TXAA counters and 32 detailed observations remain independent. The candidate registry retains at most 256 shader identities, reports saturation, and retains no scene textures. No additional GPU readback.

The packaged candidate-roles.json maps observed hashes to static audit labels. The offline analyzer lists submitted hashes by role and flags unrecognized digests. A confirmed submission does not prove final-scene semantics, GPU completion, depth encoding, motion units, or HUD separation. Older reports remain readable. No role or match enables rendering.

## Artifact and procedure

Select fc4-experimental-diagnostic-v0.36-windows-x64 from a fully successful Native runtime validation run. Extract to a new trusted folder. Do not mix DLLs with previous versions. Close all game/launcher processes and remove any previous diagnostic with its original receipt and uninstall tool. No original game files are overwritten. Use Python 3.

Read-only compatibility check:

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"

Only for an explicitly accepted offline single-player diagnostic, substituting the actual bin directory:

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental --frames 3600

Load actual gameplay before triggering; follow the prompts and confirm cleanup after closing the game and launcher. Keep the JSON report, .shaders.csv, .bridge.log and .hooks.log from the same session. If a report is missing, preserve the logs; do not repeat the same session blindly. Recovery:

    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

Offline analysis can also be run with:

    python analyze_runtime_report.py fc4-report-EXAMPLE.json

This is not a playable DLSS mod. Real engine resource semantics, resolution control, pre-HUD boundary and RTX evaluation remain open. The manifest validates the packaged DLL hashes; use the trusted GitHub artifact. No game assets or NVIDIA binaries are redistributed. The original v0.35 documentation contains the earlier procedure and limitations.

## Development extension: presentation and constant provenance

Detailed observations now carry a monotonically increasing selected-context direct-draw ordinal. Scheduled collection also records an interval number after an accepted Present anchor (absent before anchor or in an unscheduled explicit report). The number is not an engine frame ID, does not cover unhooked commands, and does not establish that all submissions contributed to that presentation. A successful one-shot 112-byte constant-copy submission is marked on its precise observation; a ready sample includes the zero-based observation index. The writer and analyzer reject contradictory markers, mismatched digests and out-of-order metadata; old reports without markers remain readable. No new GPU readback. Rebuild all DLLs together; no activation.

## Development extension: compute inventory

Luma Framework's Far Cry 5 implementation obtains depth and encoded motion from a compute pass, whereas the FC4 v0.9 audit counted 925 compute shaders but selected only pixel candidates. The new native discovery tracks CreateComputeShader and nonempty direct Dispatch, with at most 1024 retained compute shader identities and 100000 dispatch submissions. The separate .compute.csv lists each retained shader's digest, byte length, dispatch count, first dispatch group counts and (when reflection is unambiguous) named depth input and unique typed 2D UAV descriptors. These are not verified motion semantics. No pixel readback, no texture retention or modifications, no indirect/deferred coverage. FC4ReadComputeStats exposes dropped identities and unknown dispatch counts for controlled hosts. Keep .compute.csv alongside the JSON and other logs. Do not mix diagnostic binaries. See docs/luma-reference-and-source-audit.md.
