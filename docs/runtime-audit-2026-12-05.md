# Runtime and integration audit — 2026-12-05

Base: 6a4d67f3b380af7017a774b289f07b74e88650a8; CI396 5/5 success, including hosted WARP, not the private SDK target. Git inventory: 443 tracked blobs, 16 tree entries; targeted static review across executable subsystems, not exhaustive line review or security certification. No local Windows/RTX or game execution; repository clone unavailable in this environment. Existing functional logs stop at render interval ready.

## Prioritized findings

| ID | Severity | Location | Finding / correction criterion |
|---|---|---|---|
| R1 | Critical | native_geometry_frame.hpp, native_hooks.cpp, private-ngx/ngx_proxy_host.cpp | First accepted depth identity may be auxiliary; missed main-depth draw blocks the entire interval. Depth-only route now covers null PS only; alpha-tested and other passes remain open. Use existing evidence to identify exact contracts and track coverage per resource; do not simply ignore missing main-depth draws. |
| R2 | Critical | nativeGeometryDraw, NativeGeometryFrame::reject, NativeDlaaSession | Raster jitter already submitted cannot be undone when later gates reject. Native compose fallback is not a true unjittered rollback. Require demonstrated scene-wide policy before jitter, or a verified native temporal fallback; no release enablement meanwhile. |
| R3 | High | native_hooks.cpp hookPresent, uploadOwner, hookExecute, write hooks | Every hooked Present currently invalidates all mirrors, including off-owner alternate chains; owner-only render boundaries differ. Potential starvation, not established cause in game. Some actual immediate-context resource writes use uploadOwner without latching conflict. Audit all write entries; preserve conservative invalidation for ambiguous/shared chains, require explicit nonowner conflict and regression for unrelated chains. |
| R4 | High | audit/private_ngx_trial.py, private-ngx/build_private_proxy.ps1 | Installer self-hashes current DLLs but does not consume build receipt/source commit; incremental or mixed builds may be indistinguishable. Generate fresh source/ABI/binary receipt after each successful build; require matching set before installation. Existing hash-based rollback must remain. |
| R5 | High (CPU) | native_hooks.cpp recordSceneDraw, native_geometry_frame.hpp recordOutputUavs, camera_capture.cpp, pass_trace.hpp | Per-draw COM getters for 8 RTVs and up to 64 OM UAVs, repeated shader lookups (linear vertex registry) and repeated buffer descriptors/mutexes. Optimize by validated state tracking, indexed shader lookup with retained identities, skip expensive raster checks for noncandidate shaders only when external contract permits. Must invalidate on setters, ClearState, command-list execution and context changes. Do not remove writer coverage to improve FPS. |
| R6 | Medium (GPU) | src/d3d11_frame.cpp captureDuniaDepthMotion, stage split PostFX | Full-size copies of depth, motion and color plus reconstruction. At 3840x2160, R32 + RG16 + RGBA16 = 132,710,400 bytes payload per frame (126.56 MiB); read+write traffic theoretical, actual GPU cost unmeasured. Investigate direct compatible resources or safe lifetime joins; preserve producer/consumer ordering and avoid aliasing. |
| R7 | Medium | settings/schema.json, stage.py, menu/Enhanced.lua | Missing explicit dlaa_m request despite direct NGX M. Corrected in this batch (request only), preserve existing K and default native. Streamline adapter currently K for DLAA; do not silently relabel or activate. |
| R8 | High (release) | docs/project-state.json, menu/EnhancedFovNative.lua, EnhancedFpsRow.as, hdr_api.cpp, reflex_session.cpp | Native menu receiver, camera setters, actual Reflex marker timings, HDR output and SR internal geometry still blocked. Keep settings unavailable; no claims of native feature effect. |
| R9 | Medium | .github/workflows/native.yml, private-ngx/CMakeLists.txt | Public CI exercises fixtures, not private SDK host. Add a local authorized compilation and coherent receipt gate, avoid public SDK binaries. |
| R10 | Medium | native-runtime/cpu_affinity.hpp, settings/stage.py | CPU affinity opt-in respects topology and original mask; do not force 4 cores or disable SMT on Ryzen by default. Profile queue/mip settings not verified performance wins. |

## Reviewed safeguards

Pinned dependencies and actions, read-only default workflow permissions, exact game-build check, explicit SDK ownership, no shared NGX/Streamline session, source-only private SDK route, transactional staging and hash-based uninstall, no automatic shader or profile changes for unverified requests. These checks are not proof of security or full runtime correctness.

## Order

1. Correct ownership/boundaries and depth/geometry coverage; isolate non-null PS routes by real shader evidence.
2. Establish no harmful partial-jitter fallback; verify DLAA publication and visual quality before enabling SR.
3. Make private incremental-build receipt mandatory and trace actual loaded model; group final functional validation.
4. Reduce per-draw CPU work and full-frame copies with measurable correctness/performance acceptance.
5. Continue native UI/FOV/Reflex/HDR in independent tracks; no user diagnostic repetition.

## Correction batch 1

2026-12-05 — CI397 run 47500132733 on 85413ef completed 5/5. Audit R3/R4/R5 partial corrections: native context write hooks check wrong immediate-context owner before forwarding (including Map/Unmap, copy/update/discard, ExecuteCommandList, view writes, resolve); existing invalidation and native forwarding remain. Ignore alternate Present for temporal state only after activation and positive distinct canonical D3D11 device identity, preserve conservative handling on same/unknown device. WARP tests actual same/distinct device predicate. VertexIdentityRegistry uses bounded open addressing (retained COM identity, duplicate protection, reset only), no additional GPU work. Private runner requires current clean source commit and existing builder receipt, pinned dependency revisions, exact three DLL sizes/SHA256, rechecks set before installation; builder verifies source again after build. Fresh scripted build required; old incremental receipt rejected, no arbitrary restamping. Existing rollback unaffected. Receipt is consistency/provenance evidence, not cryptographic build attestation; tests cover BOM, old source, altered DLL and duplicate names. No changes to SDK contract, geometry coverage, jitter rollback or release availability. Same-device alternate and unhooked state changes still open; no measured FPS gain. New CI pending; no user diagnostic.
