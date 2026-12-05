# Private NGX D3D11 lifecycle probe

Source-only, standalone Windows x64 executable. No game files, hooks, SDK distribution, or Streamline coexistence. Not in root CMake or CI. This is not a release or a quality benchmark. Read [architecture and license notes](../docs/ngx-d3d11-alternative.md) first. The pinned SDK license must be reviewed and applicable rights established by the local operator; the build option is an explicit acknowledgement, not a grant of rights.

Use only a trusted local checkout of official NVIDIA/DLSS at `9981c6350dc58c0ce21f024fd65e31e851c31689`, LF header bytes and original binary bytes. Configure checks Git blob identity of the six directly used headers, static library and feature DLL. Build and runtime must use a private directory outside the game and repository; do not redistribute the staged output. Private MSVC x64 compile/link has succeeded on the tested toolchain. Run the following only in a local authorized Windows development environment:

```powershell
cmake -S private-ngx -B "$env:LOCALAPPDATA\FC4NgxProbe\build" -A x64 -DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON -DFC4_NGX_SDK_ROOT="PATH_TO_PINNED_LOCAL_SDK"
cmake --build "$env:LOCALAPPDATA\FC4NgxProbe\build" --config Release
```

The executable requires the operator's own legitimate project GUID (not a borrowed ID) and an existing private absolute data directory. Do not run with the game open or from its bin directory.

```powershell
& "$env:LOCALAPPDATA\FC4NgxProbe\build\Release\fc4_private_ngx_probe.exe" --confirm-private-sdk "<OWN_PROJECT_GUID>" "<EXISTING_PRIVATE_ABSOLUTE_DATA_DIR>"
```

Success requires SDK capability/optimal dimensions, create/evaluate twice (reset on first), fully finite non-sentinel RGB output, restored viewport, observed staged feature-module path and GPU completion before orderly release/destroy/shutdown. A nonzero exit is not proof that NGX requires a swapchain: inspect the exact stage, SDK logs, hardware/driver and link/runtime dependencies. A successful result proves only the isolated no-swapchain lifecycle on the tested device and runtime, not preset selection internally, visual quality, performance, engine timing, actual game temporal inputs, SDK integration or coexistence. No automatic SDK fetching or claim that the driver cannot choose/update internal components.

The probe verifies the actual default D3D11 hardware adapter vendor ID before NGX initialization. If it is not NVIDIA, stop rather than classify the SDK as unsupported. On multi-GPU PCs the operator may assign this executable to the NVIDIA adapter using Windows Graphics settings; no adapter is inferred from the presence of an RTX card. GPU readback now waits for a bounded event query and uses nonblocking Map; SDK calls themselves have no guaranteed time bound. Device removal or uncertain completion is a failure, not a proof of incompatibility. Build staging should be verified again before use (Git hash-object --no-filters on the staged DLL must return 23c4672e4a31ef303e8f98ff4f0d146bd1718ccf).

Status: private Windows Release rebuild and isolated lifecycle succeeded at c84b1e4; two native DLAA submissions/readbacks, no swapchain, exit 0. See normalized evidence and architecture record. No repeat of this campaign or game activation.

## Private frame backend (source, not a game kit)

The owner selected direct NGX as the primary development route. The optional `FC4_NGX_FRAME_BACKEND=ON` target builds `fc4_ngx_frame`, implementing the shared FrameSession contract with the real NGX API. Also set `STREAMLINE_INCLUDE_DIR` to the existing pinned public headers (types only; no Streamline DLL load). Build explicitly with `cmake --build <private-build> --config Release --target fc4_ngx_frame`. The host supplies exclusive SDK ownership, actual render owner, verified input semantics, measured same-frame delta and quiescence; stop on the owner even after partial initialization, retain the instance on stop failure. Current frame backend requests M for DLAA and controlled-host Quality, accepts independently verified linear HDR input with per-frame pre-exposure (unit only for explicitly unscaled scene), and uses auto-exposure without a supplied exposure texture. Native Quality geometry, Reflex and automatic game hookup remain unavailable. No new smoke requested. No private SDK compilation or execution in hosted CI.

## DLSS 4.5 owner policy

