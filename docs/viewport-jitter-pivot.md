# Architecture pivot — campaign and Valley of the Yetis

## Why stop extending individual shader admission

CI444 all five jobs passed (c96eda4). The following private functional trial, source c96eda4, completed with exit 0 and all three DLLs removed. Last bounded sample: 2640 Presents, 2417 depth candidates, 2416 depth selections, 351093 main-depth draw observations, 313715 camera candidates, 33707 rejected VS calls, 20139 preflight passes, zero preflight-ready, zero successful seals, zero compose attempts. The counters are cumulative observations, not coverage fractions or timings. NGX creation succeeded; no evaluation. Owner reports windowed mode again. Prior CI291 already recorded a windowed chain; root cause unknown. Do not force fullscreen or remove resize safety.

The current per-shader all-or-nothing raster admission is not a scalable approach to different levels, materials or DLC. Freeze this experimental route as a reference, not a release fallback. No further digest-by-digest admissions as primary development strategy.

## Candidate alternative

Use a shared fractional D3D11 viewport translation after the last vertex-processing stage. Microsoft documents the viewport transform:
https://learn.microsoft.com/en-us/windows/win32/direct3d11/d3d10-graphics-programming-guide-rasterizer-stage-getting-started
https://learn.microsoft.com/en-us/windows/win32/api/d3d11/ns-d3d11-d3d11_viewport

This moves raster positions without rewriting VS/GS/DS constants or original shaders. It is not identical to a projection change at clip boundaries, and it changes the relationship between interpolants, depth, SV_Position and screen-space shader calculations. The actual renderer's viewport/scissor and main-depth phase must be respected. Do not shift UI, shadow maps, lighting fullscreen passes, temporal conversion or native composition. Do not assume every draw with a bound DSV is 3D. Preserve viewport state and unjittered auxiliary stages. Prefer shared pass/resource state and renderer phase to shader digests. Exact archived fullscreen route hashes remain useful as initially proven phase markers, not a claim of DLC coverage.

Motion: for archived previous-minus-current object PS with centered camera and zero offsets, a viewport shift introduces -jitter/extent into current-coordinate-derived vectors, while other producer conventions may differ. Need an isolated compensation path using actual PS semantics and nonzero-vs-zero sentinel handling, or an equivalent shared engine camera offset; never globally bias the native corrected motion surface. Retain existing camera fallback reconstruction and independent matrix check. Need a controlled synthetic previous-varying and native resolve fixture that tests both signs, stationary/dynamic objects, zero sentinel, depth edges and screen-space effects before live admission. No assertion that the new helper establishes these requirements.

## Exit criteria, no more shader-count treadmill

1. Prove a real scene/depth/motion to NGX/compose handoff without modifying geometry (explicit zero-jitter bring-up only, not production DLAA and not fake verified jitter). Use isolated mode, retain native render, history reset and native fallback. Existing NGX capability and private receipt checks remain.
2. Validate the shared viewport mechanism and corrected motion on controlled fixtures; integrate phase-based scene selection with coverage of depth-tested and depth-writing 3D plus transparent geometry as appropriate. Keep UI/fullscreen stages native. If reliable phase separation cannot be established, investigate upstream Dunia camera/provider call site from the pinned engine instead of adding shader hashes indefinitely.
3. One final functional campaign tests the main story AND Valley of the Yetis, same native AA Off extent, moving character/camera/foliage, HUD/menu, scene transitions and stable fullscreen/borderless choice. Require sustained actual NGX evaluation and compose/Present joins, image quality and no partial-jitter artifacts. No new user diagnostic-only campaign. No claim of DLC compatibility before the actual DLC test. DLSS Quality SR follows DLAA; different render extent remains a distinct dependency. Reflex separate.

If neither common injection route can be validated, ship neither as working DLSS; native AA or DLDSR remains a playable alternative, not DLAA. No proprietary game code or SDK in the repository.


## Implementation checkpoint

2026-12-05 — Implement explicit private --evaluation-only unjittered NGX bring-up after viewport pivot. New combined route flag, matching DLLs rebuilt; only built-in private host with archived assumptions and explicit environment. Native main-depth camera witness counted separately from jitter submissions, zero offset enforced, skip per-shader coverage/MRT allowlist only in this nonpublishing mode; keep exact selected chain/depth, CPU camera and motion matrix, typed depth/motion/copy/scene writer/compose resource joins and owner/resize/SDK gates. Isolated evaluation output discarded; original composition always runs, history reset, no fake production DLAA or publication witness. WARP native witness/zero-offset rejection and Python environment opt-in tests. This is a bring-up mechanism, not the final viewport route, not a DLC validation. No new user test requested; continue independent motion/phase work without waiting for each CI. C28020 open; new CI pending.


## Shared viewport motion convention

2026-12-05 — CI445 run 47521134218 5/5 on 95e577f. CI446 launched on 07d6d3f, no wait before independent development. Add explicit object-vector convention to private GPU reconstruction: previous-minus-current UV with unjittered previous varying and current viewport displacement -> add jitter/extent ONLY to original nonzero object branch; detect zero sentinel first, do not reclassify compensated zero. Zero input uses existing unjittered camera reprojection. Require separately attested preservation of zero sentinel and explicit convention; reject unknown convention. No global bias to native motion, no new dispatch/readback, existing default unchanged. WARP fixture tests both signs, exact cancelling FP16 vector, moving object and zero-camera branch on non-square extent. Sentinel collision/quantization and mixed producers remain live blockers; no automatic assertion of game semantics, no hook activation. C28020 open; new CI pending; no user diagnostic.


