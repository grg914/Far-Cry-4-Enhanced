# Quality profile staging and Reflex prerequisites

## Quality (offline only)

The NVIDIA FC4 guide https://www.nvidia.com/en-us/geforce/news/far-cry-4-graphics-performance-and-tweaking-guide/ documents individual quality settings, custom profile selection, the Lighting Quality Ultra High value and AlphaToCoverage 0/1/2. The XML attribute spelling is corroborated by publicly shared FC4 profiles (https://steamcommunity.com/app/298110/discussions/0/601906562849580023/), not by an official XML schema. Never create absent fields in the new quality path. Values are requests; acceptance and visual effect must be tested in game.

- quality_preset=ultra: GeometryQuality, TerrainQuality, VegetationQuality, WaterQuality, EnvironmentQuality, PostFxQuality -> ultrahigh. This is a stock-quality preset, not a claim of beyond-stock LOD.
- lighting_quality=ultrahigh: LightingQuality -> ultrahigh.
- alpha_to_coverage=0/1/2: explicit RenderProfile AlphaToCoverage; effectiveness depends on AA path.
- All new options default to preserve. Existing AA, shadow, depth, resolution, FOV, HDR and texture settings are not changed by these new choices. Existing independent options retain their own behavior.
- Stage via settings/stage.py into a new directory; the original profile is never written. plan.json records requested edits and engine_application_verified=false.
- No changes to the diagnostic capture settings for the next FPS test.

## Reflex

Pinned source: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideReflex.md. Reflex and PCL are distinct features. Before runtime enablement: extend the local pinned plugin registry and verify exact trusted DLL hashes; query support and ReflexState.lowLatencyAvailable; identify real simulation/input, render-submit and Present boundaries; correlate true frame token across these, including skipped frames; place slReflexSleep at the documented engine boundary; always emit supported markers and sleep calls regardless of user mode after integration; set options at least once, handle shutdown and fallback. Verify with Reflex verification HUD and latency traces on hardware. Current diagnostic Present intervals are not simulation frame tokens. Do not insert sleeps into Present or report low latency based on FPS. No new NVIDIA DLL is loaded here; off/on/on_boost are preferences only.

## Next validation

CI tests verify configuration and staging, not engine acceptance. Keep the next diagnostic capture unchanged except for FPS. Validate profile changes separately, with original backup and one variable at a time; confirm whether the game rewrites the profile. For beyond-stock geometry/LOD, locate actual game quality definitions and validate asset conflicts before any additional values.

## Implemented controlled Reflex backend (post CI126)
Exact SDK 2.14.16 sl_reflex.h/sl_pcl.h and guide consulted at pinned commit. FC4SlOpenWithReflex verifies sl.reflex and sl.pcl against private runtime inventory, requests Reflex at slInit (PCL default-loaded by Streamline), checks feature support independently and lowLatencyAvailable, resolves SDK exports. The serial owner calls explicit begin at the verified sleep location, then six real simulation/render/present markers and optional genuine PCL ping for its consuming frame. Same frame token is reused in DLSS during render-submit; no fabricated markers, no Present-only sleep, no automatic frame limiter. Off still sends markers and calls sleep. Invalid frame/order/boundary invalidates report history. Driver report reader exposes explicitly simulation-to-GPU-end duration only, restricted to completed marker frames and bounded freshness by frame index; not PC latency, not display scanout, not a substitute for PCL. Game integration needs real simulation and render boundaries, ping routing, thread synchronization and independent full PC latency measurement. Serial host constraint may need extension for overlapping engine frames. No FPS+latency display enabled yet. WARP/CPU mock tests only, actual RTX validation grouped later. No new test request.

Cross-feature regression: actual Session::bindDevice resolves optional Reflex/PCL exports through mocked SDK, starts one token, reuses it for DLSS evaluation (no second token acquisition), rejects a mismatched active frame and checks unsupported Reflex leaves ordinary DLSS functional. Startup ownership transfer is blocked during active Reflex tracking. CI for this extension pending. Render timing remains only a component of PC latency.

## Shared strict native profile transformation and replacement
CI173 passed all five jobs. The offline staging and closed-game Apply path
now share a strict unique RenderProfile/CustomQuality/quality parser and
reject absent TextureQuality/DisableLoadingMip0 on explicit requests, rather
than creating fields in staging only. The report lists exact before/after
attribute edits, including texture, mip0, custom selector and FOV factor;
requested values and actual engine acceptance remain separate. Apply and
Restore recheck the expected profile bytes after temp-file preparation, just
before replacement; the original receipt survives a refused replacement.
Caller must still exclude concurrent writers (including cloud sync); this
is not a filesystem CAS or a live game callback. No game changes or new
hardware test requested. CI of the new commit must be checked.


