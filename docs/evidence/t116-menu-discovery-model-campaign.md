# T116 — Menu discovery latency and private model qualification options
T106 owner log: full scan round60 3619 MB / 20214.4 ms,
round360 6819 MB / 12503.9 ms; pages discovered on full passes.
Keep small-region scan every round. Large-region discovery is now
incremental (16 MiB chunks, 64 MiB core per iteration, 64 KiB
overlap, bounded VirtualQuery count), preserving signatures crossing
chunks and prior identity checks. Longer complete large-heap cycle
is a deliberate tradeoff; does not guarantee immediate discovery of
all pages. Register after native page build as well as before/after
update, replace stale same-page dispatcher tracking, report
unconsumed native click without forcing an unverified page state.
No new offsets. No native HUD changes. Owner reticule re-enable
still unresolved; actual h_reticule.feu/inventory not supplied.
Private photometric campaign accepts explicit -NrModelPreset
Auto/Original/OptimizedFP8, -NrPassCount 1/2, -NrDeferredPre (pre only).
Strict child args and report request metadata; model identity not
verified simply by successful creation. With two passes, independently
read back first raw answer and final answer in the probe; fail on
invalid/poison/empty first output even if safe clamp hid it.
Live no CPU readback. WARP tests deferred identity/offset.
No private execution here. T113 Windows C2628 addressed by T114.
