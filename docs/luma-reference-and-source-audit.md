# Luma reference and supplied source audit — 2026-12-02

Reference reviewed: Filoppi/Luma-Framework at 30c4045a47edc1a175646bd8a0e18b89778f91e5. The Far Cry 5 mod credits HenDGS. Luma's custom MIT license requires attribution for code reuse, preserves notices, and requires author permission for commercial usage. This change is independent project code, informed by the design; no Luma source or binaries copied. See https://github.com/Filoppi/Luma-Framework/blob/30c4045a47edc1a175646bd8a0e18b89778f91e5/LICENSE.md .

## Specific technical lessons

- [FC5 main.cpp](https://github.com/Filoppi/Luma-Framework/blob/30c4045a47edc1a175646bd8a0e18b89778f91e5/Source/Games/Far%20Cry%205/main.cpp), lines 23–32, 331–415, 425–633: motion/depth producer is a compute shader, TAA has a scope variant; in upscale mode native TAA still runs and the reconstructed output is handed off at the later verified sharpening consumer, matching actual resource identity and dimensions. In same-size DLAA mode the TAA draw may be replaced. This is source behavior, not proof of visual correctness in FC4. FC5 hashes, slots, motion encoding and depth convention are not FC4 evidence.
- [FC5 validation.h](https://github.com/Filoppi/Luma-Framework/blob/30c4045a47edc1a175646bd8a0e18b89778f91e5/Source/Games/Far%20Cry%205/validation.h): independent projection/jitter consistency and typed subresource/extent checks. FC5 has off-center projection cases; do not mistake baseline projection shift for jitter.
- [NGX DLSS.cpp](https://github.com/Filoppi/Luma-Framework/blob/30c4045a47edc1a175646bd8a0e18b89778f91e5/Source/Core/dlss/DLSS.cpp): direct NGX D3D11 implementation; FC4 currently uses Streamline and requires its own valid application/project identity. No switch of SDK or reuse of another title's ID.
- [ReadMe.md](https://github.com/Filoppi/Luma-Framework/blob/30c4045a47edc1a175646bd8a0e18b89778f91e5/ReadMe.md): ReShade add-on framework, general DX11 graphics analyzer, useful alternative inspection workflow. Do not run simultaneously with the independent FC4 D3D11 proxy without explicit compatibility testing.

## Supplied archives, inspected without executing binaries

FC4-Enhanced-Dev-v0.9.zip includes development source and static audits, no original game assets. The audit lists 925 compute, 29324 pixel, 4403 vertex, 8 domain and 3 hull shader entries; all 745 classified candidates are pixel shaders. Therefore no conclusion about absence of a compute motion producer is justified. The new diagnostic covers direct compute dispatches separately.

streamline-runtime new.zip contains 16 DLLs. All four required runtime binaries match the existing pinned SHA-256 values in src/streamline_runtime_api.cpp: sl.interposer.dll, sl.common.dll, sl.dlss.dll, nvngx_dlss.dll. Hash match is not independent Authenticode or driver/hardware verification. Other binaries were not selected for inclusion.

Nouveau dossier (2).7z.001–004: reassembled and enumerated all five nested archives. The ZIP member hashes of Improved Graphics and FC4E Weapons (both FAT/DAT pairs), plus Golden Path 1.48 _FC4_GoldenPath.bin, all match the v0.9 native-builder/native-manifest.json source records. The archive also contains Blood Size Splatter and RTGI Realistic Visual RAR files; their internal payloads were not inspected in this pass. No mod assets copied to repository.

Golden Path's three FOV packages were independently read and verified against the v0.9 golden audit. Selectable Viewmodel FOV uses per-archetype CommonProperties/fNearFovDegrees and DriveAndShoot/fDriveAndShootNearFOVDegrees, 75–120 degrees in steps of 5. FOV Scaler combines archetype edits with FC64.dll binary replacements and instructs the user to center the native FOV slider; FOV Unlocker patches FC64.dll for the 21:9 slider and is documented for game v1.10.0. Do not apply those DLL edits automatically or combine them with profile preservation. No evidence of a native menu implementation for the weapon FOV yet.

## Consequence for FC4

Prioritize compute and pixel producer/consumer identity tracking before trying to replace any temporal draw. A verified later consumer permits native history/fallback retention, but requires a same-frame resource chain, known scene encoding and output format, independently attested camera/depth/motion semantics, original draw behavior and HUD separation. FC4's existing controlled-host FP16 CopyResource publication cannot be assumed compatible with an engine target. No game execution, RTX test, DLL patch, or renderer activation was performed.
