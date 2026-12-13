# Hybrid HDR — E37 native SubResolution entry point

E37-HYBRID (2026-12-13) — owner explicitly authorizes reuse of FarCry4-DLSS; public MIT license verified and retained verbatim. Pinned upstream 41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647. Targeted full low_resolution.cpp reviewed: internal FC64 settings reader (enabled +0x60, width +0x64, height +0x68), RIP-relative global pointer, window dimensions +0x20/+0x24. New audit/subresolution_native_locator.py is a read-only on-disk AMD64 PE locator adapting that signature with strict bounded sections, unique executable reader and preceding load, signed displacement, aligned writable non-executable slot, known build SHA256 and explicit no-activation result. Six synthetic test methods cover malformed/ambiguous PE and pointer candidates, signed displacement, virtual tail and unchanged input. It does not verify instruction boundaries/dataflow, live pointer, lifetime, native geometry or effect. No FC64 bytes available here; no root XML retry (v0.55 quarantine preserved), no memory writes/hook or game launch. Existing branch MRT4 capture and same-frame producer gate already implemented; do not duplicate. Upstream camera matrix and native-motion route require separate contract review; HDR early anchor must keep full-size downstream outputs despite native engine's late SDR upscale. E36 last public CI 49102544594 5/5, Windows 66/66; E37 CI requested, not yet verified. No merge or main write.

## Reference and provenance

- [Pinned upstream](https://github.com/s1910238061/FarCry4-DLSS/tree/41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647): full low_resolution.cpp and MIT LICENSE inspected; also reviewed context_hooks.cpp, camera.cpp, shaders.h, scene_finder.cpp, upscaler.cpp, fur_motion.cpp, ground_detail.cpp, dx12_presenter.cpp and frame_generation.cpp in the architecture comparison (targeted scope, not whole-project security audit).
- MIT notice preserved at licenses/FarCry4-DLSS-MIT.txt. Owner permission reported 2026-12-13; no redistribution rights for Ubisoft assets or NVIDIA SDK/runtime inferred.
- Adapted only the reader/load signature and field offsets into offline Python. No third-party DLL, game bytecode dump, SDK, build dependency, hook or writable live pointer imported. No networking or process access in the scanner.
- Upstream DLL mutates live fields at Present; pointer and window check alone do not attest object lifetime, concurrent access, engine reallocation or rollback. Do not copy its write path into runtime until those contracts are known.

## Three distinct routes

| Route | Internal resolution | NGX boundary | Publication |
|---|---|---|---|
| Legacy HDR (existing) | D3D11 resource virtualization | RGBA16F before tone map | Full-resolution twins |
| Native SDR (comparison, not implemented) | Dunia SubResolution | BGRA8 after effects | Replace native enlarged frame before HUD |
| Hybrid HDR (target, not implemented) | Dunia SubResolution | Preserve current HDR anchor | Prove full-size downstream consumer or narrowly scoped twins |

SubResolution and legacy shrinking must be mutually exclusive. Do not flip engine dimensions mid-frame, expose an inert menu option, or assume a 4K result can be injected into a smaller allocation. On unknown identity, mode transition or failed validation, leave the original path intact. The native SDR route is a benchmark control, not an automatic fallback for HDR.

## Required evidence and order

1. Read-only locator on exact local known FC64 build, independently disassemble unique reader and pointer load and prove dataflow/field semantics; compare original engine build hash and candidate RVA. Static result is never live control evidence. No new owner diagnostic request before grouped qualification.
2. Establish owner of settings object, exact lifetime, render-thread transaction boundary, initial state capture, write/readback and conditional exact restoration. Refuse unknown builds, existing active SubResolution owned elsewhere, mismatched display dimensions, invalid aspect or conflicting proxy. Preserve root XML quarantine.
3. Prove native internal scene/depth/motion geometry at stable boundary and preserve display extent; no double shrinking or duplicate upscale. Inspect actual HDR producer and post effects: no downsample-after-NGX or redundant engine upscale. Keep current working path as comparison and separate optional controlled integration.
4. Existing experimental MRT4 path: same-frame producer identity + consumer t1 gate already present, coverage and jitter convention unverified. Upstream uses bound fifth target and accepts finite zero as valid, whereas our current hybrid shader treats zero as sentinel. Establish actual validity contract before changing, use independent validity mask if supported. Compare native vector sign, units, camera-inclusive semantics and camera-only fallback. Never add camera motion twice.
5. Matrix jitter: audit current/previous/inverse matrices, exact buffer identities and sizes, raster/depth/lighting consistency, HairWorks and weapon path. Projection jitter and viewport jitter exclusive. Evaluate against existing route before replacing. Fur DXBC rewrite and terrain derivatives separately audit exact shaders, checksums and fallback; preserve upstream MIT credits if imported.
6. Compare equal resolution/preset/scene on RTX: real FPS and 1% lows, CPU/GPU timings, latency, VRAM, ghosting, foliage/fur, AA, HBAO+, weapon/water, UI, transitions and rollback. Grouped functional owner trial only after private gates. NR remains separately blocked on actual feature create/evaluate contract; FG optional and no replacement of native swapchain for NR.

## Offline tool

audit/subresolution_native_locator.py consumes a local FC64.dll, reports JSON to stdout and never writes the file. Only the known hash from game_preflight.py is considered the current recognized binary; even its static candidate does not establish safe writable memory or effect. Synthetic PE tests are integrated into the existing audit unittest discovery. No game executable or raw bytes committed. No game test or private SDK build requested at E37.


## E38-HYBRID
E38-HYBRID — E37 CI49149390073 5/5, Windows 66/66, audit 423 and settings 50 passed. Add opt-in -MotionZeroValid (requires MotionHybrid), default off; reuse 32-byte CS parameter padding, finite raw zero accepted only when requested, optional jitter correction independent; invalid suppression and same-frame MRT4 provenance unchanged. WARP tests extend existing shader, no extra GPU pass/allocation. Upstream shaders.h accepts abs(vector)<4 incl zero and falls back for invalid; our <=4 and invalid suppression intentionally distinct. Coverage not proven. No private build, game or main changes. [skip ci] only to group with E39 NR placement before combined CI.
