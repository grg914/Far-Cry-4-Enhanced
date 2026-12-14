# T84 — Reversible HDR range bridge candidate
T82 report: raw FP16 dynamic highlights 151851/2073600; identity and SDR
all pass. A vendor clamp is a hypothesis, not established cause.
Private HDR probe now uses an affine FP16 scene encoding (RGB+2)/16
before NGX, restores RGB*16-2 after the returned warp, leaves alpha
unchanged, preserves separate transparent NGX UI, restores HUD/viewmodel
only after decode. Bounded domain [-2,14] scRGB, not universal HDR.
Out-of-range/non-finite inputs are poisoned, not clamped. No live use.
All previous geometric and highlight thresholds still evaluated in original
scRGB; signed scene fixture, independent exact input encoding audit,
input preservation, WARP round-trip/domain refusal, required report marker.
No SDK flags or SDR transport changes. If NGX is not affine-compatible
or loss exceeds limits, qualification must still refuse. No actual RTX
or Windows execution here. Source code is an experimental corrective
candidate, not confirmed native HDR support.
