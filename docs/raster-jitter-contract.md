# Independent raster jitter and deferred DLAA publication
The existing real FC4 sample from 91ae2cd5 has unused jitter/matrix fields. Do not use them as evidence. The new explicitly selected verifiedRaster path takes an independently verified centered baseline projection and actual raster projection, with the existing same-frame and new jitterAppliedVerified attestation; it computes signed screen-pixel offsets, rejects changed FOV/depth/other coefficients and offsets outside half a pixel, and retains comparison against the independently supplied reprojection matrix. Raw jitter words may be undefined and are ignored only in this mode. No game attestation is automatically generated.
applyProjectionJitter produces a centered finite perspective raster matrix for an explicit pixel offset; it does not apply it to any live shader or engine. The CPU test checks LH/RH and multiple view distances; a future engine integration must verify real scene raster use and motion consistency, not simply call the helper or feed Halton to Streamline. Zero measured jitter can be diagnosed, not evidence of a useful temporal sampling sequence.
Deferred publication now admits equal render/output dimensions only when the prepared Session is DLAA. Native pass and distinct source/output/destination identities, shader, view, output masks, same frame, state isolation and all previous gates stay intact. WARP test exercises actual GPU copy with mocked DLSS API, no RTX inference.
No change to game startup or menu. No live DLAA, DLSS, Reflex or ADS activation. CI117 (previous commit) fully green; new CI pending.
## Combined projection candidates from existing real capture
CI166 status checked before this change. The offline analyzer now separates
projection inferred from _ViewProjectionMatrix and _ViewRotProjectionMatrix
using the independently captured view rotation. It checks orthonormality,
handedness, perspective coefficients, and the translation row in the forward
direction (avoids subtracting large world positions to infer jitter).
Report center offset and difference from declared projection in render pixels,
with separate RDEF USED flags. No inferred actual raster use. The v0.53
real focused sample has a reconstructed _ViewProjectionMatrix center offset
approximately [-0.00002330, +0.00001707] pixels at 2560x1440, but the field
is not marked USED. This supports a centered matrix candidate, not absence
of jitter in geometry rendering. Synthetic offset, wrong FOV, translation,
rotation, row/column and real-v0.53 regression tests. No new GPU hooks.

## Conservative SV_Position dependency candidates
CI167 checked before this commit: gate:success, avm1-compile:success, windows:success, full-adapter (ubuntu-latest):success, full-adapter (windows-2022):success.
On creation of a reflected FC4 928-byte b0 vertex shader, use D3DReflect
position system-value register and bounded D3DDisassemble text to follow
straight-line arithmetic dependencies from b0 constant rows to that output.
Unsupported opcodes/control flow, relative indexing, uninitialized source
lanes, incomplete position, size/instruction limits refuse the analysis.
Source lane unions intentionally overapproximate component dependencies;
no actual execution or exact dataflow proof. Other buffers/input values
are not tracked; shader stages after VS are not covered. Only row indices
and availability are retained, joined to sampled camera SHA and ordinal
in camera_stats.position_dependencies. No shader bytes or text exported.
WARP verifies the actual synthetic compiled shader and separate text fixtures;
Python checks exact sample identity and bounded row metadata. No new hooks,
no actual game vertex shader analysis yet, no automatic raster attestation.


## Native publication camera discriminator

2026-12-04 — Native publication camera discriminator implemented, not yet CI validated. CI281 used all eight camera slots at 512x512 with zero scene/depth links; legacy focused capture targets two-thirds output and single-sample depth only, unsuitable for the quarantined native TXAA path. In publication mode only, arm existing CameraCapture at actual selected backbuffer extent; accept exact R32G8X24 typeless/D32_FLOAT_S8X24 DSV, mip0 non-array 1x or 2x/4x multisample views, and exactly one matching full-origin/full-depth-range viewport. Reject shadow/ambiguous/off-size candidates before spending bounded sample slots; record native_extent_focus and observed sample count. No new hooks, no depth/color writes, no geometry changes, no readback of depth payload, no root subresolution. Existing legacy focused/surface path unchanged; Python parser admits 1/2/4 descriptors but prior single-sample surface analysis remains single-sample only. Add WARP real depth-view rejection/acceptance and exact identity tests plus parser regression. Actual native depth format, identity, raster use, jitter, motion, exposure, last writer and ownership remain unknown; zero candidates is inconclusive, not proof of absence. This is a distinct camera discriminator, not a repeat of the CI281 publication test; no hardware session requested until new CI succeeds and remaining evidence grouped. No activation or menu availability changes. Prior private NGX isolated lifecycle remains closed.


## CI283 native AA evidence and duplicate viewport discriminator

