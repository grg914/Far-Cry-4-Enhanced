# Required final UI: native Options > Enhanced
The user explicitly requires the original game settings screen (both main menu and pause menu), not an F8 overlay, external launcher, config-only controls or a mockup. Native front-end resources and callbacks have not been recovered in this session. Do not guess a GFx address, ActionScript class, menu identifier or callable engine setter. Public Dunia modding documentation identifies unpacked gfx assets and unpacking FAT archives, but not a verified FC4 Options injection path. FC4Hook F8 remains separate and is not acceptance of this requirement.
## Backend status
- FPS top-left: observed in game; diagnostic launch toggle works.
- FOV factor and existing Ultra/lighting/alpha-to-coverage/texture/mip fields: actual profile transaction implemented in settings/apply_profile.py, requiring game closed and restart. Original SHA backup. Rejects unrelated/pending settings; restoration refuses newer changes. Engine acceptance beyond native limits still unverified.
- Spatial publication: actual optional SDR path v0.48, WARP coverage, game test pending. Not DLSS.
- DLSS/DLAA: controlled-host adapter, not live engine integration. v0.47 matrix prefix implausible, jitter zero, no registered camera VS. Need original shader bytecode and verified convention; do not tag BGRA8 final composite as HDR or mask as scene.
- Reflex: no verified markers, not active. HDR: controlled path only, not game.
- ADS and weapon FOV: no verified field or binding; no live writes.
- Archive modules: local rebuild, not live toggles.
Native menu will require a versioned mapping for menu construction, input/focus/close, value read/set, persistence, immediate vs restart, capability gating and revert; acceptance requires actual runtime effects, no silently inert controls.
## Source collection (no game launch)
Use the user's own already unpacked game folders from a trusted Dunia unpacker. Run from kit:
    python native_source_inventory.py --unpacked "path to unpacked game data" --output native-source-inventory.zip --include-files
Without --include-files only relative paths, hashes and categories are collected. With it, bounded candidate original UI/weapon source files are included in a local ZIP; review before sharing. No user profile, saves, executables or game modification. Filename/keyword heuristics can miss hashed or stripped sources. Also obtain the original shadersobj.fat/.dat pair (or exact selected DXBCs with matching hashes) separately for shader semantics. Do not commit or redistribute proprietary game assets. Old uploads no longer accessible. No repeated gameplay diagnostics requested for source collection.

## Performance overlay — final requirement
Native Options > Enhanced, upper left: Off / FPS only / FPS + measured PC latency. The legacy diagnostic `on` is explicitly FPS + Present-derived frame time (1000/FPS), not latency. Retain as a separate diagnostic option for backwards compatibility. `fps` and `--fps-only` select the implemented FPS-only backend; `fps_latency` records the requested final mode but falls back to FPS only until validated Reflex/PCL measurements are available. Do not synthesize latency from frame time. If a valid latency sample becomes unavailable, suppress it (never report 0 ms). Native menu binding and true latency backend remain pending; no new hardware test requested.