## Viewport phase classification

2026-12-05 — CI446 run 47521608269 completed 5/5 on 07d6d3f (isolated unjittered evaluation route). CI447 launched on 3ac8f99. Add shader-independent viewport pass state classifier from actual immediate FL11+ selected DSV, full extent single-sample RTVs, no predication/SO/OM UAV, depth/stencil write and test state; exact typed RG16 MRT4 identity/overwrite when bound. Depth-tested or depth-writing scene candidates, native no-test/no-write single-output overlay candidates, ambiguous passes fail closed; late read-only single-color candidate separated. Existing archived motion target helper reuses descriptor check unchanged. Real WARP state fixtures cover depth-only, scene/overlay, late color, wrong extent/depth, UAV, blend mask, wrong MRT4 and stencil-write ambiguity. State alone is not proof of 3D vs deferred-light volumes; private trial hypotheses only, no live hook yet. No extra readback or user diagnostic. C28020 open; new CI pending.


## Live shared viewport integration

2026-12-05 — CI447 run 47521778789 5/5 on 3ac8f99; CI448 run 47522131448 5/5 on 3646db8. Wire explicit private --viewport-trial shared raster mode: state-based main-depth draw classification, synchronous scoped RS viewport shift and restoration (no geometry constant mutation), actual typed MRT4 identity held through callback/seal/capture, native overlays, depth-only, direct/instanced/opaque indirect forwarding without fabricated counts, late read-only single-color candidate before compose, close at compose, native preflight and existing rollback/history. Generalize shared-mode discovery and fresh camera witness to reflected VS/GS camera candidates, retain numeric current/previous centered/offset/matrix check and exact fullscreen depth/motion/copy/compose/last-writer joins; no admission based on material hashes. Explicit trial hypotheses for object current viewport displacement and zero sentinel, no production assertion. Nonpublishing evaluation-only remains distinct, legacy route unchanged. New matching ABI, opt-in mutually exclusive environment/runner flags and report mode; WARP late-phase identity/closure and mode rejection plus Python opt-in regression. Depthless geometry, deferred lighting/overlay ambiguity, mixed motion writers/sentinel collision, partial jitter on unexpected late failure, fullscreen and DLC actual behavior remain unresolved; no shader-independent complete coverage claim. No new user diagnostic until grouped functional trial, no SDK binaries in repo. C28020 open; new CI pending.


## Automatic staged viewport trial

2026-12-05 — CI449 run 47522529888 5/5 on cbeaaf8 (shared viewport integration). Make --viewport-trial self-staging within one run: preflight forwards every original native draw, seals planned offset and exact attachments, exposes actual zero jitter and unshifted motion to isolated NGX; distinct success HRESULT never suppresses original composition; discard isolated output/history. Arm viewport only after successful isolated evaluation plus verified native publication/Present, and continue only after successful jittered composition/Present. Failure returns to native evaluation stage. Legacy and explicit evaluation-only remain separate. WARP callback witness/one-shot cancellation and warmup transition regressions. No extra hardware test needed between phases, no release claims; actual campaign/DLC, partial-jitter failure and motion assumptions remain outstanding. CI pending.


## Viewport effective outputs

2026-12-05 — While CI450 runs on 5a7ad6f, correct state-based liveness for bound-but-masked RTVs: actual independent blend write masks distinguish a nonwriting MRT4 from a partial RG writer, preserve exact bound view checks and refuse partially written motion. Keep depth-tested no-output draws native when no color/depth/stencil writes and no predication/SO/UAV; do not use such draws as scene coverage or motion evidence. WARP fixtures for masked MRT4 and read-only/no-output state. No actual DLC/engine execution, no claim of full coverage or performance improvement. C28020 outstanding; new CI pending. Owner wants independent tasks chained without waiting for each hosted CI; final private build and single functional campaign/DLC run only after all mandatory gates.

## Null pixel-shader depth prepass

2026-12-05 — CI451 run 47523051715 completed 5/5 on b38aabc (all jobs inspected); CI446–451 successful. Fix shared viewport pass output liveness when the pixel shader is null: bound RTVs are not color/motion writers without PS execution, while writable depth still qualifies as a scene candidate. Keep exact bound-view format/extent and depth/stencil/UAV/SO/predication guards, no fake motion identity, no new shader hashes or GPU readback. Microsoft D3D11 rasterizer contract: https://learn.microsoft.com/windows/win32/direct3d11/d3d10-graphics-programming-guide-rasterizer-stage . WARP fixture now compiles/binds a real independent MRT0/4 PS for positive cases and checks null-PS depth-only, no-output and restored motion cases. This is a source-level correction, not evidence of the actual FC4/DLC refusal cause or complete coverage; private SDK and campaign/DLC gameplay remain unverified. Fullscreen root cause and C28020 still open. New CI pending; no additional user diagnostic.
