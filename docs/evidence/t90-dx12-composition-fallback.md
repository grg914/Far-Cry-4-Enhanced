# T90 — DX12 composition fallback for E_ACCESSDENIED
T84 user report: direct alternate swap chain fails E_ACCESSDENIED. A
conflicting HWND flip chain is plausible, not proved. Microsoft permits
one HWND flip-model chain and documents composition swapchains separately:
https://learn.microsoft.com/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgifactory2-createswapchainforhwnd
https://learn.microsoft.com/windows/win32/api/dxgi1_2/nf-dxgi1_2-idxgifactory2-createswapchainforcomposition
https://learn.microsoft.com/windows/win32/api/dcomp/nf-dcomp-idcompositiondevice-createtargetforhwnd
Existing DX12 opt-in only: after E_ACCESSDENIED with no returned chain,
try a separate D3D12 composition swapchain, flip sequential, stretch,
alpha ignore, no tearing. Require same-process window and exact client
size. Never destroy game/third-party chains or existing visual targets.
Attach only after successful Present, detach on refusal, disable or
destruction; native fallback remains. Monitor info comes from game chain.
HDR requires successful color space selection on reshape. Preserve
initial HRESULT, log fallback route; no new settings, no NR/warp changes.
DComp may fail if the target is occupied or unsupported; latency,
visibility, HDR and actual access denied cause remain unverified.
Regression covers exact HRESULT admission, normal WARP remains optional.
