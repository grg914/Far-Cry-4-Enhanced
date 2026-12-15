# T109 — Isolated photometric NR candidate
Base T108 4a12aeb. Independent implementation, no code copied from OptiScaler.
Reference: wilsjo2/OptiScaler-DLSSNR-PreSR-Multipass a8a7a950;
DlssNr_Dx12_Run.cpp, precompile/dlssnr.hlsl, DlssNr_ModelParameters.h.
Our first controlled alternative is deliberately smaller: fixed scene
white 1, hue-preserving soft shoulder, standard sRGB transfer, FP16
quantized model input with opaque alpha. Keep original linear source
unchanged. Decode NR and matching proxy, transfer bounded signed edit
in the original scale, common RGB bound relative to scene peak and
fade evaluated in normalized proxy domain. Keep original alpha; negative
reference, out-of-range/invalid NR result and identity preserve reference.
100% mix and 100% variation used explicitly for this private comparison;
no global live change or guarantee of visual quality. Separate D3D12
descriptor heaps and PSOs for encode and resolve, private texture only
in standalone qualification, no writes to original, no live admission.
Explicit observed community tuning keys, full model intensity, style0,
local structure1, local tone0, skin -1, auto mask1; no guessed exposure
or jitter ABI. Fixed white is a hypothesis, not calibrated Dunia
exposure; no adaptive exposure, model-scale, multipass or deferred SR
yet. Range guard and returned pixels remain verified by the existing
48-frame campaign. The previous T106 results remain valid for old
pipeline only; this test has a distinct report flag and full mix.
WARP tests compile both shaders, test signed/invalid bypass, proxy
range, exact identity, 0% and increased bound. No RTX test here.
Standalone only:
.\private-ngx\run_neural_execution.ps1 -ConfirmPrivateLicense -NrPhotometricCampaign
No game or Frame Warp activation. Ordinary SR/NR/final presenter
unchanged apart from T108 preferences. No new menu option required.
