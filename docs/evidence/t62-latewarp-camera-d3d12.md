# T62 — Camera producer and D3D12 Latewarp evidence

## Exact runtime identity

External reference: [reflex2-warp-lab, c29f1c2](https://github.com/chasmlol/reflex2-warp-lab/tree/c29f1c27d216b9abbae4af7fc57222e38c81eeb3), dated 2026-12-10, MIT license. Inspected [wrapper](https://github.com/chasmlol/reflex2-warp-lab/blob/c29f1c27d216b9abbae4af7fc57222e38c81eeb3/src/latewarp.cpp) and [findings](https://github.com/chasmlol/reflex2-warp-lab/blob/c29f1c27d216b9abbae4af7fc57222e38c81eeb3/docs/FINDINGS.md). No code copied, no vendor binary downloaded. Source reports hash `4cd075c1602458f731480db39c8c84965fb15c36e77c5ecc3304a6c199a893d2` for nvngx_latewarp.dll, exactly our independently qualified T51/T52 D3D11 pin. External report is not independently reproduced here.

| Item | Evidence and limit |
|---|---|
| D3D12 Feature Reserved15 | Author's direct NGX demonstration on RTX 5090; no Streamline, no SR/NR coexistence evidence |
| Pointer matrix recipe | Existing FC4 writeEvaluation key list corresponds to reference; reverse-Z explicit, transparent UI + external compositor preserved from T52 |
| GPU matrix buffer | External report: 128 bytes, target clip to rendered clip transform followed by inverse; GPU consumes late contents, reference compared to pointer path. No FC4 buffer or D3D11 buffer ABI claim |
| Resource states | Reference reports non-pixel shader resource inputs and UAV output worked; debug layer not tested |
| Lifecycle | Rebind descriptor heaps after NGX; existing transport uses private queue and fences. Never inherit example application identity; use authorized project GUID, separate parameter map and feature, exact pinned modules |
| Next work | D3D12 RGBA8 display-size transport and pointer-based evaluation first; then late buffer if required. Test actual coexistence SR-only and SR+NR in same session. No second API init or whole engine wait |

Official [NVIDIA launch, 2026-12-09](https://www.nvidia.com/en-us/geforce/news/reflex-2-frame-warp-available-now-in-the-finals/) describes current implementation; [original technical explanation](https://www.nvidia.com/en-us/geforce/news/reflex-2-even-lower-latency-gameplay-with-frame-warp/) describes next-frame CPU camera. A second same-frame buffer upload is not a necessary architecture; a legitimately newer frame's camera may be usable if recorded before presentation with independently proven producer and safe queue dependencies. Never wait on the same blocked thread for its next camera.

## Concrete Dunia leads

Reference: [Frans Bouma FC4 camera table, historical gist](https://gist.github.com/FransBouma/02a69738eb200f8747de475520f491cd), build unknown, no explicit reuse licence verified. Historical addresses are research leads only, not executable addresses for our version. No table code imported.

| Historical RVA | Reported role | Local status |
|---|---|---|
| 0x29B0C6 | Camera-associated scalar read/receiver | unverified |
| 0x1EBA1C, 0x1EBA22, 0x1EBA28 | Candidate camera-related copy/writes | unverified |
| 0x890CDB, 0x890CE7, 0x890CF3 | Candidate camera position writes | unverified |

The existing owner section report `audit/dunia-engine-sections-2026-12-04.json` places all these RVAs within the virtual-only first section, with raw size zero. This is a *range comparison*, not a byte or loaded-instruction match. No new offline disassembly can validate these addresses from this on-disk image. Do not hook guessed addresses or execute historical scripts. These references do not identify yaw/pitch, simulation thread, active main camera, or fresh input.

Reference: [FC4Hook pinned input.cpp](https://github.com/PropertyNotYours/FC4Hook/blob/1587cbb3b771ba9a2da4a6bfd97a281a177c7184/src/input.cpp). Its source describes DirectInput8 mouse reads using GetDeviceState/GetDeviceData, with separate XInput handling. This narrows the input observer target; it does not establish our local build's timing. No code copied. DirectInput buffered reads can consume events and relative state reads can change accumulation semantics: do not call again at Present. Passive observation of the game's existing successful calls only, excluding peeks and duplicates, with time, thread, device, focus and frame identity. Input deltas alone are not a pose: ADS, acceleration, sensitivity, roll, camera animation, vehicles and cutscenes must be accounted for; no artificial camera promotion.

## Acceptance

Record one coherent new producer/consumer sequence, with independent newer view, main camera identity, frame tokens and actual input arrival/consumption ordering. Compare with already captured 928-byte render matrices and same-frame color. Reuse bounded existing observer; no new user trial until targeted test is ready. Keep original output when provenance is missing. D3D12 external reference unlocks design, not actual RTX coexistence or live game integration.
