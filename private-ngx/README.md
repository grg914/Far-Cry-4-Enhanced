# Private NGX D3D11 lifecycle probe

Source-only, standalone Windows x64 executable. No game files, hooks, SDK distribution, or Streamline coexistence. Not in root CMake or CI. This is not a release or a quality benchmark. Read [architecture and license notes](../docs/ngx-d3d11-alternative.md) first. The pinned SDK license must be reviewed and applicable rights established by the local operator; the build option is an explicit acknowledgement, not a grant of rights.

Use only a trusted local checkout of official NVIDIA/DLSS at `9981c6350dc58c0ce21f024fd65e31e851c31689`, LF header bytes and original binary bytes. Configure checks Git blob identity of the six directly used headers, static library and feature DLL. Build and runtime must use a private directory outside the game and repository; do not redistribute the staged output. The static library CRT/link assumptions are not yet compiled on MSVC. Run the following only in a local authorized Windows development environment:

```powershell
cmake -S private-ngx -B "$env:LOCALAPPDATA\FC4NgxProbe\build" -A x64 -DFC4_NGX_PRIVATE_LICENSE_ACCEPTED=ON -DFC4_NGX_SDK_ROOT="PATH_TO_PINNED_LOCAL_SDK"
cmake --build "$env:LOCALAPPDATA\FC4NgxProbe\build" --config Release
```

The executable requires the operator's own legitimate project GUID (not a borrowed ID) and an existing private absolute data directory. Do not run with the game open or from its bin directory.

```powershell
& "$env:LOCALAPPDATA\FC4NgxProbe\build\Release\fc4_private_ngx_probe.exe" --confirm-private-sdk "<OWN_PROJECT_GUID>" "<EXISTING_PRIVATE_ABSOLUTE_DATA_DIR>"
```

Success requires SDK capability/optimal dimensions, create/evaluate twice (reset on first), fully finite non-sentinel RGB output, restored viewport, observed staged feature-module path and GPU completion before orderly release/destroy/shutdown. A nonzero exit is not proof that NGX requires a swapchain: inspect the exact stage, SDK logs, hardware/driver and link/runtime dependencies. A successful result proves only the isolated no-swapchain lifecycle on the tested device and runtime, not preset selection internally, visual quality, performance, engine timing, actual game temporal inputs, SDK integration or coexistence. No automatic SDK fetching or claim that the driver cannot choose/update internal components.

The probe verifies the actual default D3D11 hardware adapter vendor ID before NGX initialization. If it is not NVIDIA, stop rather than classify the SDK as unsupported. On multi-GPU PCs the operator may assign this executable to the NVIDIA adapter using Windows Graphics settings; no adapter is inferred from the presence of an RTX card. GPU readback now waits for a bounded event query and uses nonblocking Map; SDK calls themselves have no guaranteed time bound. Device removal or uncertain completion is a failure, not a proof of incompatibility. Build staging should be verified again before use (Git hash-object --no-filters on the staged DLL must return 23c4672e4a31ef303e8f98ff4f0d146bd1718ccf).

Status: actual private Windows Release compile/link succeeded at 05fc2bb with one C4244 GUID conversion warning. Explicit checked ASCII cast now removes the implicit narrowing in source; rebuild and runtime not yet verified. See architecture record for exact toolchain and transcript digest. No new user game capture requested.
