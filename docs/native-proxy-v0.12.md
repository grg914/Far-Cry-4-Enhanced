# v0.12: isolated native D3D11 proxy experiment

Read-only PE inspection confirmed that the supplied FC64.dll imports D3D11CreateDevice directly and CreateDXGIFactory separately. See [import evidence](../audit/d3d11-imports-v0.12.txt). The proxy experiment exports the two public creation APIs and status/stop, delegates to the existing bridge, and loads the real D3D11 from an absolute system-directory path. It validates the actual module path to reject accidental self-resolution. It obtains an immediate context from the device even when the caller does not request one. No original file is altered.

The proxy is built into an isolated build-native/proxy directory, **not** the normal diagnostics artifact and **not** a complete drop-in replacement for the system DLL. Only two D3D exports are implemented; additional static/dynamic imports, DLL search order, original game protection/loader behavior, device creation vs. render thread and separate DXGI swap-chain creation must be checked before deployment. No attempt is made to bypass any protection. The observer remains passive unless FC4_ENHANCED_DIAGNOSTICS=1 is explicitly present before the first proxy call; this option is currently only for the controlled test host. Nothing happens in DllMain. Stop must succeed before unloading and lifecycle operations must be quiescent.

Three new WARP tests load the actual isolated DLL by absolute path: passive creation, opt-in attachment when the immediate context output is omitted, and passive windowed swap-chain forwarding. They test API forwarding and lifecycle, not game loading, DLSS, HDR, or FPS.

Microsoft references:
- https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order
- https://learn.microsoft.com/en-us/windows/win32/api/libloaderapi/nf-libloaderapi-loadlibraryexw
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-d3d11createdevice
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11device-getimmediatecontext
