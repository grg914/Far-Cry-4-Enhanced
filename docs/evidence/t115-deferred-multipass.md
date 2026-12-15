# T115 — Deferred pre-SR and two-pass photometric NR
Base T114 31a4ba8. Append rows 55/56, default direct/one pass.
Deferred Pre: native-sized NR before SR, original scene for SR,
then edge-attenuated signed residual on untouched full-resolution
SR. Map raster centers using measured raster offset (bounded +/-0.5).
No neural enlargement of residual or temporal equivalence claim.
Two-pass: independent NGX handle/map, separate retired creation,
distinct raw output and feedback textures, separate descriptor
heaps. Invalid/out-of-domain first output falls back to original
proxy before second model. Resolve final answer against original
once, not double strength. Both models get selected preset and
creation tuning. No hidden downgrade, no third pass, no live
continuous history. More VRAM and inference cost. Zero mix retains
SR-only bypass. No Reflex dependency. All old setting IDs retained.
Community reference OptiScaler a8a7a950 DlssNr_Dx12_Run.cpp and
DlssNr_Proxy.cpp, independent implementation. WARP compile of
additional entry points; RTX variant and two-pass execution still
need qualification. No private build performed here.
