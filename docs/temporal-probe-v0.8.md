# v0.8 — Temporal reflection and observation

The 12 unique temporal pixel shader SHA-256 fingerprints are mapped to four SRV registers (t0 motion, t1 history motion, t2 scene color, t3 previous scene color). Eight variants additionally bind t4 accumulation and b0 CTemporalEffectsProvider. RDEF reflection from the actual supplied shadersobj archive establishes an identical 112-byte layout for all eight: _CurrentToPrevMatrix at 0 (64 bytes), _JitterParameters at 64 (16), _SceneTextureSize at 80 (16), _TemporalParameters at 96 (16). These offsets do not establish matrix convention, actual jitter units, motion vector sign, HDR encoding or runtime use. No depth resource is identified by these four SRVs. Never treat this registry as sufficient to enable DLSS.

The Windows-only TemporalShaderProbe accepts the real CreatePixelShader arguments from a future host callback, hashes the bytecode via BCrypt SHA-256, retains the exact matching shader object and queries the currently bound SRV and constant buffer descriptors on the owning immediate context. It does not install hooks, log to disk, copy pixels or read constant buffer values; callers must supply valid COM objects and synchronize per render thread. No draws, resource updates or swapchain changes. The check is conservative and can reject valid mixed-size engine resources. It never authorizes rendering replacement. A host adapter (e.g. ReShade add-on or a dedicated D3D11 proxy) and lifecycle management for multiple shader objects are still needed. Native menu, HDR and DLSS activation remain blocked.

## Reproduction

```
python audit/generate_temporal_registry.py
python audit/test_temporal_registry.py
python audit/temporal_constants.py /local/data_win32/shadersobj.fat
cmake -S . -B build -DSTREAMLINE_INCLUDE_DIR=/local/sdk/include -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Linux: 6 C++ suites and 3 Python registry tests passed. Eight reflected layouts verified against original local archive. Windows: WARP smoke test source added, not compiled or run here; it tests texture descriptor acquisition and unknown shader rejection only. No GPU timing or visual verification. No runtime dependencies downloaded or proprietary game assets embedded.

References: https://learn.microsoft.com/en-us/windows/desktop/api/d3d11/nf-d3d11-id3d11device-createpixelshader ; https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-psgetshaderresources ; https://crosire.github.io/reshade-docs/ .
