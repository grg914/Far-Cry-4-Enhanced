# v0.25 — correct static-import identity validation

v0.24 built successfully but native_static_import_passive and native_static_import_active failed at step 6 (18/20 passed). GetModuleHandleEx(FROM_ADDRESS, &D3D11CreateDevice) returned the test executable itself, consistent with the compiler/linker emitting a local import thunk. That failure did not establish whether Windows chose the local proxy or the system DLL.

The MSVC x64 test now inspects the read-only resolved __imp_D3D11CreateDevice slot, validates that its module is the expected local d3d11.dll and cross-checks the resolved address against GetProcAddress. The ordinary import call remains unchanged. No IAT patch, explicit proxy loading or changes to loader policy. The test still requires the separate DXGI factory and successful automatic report in active mode, and no report in passive mode. The CMake staging target now copies the latest dependencies on every default build, avoiding stale DLLs after incremental recompilation.

References:
- https://learn.microsoft.com/en-us/cpp/build/importing-function-calls-using-declspec-dllimport
- https://learn.microsoft.com/en-us/windows/win32/debug/pe-format

No game compatibility established until the corrected test runs; even a successful synthetic run does not validate Dunia 2. The proxy remains excluded from deployment artifacts.
