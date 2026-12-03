# Repository audit — 2026-12-03 (baseline ff23004)

Scope: inventory of 289 tracked blobs (4,119,602 bytes), CI workflow, both
CMake configurations, diagnostic package/installer and native profile paths,
native D3D11 draw/Present/creation hooks, shader hashing/identity registries,
Streamline session/loader and saved audits. CI130: all four jobs successful.
This is a repository-wide architectural and targeted static code review, not
an exhaustive line-by-line or binary/security certification. Local container
unavailable; no profiler, original game data or RTX run in this session.

## Fixed in this audit
- CI previously listed individual audit tests and omitted test_v05,
  test_native_pipeline and test_temporal_registry (including generated
  registry freshness). Discover all test_*.py in audit and settings on Linux;
  keep Windows-specific integration tests. Check generated tracked files
  remain unchanged. Include native-builder path in trigger.
- Diagnostic kit omitted feu_menu_sources.py. Include and smoke-test --help;
  regression builds a synthetic kit without executing any DLL.
- Profile preserve and already-effective requests could serialize the entire
  XML, alter formatting and create needless backups. Return exact
  original bytes when target attributes are unchanged; cap staging read
  before parsing; regression checks no consent/write/receipt for no-op.
  Non-no-op XML serialization can still change formatting; retain backups. Existing rejection of XML declarations beginning with <! (including comments and DTDs) is unchanged.
- SHA-256 opened and closed a Windows algorithm provider for every shader.
  Reuse one provider over the quiescent hook lifetime; BCryptHash still
  uses independent one-shot hash state per call, exact digests unchanged.
  Open before attaching, close after hook removal. No claimed FPS benefit
  without measurement. Existing shader/reflection/WARP tests exercise path.

## Open findings, priority
| Priority | Area | Evidence / next action |
|---|---|---|
| P0 | Native UI and runtime integration | FEU real code not recovered, no verified engine callback; only controlled host exports. Finish frontend registration, focus/navigation, settings persistence and actual backend binding. |
| P0 | DLSS/DLAA | Session and WARP snapshot support exist, but proxy does not own Streamline startup/device/chain transfer and raster jitter remains unverified. Keep native fallback; no forced semantic attestation. |
| P0 | Reflex/PCL | Real simulation/input/render markers and PC latency not connected. Don't convert frame time into latency. |
| P0 | Packaging | No final offline installer or exact redistribution permission. Validate authorized local payload, signatures, install transaction and rollback before production. |
| P1 | Hot path | native_hooks.cpp observe/PS bind and producer bookkeeping remain diagnostic-heavy; active pixel budget up to 100k draws, SHA registration up to 4096 retained identities. Separate release feature dependencies from diagnostic capture, benchmark with diagnostics disabled, no blind removal of provenance checks. |
| P1 | GPU overhead | Spatial and FPS paths use context-state swap, COM queries and transient RTVs; snapshot copies full-sized textures. Profile GPU/CPU cost and VRAM under resize/device changes; no retained swapchain backbuffers. |
| P1 | Source parser | FEU extractor assumes UEF/FWS v8 and narrow FAT2 layout. Need actual movie bytes and AS2 analysis; no inference from string hits. |
| P1 | Installer transactions | Diagnostic install validates DLL hashes and refuses conflicts; interrupted partial copies can require manual cleanup. Production installer needs atomic publication and exact receipt/backup, hardlink/reparse/path checks, crash recovery. |
| P1 | Config | schema, generated Lua and Python staging have separate lifecycles; unify actual requested/effective/error status before native UI. Live FPS backend currently has no persistence or real native callback. |
| P2 | Code structure | native_hooks.cpp is ~76 KB, several responsibilities and duplicated state logic. Extract diagnostic registration, render ownership, presentation, settings and trace modules after regression coverage; avoid broad rewrite before integration. |
| P2 | Offline builder | Large assets read repeatedly for SHA verification and copy checks; stream package hashing/copying where practical; check cross-archive semantic conflicts, not only file paths. |
| P2 | Build efficiency | CI runs full four-job matrix on all code changes; keep coverage until native integration stable, then use measured path-aware matrix/caching pinned dependencies. No unnecessary hardware recaptures. |

## Acceptance
No source or runtime audit can certify the in-game result without a final
consolidated validation on the target hardware. Keep main/pause native
Enhanced menu, private release and no proprietary binaries in Git.
No new hardware test requested. CI for this change must be checked.

## Additional issue discovered by CI131
The newly exercised kit subprocess failed under Python 3.14: local `audit/inspect.py` shadowed the standard-library `inspect` used by argparse/dataclasses. Rename the project script to `fc4_shader_inspect.py` and update its consumers and historical usage documentation. Keep the test enabled. 107 other audit tests passed; next CI must confirm the fix.

CI132 found two remaining inspector references; fixed in b976cb9. CI133 all 108 audit tests passed, but the new no-op fixture contained a comment rejected by the existing conservative XML guard. Use a valid declaration/whitespace fixture and separately assert DTD/comment rejection; no runtime guard relaxed.