## T44 — distinction of legacy approximation from late-camera provenance

GPT T44 — reviewed existing ReflexSession, direct NVAPI implementation, archived engine function/linkage reports and FC4Hook native/script-thread evidence; no independent engine input/pose producer or frame-token ABI identified. Claude legacy NVAPI sleeps/three consecutive approximate markers after Present are not simulation evidence; preserve legacy options/behavior, never use those markers for Latewarp provenance. Reuse nativeUploadDescriptor and existing D3D11 Map/Unmap/UpdateSubresource/Copy/ExecuteCommandList hooks: count actual owner-context completed WRITE_DISCARD lifetimes separately from full default updates to exact observed camera buffer, no reading write-only mapped memory. Refresh private render snapshot when recognized write followed by recognized draw; clear counters, compare to Present copy. Reject unpaired/partial map, opaque write, command list during observation, changed extent/source. Not all writer coverage, no independent late input, no pointer/offset guesses or gameplay memory writes. Existing WARP fixture expanded with real dynamic map/unmap, render refresh, opaque/list/unpaired refusal. Only explicit capture opt-in, no Latewarp activation. T42 final 4/5 cancelled Windows. T43 CI49191972008 4/5 successes observed; windows in_progress. T44 CI/private pending. Next concrete blocker: exact independently updated camera source and verified consumer/frame identity; reuse archived local evidence if available, no repeat of prior RTX bench, no owner trial. main/Claude unchanged.


## T45 — distinct reverse-Z ABI candidate

GPT T45 — reuse E48/T43 isolated RTX feature and original parameter writer. Add explicit depth convention enum with original forward-Z default; reverse-Z sets only Latewarp.DepthInverted=1 and unknown conventions refuse before map writes. Existing parameter recorder checks both. Opt-in --evaluate-dunia-reverse-z uses RH finite reverse-Z DirectXMath projection (near/far swapped), depth .05 complementary to legacy .95, original scene, zero MV/transparent UI, two poses and existing input/poison/retirement/pin checks. Independent target pixel ray inverse-rotation and projection into rendered camera; restrict to stable four-neighbor color regions and positions where identity is wrong; require >1% eligible and >=80% RGB agreement. Candidate threshold, not RTX evidence or SDK guarantee. Legacy test unchanged and not requested again. Existing run_neural_execution.ps1 gains mutually exclusive -LatewarpDuniaOnly, stages only exact SR+Latewarp DLL pair, builds only warp target, no NR runtime or execution; one separate positive marker and report scope. No automatic deployment or new user run requested. Prior camera producer research remains blocked: no independent late input source. HUD semantics, nonzero motion, actual guide resize, same-session execution, private compile and real game remain unverified. T43 final 4/5 Windows cancelled. T44 CI49192312825 4/5 successes observed; windows in_progress. T45 CI/private pending. Next reuse postGuideShader for display-resolution private guide conversion or establish genuine engine late camera source; no repetition of closed campaigns. main/Claude unchanged.


## T47 — reused native query boundary

GPT T47 — reuse NativeActiveQueries from the already developed native runtime, not another query tracker. Direct route installs exact ID3D11DeviceContext Begin/End vtable slots 27/28 only when explicit latewarpCapture is enabled; retain exact immediate context before hook enable and track queries even before first Present and during own timing instrumentation. Observe Begin before/End after original; foreign-thread query or opaque ExecuteCommandList loses proof permanently. Existing guard checks owner, exact context, clear query epoch, loss mask and no D3D11 predication without changing predicate. Actual capture camera/scene/tail and Present diagnostic are gated; refused frame discards candidate, no sticky loss reset at Present. Existing WARP capture fixture extends with real occlusion Begin/End, epoch changes, active predicate retained and opaque loss. No private dispatch/evaluation/publication added to game, no claim of pre-install query coverage, all writer coverage, cross-thread serialization or genuine late pose. Query-safe observation is necessary but not sufficient for live activation. T45 final 4/5 Windows cancelled. T46 CI49193134905 4/5 successes observed; windows in_progress. T47 CI/private pending. Next prioritize genuine engine late source; reuse actual original captures and qualify RTX reverse-Z/HUD/guide ABI and same-session evaluation; no repeat closed campaigns, no owner trial. main/Claude unchanged.
