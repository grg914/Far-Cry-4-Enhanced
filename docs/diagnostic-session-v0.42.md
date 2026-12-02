# v0.42 — optional FPS overlay

Same reversible diagnostic as v0.41, with optional FPS and mean frame time in the top-right corner. Use the complete fc4-experimental-diagnostic-v0.42-windows-x64 kit from a successful CI. No ReShade or second proxy. From extracted kit:

    python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 3600 --fps

Without --fps the overlay is off. It counts successful non-test legacy Present calls on the selected chain, using QueryPerformanceCounter and updates the mean on windows of at least half a second. This is presentation FPS, not GPU execution time or monitor scanout rate. One small opaque bitmap draw before Present; temporary backbuffer/RTV references, D3D11.1 context-state isolation, no retained backbuffer, internal shader creation and draw excluded from diagnostic counts. The first supported chain may display placeholders before a complete timing window; timing resets on chain replacement or failed Present. SDR BGRA8/RGBA8 UNORM, single sample, zero Present flags only. No HDR color-space support, Present1, or guarantees for active GPU queries. If unsupported, skip overlay and preserve original Present return. Visible result and real overhead require game testing. This feature is experimental, not a persistent installation; cleanup removes it. No game file overwrite or DLSS activation.

Close game/launcher, use check first, follow the guided prompts; see docs/diagnostic-session-v0.41.md in repository for full prior capture instructions. Preserve JSON and .active.json, .camera.csv, .compute.csv, .shaders.csv, .bridge.log, .hooks.log. Keep the current AA mode unchanged for this overlay trial. To benchmark without diagnostics, a separate low-overhead mode remains future work. No repeat of standalone RTX smoke is required for the overlay.

    python diagnostic_session.py uninstall "C:\Game\Far Cry 4\bin" --confirm-experimental

WARP test validates actual pixels, unaffected surrounding red background, restored RTV/topology and ResizeBuffers; portable test validates timing and reset. Neither proves visibility or overhead on FC4.
