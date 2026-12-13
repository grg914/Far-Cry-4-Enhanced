# PC subresolution: controlled A/B experiment

The original user GamerProfile.xml was reread: display request 3840x2160, nested custom quality dimensions 1280x720, FOVScaleFactor 1.5, AntiAliasingMode 6, no EnableSubResolution. The static archive audit contains the root flags EnableSubResolution=1, SubResolutionX=1440, SubResolutionY=1080 in a Durango console profile. This is not evidence that the PC renderer accepts them.

The standalone offline tool generates three independent profiles in a NEW folder:

    python subresolution_experiment.py stage "C:\Backup\GamerProfile.xml" experiment --width 2560 --height 1440

- baseline: original bytes.
- quality_fields: only the two existing nested quality resolution attributes.
- experimental_root_fields: only the three console-derived attributes added to RenderProfile; nested quality unchanged.

Use the script from the v0.39 diagnostic kit or the audit directory of the repository. Only use copies of your own profile. It does not install the variants. XML serialization may change insignificant whitespace/attribute formatting in variants; the baseline is byte-exact. All other setting values, including FOV, AA and display request, are retained.

If testing on a trusted offline single-player installation, back up the current profile to a separate location before any manual replacement; close the game and launcher, disable any conflicting profile synchronization for the experiment, and restore the original after each variant or upon failure. Do not edit FC64.dll or install multiple graphics proxies. Capture baseline first with v0.39 and the actual same gameplay scene, then test one variant at a time (separate launches). Preserve before/after profile copies and hashes locally because the game can rewrite or ignore fields. Keep native AA and FOV unchanged; do not alter graphics options mid-trial. Use the guided diagnostic and unique report paths. Restore the original profile before continuing normal play. Stop if the game fails to launch or renders incorrectly.

Compare a baseline and each trial separately:

    python subresolution_experiment.py compare baseline.json trial.json --width 2560 --height 1440

Only identical exact shader signatures with nonempty direct draw and single-sample matching motion/scene extents are compared. Inconsistent observations for one digest, changed output extent or changed formats are flagged instead of cherry-picking. A matching requested extent is a lead, not proof that an XML field controls the scene renderer, because the script cannot attest the active profile, actual scene, frame provenance or HUD. No common signatures means inconclusive, not proof of failure. No automatic DLSS activation. Repeat a positive trial with the baseline restored before considering the result reproducible.

## Quarantine 2026-12-03
A real v0.55 session produced persistent edge streaking. See the incident in
 docs/diagnostic-session-v0.55.md. Do not retry root subresolution before
 analyzing the submitted report. The current full_validation campaign skips
 that phase by default and refuses focused mode without explicit unsafe opt-in.
 Historical commands above are documentation, not current instructions.

Le lanceur commun efface également la variable SPATIAL_PREVIEW héritée;
seule une demande explicite de campagne focused, soumise à la quarantaine,
peut la transmettre. Aucun nouveau test réel recommandé.

## Exact native final-blit bound raster state (after CI179)
The recovered v0.55 late trace has three adjacent compose/copy pairs, each
with the same trace-local SDR resource and exact backbuffer mask, but only
viewport_count=5. The final-blit state is now captured for the exact copy
shader and backbuffer mask 1 only: all bound viewport float words, scissor
rectangles and enable, PS sampler0 filter/address modes, IA topology and GS
presence. No GPU readback, draw replacement, shader injection or state
mutation; no swapchain buffer retained by the registry. Existing JSON schema
remains backward compatible; optional metadata validated by offline analyzer.
WARP exercises two viewports, scissor and clamp sampler, verifies capture
without changing viewport count, and excludes internal copies. This is bound
state only: no effective viewport selection, vertex UVs, actual raster coverage
or cause verified. No new game test; root quarantine remains in force.

## Two-axis synthetic CLAMP reproduction (after CI180)
The saved original shader instruction audit says 1f572a8b performs SAMPLE
from t0/s0 using v1.xy, then RET; no scaling arithmetic in the pixel shader.
The existing WARP replacement test now uses an affine two-axis BGRA ramp
rather than a vertical split, compares all 20,736 output pixels against an
independent CPU bilinear reference (2 UNORM levels tolerance), and deliberately
renders a second synthetic fullscreen blit with UV multiplied by 1.5 on both
axes and CLAMP addressing. It checks the right/bottom edge channels exactly
and requires disagreement with the correct reference over half the image.
This is an isolated counterexample showing sufficiency of an assumed UV
fault, not proof FC4 uses these UVs or that its real bands have this cause.
No change to production renderer, no original bytecode used, no game test.
CI of new test pending; root quarantine remains active.

## Vertex identity at the exact native final blit (after CI181)
CI181 passed 5/5, including the two-axis synthetic CLAMP counterexample.
The old pixel instruction audit shows SAMPLE(v1.xy) without rescaling;
identifying the actual producer of the interpolated coordinates is now the
priority. Discovery-only CreateVertexShader interception reuses the existing
SHA256 routine, storing up to 4096 shader identities with strong references
(no bytecode or swapchain buffers, cleared on cleanup/start). At the exact
native copy to the selected backbuffer, query the currently bound VS and
report its digest or null if unavailable. Legacy reports remain accepted.
WARP exercises unknown, registered and reset identities using a synthetic
VS and injected test digest; Python checks optional digest parsing. This
identifies a possible static-audit target, not actual UVs or effective shader
linkage; no new hooks, draw modifications or GPU readback. CI pending.
No new game test requested, root quarantine unchanged.


## E37-HYBRID — native SubResolution reference
E37-HYBRID (2026-12-13) — owner explicitly authorizes reuse of FarCry4-DLSS; public MIT license verified and retained verbatim. Pinned upstream 41debd3a869329e584679b3b53b0b9827950c0c93ff38e9b7a8922d947712647. Targeted full low_resolution.cpp reviewed: internal FC64 settings reader (enabled +0x60, width +0x64, height +0x68), RIP-relative global pointer, window dimensions +0x20/+0x24. New audit/subresolution_native_locator.py is a read-only on-disk AMD64 PE locator adapting that signature with strict bounded sections, unique executable reader and preceding load, signed displacement, aligned writable non-executable slot, known build SHA256 and explicit no-activation result. Six synthetic test methods cover malformed/ambiguous PE and pointer candidates, signed displacement, virtual tail and unchanged input. It does not verify instruction boundaries/dataflow, live pointer, lifetime, native geometry or effect. No FC64 bytes available here; no root XML retry (v0.55 quarantine preserved), no memory writes/hook or game launch. Existing branch MRT4 capture and same-frame producer gate already implemented; do not duplicate. Upstream camera matrix and native-motion route require separate contract review; HDR early anchor must keep full-size downstream outputs despite native engine's late SDR upscale. E36 last public CI 49102544594 5/5, Windows 66/66; E37 CI requested, not yet verified. No merge or main write.
See docs/hybrid-hdr-plan.md. Source MIT notice: licenses/FarCry4-DLSS-MIT.txt.
