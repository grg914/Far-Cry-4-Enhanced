# v0.16 — native HDR DLL API and output configuration

FC4Enhanced.dll now contains the original native HLSL pass and exposes explicit create/render/destroy calls through an opaque owner-thread handle. The controlled host supplies the scene, separately linearized UI and output RTV. The test links to the DLL API (and to the CPU reference math), renders known FP32 inputs into FP16 and validates output values and state restoration. A staging readback exists only in the test. Runtime rendering does not read back pixels.

FC4HdrConfigureOutput accepts only a same-device, already existing single-sampled FP16 flip-model swap chain. It verifies HDR display state and scRGB PRESENT support and calls SetColorSpace1(RGB_FULL_G10_NONE_P709) only if the checks succeed. This is explicit opt-in, never automatic; it does not recreate the swap chain, switch Windows HDR, present, or restore the caller's previous color space. Host owns the chain, decides restoration and must revalidate after a display/format change. The test exercises rejection of an ordinary SDR chain. A portable truth table checks the capability policy. The successful HDR-monitor path cannot be validated with headless WARP.

No actual Dunia 2 pre-tonemap or HUD resources have been identified at runtime. No change to original game files, no automatic installation, no FPS measurements. Do not install the diagnostic DLL as a playable mod.

Microsoft documentation:
- https://learn.microsoft.com/en-us/windows/win32/direct3darticles/high-dynamic-range
- https://learn.microsoft.com/en-us/windows/win32/api/dxgi1_4/nf-dxgi1_4-idxgiswapchain3-setcolorspace1
