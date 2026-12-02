# v0.13 — legacy DXGI swap-chain observation and resolution evidence

In a controlled owner-thread session, FC4WatchFactory adds a hook to IDXGIFactory::CreateSwapChain (legacy COM slot 10). It forwards the original call, captures the first successful chain belonging to the observed D3D11 device, and never alters the original result. FC4ReadSwapChain reads the actual backbuffer descriptor, not the requested dimensions, and releases its temporary reference before returning. The chain itself is retained until stop. The optional HDR capability query reports its HRESULT separately; no HDR mode or output format is changed.

The portable resolution comparison is geometric evidence only. A 2560x1440 scene candidate and 3840x2160 backbuffer have matching aspect ratios and different dimensions. This does not prove engine subresolution support or correct scene semantics. The earlier archived Durango profile is not PC evidence. No parameter is changed.

The WARP test creates a swap chain through the real factory, verifies dimensions and format, resizes it, refreshes descriptors and stops cleanly. No GPU readback or per-frame DXGI queries. Scope: one explicit factory and one chain, legacy CreateSwapChain only; no Present/ResizeBuffers hooks, no automatic factory discovery, no game deployment. Same-thread/quiescent lifecycle remains required.

References:
- https://learn.microsoft.com/windows/win32/api/dxgi/nf-dxgi-idxgifactory-createswapchain
- https://learn.microsoft.com/windows/win32/api/dxgi/nf-dxgi-idxgiswapchain-getbuffer
- https://learn.microsoft.com/windows/win32/direct3darticles/high-dynamic-range
