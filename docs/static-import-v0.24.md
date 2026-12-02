# v0.24 — isolated ordinary-import loading experiment

The synthetic test executable imports D3D11CreateDevice from d3d11.dll and CreateDXGIFactory from DXGI through normal PE imports. It never explicitly loads the proxy. CMake places the proxy, project dependencies and executable in an isolated build directory. The test verifies that the function address belongs to the expected local DLL, creates a WARP device and a separate legacy factory, presents two frames, and checks that the opted-in report exists while passive mode emits no report. A TEST presentation must not advance the deadline. This is a test of the Windows loader and the combined diagnostic path, not of the game.

The experimental proxy accepts FC4_ENHANCED_REPORT_FRAMES in 1..36000 with a default of 1800 for absent or invalid values. All existing opt-in and no-overwrite constraints remain. No alteration to Windows DLL search policies or original game binaries. The proxy still only implements two D3D11 exports and is deliberately excluded from game deployment artifacts. If Windows resolves the system DLL instead, the test fails explicitly; no attempt to bypass known DLL policy or protection is made. Actual engine creation/render thread behavior, separate factory implementation identity, and transitive/dynamic dependencies remain unverified.

Microsoft references:
- https://learn.microsoft.com/en-us/windows/win32/dlls/dynamic-link-library-search-order
- https://learn.microsoft.com/en-us/windows/win32/api/dxgi/nf-dxgi-createdxgifactory

No DLSS or HDR activation, no game execution, no FPS claims.
