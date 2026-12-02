# Standalone RTX hardware smoke test

This is not a Far Cry 4 installer. It tests the real pinned Streamline runtime on Windows D3D11 independently of the game. CI builds the executable and checks help/invalid identity only. Hosted runners are not used to claim RTX results.

Download the fc4-rtx-smoke-windows-x64 artifact from a fully successful workflow, extract into a new folder, and keep FC4Streamline.dll alongside fc4_rtx_smoke.exe. The runtime folder is separate: use the four original audited DLLs (sl.interposer.dll, sl.common.dll, sl.dlss.dll, nvngx_dlss.dll). FC4SlOpen enforces the existing exact SHA-256 pins. No NVIDIA DLLs are included. No OTA. A legitimately assigned NVIDIA application ID is mandatory; no borrowed title ID or default is provided. Run from a normal Windows session with an updated NVIDIA driver and keep the synthetic test window visible.

    .\fc4_rtx_smoke.exe "C:\Trusted\Streamline" YOUR_AUTHORIZED_APP_ID 0

Replace YOUR_AUTHORIZED_APP_ID with the actual numeric ID. Modes: 0 Quality K, 1 Balanced K, 2 Performance M. Run each mode separately. The test chooses the first non-software NVIDIA adapter, checks actual DLSS support through the SDK, creates a 1920x1080 FP16 swapchain and allocates SDK-recommended render targets. It evaluates eight static synthetic frames with zero motion/jitter, known perspective depth and history resets on frames 0 and 4. It poisons both isolated output and destination before every evaluation, checks all RGB values are finite, verifies left/right red contrast, and presents the result. The event query has a 15-second polling budget; driver calls themselves may still block. Exit code zero and PASS require all eight checks and successful shutdown. Capture stdout/stderr for diagnostics. If SDK shutdown or GPU quiescence fails, the standalone process terminates without explicit SDK unloading.

This smoke test does not assess temporal image quality, real motion, exposure accuracy, HDR monitor output, game frame rate, or deferred consumer replacement. It does not attest the validity of any engine shader, camera convention or HUD boundary. A successful run is necessary hardware evidence, not a playable DLSS mod.
