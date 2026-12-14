# T117 — Bounded temporal exposure and exact zero-transfer bypass
Base T116 9da6422. No change to model temporal reset policy. The
photometric auto-white meter now samples its previous retired 1x1
texture, interpolating in log2 space by 1/8, capped at 0.08 stops
per rendered NR frame. No elapsed-time claim. Empty meter holds
previous valid white; fixed mode ignores history. Clear history
on first frame, existing reset/cut, changed guard/photo settings,
bypass, or feature release. Two nonaliasing private textures swap
only after transport retirement, no CPU readback in game. The same
current white is used for encoding and resolving each frame.
Both detail/color zero (photometric only) skips all NR work via
existing SR-only bypass, as does output mix zero. Classic unchanged.
Preserve model allocations so reenable is immediate; no preset or
Reflex dependency. WARP checks capped adaptation, fixed selection,
empty-meter behavior and original pixels with zero correction.
Portable tests cover all transfer combinations. Potential remaining
flicker from model response, spatial reconstruction or native HDR
is not proven fixed. No private SDK/RTX test here. 57 settings remain.
