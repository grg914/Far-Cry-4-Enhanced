# T80 — Private display-linear FP16 HUD recomposition

Base T79 8c2da30, public CI 49210857622: five successful jobs verified.
The existing SDR path still accepts only RGBA8 and keeps its saturation.
New explicit submitScRgb path accepts only matching R16G16B16A16_FLOAT
surfaces, already converted to the same display-linear scRGB units (1 = 80
nits), opaque scene and normalized UI coverage, finite representable RGB.
Straight and premultiplied alpha are separate shader variants; no SDR clipping,
tone mapping, gamut conversion or second paper-white/UI-white scaling.
No format inference, no change to menu, HDR settings, game hooks, or NGX ABI.
The separate output, context state guard, alias/format/device/size rejection
and caller-owned query/retirement contract remain in place.

WARP test covers exact binary16 output at odd dimensions, transparent,
half-covered and opaque pixels, two successive layers, negative components,
highlights above 1, input preservation, aliases and mixed SDR/FP16 rejection.
No runtime HDR capture or presentation activated. Actual native HDR/HUD
transfer and coverage, exact Latewarp FP16 RTX compatibility, same-frame
camera/weapon ownership and real publication are still open. The existing
HDR renderer owns tone mapping and UI-white conversion; do not run it again
on an already display-linear output. No actual SDK/RTX trial in T80.
