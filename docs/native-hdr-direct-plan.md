# E09 — native scRGB HDR after direct NGX

Owner requested native HDR, not an SDR expansion or HDR10+ signaling. Reuse the existing controlled HDR backend rather than a parallel tonemapper. Microsoft Advanced Color documentation (https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range, checked 2026-12-12) establishes Windows FP16 scRGB composition and HDR reference 1.0 = 80 nits. No external code copied.

## Implemented controlled-host calibration

- Peak 400–2000 nits, paper white 100–300, UI white 80–300 (existing).
- Relative scene exposure -4 to +4 EV supplied by the caller, default 0. Can vary each image; no assumption about Dunia exposure sign, scale or whether it is already applied. This is not an automatic exposure algorithm or a proof of adaptive game tone mapping.
- Near-black cutoff 0–1 nit, default 0. Remap below paper white; preserve diffuse white and shoulder. Not panel minimum luminance, not a default black crush.
- Original FC4HdrRender signature/behavior retained. FC4HdrRenderCalibrated supplies both additional settings; constant buffer 32 bytes. Separate straight-alpha linear UI unaffected by scene calibration.
- Existing WARP controlled-host context isolation retained. Do not call this pass mid-frame in FC4: live direct route previously required manual targeted state restoration after SwapDeviceContextState freezes. Tests cover CPU/GPU calibrated output, invalid settings and opaque UI; not hardware output.

## Real integration boundary (not yet implemented)

The direct route already publishes scene FP16 at the existing anchor; that is the candidate input, not proof of linear Rec.709 encoding, exposure or final post-processing semantics. Existing audit/dunia-native-exposure-leads.json has scalar/history/bloom candidates but explicitly lacks verified scene encoding, pre-exposure and actual bindings. Do not guess a constant offset or apply exposure twice. Need to follow the real compose shader path, preserve native exposure/bloom/color grading as appropriate, prove the final linear input, and identify a genuine separate UI composition (including menus). Avoid simply tonemapping pre-bloom scene or treating the final SDR backbuffer as linear HDR.

The game swapchain is still created unchanged in hkCreateSwapChain, and ResizeBuffers is forwarded. Existing FC4HdrConfigureOutput only accepts an already FP16 flip-model chain with verified HDR output and PRESENT color-space support. It cannot turn the original SDR chain into HDR. Coordinate a swapchain/presentation strategy with Claude, including resize, fullscreen, display change, resource references and exact native SDR fallback; never set scRGB color space on an ordinary 8-bit SDR chain. HDR must not alter NGX inputs, scaled texture identities, HBAO+, sampler mip bias or temporal history. Disable before any mutation when the output/route isn't proven; after a presentation-format change, rollback must restore the original output contract, not just stop the shader.

Acceptance: real HDR output and highlight retention, calibrated exposure across indoor/outdoor transitions, menus/HUD independent white, SDR fallback and resize, DLAA and all SR modes without new ghosting, black bars, crashes or device removal. No game verification or user test requested at this checkpoint.
