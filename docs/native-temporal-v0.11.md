# v0.11 — temporal diagnostic on actual D3D11 resources

The diagnostic now distinguishes exact SHA-256 matches from reflection-only candidates. The latter require four uniquely bound named Texture2D resources found in the previous archive audit, with optional accumulation and constant-buffer bindings. A name match is not semantic proof. Reflection occurs during shader creation, not at each draw; it adds unmeasured CPU startup overhead. The observer reports the SHA-256, identification mode, input descriptors and first bound color/depth target descriptors at mip zero. A depth attachment may be absent or unrelated to the scene depth needed by DLSS. No GPU data copy, no readback, no changes to rendering and no activation of DLSS/HDR. The ABI of FC4Observation has changed: rebuild all consumers.

The WARP test compiles an original synthetic shader with the named inputs, binds five real textures, a 112-byte constant buffer, and color/depth attachments. It expects descriptor dimensions/formats and the bounded 32-observation limit. It does not execute actual Far Cry 4 shader bytecode or validate temporal data values. WARP is a software D3D11 implementation, not an RTX validation. Same-thread/quiescent host restrictions remain. No automatic game loading in this version.

Microsoft reference: https://learn.microsoft.com/en-us/windows/win32/api/d3dcompiler/nf-d3dcompiler-d3dreflect
