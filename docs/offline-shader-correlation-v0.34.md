# Offline development checkpoint after v0.34

The user's existing v0.33/v0.34 gameplay reports contain no observed temporal
draws and no captured constant values. Both reports were produced successfully
after following the alternate presentation chain. Do not ask for another
identical capture. This checkpoint does not change the native DLLs.

## Verified correlation against user-owned original data

v0.34: 1506 creation records, 1497 distinct SHA-256 hashes, 2 exact registered
temporal signatures created, 0 matched binds while observations enabled.
v0.33 vs v0.34: 1489 common hashes, 8 new, 1 previous-only.
The v0.34 full shader archive scan decoded all 34925 entries and found 34663
distinct DXBC shaders. 1382 captured hashes match that archive. The following
DLLs account for 113 additional disjoint hashes: ShadowLib 61, SSAO 29,
TXAA 12, Godrays 11. Combined 1495/1497 (99.8664%). Two unmatched hashes
remain, sizes 840 and 6396 bytes. No matches for those two in the supplied
FC64.dll, FarCry4.exe, IGE_WPF64.exe or common.fat. This does not exclude
other sources or dynamically generated code.

All twelve TXAA library pixel shader variants are created, including the
diagnostic difference variants. Creation is not evidence of usage.
The full temporal shader ab6ab73c... and partial 91ae2cd5... are also
created without an observed bind during the enabled window. The archive
reflection shortlist contains 54 matching candidate hashes from the static
audit (43 HDR, 10 motion, 7 depth, 2 SMAA, 1 full temporal; labels overlap).
There is no runtime proof of actual scene color, depth, motion units,
jitter values, frame ordering or UI separation.

## Next workflow (no user capture needed now)

Reuse the existing CSV with correlate_shader_inventory.py and locally
owned FAT/DAT and DLL inputs. Emit hashes and reflection metadata only.
The tool can compare inventory sets and enumerate the TXAA variants created;
it cannot infer draw ordering or choose the active shader. Continue
developing and testing resolution separation, resource lifetime, format
conversion, HDR and DLSS adapter contracts with synthetic inputs in CI.
No original game code or shader bytecode is committed. Native activation
must remain fail-closed until actual game resource and semantic evidence
is available. A later integration validation may still be necessary,
but no additional manual capture is required for this offline checkpoint.

## Broadened diagnostic reflection

The prior reports showed zero matching temporal binds, despite successful render-thread observation. The static inventory contains 53 motion-labelled candidates with alternative MotionVectorTexture/OriginalSceneTexture names. The diagnostic now accepts an unambiguous, single-sample Texture2D motion+scene pair even when history bindings are absent, using only descriptor reflection. Duplicate aliases, wrong resource types and multisampled inputs are rejected. Full-frame evidence remains missing for partial observations. No constant readback is enabled for reflection-only matches. The analyzer separately reports partial motion/scene geometry, never activation. WARP tests cover full and partial candidates and ambiguous aliases. This increases diagnostic coverage for a future distinct evidence collection; it does not establish actual game usage or require another identical capture now.

## TXAA usage evidence (diagnostic only)

The twelve audited TXAA pixel-shader digests now have a separate fixed registry (128 retained COM identities) and a bounded 100,000 binding-episode observation window starting when observation is enabled. A mode is recorded as bound only when the selected immediate context receives its exact shader; a draw episode is counted once when the next nonzero Draw/DrawIndexed has that same actual PS confirmed by PSGetShader. Rebinding or a pause cancels pending evidence. The currently bound shader at resume is treated as a binding episode, not proof of a new bind call. Counters distinguish creations, bindings, and submitted draw episodes, not completed GPU execution. Other draw entry points and command lists are not covered. No new GPU readback or render changes. The JSON report includes budget/overflow and per-mode counts; legacy reports remain readable. Zero usage in a bounded window is not proof of absence. Original shader bytecode is not shipped. No activation follows from a TXAA match, and a future distinct game diagnostic is necessary for real usage evidence.

## Diversity budget and engine literature

The expanded reflection detector can otherwise spend all 32 observations on a recurring secondary pass before the exact temporal shader appears. The opt-in render-discovery path now allows at most four descriptor samples per reflected digest and at most 24 reflected samples overall, reserving eight slots for audited exact signatures. Empty draws and stale PS identities do not consume this discovery budget. The old explicit controlled-host budget is unchanged. The existing presentation deadline still guarantees a report when the budget cannot be filled; a partial report may therefore arrive only at the deadline. No constant readback for reflection candidates.

Ubisoft's GDC 2015 talk *Rendering the World of Far Cry 4* (antialiasing section, slides 86–108) distinguishes frame reconstruction from temporal stabilization of intermediate buffers such as SMAA, ambient occlusion, motion vectors and bloom. The SIGGRAPH 2014 HRAA talk describes a related hybrid reconstruction algorithm. These are architectural leads, not verified PC-build bindings or proof of the active AA mode. Retain other temporal effects and do not equate a reflection match or a TXAA debug variant with the final scene reconstruction. References: https://www.gdcvault.com/play/1022235/Rendering-the-World-of-Far and https://michaldrobot.com/2014/08/13/hraa-siggraph-2014-slides-available/ . Public profile references do not establish that CustomQuality ResolutionX/Y or EnableSubResolution controls the active PC internal scene size. No profile changes or shader replacement are inferred from these sources.

## Pass geometry and sampled depth

Each accepted observation now distinguishes the sampled depth SRV (unambiguous audited reflection names) from the depth-stencil attachment. It records the slot, dimensions, typed view format, sample count, active render-target count, and a single finite viewport including origin and depth range. Ambiguous depth names, unsupported dimensions and overlapping reflected role slots are not accepted as a depth source. The report analyzer distinguishes scene-size versus display-size pass outputs and checks the full-target viewport independently of texture dimensions. Older reports remain readable. This is descriptor evidence, not depth encoding, same-frame provenance, or proof of HUD separation. No additional GPU copy, pixel readback or retained render target references. Rebuild all project DLLs together because FC4Observation was extended; no mixing old and new kits.

## Direct instanced draws

Diagnostic coverage now includes DrawInstanced and DrawIndexedInstanced in addition to Draw and DrawIndexed. The ABI slots are 21 and 20 respectively on ID3D11DeviceContext (including IUnknown); all six base hooks must install before activation and factory/Present hooks follow the enlarged base set. Nested driver forwarding is counted once at the outer submission. Nonzero elements AND instances are required for real-game discovery and TXAA usage; explicit host test behavior remains unchanged. Optional per-observation metadata records command type and submitted counts, and aggregate selected-context instanced counters are exported. No argument-buffer readback, DrawAuto, indirect draws, deferred command-list execution, or compute dispatch coverage; no GPU execution claim. Rebuild all diagnostic DLLs together. Reference: https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-drawindexedinstanced and https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nn-d3d11-id3d11devicecontext .