The primary direct NGX frame backend explicitly requests preset M for DLAA and Quality (second-generation Transformer). The current feature creation remains native DLAA only; Quality/SR geometry is not enabled. The isolated lifecycle probe stays K, preserving its prior evidence. NVIDIA recommends K for native/Quality/Balanced as a quality/performance tradeoff; M may cost more GPU time. The owner prioritizes the newer model. See NVIDIA's [DLSS 4.5 Super Resolution FAQ](https://www.nvidia.com/en-us/geforce/forums/geforce-graphics-cards/5/580689/dlss-45-super-resolution-faq-updated-jan-14/). Requested preset is not observed runtime model; verify the actual model and visual/latency behavior during final game validation. No new isolated smoke.

## Controlled DLSS 4.5 Quality preparation

`NgxNativeOptions::mode` now accepts `QualityMode::quality` in addition to default DLAA. The actual render extent comes from NGX optimal settings; output extent is supplied separately. Quality requests M and uses native render-size undilated 2D motion with pixel-space scaling based on the input dimensions. No dynamic resolution or native game resizing. `NativeDlaaSession` deliberately rejects Quality until the separate Dunia internal-resolution and post-FX coverage contract is implemented. Private CMake derives the expected staged DLL SHA256 from the exact verified Git blob and selects static CRT consistently with the known local SDK probe. No SDK binary is added to Git. Private compilation and end-to-end game validation still outstanding.

## Private proxy target

Configure with both `FC4_NGX_FRAME_BACKEND=ON` and `FC4_NGX_PRIVATE_PROXY=ON`, plus audited local `MINHOOK_SOURCE_DIR` and pinned public `STREAMLINE_INCLUDE_DIR`. Build `FC4PrivateNgxProxy` in the private build tree (builds and stages the proxy and the two original project DLLs). The source-only proxy exports explicit host discovery/attach/detach functions in `ngx_proxy_host.hpp`. The trusted engine host must select the actual main device before shaders, provide the admitted exact VS/PS pairs, whole-scene/writer/depth seal, raster offset and temporal/color evidence. Discovery retains the original chain; NGX attaches directly to its actual device and managed combined DLAA session, never upgrades the chain or loads Streamline. Explicit owner-thread detach after GPU completion precedes hook stop on startup owner. Do not install in the game until these host contracts are implemented and the private build validated. Quality/SR and Reflex remain separate pending engine integration. The private proxy does not automatically enable DLAA and is not a playable kit.

## Optional automatic candidate discovery

Only the private proxy (or isolated WARP fixture) recognizes `FC4_ENHANCED_NGX_AUTO_DISCOVERY=1` together with `FC4_ENHANCED_NATIVE_UPLOAD_MIRROR=1` before the first forwarded creation. Diagnostic and trace modes are incompatible. The first successful eligible multithreaded NVIDIA D3D11 device (FL11+) is a candidate only, not a primary-device attestation. Original outputs and HRESULT are preserved; later devices do not replace it. Parent factory and initial combined chain are observed, then exact native compose/blit/ordinary Present discovery must confirm the original chain. Assumes serialized startup hook installation and the observed CI231 device topology; other device topologies can remain native. `FC4PrivateNgxDiscoveryArmed` reports installed discovery, not SDK availability or game activation. Stop on startup owner, with actual quiescence and after any SDK detach. One attempt per process. No automatic attach, jitter, NGX evaluation, private compilation or playable-kit claim.

## Explicit scene pre-exposure

The provider may supply either the existing unscaled linear scene flag, or `NativeSceneExposure` with the actual frame index, finite positive factor already multiplied into scene RGB by the engine, and independent linear pre-exposed evidence. Contradictions and missing/stale values reject. The native compose path forwards the resolved scalar to the shared frame and the direct NGX backend sets `InPreExposure` each evaluation; `InExposureScale` stays unity and SDK auto-exposure stays enabled. No color-space inference from texture format and no reuse of post-FX masks. The exact pinned NVIDIA header `include/nvsdk_ngx_helpers_d3d.h` maps both parameters independently (zero would default to unity; our validation rejects zero). This supports an explicit radiometric contract, not automatic extraction from Dunia or proof of matching output radiometry. Private compile and game verification required.
