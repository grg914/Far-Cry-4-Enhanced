# v0.28.1 — mixed PE architectures

The first user preflight scanned 28 binaries; both audited game hashes matched, FC64 imported only D3D11CreateDevice, and no unsupported imports or named conflicts remained after temporarily renaming the existing dxgi wrapper. Thirteen ancillary DLLs failed with "not AMD64 PE32+". This was a scanner limitation, not a demonstrated game incompatibility.

Parse both PE32/x86 and PE32+/AMD64 headers, including pointer-width-specific import thunks and normal/delay directories. Record the architecture of each parsed binary. Require x64 and the original hashes for game binaries. Keep parse failures and unsupported imports blocking; an x86 image importing d3d11 is also blocking because the proposed proxy is x64. Managed P/Invoke and dynamic loads remain outside static verification. No compatibility check is bypassed.

The Python-only hotfix can replace game_preflight.py in the existing v0.28 kit without changing any diagnostic DLL or manifest hash. Actual user DLLs have not been inspected beyond their supplied report; a new preflight is required.