# v0.35 — targeted experimental evidence collection

**Diagnostic only, not a playable mod. DLSS and HDR are inactive.** The previous gameplay reports showed millions of direct draw calls but no accepted temporal observations. This kit changes what is measured rather than asking for a repeat of the same diagnostic.

## New evidence

- Exact TXAA digest creation, binding and nonempty submitted draw episodes, independent of the temporal descriptor budget.
- Reflection-only partial motion/scene passes, with at most four samples per digest and 24 total; eight of the 32 observations remain reserved for exact signatures.
- Direct DrawInstanced and DrawIndexedInstanced coverage alongside Draw and DrawIndexed. Indirect, DrawAuto, compute and deferred command-list paths remain outside the observation scope.
- Named sampled-depth SRV separately from attached DSV; active render-target count, one viewport's coordinates and depth range, and command element/instance counts.
- Offline analysis correlates positive descriptor signals only within the same observation and explicitly lists unresolved engine/hardware verification. Even a descriptor candidate is not permission to activate DLSS.

No new pixel readback or replacement draw. Optional one-shot audited 112-byte constant capture is unchanged. The real game's motion units, camera projection, depth encoding, scene/HUD ordering and internal resolution control remain unverified. GitHub WARP tests do not substitute for RTX validation.

## Reversible test procedure (only when a real-game diagnostic is accepted)

Use the artifact named fc4-experimental-diagnostic-v0.35-windows-x64 from a fully successful Native runtime validation workflow run. Extract to a new trusted folder. Python 3 is required. All three DLLs must come from the same kit; ABI changes make mixing versions unsupported. Close all game and launcher processes, uninstall any previous diagnostic using its original receipt and tool, and remove conflicting wrappers through their normal uninstall procedure before proceeding. Never overwrite original game files.

Run the read-only check first, substituting the actual game bin folder:

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"

For an explicitly accepted offline single-player session:

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental --frames 3600

Follow the prompts, load a single-player save, trigger after actual gameplay is loaded, and continue normal gameplay until the report appears. The deadline counts successful presentations, not wall time. If the exact signatures do not fill the reserved budget, the report may appear only at the deadline. Close all game/launcher processes before cleanup and confirm removal. The original launcher is used; no protection bypass or admin rights requested. If interrupted, use the explicit recovery command:

    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

Keep the report JSON, .shaders.csv, .bridge.log and .hooks.log from the same session. If there is no report, retain the logs and do not repeat long gameplay blindly. The manifest checks DLL integrity, not publisher authenticity. Obtain the kit directly from the trusted repository. No original game files or NVIDIA runtime binaries are redistributed.

Historical procedures and earlier limitations are retained in docs/diagnostic-session-v0.34.md in the repository.

## Subsequent candidate-usage extension

The next development revision also tracks 68 unique exact pixel-shader digests from the static motion, temporal-scene, depth and SMAA audit, excluding HDR-only candidates. Creation, binding episodes and verified nonempty direct draw submissions are recorded independently of the 32 descriptor samples, within a separate one-million binding-episode budget. The fixed shader-identity registry retains at most 256 COM shader identities, reports overflow, and never retains scene resources. Only observed creations are listed. No pixel readback, new draw commands or activation. A draw hash is a runtime lead, not proof of the final reconstruction pass. Older v0.35 reports do not contain this optional field.
