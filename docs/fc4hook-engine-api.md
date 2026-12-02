# FC4Hook engine API audit — 2026-12-02

Source: https://github.com/PropertyNotYours/FC4Hook at 1587cbb3b771ba9a2da4a6bfd97a281a177c7184. Upstream source is a reference, not vendored or redistributed; the third-party license file is not proof of a license for the entire mod.

## Verified source behavior

- [46_cheats_world.lua](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/dist/fc4hook/scripts/autorun/46_cheats_world.lua) uses CAPI_Player.SetPlayerFOV(player, degrees, blendSeconds, enabled) and CAPI_Player.SetPlayerNearFOV with the same argument shape; false with zero degrees releases the override. It obtains the local player, reasserts while in-world and releases active overrides on mouse/controller aiming. The source calls GetPlayerFOV and conditionally converts values below 4 from radians. That heuristic is not an independently verified unit contract. It also calls SetHudVisible.
- [page_cheats.cpp](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/src/page_cheats.cpp) exposes camera and near-camera sliders and disables unsupported controls through availability checks.
- [40_cheats.lua](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/dist/fc4hook/scripts/autorun/40_cheats.lua) stores switches in cheats.txt. Do not silently change that file or enable the remembered switches.
- [Lua 5.4 README](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/dist/fc4hook/lua/README.txt) documents game.has/game.pcall/game.player and on_tick on the script thread. These are not render-thread callbacks and cannot be assumed to represent the frame currently submitted to D3D11.
- [dump_natives.lua](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/dist/fc4hook/scripts/dump_natives.lua) traverses game-Lua global tables to depth two and exports C/L/? function names, not argument signatures or implementation details. It writes fc4hook/dumps/natives.txt. The Developer menu already offers this export.

## Practical conclusions

If a compatible FC4Hook installation is independently trusted and already used, its F8 Cheats page provides an alternative degree-based weapon FOV control (choose 75–120 degrees) without an on-disk FC64.dll patch. This is not the same as Golden Path archetype FOV and not the same as the native FOVScaleFactor multiplier. Preserve the original 1.5 factor and leave camera override disabled unless explicitly testing it. Do not enable competing near-camera overrides or assume cutscenes/vehicles are covered. FC4Hook's source is evidence of its intended behavior, not our own in-game test. No FC4Hook installation is added to our mod.

For DLSS, the native function list could reveal engine-level resolution, viewport and camera controls instead of guessed memory offsets. No such callable resolution function has been verified in this review. Do not call any discovered setter from an inferred name. A script-thread getter would still need synchronization and independent render-frame provenance. HUD visibility is not proof of a pre-HUD boundary.

## Offline analysis tool

Use the upstream dump only from a separate, already trusted FC4Hook session (Developer > Dump natives). Do not combine it with our D3D11 diagnostic proxy or other graphics hooks without compatibility testing. No need to reinstall the game or repeat v0.33/v0.34 captures. Our offline tool accepts the native dump and emits classified names and exact-known FOV availability:

    python audit/analyze_fc4hook_natives.py natives.txt

It does not call game functions, inspect memory, alter a profile, or infer argument signatures. Native C entries and script L entries are kept distinct. Ambiguous duplicates and malformed lines are rejected, and absence from a bounded traversal is not proof a function does not exist. A result is a research lead only. Existing v0.38 and RTX kits remain separate.

Public corroboration: https://www.nexusmods.com/farcry4/mods/185 (FC4Hook description and v1.3.x FOV notes). NVIDIA original FC4 graphics guide documents profile settings, but no verified independent internal-resolution API was found: https://www.nvidia.com/en-us/geforce/news/far-cry-4-graphics-performance-and-tweaking-guide/ .
