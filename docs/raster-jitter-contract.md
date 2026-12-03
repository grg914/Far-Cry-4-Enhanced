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
