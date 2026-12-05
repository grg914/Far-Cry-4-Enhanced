# FC5 vendored source safety audit — 2026-12-05

Scope: FC4 main 833ff911b777c54098fe1bdebf81e7e7bfabead5; HenDGS/fc5-dlss upstream 88605f305892c0941e36dc990556b62d9151274f. Read both complete imported headers, upstream originals, license, build target and controlled test. Compared exact contents and Git blob IDs. No malicious behavior identified in inspected code; not a certification of upstream repository or binary safety.

## Provenance

- gpu_probe.h identical, 0989b72dd760ba7b14ce1cb68b7a6c3d2c9521b6.
- upload_snapshot.h upstream ddc668fbb6bc87a87d9df475cde6e6f19be56fb0; local 92662f56dd4c6ce0f214ea7fb21e3e2d7775c6c8. Exact transformation verified: template size/default 896, static size/alignment assertion; no other changes.
- LICENSE.md identical eb042d6be57c45b07f7367f7ef31efd720fcf799, retain copyright and attribution; commercial use requires prior permission.
- No files/network/registry/process operations in inspected headers. No hooks, SDK or binary imported. CMake compiles isolated warp_fc5_reuse_test, not FC4Enhanced production module.

## Technical findings

| ID | Component | Severity if misused in production | Finding / required integration gate |
|---|---|---|---|
| F1 | GPUProbe | High | Scope stores borrowed context and Slot pointers; owner copy/move, destruction or device replacement can invalidate associations. No explicit device identity or owner-thread validation in Poll/Begin. Require noncopyable owner, retained identity, null guards and quiescent teardown. |
| F2 | GPUProbe | Medium-high | pending means active or submitted; polling a scope before End and nested scopes are not rejected. Mark(2) before Mark(1) is accepted, later nonmonotonic timestamps rejected; verify ordering before submission. Distinguish active/submitted slots, refuse overlapping scopes, drop incomplete/error queries without premature reuse; preserve DONOTFLUSH/no wait, bounded eight slots/five queries each. |
| F3 | UploadSnapshot | High | Begin bounds math is subtraction-safe and End requires matching thread/epoch, but raw mapped pointer survives until End. Caller must guarantee live mapping and full initialization, immutable resource/range identity, serialized access; copy before real Unmap, publish only after return. Any other write, command-list replay, destruction or offset change invalidates. No assumption WRITE_DISCARD implies all bytes initialized. CPU reads from write-combined memory may be expensive; measure. |
| F4 | UploadTrust | Medium-high | Confirm counts unequal epochs, including regressions; sequence 1,2,1,2 can establish four confirmations. Requires strictly increasing unique observed frames, full byte equality at correct bound range, resource generation/owner/dimensions, invalidate on mismatch or reset. Existing 120-epoch expiry is policy, not correctness evidence. |
| F5 | UploadDeviceGate | High | Safe permits deferred_seen when native_capture true, which alone does not prove all deferred writes or ordered replay tracked. Require complete tracked write coverage or disable CPU fast path for deferred/unknown writes; preserve fail-closed audit and owner gates. |
| F6 | Test scope | Medium | WARP test checks real 928-byte snapshot readback equality, bounds, stale/thread flags, trust and basic GPU probe invocation. It does not require completed timing results, test multithreaded mapping, device recreation or game frame provenance. No game performance claim. |

Verdict: retain audited source for controlled tests. Do not activate either header in game until F1–F5 are resolved at actual integration boundary and regressions cover F6. No immediate source edit necessary while isolated; reuse directly rather than duplicate safe code. ReShade hooks and telemetry control not imported.

CI326 [run 47463179786](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47463179786): all five jobs succeeded. Windows [job 145493439809](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47463179786/job/145493439809) reports 49/49 tests, including native_warp_fc5_reuse and native_cpu_affinity. No new local Windows execution or user game capture.
