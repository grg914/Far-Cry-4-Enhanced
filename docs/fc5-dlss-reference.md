# Far Cry 5 DLSS reference — FC4 adaptation

Reviewed 2026-12-05, [HenDGS/fc5-dlss at 88605f3](https://github.com/HenDGS/fc5-dlss/tree/88605f305892c0941e36dc990556b62d9151274f), integration by HenDGS, Luma Framework by Filippo Tarpini and contributors. [License](https://github.com/HenDGS/fc5-dlss/blob/88605f305892c0941e36dc990556b62d9151274f/LICENSE.md) is a custom MIT-like license, attribution required and commercial use needs permission. No source copied, no SDK, ReShade or Luma dependency added. Reference is reported FC5 behavior, not independent hardware verification or FC4 evidence.

| Reference mechanism | FC4 decision |
|---|---|
| camera_probe.h / validation.h: independently measure projected offsets, including off-center gameplay | New offline current/previous rotation-projection candidate, no previous-is-unjittered assumption. FC4 uses its own reflected offsets and SV_Position analysis. |
| upload_probe.h / upload_snapshot.h / native_upload_hooks.h: track selected Map/Unmap CPU uploads; validate against GPU | Production optimization target, not yet implemented. Require exact bound range and identity, write/discard/NO_OVERWRITE and UpdateSubresource/Copy invalidation, thread/context/command-list ownership, bounded freshness and periodic byte comparison. Keep diagnostic nonblocking staging as oracle; never introduce blocking per-draw fallback in release. |
| main.cpp: producer/consumer identity, dimensions, full viewport, typed views and native fallback | Existing FC4 guards and isolated reconstruction retained. FC5 TAA t0/t2, CS u0, ADS hashes and sharpen handoff do not identify any FC4 pass. |
| FC5 SR retains native TAA until verified full-output sharpen handoff; DLAA replaces resolve at same size | Preserve FC4 DLAA-first and distinct verified SR output route; no blind root scaling, no suppression of MSAA or temporal history. |
| Luma_PrepareInputs.hlsl: nonlinear R8G8_UNORM motion decode | Not transferable to FC4 RG16_FLOAT; retain CI306 UV direction/units candidate and dense moving object evidence requirement. |
| Luma sampler patch: ordinary anisotropic only, comparison/linear exclusions | New descriptor-level exclusion in exact FC4 replay. Even ordinary anisotropic can be shared; require actual role/coverage before override. Reference mip bias log2(renderHeight/outputHeight)-1 only after effective dimensions, base bias and eligibility verified; no global forced AF. |
| RCAS after reconstruction | Candidate after native publication, only if validated HDR/color/alpha, no duplicate sharpening. Existing Natural SDR setting is not RCAS. |
| Luma_PrepareHDRColor.hlsl and changelog v1.1.1: linear scRGB, PQ fallback | Keep native formats; no assumed FC5 conversion or paper white, no PQ DLSS route without semantic validation. FC4 does not inherit FC5 native HDR selector. |
| GPU/CPU probes, reset on failed route or dimension change | Existing controlled tests and timing path; add scoped nonblocking per-pass measurements once game route exists. No performance claim. |
| RemoteDataProvider suspension, Special K/ReShade load ordering | Not relevant to native FC4 target; do not import. |

Acceptance: one combined campaign must capture actual FC4 geometry/ADS permutations, camera offsets and raster evidence, motion/depth, FP16 provenance/exposure, primary chain, resource roles and lifecycle. Preserve already closed campaigns. New offline tests are not new user tests. Menu, FOV, HDR display, SDK execution and release stability remain separate acceptance gates.
