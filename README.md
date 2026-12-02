# Far Cry 4 Enhanced — v0.9 (development)

Native DirectX 11 x64 module independent of ReShade and FC4Hook. This repository currently contains the v0.9 native diagnostic module and its shader signature registry. The full v0.9 development snapshot (including earlier DLSS adapter, HDR prototype, menu/configuration, builder and evidence) is delivered separately as an archive; it has not all been imported here yet.

## Build

Linux portable diagnostic gate: cmake -S native-runtime -B build-native && cmake --build build-native && ctest --test-dir build-native --output-on-failure

Windows x64: use MSVC and a locally audited checkout of https://github.com/TsudaKageyu/minhook . Configure with cmake -S native-runtime -B build-native -A x64 -DMINHOOK_SOURCE_DIR=C:/local/minhook, build with --config Release, test with ctest --test-dir build-native -C Release --output-on-failure.

The hook smoke test uses WARP software D3D11. It is not a DLSS test. No automatic loading into Far Cry 4, no GPU pixel readback or rendering replacement. Start and stop only on an explicitly supplied quiescent immediate render context. If start fails after partial setup, keep the module loaded and call FC4Stop; if stop fails, do not unload. The module samples at most 32 known shader bindings per session and retains at most 128 matched shader objects. Deferred contexts and other draw variants are outside its coverage.

Locally verified: 1 portable gate test and 6 inherited CPU/mock tests in the complete archive. Windows hook code and WARP smoke test not yet compiled or executed. No FPS claims.

## Target

4K output, Ultra textures, native DLSS Super Resolution without frame generation, native scRGB HDR before UI composition, original-game options menu. All still require engine integration and hardware validation. No game archives, licensed mods, SDK binaries or credentials belong in Git, even in a private repository.
