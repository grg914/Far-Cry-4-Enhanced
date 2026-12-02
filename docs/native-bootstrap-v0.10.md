# v0.10: explicit D3D11 bootstrap prototype

FC4D3D11Bridge.dll forwards both public device-creation APIs to the system D3D11 runtime, with an explicit opt-in arm operation. It can attach the existing bounded shader observer to the returned immediate context. It never changes the D3D HRESULT or output pointers after successful creation. The observer saves up to 32 descriptors in memory, with no file I/O, GPU readback or extra draw passes. Unknown shaders continue unchanged.

The host must arm the bridge and create the device on a quiescent render thread; the test is a controlled WARP application. This does not establish that Far Cry 4 uses the same creation/render thread, the same device, or compatible shader bytecode. No DllMain initialization, no automatic injection, no replacement of d3d11.dll or original binaries. The bridge has deliberately distinct exports and must not be renamed into a drop-in proxy. Actual game loading still requires an audited host adapter and runtime validation. The lifecycle assumes exclusive control, no simultaneous D3D calls during start/stop, and the same owner thread. Never unload after a failed stop.

CI builds the native runtime on Windows x64 and Linux, and separately compiles the full earlier Streamline adapter against the pinned public v2.14.16 headers (commit 625db07d4bca5abc67d781c42af7e7fb0761f1b6). No NVIDIA runtime binary is required by the CPU/mock tests. The WARP test covers forwarding, arming, failed creation, explicit attachment, unknown shaders, stop/re-arm and swap-chain creation. Native diagnostic DLL artifacts are for development only, not an installer. HDR/DLSS are not enabled and no hardware performance measurement is claimed.

References:
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdevice
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdeviceandswapchain
- https://learn.microsoft.com/en-us/windows/win32/direct3d11/overviews-direct3d-11-render-multi-thread-intro
