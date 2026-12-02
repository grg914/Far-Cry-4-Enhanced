# v0.15 — native HDR rendering pass

The original project HLSL is embedded at CMake configuration and compiled once at initialization along with a full-screen triangle vertex shader. HdrPass owns reusable shaders, sampler, constant buffer and D3D11.1 context state. It accepts linear pre-tonemap scene and separately linearized straight-alpha UI views and writes to a distinct FP16 render target of identical dimensions. Invalid settings, aliases, incompatible views, device mismatch and multisampling are rejected. Caller must establish actual color semantics and schedule the pass at a quiescent immediate-context boundary. The pass restores D3D context state; it cannot undo GPU writes. There is no readback in the pass, no shader compilation per draw, no swapchain modification and no dependency on ReShade.

The WARP test binds actual FP32 inputs, performs a draw into FP16, verifies the output against CPU reference math, checks context state restoration and rejects invalid/aliased input. A staging texture/readback is used solely by the test. This proves neither HDR display output nor game integration. The pass is presently a static library built and linked into the test executable; it is not called by the diagnostic DLLs. Runtime integration needs actual pre-tonemap inputs, separate UI, validated HDR display/swapchain and verified render boundary. Performance on RTX is unmeasured.

References:
- https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range
- https://learn.microsoft.com/en-us/windows/win32/api/d3d11_1/nf-d3d11_1-id3d11devicecontext1-swapdevicecontextstate
