# T113 — Reduced working resolution for photometric Post-SR
Base T112 65ab90b. Pinned OptiScaler a8a7a950 DlssNr_Dx12_Run.cpp:
working size independent of output, matched guides, paired residual
enlargement instead of replacing the whole high-resolution frame.
Independent implementation, bounded Quality geometry: native model
size or original render extent in Post-SR Photometric only; Pre-SR
already runs at render extent. Moteur and classic unchanged. New
persistent menu row 53 (54 total), default native, restart required.
At 3840x2160 Quality 2560x1440, model area 44.44% of full Post-SR.
Preserve original SR result at output extent. Area downsample HDR
base into private render-size texture; match depth and motion to
same extent using existing post raster guide shader; feature sizes,
regions and motion pixel scales use actual model extent. Encode,
infer, resolve at render extent; separately enlarge signed edit
with bilinear weights attenuated across brightness discontinuities.
Full-res alpha and identity preserved, negative references bypass;
bound RGB delta relative to full-res brightness. No claim of
equivalence to OptiScaler spatial reconstruction or HDR quality.
Separate PSOs/heaps and private textures, existing queue retirement.
No frame CPU readback. Extra passes add cost; FPS gain unmeasured.
No implicit resolution change, no new DLSS mode, no Reflex dependency.
SDK-free WARP tests area filter/identity/alpha and finite edit.
Private standalone temporal campaign retains full extent; reduced
game path requires its own RTX and visual A/B. No live temporal
history, multipass or model variant claims. No private compile here.
