# E29-NR — conditional internal D3D11/D3D12 interop for FC4 (2026-12-13)

E29-NR — Last Light Redux live schema 2 report received: distinct metro.exe SHA256 8b16746b2786ea3de533c8aec6fddb96de72633ef0b4234f6eb0eed1509adb31, version 1.0.0.4; SR/NR SHA256 and signatures match Metro 2033 exactly, same ten observed modules, same named graphics dependencies including amd_fidelityfx_dx12.dll. No NR evaluation API proven. Owner asks feasibility of internal D3D11/D3D12 interop. Document conditional alternative only; native official D3D11 remains preferred, no transport code, no SDK/runtime or main change. Microsoft documented shared textures/fences offer a plausible path with same adapter, private resources and no CPU readback. Authorized NR SDK and compatible SR/NR session ownership still required; no assumption that Metro uses exact proposed transport. No repeat inventory requested.

## Architecture decision for Claude
Keep the game's native ID3D11Device, immediate context, swapchain, resolution route, NGX SR and presets unchanged. A separate D3D12 device on the same physical DXGI adapter (verify LUID) is a possible optional NR transport. Do not replace Dunia's native D3D11 device with D3D11On12: Microsoft documents D3D11On12CreateDevice as creating a new D3D11 device over an existing D3D12 device/queue, not retrofitting an arbitrary D3D11 device. No general renderer conversion. Study-only alternative, no owner approval to activate, no actual backend.

Candidate seam remains after successful SR evaluate and before proven HUD-free publication, only if vendor NR contract permits that sequence; otherwise qualify correct boundary or official joint evaluation. Copy from private immutable SR reference to distinct shareable allocation; share required motion/depth only if documented by SDK. D3D12 reads shared inputs, writes separate private candidate; hand back result to D3D11 and publish only if same frame/epoch, complete and safe. No swapchain sharing, no SR history contamination, no engine resources exported. Shared resources are a separate interop path: do not relax NR1 native preflight's deliberate MiscFlags=0 guard.

Use official Windows APIs: D3D12 shared committed texture/heap and NT handle, D3D11Device1 OpenSharedResource1, D3D11Device5 OpenSharedFence, D3D11DeviceContext4 Signal/Wait and D3D12 queue fence synchronization. Verify exact resource format, layout, bind flags, feature tier, device/adapter identity and actual sharing support; ExtendedResourceSharing alone is not proof of cross-API format support. Use explicit D3D12 state transitions, monotonic fence values, two-direction ownership, no reuse before retirement, no wait on unscheduled signal. No indefinite CPU wait. GPU queue waits can still stall or TDR; normal fallback cannot undo device removal or GPU hang. Require bounded preflight/backpressure; never publish a previous-frame result merely to avoid a wait. In-flight failed output quarantined until safe retirement, no forced resource free. Do not promise zero copies or zero stalls.

Keep default off: no D3D12 device/queue, handles, allocations, synchronization or additional hooks in live off path. No second NGX/SL session unless NVIDIA documents compatible coexistence/ownership; if unsupported, mutually exclusive controlled experiment only, not silent SR replacement. No raw entrypoint calls, guessed feature IDs, app ID substitution or borrowed commercial runtime. Real NR still blocked on authorized SDK/API contract even if transport works.

## Proposed staged qualification (not yet implemented)
I0: isolated SDK-free D3D11/D3D12 host with real same-adapter devices; test shareable FP16 color and separately documented formats, shared fences and bidirectional copies with deterministic GPU data. Readback for fixture only. No game injection.
I1: failure injection, resize/epoch, identity, format refusal, skipped frames, queue ownership and bounded retirement, device removal and resource cleanup; compare original/candidate bytes; test same-frame publication simulation and off invariance.
I2: only with authorized NR contract, separate RTX host: actual NR evaluation, SR coexistence and independent lifecycle; verify SDK/pins, latency, format/inputs and GPU state restore. No inference claim from WARP or transport.
I3: only after gates, integrate optional path in branch at qualified boundary with no per-draw hook, preserve original SR/DLAA behavior; compare native/SR mode matrix, frame time, VRAM, reset, load, menu and rollback. Claude owns main integration, no blind merge.

4K RGBA16F = 63.28 MiB/texture; 2 distinct surfaces = 126.56 MiB of logical payload before other resources, alignment, histories or rings. Not measured VRAM. 90 FPS baseline + 3 ms serialized incremental work gives ~70.9 FPS; +5 ms gives ~62.1 FPS. Actual scheduling/copy/inference cost unknown.

## Sources (Microsoft API docs, inspected 2026-12-13)
- https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-createsharedhandle
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11_4/nf-d3d11_4-id3d11device5-opensharedfence
- https://learn.microsoft.com/en-us/windows/win32/direct3d11/direct3d-11-4-features
- https://learn.microsoft.com/en-us/windows/win32/direct3d12/direct3d-11-on-12
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ne-d3d11-d3d11_shared_resource_tier
- https://learn.microsoft.com/en-us/windows/win32/direct3d12/user-mode-heap-synchronization
No source copied. Metro observations are reference evidence, not FC4 interoperability qualification.
