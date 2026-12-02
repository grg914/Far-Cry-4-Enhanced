# v0.7 — Native pipeline evidence

Read-only analysis of the local `common` and `shadersobj` pairs, FAT2 v9. No game resources or vendor binaries are redistributed. The previous v0.6 prototype is unchanged at runtime.

- 3,281 common resources and 34,925 shader resources decoded, without decoding errors.
- 34,663 structurally parsed DXBC shaders. Reflection names and shader SHA-256 are indexed in `audit/native-pipeline-evidence.json`.
- Twelve shaders bind current scene color, previous scene color and motion vectors. These are candidates for locating the temporal pass, not proof of correct DLSS inputs.
- A Durango profile has `EnableSubResolution=1`, `SubResolutionX=1440`, `SubResolutionY=1080`. No PC support is established. Do not enable this blindly.
- HDR-related reflection names indicate internal processing; native HDR display output is unverified.
- The native menu event bindings remain unidentified. No menu files have been patched.

To reproduce locally on Linux with Python and liblzo2:

```
python audit/native_pipeline.py /path/to/data_win32 > evidence.json
python audit/test_native_pipeline.py
```

Do not use these matches to activate rendering hooks automatically. Runtime identification of actual buffers, jitter, formats, resolution control, and composition order is still required. No Windows or RTX tests were performed for this increment.
