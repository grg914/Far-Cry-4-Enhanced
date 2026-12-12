# Parallel Enhanced features — E01

Owner request 2026-12-12: native HDR, weapon FOV, ADS FOV, independent ADS sensitivity, AF16x, graphics quality options, native Enhanced menu. Branch chatgpt/enhanced-features, fork b85c5cbaf5abc4833123311c67d41ff0a4b8debd (Pass 231, CI965 success). Claude continues DLSS. Never merge into main without coordination.

## E01 — experimental AF16
The old createSceneSamplerVariant in src/d3d11_frame.cpp depends on the legacy Session and explicit material evidence. Do not import that pipeline. The new small scoped sampler helper upgrades only existing ordinary anisotropic samplers with wrap/mirror U/V, valid LOD range, anisotropy 1..15, on indexed scene draws with main depth and depth test, before anchor. No linear-to-anisotropic conversion, no mip bias changes, no comparison filters, no permanent binding change, no new hook. 32 retained original/variant pairs; saturation or creation failure forwards native. Off by default; private launcher -AF16 and sidecar allowlist. First actual changed draw emits af16_first_scene_draw. Scope is a material-like heuristic, not proof of all material texture/sampler associations or complete exclusion of all effects; do not advertise full AF16. Per-draw PSGetSamplers and cache lookup overhead not measured. Requires private direct runtime activation; no standalone proxy mode yet. WARP fixture checks actual descriptor, point/comparison exclusion, repeat and binding restoration, not real FC4 material identity. CI pending; no local compilation or game test.

## Work queue
- AF16: verify CI and measure actual material scope/performance; expand only with evidence.
- Weapon FOV: reuse native-builder/viewmodel.py and completed original 95-weapon coverage; verify precedence/rollback and actual effect, no new broad archive scans.
- ADS FOV and sensitivity: independent from world FOV/hip-fire; identify exact weapon archetype or engine setter, no guessed CAPI, 100% native ADS factor; see docs/ads-sensitivity-plan.md.
- Quality: reuse settings/schema.json and settings/apply_profile.py; verify native effect and reversible profile transaction.
- Native HDR: reuse hdr_api/hdr_pass, verify pre-tonemap HDR and actual output color space, exposure, UI, resize and fallback; do not equate Auto HDR with native HDR. Coordinate presentation integration with Claude.
- Native menu: original Scaleform/FEU provider and receiver evidence; main and pause, no F8 substitute, hide unavailable controls, no repeated broad scan.

No game assets, SDK or binary published. No new hardware trial until targeted validation. Branch-specific progress does not promote legacy strict registry gates or Claude's DLSS status.
