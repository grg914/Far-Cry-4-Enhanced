# Vanilla restoration — E05

Owner direction: preserve the original Far Cry 4 art and gameplay; improve visibly deficient stock textures/visual elements and correct documented bugs. Keep artistic alternatives and gameplay changes separate and opt-in. No generic claim of a better image without comparison.

## Actual private source review

- Improved Graphics ZIP: FAT SHA256 68f329f2343c2e8d710cb9fc77580e71456f84318fcfca6c06803e9ffa30b963; DAT SHA256 2de794cadf51747a11010f9a4844c823481a9ed345d85e9f0a0af37f9a906118. Both match existing audit/module-overlap-evidence.json. 320 records (all raw), profile key 5c8ccadf9d542a47, 38270 bytes at offset 41600, XML 136 elements. Profile contains TextureFilteringQuality, UseParallaxOcclusionMapping, SSAOMaxDistance and reflection geometry settings. These are observed attributes, not evidence of engine units, visual gain or performance. Existing authenticated stock-vs-mod comparison and DOF merge proof remain authoritative; do not repeat them or install the complete replacement patch_hd.
- Golden Path: available ZIP is truncated: 398458880 bytes; first local ZIP header declares compressed size 459364825, decoded size 460547203. Streaming raw deflate yielded 399501198 decoded bytes without end-of-stream. Recover only exact bounded package spans from prior golden-audit.json, compare lengths and SHA256 before opening nested ZIP. Seven below match individually. No outer ZIP CRC or complete IMCF validation. Vibrant Water span not available, rely only on historical manifest for its inventory. No need to resend entire archive immediately; missing candidates can be supplied individually later.
- RTGI Realistic Visual RAR: one 23134-byte INI (Realistic Vsiual RTGI.ini). Techniques= is empty in the inspected preset; sorting and key bindings list external ReShade RTGI/GI, AO, SSR, bloom, sharpening, anti-aliasing and tonemap shaders. No shader source or native game textures in archive. No proof of active effect; not native HDR or a replacement for engine lighting. Avoid mandatory ReShade, duplicate AA/AO, or altering Claude's DLSS route.

## Candidate selection (not installed)

| Golden Path package | Observed content / author claim | Decision |
|---|---|---|
| Ceano's Sharper Vanilla Sights | Five XBT textures; original reticle style, author says sharper; handguns/rifles/bow, not sniper or LK-1018 scope reticles | First visual candidate; compare stock resolution, alpha, UV/atlas behavior, mip chain and sight appearance |
| HD UI Remake | 68 XBT entries, including font and UI atlases; package SHA256 matches prior audit but prior IMCF MD5 mismatch remains | Quarantine until provenance/integrity clarified; inspect separately, avoid conflict with native Enhanced menu |
| Arena MG42 Fixer | One archetype FCB; author says dropped MG42 can be picked up | Bug-fix candidate, compare stock behavior before selective patch |
| Drunk Kanak’s Truck Location Fix | Replacement metadata targets mapobjectivemarkerslibrary.fcb and worldsector_16900.data.fcb, five Vector3 field changes | Discovery bug candidate; verify exact stock identity, avoid importing whole sectors |
| Loading Screen Music Fix | Two SPK assets; author says restores loading music | Optional restoration candidate; test original audio behavior and language/DLC compatibility |
| MusicFixer FC4 | One replacement XML; author says restores ambient music after Valley of the Yetis DLC | Candidate, inspect precise changes and cross-DLC scope before activation |
| Better Reflections (reflections.a3) | 150-element default render profile; author claims doubled water reflection resolution at ultra | Graphics option only, compare exact field-level stock delta; no whole-profile replacement |
| E3 2014 Lighting, Vibrant Water, DOF Remover | Historical manifest and prior audit | Optional artistic or preference controls, not mandatory bug fixes |

All seven inspected recovered packages match SHA256 in existing golden-audit.json; the HD UI inner-package identity does not resolve the known container MD5 mismatch. Do not import mod assets or third-party code without permission; use user-owned local input and documented provenance, original code where applicable. No supplied asset contents committed.

## Acceptance and integration order

1. Compare only targeted stock and candidate resources, respecting exact path/hash, dimensions, encoding, alpha and mip chains for textures, format and field identity for FCB. Preserve UVs and UI atlas layout. Test original art fidelity; no indiscriminate AI upscaling.
2. Build a single local reversible archive merge with original per-resource identity and overlap checks; never stack patch_hd archives or overwrite entire render profiles. Preserve DLC and localization. No default-on until game effect and rollback validated.
3. Classify options: bug fixes, texture restoration, advanced graphics (LOD, reflections, shadows, AF, POM only when supported), optional art presets. Preserve native AO and coordinate any render change with Claude. No FPS or quality claim without measurement.
4. Integrate native menu after actual engine binding. No inert option; restart-required asset changes distinguished from live settings.

First concrete restoration target: five Sharper Vanilla Sights textures, then selective Kanak/arena fixes and stock-vs-mod render config comparison. Need stock originals locally for proof of improvement, no repeat of previously completed FOV archive trials. This checkpoint is research/documentation, not implemented texture/bug-fix support.
