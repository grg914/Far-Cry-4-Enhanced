# T83 — Isolate T82 HDR failure without re-running accepted SDR
Owner report FC4-NeuralExecution-596223d9e058-7d9a3a35.zip:
compiled=true, 3 positive SDR cases (SR/pre/post), no timeout; each
identity 2073600/2073600, rotation 1195247/1208172, 1195235/1208172,
1195237/1208172 respectively. HDR identity 2073600 highlights and
fixed HDR zero mismatches. HDR async rotation only 151851 highlights
of 2073600, invalid=0, exit 13 fp16_highlights_clipped. Next SR succeeded.
Root cause not established: original test varied pose, transport, and
subsequent SR. T83 adds HDR sync rotation and async identity before the
original async rotation+next SR case, with per-case geometry and highlight
metrics. No weakening of the 90%/80% thresholds or poison/input checks.
Only quality refusals defer until the four cases are measured, not unsafe
API or invalid pixels. HDR-only switch avoids repeating 3 passed SDR cases.
CaptureOnly is explicit, diagnostic only, cannot activate warp, and does
not claim the private RTX campaign passed. No HDR renderer or NGX ABI
change; actual fix requires isolation evidence.
