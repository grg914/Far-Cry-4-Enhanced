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
