# Quality profile staging and Reflex prerequisites

## Quality (offline only)

The NVIDIA FC4 guide https://www.nvidia.com/en-us/geforce/news/far-cry-4-graphics-performance-and-tweaking-guide/ documents individual quality settings, custom profile selection, the Lighting Quality Ultra High value and AlphaToCoverage 0/1/2. The XML attribute spelling is corroborated by publicly shared FC4 profiles (https://steamcommunity.com/app/298110/discussions/0/601906562849580023/), not by an official XML schema. Never create absent fields in the new quality path. Values are requests; acceptance and visual effect must be tested in game.

- quality_preset=ultra: GeometryQuality, TerrainQuality, VegetationQuality, WaterQuality, EnvironmentQuality, PostFxQuality -> ultrahigh. This is a stock-quality preset, not a claim of beyond-stock LOD.
- lighting_quality=ultrahigh: LightingQuality -> ultrahigh.
- alpha_to_coverage=0/1/2: explicit RenderProfile AlphaToCoverage; effectiveness depends on AA path.
- All new options default to preserve. Existing AA, shadow, depth, resolution, FOV, HDR and texture settings are not changed by these new choices. Existing independent options retain their own behavior.
- Stage via settings/stage.py into a new directory; the original profile is never written. plan.json records requested edits and engine_application_verified=false.
- No changes to the diagnostic capture settings for the next FPS test.

## Reflex

Pinned source: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideReflex.md. Reflex and PCL are distinct features. Before runtime enablement: extend the local pinned plugin registry and verify exact trusted DLL hashes; query support and ReflexState.lowLatencyAvailable; identify real simulation/input, render-submit and Present boundaries; correlate true frame token across these, including skipped frames; place slReflexSleep at the documented engine boundary; always emit supported markers and sleep calls regardless of user mode after integration; set options at least once, handle shutdown and fallback. Verify with Reflex verification HUD and latency traces on hardware. Current diagnostic Present intervals are not simulation frame tokens. Do not insert sleeps into Present or report low latency based on FPS. No new NVIDIA DLL is loaded here; off/on/on_boost are preferences only.

## Next validation

CI tests verify configuration and staging, not engine acceptance. Keep the next diagnostic capture unchanged except for FPS. Validate profile changes separately, with original backup and one variable at a time; confirm whether the game rewrites the profile. For beyond-stock geometry/LOD, locate actual game quality definitions and validate asset conflicts before any additional values.

## Implemented controlled Reflex backend (post CI126)
Exact SDK 2.14.16 sl_reflex.h/sl_pcl.h and guide consulted at pinned commit. FC4SlOpenWithReflex verifies sl.reflex and sl.pcl against private runtime inventory, requests Reflex at slInit (PCL default-loaded by Streamline), checks feature support independently and lowLatencyAvailable, resolves SDK exports. The serial owner calls explicit begin at the verified sleep location, then six real simulation/render/present markers and optional genuine PCL ping for its consuming frame. Same frame token is reused in DLSS during render-submit; no fabricated markers, no Present-only sleep, no automatic frame limiter. Off still sends markers and calls sleep. Invalid frame/order/boundary invalidates report history. Driver report reader exposes explicitly simulation-to-GPU-end duration only, restricted to completed marker frames and bounded freshness by frame index; not PC latency, not display scanout, not a substitute for PCL. Game integration needs real simulation and render boundaries, ping routing, thread synchronization and independent full PC latency measurement. Serial host constraint may need extension for overlapping engine frames. No FPS+latency display enabled yet. WARP/CPU mock tests only, actual RTX validation grouped later. No new test request.

Cross-feature regression: actual Session::bindDevice resolves optional Reflex/PCL exports through mocked SDK, starts one token, reuses it for DLSS evaluation (no second token acquisition), rejects a mismatched active frame and checks unsupported Reflex leaves ordinary DLSS functional. Startup ownership transfer is blocked during active Reflex tracking. CI for this extension pending. Render timing remains only a component of PC latency.

## Shared strict native profile transformation and replacement
CI173 passed all five jobs. The offline staging and closed-game Apply path
now share a strict unique RenderProfile/CustomQuality/quality parser and
reject absent TextureQuality/DisableLoadingMip0 on explicit requests, rather
than creating fields in staging only. The report lists exact before/after
attribute edits, including texture, mip0, custom selector and FOV factor;
requested values and actual engine acceptance remain separate. Apply and
Restore recheck the expected profile bytes after temp-file preparation, just
before replacement; the original receipt survives a refused replacement.
Caller must still exclude concurrent writers (including cloud sync); this
is not a filesystem CAS or a live game callback. No game changes or new
hardware test requested. CI of the new commit must be checked.

## E46-LATEWARP
E46-LATEWARP — source 960053f, static inventory + 5 synthetic test methods, not runtime proof. Reference chasmlol/reflex2-warp-lab c29f1c27d216b9abbae4af7fc57222e38c81eeb3 MIT code only, direct D3D12 selftest reported, not native D3D11. No sample ID reuse or imported code. v310.7.0 reported digest 4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2; public SDK Reserved15 only. Four CPU matrices or D3D12 128-byte GPU late-latch, HUDless color, device depth and private output, optional no-warp weapon/UI. Camera response not click latency; reported hole fallback and saturated composite require HDR/color/occlusion review. Offline PE scanner distinguishes D3D11/12 candidate code from missing/forwarded; no actual DLL, no signature/licensing verification or runtime evidence. CI 49155630788 status in_progress, conclusion pending at inspection; last verified E40 CI49151869140 5/5. Next local authorized inventory and Authenticode, then D3D11 own-project discovery, exact scene/depth/camera contract and latency measurement. Reflex 1 fallback, FG OFF, D3D12 deferred, E45 unchanged. No game/main changes or owner trial.

## E47-LATEWARP
E47-LATEWARP — source 7801f24: private optional FC4_NGX_LATEWARP_DISCOVERY builds fc4_private_latewarp_discovery using pinned general NGX SDK, D3D11/DXGI only host API, bcrypt/wintrust/crypt32, no private NR headers, no direct snippet loading or Streamline. Explicit authorized-use flag and own GUID, unique NVIDIA adapter, trusted isolated two-file directory containing exact previously pinned SR and reference Latewarp v310.7.0 SHA256, non-reparse file guards and held handles, bounded sizes, Windows Authenticode chain trust with NVIDIA signer CN, cache-only revocation policy may refuse if evidence unavailable. No assertion of legal entitlement from signature. Query SR then Reserved15 via real general NGX D3D11 GetFeatureRequirements; optional --initialized-discovery repeats same queries after isolated D3D11 Init and checks public SR availability/driver map before shutdown. Positive discovery plus observed pinned residency only, not native Latewarp support, no create/eval, no D3D12 fallback. E46 CI49155630788 exact 5/5, gate20/20, audit428 (2 skips), settings50, Windows66/66. E47 private target excluded, source checks only, no SDK compile, actual DLL inventory/signature or execution here. No main/game/FG change or owner trial. Next native discovery actual qualification before create/evaluate and late camera/HUD/depth contract, keep Reflex1 fallback and NR/hybrid separate.
