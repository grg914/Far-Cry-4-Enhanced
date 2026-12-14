# T112 — NR exposure and independent luminance/chroma transfer
Base T111 0bb94cf, its gate failed only on stale Python row count
(50 != 45); extend schema/selector fixture to 53 and retain old IDs.
Pinned OptiScaler fork a8a7a950 precompile/dlssnr.hlsl WhitePoint,
metering and luminance/chroma separation consulted. Independent
implementation: GPU stratified 32x32 log-luminance samples, one
64-thread group, 1x1 FP16 white texture, bounded .25..8 auto; fixed
1(default), .5,2,4 choices. Identical white for encode and resolve.
No adaptive history yet: auto may pump between frames; fixed choice
is reproducible. No change to game's exposure or HDR output.
Decompose reconstructed scene RGB edit into original-hue luminance
component and chroma residual, independent 0..100% sliders, default
1/1 exact original vector. Common RGB bound and invalid/negative
protection retained. Color0 preserves original hue (apart from FP16
rounding), both0 exact bypass of correction, not inference.
Atomic per-frame snapshot of three preferences, reset SR once on
changes, no Reflex dependencies. Append IDs 50..52 only, no old
INI remap. Dedicated meter PSO/heap, no per-frame CPU readback or
descriptor reuse before retirement. D3D12 descriptor layout expanded
to three SRVs and one UAV, poison slot separate, constants eight
(first four unchanged for classic). Standalone T109 campaign remains
fixed white/default transfer for comparability. WARP tests meter,
fixed identity, independent transfer and bounds; portable packing
and all menu pairs. Private compile and actual HDR color/quality
still unverified. No model resolution, multipass or deferred-SR
claim: those require guide resampling and a separate verified path.
