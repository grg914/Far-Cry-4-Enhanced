# T85 — Historical exact Final Blit join
Owner supplied test.zip and FC4-publication-assembly.json / FC4-Present-Tail-Disassembly.json.
Re-examined late_trace events in v0.47/0.49/0.50/0.51/0.53 active reports.
Exact producer SHA 130fccec... -> exact consumer 1f572a8b... on consecutive
ordinals and matching segment and producer RT0 / consumer t0 resource ID,
consumer backbuffer RTV mask bit 0: 3 each, 15 total.
Producer RT0 2560x1440 DXGI 87 (BGRA8), MRT1 DXGI 61 (R8_UNORM).
180 later backbuffer-bound draws in those segments (165 SHA 335bd390...,
15 SHA 5983c82a...). These are binding observations, not actual pixel writes
or alpha semantics. Earlier broader tally used a different selection.
Final Blit static disassembly is texture sample; DXGI 11fbd796... LUT pass
is not the Dunia compose nor a HUD layer.
Runtime adds a bounded exact historical join with same frame, consecutive
issued draw ordinal, resource identity, selected backbuffer, viewport,
no depth, matching query epoch. Intervening observed writes/opaque
execution clear the candidate. Only existing RGBA8 capture is allowed;
BGRA8 and HDR logs are evidence only. Never add a second capture over
an existing candidate. Fixes charging color capture budget on non-backbuffer
compose targets; skipped draws no longer start a compose capture.
WARP regression checks source/frame/ordinal/epoch/target invalidation.
No original DXBC, private report, or DLL is copied to GitHub.
Native late camera producer, fixed weapon coverage and independent HDR HUD
still require proof. No actual warp activation or new menu settings.
