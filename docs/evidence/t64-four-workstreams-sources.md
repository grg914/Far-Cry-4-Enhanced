# T64 — Four-workstream supplementary sources

Research only. No implementation copied; no new proof of FC4 live functionality. T62 exact runtime reference remains primary.

## Camera

- [Hattiwatti/CinematicTools b548db679d9964a0503cc536e62f9902d6e17676](https://github.com/Hattiwatti/CinematicTools/tree/b548db679d9964a0503cc536e62f9902d6e17676/Far%20Cry%205): inspected `Dunya.h` and `Util/Hooks.cpp` lines 22,78–90,206–207, and `Modules/CameraManager.cpp`. Separate update and angle functions, marketing/photo-camera transform. No verified reuse license; FC5 class/offset/ABI not FC4. Search actual loaded FC4 producer and main-camera consumer; no guessed hook.
- [New Dawn projection research](https://zero-irp.github.io/Proj-Blog/part-1-intro/): related Dunia matrix construction, not local game proof.
- [NVIDIA sl_reflex.h](https://github.com/NVIDIA-RTX/Streamline/blob/main/include/sl_reflex.h): upcoming-frame camera contract. Do not introduce SL session merely for this reference.
- [XPAR camera estimator](https://github.com/xPoiler/Reshade-Asynchronous-Reprojection/blob/15f6e561535fde8405897c9527fb6047f28db99a/src/presenter/camera_estimator.hpp), GPLv3. Robust fitting from motion/depth and reject moving-object outliers; compare existing FC4 camera math independently. Cannot establish newer camera from old rendered guides alone; predicted pose not native pose.

## D3D12 evaluation

- [XPAR latewarp12.cpp](https://github.com/xPoiler/Reshade-Asynchronous-Reprojection/blob/15f6e561535fde8405897c9527fb6047f28db99a/src/presenter/latewarp12.cpp#L68-L122), GPLv3. Direct NGX feature 15, pointer matrices, color/depth subrects. This is supplementary, not same-hash proof or same-session SR+NR evidence. Its register-frame step is not needed in the exact T62 reference; preserve current one-call recipe. No borrowed identity.
- [Warp Lab c29f1c2](https://github.com/chasmlol/reflex2-warp-lab/tree/c29f1c27d216b9abbae4af7fc57222e38c81eeb3), MIT, already reviewed T62; same reported runtime hash. Grouped qualification must actually create/evaluate/retire in the existing SR-only, NR-pre, NR-post session, compare real pixel output and unchanged inputs, verify clean shutdown. No repeat of D3D11 T52.

## Latency

- [Luma D3D12Interop.cpp](https://github.com/Filoppi/Luma-Framework/blob/8d5bfae1684d6ee77f242533d706bc7bc4e735dc/Source/Core/interop/D3D12Interop.cpp#L261-L324): actual cross-API Signal/Flush/queue Wait/Execute/Signal/context Wait, ring of allocators and bounded retirement wait. [Custom MIT license](https://github.com/Filoppi/Luma-Framework/blob/8d5bfae1684d6ee77f242533d706bc7bc4e735dc/LICENSE.md) requires attribution and permission for commercial use. No code imported.
- Microsoft [D3D11 Wait](https://learn.microsoft.com/en-us/windows/win32/api/d3d11_3/nf-d3d11_3-id3d11devicecontext4-wait), [D3D12 Wait](https://learn.microsoft.com/windows/win32/api/d3d12/nf-d3d12-id3d12commandqueue-wait), [fence resource management](https://learn.microsoft.com/en-us/windows/win32/direct3d12/fence-based-resource-management), [shared handles](https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12device-createsharedhandle).
- Proposed original implementation: separate qualified asynchronous path, same device/session, exact fence serials, initially one outstanding operation with nonblocking busy refusal and original-frame fallback; expand bounded ring only if profiling demonstrates need. Do not wait for a future camera on a queue/thread dependency cycle. Do not claim GPU scheduling eliminates all latency or remove necessary D3D11 submission Flush. Keep existing synchronous qualification path.

## HUD and publication

- [XPAR HUD learner](https://github.com/xPoiler/Reshade-Asynchronous-Reprojection/blob/15f6e561535fde8405897c9527fb6047f28db99a/src/addon/hud_learn.cpp), [rules](https://github.com/xPoiler/Reshade-Asynchronous-Reprojection/blob/15f6e561535fde8405897c9527fb6047f28db99a/src/presenter/hud_learn_rules.hpp) GPLv3. Compare multiple candidate passes, persistence in screen rather than world coordinates, reject cuts/menu/repeated frames, replay evidence. Do not import source or use estimated mask as qualified native UI.
- [ReScaleFrame vendor FG contracts](https://github.com/KillerPixelCrew/ReScaleFrame/blob/9f37232943cc92ba4d129cd4e251706f5f1e6633/docs/research/vendor-fg-contracts.md): HUDless and UI contracts as reference only, no FG requirement or implementation.
- Reuse T54 compositor comparison, T61 exact target publication guard. Extend real shader/copy provenance only as required by evidence. Require same frame and swapchain, validated UI, output completeness and no state corruption. Preserve original image before any uncertain publication.

No source here identifies the actual independent FC4 late producer, establishes D3D12 coexistence on user's RTX, or demonstrates live latency reduction. No code copied.
