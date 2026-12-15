# T108 — NR 100% bound and independent Reflex
Base T107 312d146; preserve all 45 existing IDs, existing persisted index
0..3 (5/10/20/40), add indices 4..6 (60/80/100), default 10%. Bit 7
extends packed bound without changing legacy values/default 41. No
unbounded mode: 100% is the correction bound, separate from model mix
and highlight protection. Test 105 combinations, including actual
moderate model outputs, existing alpha/poison and candidate HDR guard.
Classic Reflex Off/On/Boost no longer implicitly raised by a saved
Frame Warp request. T107 already removed live preference from capture
admission. Full independent route/NR/warp/classic preference matrix
test retained. No auto-enable NR, DLSS, HDR, HUD or Frame Warp.
Reference community fork wilsjo2/OptiScaler-DLSSNR-PreSR-Multipass
pinned a8a7a950c9fc1fe553a28bc607149a1178fe1a95:
OptiScaler/shaders/dlssnr/precompile/dlssnr.hlsl encodes HDR input
to bounded sRGB proxy, stores original, decodes and composes in same
white-point domain; comments describe weak synthesis on mismatched
normalization. DlssNr_Exposure.h exposes exposure normalization;
DlssNr_ModelParameters.h explicitly supplies Intensity, Style, Local
Structure, Local Tone, Skin Structure, AutoMask. DlssNr_Dx12_Run.cpp
has separate scratch, history and model scale. Deferred mode enlarges
a signed edit independently rather than feeding altered HDR into SR.
These community observations do not prove the private NVIDIA ABI.
Our current direct linear FP16 input/guard likely suppresses much
of the edit, especially above the scene-unit threshold. Next need
independent model proxy + HDR resolve, verified before replacing the
live path; no source code copied. No private game test here.
