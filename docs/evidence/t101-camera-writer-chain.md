# T101 — Native camera writer chain and refusal provenance
Base T100 fce618f, CI 49361989311 5/5.
T93 recognized two render consumers, not an independent input producer.
Existing hook records immediate caller only; rejected frames lost writer
context. Capture at most 24 return PCs on completed full UpdateSubresource
or Unmap for a candidate camera buffer, at most 8 pre-draw and 8 after
first recognized draw per observation, return only four EXE/FC64 sites.
Require exact hook return PC in captured stack before reporting chain.
No raw addresses, stack memory, native function invocation or offsets.
Pre-draw dynamic discard without existing CPU shadow now retains producer
metadata (not CPU bytes), including Moteur route. GPU snapshot remains
authoritative; no CPU pair without full CPU uploads. A recognized later
consumer folds the writer chain into rendered state. Exhausted budget
clears chain rather than reusing stale attribution.
On first rejected unclassified binding, log frame, stage (1 VS, 2 PS,
3 GS, 4 HS, 5 DS, 6 CS), slot, draw ordinal, caller RVA, render/late
writer chains and actual bound PS digest when available. At most eight
rejected consumer logs. Binding is conservative possible use, not proof
of actual shader read. Existing rejection and query guards unchanged.
WARP tests cover anchor filtering, stage/slot and no-shadow provenance.
No new game option, no NR/transport changes, no live warp or input hook.
Independent producer, input consumption and viewmodel/HUD remain open.
Private game evidence needed; CI pending.