2026-12-04 — Actual CI283 grouped native AA comparison received and analyzed (archive SHA256 7002bde05b665e2c30018459f8a4c4ddab327f953b07166941c5553c94ecac7f; normalized audit/dunia-native-aa-ci283.json). Both 3840x2160 selected backbuffers, 96 trace events, zero dropped identities, 3/3 exact compose/final-blit links to ordinary selected-chain Present (TXAA chain3 seq40–42, AA-off chain1 seq32–34; IDs process-local). TXAA compose outputs BGRA8/R8 2x; 3 upstream FP16 2x-to-1x shader resolves feed compose t0. AA off both outputs 1x, final single-sample blit, 3 upstream FP16 1x copy candidates whose SOURCE is compose t0, not their destination; no observed FP16 MSAA resolve. Mode0 191 vs 0 episodes, TXAA capture binding budget exhausted, no exhaustive proof. AA-off motion matrix ready (state3), TXAA state1, no motion semantics. No observed R8 reader in bounded traces. Prefer native AA-off path for first DLAA, no global allocation replacement; retain native fallback and secondary passes. Camera zero samples in both: TXAA 88030 matched, 42435 depth rejects, 45595 viewport rejects; AA-off 35905 matched, 13299 depth rejects, 22606 viewport rejects. Both compose raster states show two identical full 4K viewports plus three all-zero slots; this is a concrete duplicate-layout counterexample, not proof the camera draws have that layout. Native camera focus now admits multiple exact full-extent viewports only when all remaining slots are zero, retains selection=1 (ambiguous index) and strict depth descriptor, rejects mixed/nonempty slots, records separate no-match/mixed/duplicate counters. Existing unique and legacy paths unchanged; WARP regression for duplicate candidate and rejection stats. New CI pending. No camera activation, no jitter evidence, no game SDK call, no new menu status. Capture intervals 1199 vs 27 not comparable FPS; no performance claim. No final console cleanup receipts, no independently verified same save/settings or restored AA. Close CI283 publication comparison with scope, no repeat of identical test. No additional game test requested until next distinct camera evidence gate. Keep all dependencies blocked where proof missing.


## Exact sampled temporal matrix binding join

2026-12-04 — Reopened original CI283 archive; exact SHA confirmed. AA-off matrix sample at command 4258791 state3, b0 128 bytes, exact shader 886924cd... RDEF DepthTexture t0, MotionVectorsTexture t1, CTemporalEffectsProvider b0; next observed command 4258792 is a full-size format34 single-sample copy with distinct trace-local IDs. Matrix command itself omitted from publication trace by existing shader filter, so no identity or actual access link; adjacency alone insufficient. TXAA sample remains armed state1. This distinguishes a retained temporal-shader candidate with AA off, not usable DLSS vectors. Change existing publication-only trace filter to admit only exact one-shot sampled motion matrix ordinal and digest inside existing <=6 vertex/one-instance branch; no additional hooks, no extra GPU copy, no general motion draw capture, no ABI assumption or activation. Existing trace budget and Present linkage unchanged; may be absent if sample outside branch or trace exhausted. Add analyzer join on exact command/digest/stage and three distinct depth/motion/output binding IDs; report extent and sample-count comparison, refuse mismatched ordinal and mark missing/aliased evidence unknown. Regression covers success, absent, alias, wrong digest, dropped IDs. Historical CI283 remains analyzable and closed, no raw matrix payload committed. CI284 not yet confirmed 5/5 at inspection. New CI pending. No new game test before combined camera and matrix provenance diagnostic validated; no new hardware smoke. Native DLAA candidate route AA-off retained, all engine temporal/ownership gates unchanged.


## CI284 regression correction

2026-12-04 — CI284 Windows runtime ctest failed 1/46 (native_warp_fc4_camera_layout SEGFAULT, job 145410723128); all other jobs passed, native compile succeeded, no experimental diagnostic artifact published. New duplicate fixture added a sixth large CameraCapture registry to the test stack; stack exhaustion plausible, not independently confirmed. Move all six test collectors to heap while keeping identical assertions and runtime behavior; no production stack/layout modification. Retain failed CI284 in history, last verified full CI283. New combined commit and CI pending, no use of failed kit.


## Fixed publication observation window

2026-12-04 — CI286 (47439538944) completed 5/5 success on 4993411, experimental artifact 15896389924 size 356047 SHA256 800c01197affbadf547e40c605edf006e3bf01eb4d6a9d1c6743fe6613e9cbea. Original CI283 archive reread: TXAA report 4 observations/1199 Present intervals, AA-off 32/27; both bridge report_write succeeded. Existing ReportSchedule permits early completion at 32 observations with no pending primary constant capture, explaining the unequal windows (consistent with observed counts; no exact exit-reason telemetry in old report). Publication-only opt-in now holds report scheduling to the requested count of eligible successful Presents even after the independent 32-observation cap. Legacy early completion remains default; deadline still bounds all captures, never waits for GPU completion. Add scheduler regression for full deadline with cap reached, pending capture at deadline, and legacy unchanged. No new hooks or payload capture; existing per-trace and camera caps unchanged (not a guarantee of extra samples or FPS comparability). New CI pending. Next distinct hardware evidence after CI: AA off first at native 4K, same saved scene, no FPS overlay or spatial preview, fixed 120 successful Presents as bounded diagnostic window (not benchmark); look for camera samples, native viewport reason counters, exact depth identity and sampled temporal matrix binding join, receipt with report_exists and cleanup complete. If missing camera or incomplete matrix join, analyze rejection reasons before any TXAA run; only if AA-off discriminator informative, obtain TXAA x2 matched-camera comparison needed for jitter, restore original AA. No repeat of closed CI283 publication comparison, no generic RTX/NGX retest, no engine activation. Historical cleanup not inferred.
