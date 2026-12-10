# DLSSTweaks reference comparison — 2026-12-10

Owner-supplied reference: [emoose/DLSSTweaks](https://github.com/emoose/DLSSTweaks/tree/1d2fddbe3d1e8f403f795afc17e7db239a83f6a2), frozen version 0.200.8.0 according to README. Root [MIT license](https://github.com/emoose/DLSSTweaks/blob/1d2fddbe3d1e8f403f795afc17e7db239a83f6a2/LICENSE.md), copyright emoose 2023. NVIDIA headers and other dependencies have separate terms. Later Nexus binaries not inspected. This is a targeted comparison, not a complete security audit or authorization to vendor.

| Mechanism in pinned reference | FC4 comparison / decision |
|---|---|
| ForceDLAA / GetUI dimension override (nvngx.cpp), INI ratios and ResolutionOffset | Existing direct backend selects DLAA enum and checks SDK optimal native extent. No fake dimension, +/-1 pixel hack or SR scaling changes. |
| SetUI quality-specific preset hints (nvngx.cpp) | ngx_frame_session.cpp explicitly sets DLAA and Quality M before feature creation. The request does not prove runtime model. Historical isolated lifecycle probe K intentionally retained per private-ngx/README.md. |
| on_evaluate_feature exposure texture vs AutoExposure warning | Existing FC4 path requires HDR, AutoExposure, no explicit native exposure texture and valid preExposure. Actual scene radiometry remains unproved; do not infer unit pre-exposure from absence of exposure texture. |
| Feature flag tracing | FC4 derives motion flags from explicit contract and converts UV motion scale to render pixels. DLSSTweaks does not generate engine motion, depth, jitter or camera history. |
| Library path redirection (DllMain.cpp) | FC4 already verifies authorized pinned runtime SHA256, NVIDIA adapter, exact loaded module and no Streamline coexistence. No global LoadLibrary hooks. |
| Internal DLSS preset/pattern patches and debug HUD (nvngx_dlss.cpp) | Version-sensitive proprietary code patterns, vtable changes and registry interception are excluded. A supported NVIDIA indicator, if available during final test, is supplementary evidence, not proof of current-frame publication or quality. |
| App/project ID and signature override | Excluded. Use own authorized project GUID and unmodified pinned runtime. No registry modifications. |

No code copied, binaries downloaded or new dependencies introduced. No full source/dependency safety audit necessary for this no-import decision. The useful parameter policies are already present in the direct NGX backend. DLSSTweaks cannot replace the M1/M2/M3 Dunia raster, camera and temporal joins or M5 scene provenance/post-FX.

CI785 on f1f21e49e92744909f7b3ca2bc338c83a15e7f86: 5/5 verified. No new game evidence. Next: M4/M5/M3: CI785 verified; compile the exact private opt-in NGX build on Windows with matching receipt when authorized, retain preset M request vs observed model distinction. No additional material trial until authorized; one base-only permissive diagnostic, never strict A61/A62/A63 evidence. Preserve strict gates and no DLC/SR/Reflex/HDR/MSAA until stable actual base DLAA.
