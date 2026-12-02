# v0.23 — compatibility preflight and isolated diagnostic kit

The read-only Python preflight enumerates local AMD64 PE32+ normal and delay import tables, compares the original executable and FC64 hashes against the supplied audit, reports unsupported D3D11 exports and conflicting local DLL names. It does not load binaries or modify the installation. Parse failures are conservative blockers, including non-x64 binaries. Passing static checks does not authorize deployment: dynamic imports, transitive dependencies outside the directory and Windows loader behavior remain unverified.

The legacy factory hook may now observe a different factory instance if its call reaches the same hooked implementation, on the original owner thread, and the returned swapchain belongs to the observed device. This removes an unnecessary factory instance restriction; it does not hook independent implementations or modern factory methods.

CI builds an isolated self-test kit containing original project DLLs, WARP Present/report test executable, and offline preflight/analyzer. No d3d11 proxy or vendor binaries in the kit. The kit can run outside the game; no game installer is provided. WARP does not establish game compatibility or RTX performance.
