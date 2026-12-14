# T81 — Grouped private Frame Warp closure seams
T80 base c7b20d9. No actual game activation or private RTX execution.
- Fixed viewmodel and HUD layers: explicit same-frame, coverage-qualified
  external restoration, weapon first then HUD, SDR/linear scRGB paths.
  Not the unqualified vendor NoWarpMask ABI; no inferred native pixel ownership.
- Native late camera freshness metadata policy: same world/camera/owner/
  projection, first-person, no transition, new consumed input and capture
  before Present. Does not discover or call a native producer.
- SDR publication join checks original capture generation and native
  query epoch before copying; caller still proves actual output completion.
- FP16 RTX probe now uses actual returned synthetic warp output plus fixed
  synthetic viewmodel/HUD, verifies all pixels, ordering, original resources,
  and stale refusal; parser requires both identity and rotation evidence.
  Four existing cases remain in one HybridLatewarpCampaign with FP16 switch.
No changes to actual game hooks, settings, DLL ABI, main or native HDR route.
Remaining: real engine producer and weapon/HUD isolation, HDR transfer
provenance, private SDK build and RTX report, actual in-game publication.
