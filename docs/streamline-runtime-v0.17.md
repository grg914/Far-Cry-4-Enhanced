# v0.17 — explicit Windows Streamline runtime host

FC4Streamline.dll is a separate native host module built against pinned SDK 2.14.16 headers. It verifies the four exact SHA-256 values in audit/static-report.json before loading the interposer from an absolute local path. It retains read handles that deny writes/deletion, uses explicit DLL search flags, verifies the loaded module path, and resolves the eleven official core exports used by Session. No vendor DLL is redistributed. The entire directory must be trusted by the caller: the four hash checks do not authenticate all possible transitive dependencies, driver modules or directory configuration. No OTA flag is requested.

The API separates FC4SlOpen (load/resolve), FC4SlStart (explicit SDK initialization with a legitimately assigned app ID before graphics hooks), FC4SlBindDevice (native D3D11 adapter LUID), FC4SlLastResult and FC4SlClose (shutdown before device release). No call is automatic. One handle, one owner thread; retain it if shutdown fails. No swap-chain upgrade, DLSS option preparation or frame evaluation is exposed by this increment. An NVIDIA integration identity and validated engine lifecycle remain necessary.

CI compiles two original synthetic DLL fixtures, one with eleven matching exports and one incomplete. The loader test verifies hash rejection, incomplete exports, successful load and mocked Session init/device/shutdown, and rejects the fixture directory in the production API. No NVIDIA runtime is executed in CI, no RTX card or actual game is used. The successful production path remains untested on hardware. This is not a playable DLSS mod.

SDK reference: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideManualHooking.md
