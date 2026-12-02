# v0.37 — compute/pixel dependency diagnostic

**Diagnostic only. DLSS and HDR remain inactive.** This kit extends v0.36 with the Luma-inspired compute discovery and direct command ordering documented in [the technical audit](luma-reference-and-source-audit.md). It observes up to 1024 compute shader identities and 100000 nonempty direct dispatches. The bounded producer ring temporarily retains at most 32 resource identities, releases them at selected successful Present or pause/teardown, and correlates a previous compute UAV with a pixel shader's motion SRV. Matching depth resource identity is reported separately.

The companion .compute.csv lists first-dispatch descriptors and counts, not captured pixels. The offline analyzer automatically reads this adjacent file if present, validates its schema and bounds, aggregates repeated shader digests and cross-references the JSON producer observations. Missing inventory remains unknown; even a matching submitted digest does not establish the last writer, true motion semantics, or GPU completion. Indirect and deferred commands and unobserved writes remain outside coverage. Presentation intervals are not engine frame IDs.

## Reversible procedure

Use only the artifact fc4-experimental-diagnostic-v0.37-windows-x64 from a fully successful Native runtime validation run. Extract all files into a new trusted folder. Do not mix DLLs from different versions. Python 3 required. Close all game/launcher processes and remove an older diagnostic with its original uninstall tool and receipt. Do not overwrite original files.

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"

For an explicitly accepted offline single-player session only:

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental --frames 3600

Load actual gameplay before triggering. Follow prompts and confirm cleanup after closing the game and launcher. Preserve the report JSON and its adjacent .compute.csv, .shaders.csv, .bridge.log and .hooks.log. If no report is produced, retain the logs instead of repeating the same procedure blindly. Recovery:

    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

Offline analysis:

    python analyze_runtime_report.py fc4-report-EXAMPLE.json

The native rendering path remains unchanged. No NVIDIA binaries or game assets are included. Actual internal resolution control, camera/depth/motion encoding, final output handoff, HUD separation and RTX evaluation remain unverified. The prior v0.36 instructions remain in the repository.
