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
