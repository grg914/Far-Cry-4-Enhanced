# Mandatory private NGX validation gates

Owner requirement, 2026-12-05: prevent repeatable software regressions before game trials. Do not use the owner's play session as a compiler or basic code-review substitute.

## Failure register

| Incident | Root defect or observation | Enforced prevention |
|---|---|---|
| CI406 (801d9ce) | Windows COM macro collision with enum member interface | Full Windows adapter build and platform-safe names |
| Private trial d8f93da | Null unique_ptr dereference after release in FC4PrivateNgxAttach; probable reported startup crash cause, not dump-proven | Temporary owner lexical scope ends at transfer; public compilation of exact host source; targeted static analysis; source regression |
| Trial 97f7840 | Initialization reached, preflight not established | Preserve bounded stage counters and original native fallback; never report readiness as DLAA success |

## Review before each change

1. Read current AGENTS.md, ETAT_AVANCEMENT.txt, docs/project-state.json and affected source, including call sites and ownership transfer. Review exact pinned API headers and upstream documentation, not memory alone.
2. Trace every new pointer, COM reference, callback, resource and thread across creation, move/release, use and teardown. Prefer scopes that make invalid states unrepresentable. Do not access moved/released objects.
3. Check HRESULT/S_OK vs S_FALSE, SDK return enums, actual resource/view identity, descriptor/range, render interval, partial initialization, exception paths, failure fallback, and cleanup.
4. Review complete diff and identify which changed translation units CI actually compiles. New private-only code must have an equivalent portable regression when feasible; a string test is not execution coverage.
5. Require all public jobs for the exact tested commit. Windows builds the real ngx_proxy_host.cpp as an object target with public headers only; no NGX library, no linking or hardware execution. MSVC /analyze plus /we6011 and /we6001 target null dereference and uninitialized use. See https://learn.microsoft.com/en-us/cpp/build/reference/analyze-code-analysis and https://learn.microsoft.com/en-us/cpp/code-quality/c6011. Analysis is imperfect; do not claim these checks prove absence of defects.
6. Authorized private compilation runs trial regressions first and analyzes the real SDK session and host source with the same targeted diagnostics; failure prevents a fresh build receipt. Compile/link, pins and receipt hashes are required, not evidence of actual SDK initialization.
7. Only then schedule the single functional offline trial, AA Off, native extent, with rollback and bounded report. No extra diagnostic-only launch. If a regression occurs, preserve actual evidence, correct cause, add a test that would catch recurrence, update this register and retest relevant gates. Do not lower checks to obtain green CI.

## Coverage limits

Public object compilation does not link or execute private NGX. Static analysis cannot prove driver compatibility, render-thread serialization, completeness of Dunia shader coverage, model identity or image quality. The real private build must be performed locally using the authorized SDK. Keep experimental availability false until observed gameplay acceptance. Do not upload SDK headers/binaries, dumps, project GUID or private logs.

## CI411 analyzer follow-up

2026-12-05 — CI411 run 47506242041 5/5 on cb5e915. Windows full-adapter job 145631063198 actually compiled ngx_proxy_host.cpp with analysis, 20/20 CTest. Review all analyzer output: C6262 in game_build_guard.hpp hash buffer ~65,740 bytes and path verification ~131,116 bytes stack; C28020 at native_geometry_frame.hpp OMGetRenderTargetsAndUnorderedAccessViews count annotation. Fix startup stack usage by checked nothrow heap storage (no change to SHA pins, file size, module identity, or fail-closed policy), also private exactModule path arrays. New native Windows fixture checks SHA-256 known vector, mismatch, invalid arguments, empty file, wrong process. Microsoft Learn C6262 supports stack mitigation. C28020 remains open: getter documentation lists eight UAV slots, 11.1 setter documents 64; do not silently truncate observation or suppress warning, preserve existing feature-level checks pending precise getter-contract validation. No extra per-frame allocation or GPU work. No claim these stack warnings caused reported crash. New CI and private build pending, no game launch until validated.

## CI412 duplicate registration regression

2026-12-05 — CI412 run 47506555132 on eee8634 finished 3/5: Windows and full-adapter Windows configuration failed CMP0002 duplicate game_build_guard_test target and native_game_build_guard test at native-runtime/CMakeLists.txt:98/100. Prior target already existed before stack mitigation; remove only the duplicate registration, retain original placement. Restore prior directory and missing-file cases in expanded SHA guard fixture, keep null/empty/mismatch/wrong-process cases. Add SDK-less source regression requiring exactly one registration of both names. Before adding targets or tests inspect existing declarations and fixtures across CMake source, preserve existing coverage rather than replace blindly. Last fully verified CI411 cb5e915 5/5; C6262 stack changes retained pending successful CI. No gameplay changes, no new user diagnostics; private compilation and runtime unverified. New CI pending.

## CI413 and actual private trial

2026-12-05 — CI413 run 47506780049 5/5 on f6d02e8; Windows native 52/52, full adapter 20/20; C6262 resolved, C28020 remains documented. Owner reports successful private Release x64 build 8/8 trial tests, static warnings C6246 shadowed height local and C28020, no compile/link failure. Actual private trial f6d02e8 PID6564 exits 0, all three DLLs removed, all six logs present. NGX initialization and feature creation succeeded (NGX result 1), host attach and main-depth selection succeeded. At latest sample 240 Presents/240 ready, 239 depth-motion pairs, 238 selected-depth boundaries, 5539 main draws/5539 vertex refusals, 239 seal refusals, zero preflight/jitter/compose/evaluate. Startup null dereference regression no longer observed. No confirmed save loaded or visual test from logs; counters are bounded samples not full gameplay proof. Exact archived VS79df77a9 dependency replay passes, but current rejected identities and reason unknown. Split existing vertex refusal into missing shader, unregistered reflected camera, layout mismatch, dependency analysis, missing rotation rows, extra rows; separate absent digest count and at most eight unique rejected shader digests with reason using existing bounded status log, no raw DXBC or extra GPU work. Preserve strict admission unchanged; no guessed relaxation, no claim root cause fixed. WARP classification regressions added. Continue offline using archived data; no additional diagnostic-only test. Private SDK and game activation still unverified.


## Opaque main-depth write invalidation

2026-12-05 — CI419 run 47509680223 completed 5/5 on 703a728. Source audit finds opaque API writes can change the already committed main depth without revoking geometry eligibility. Reject interval on canonical matching depth resource after admission (including after seal) for observed copy/update/discard/clear-view writes; retain native initial clears and unrelated resource writes. Add exact D3D11 ClearDepthStencilView slot 53 hook in upload mode, check owner, forward unchanged once, ignore stencil-only clear, increase writer count and bounded target capacity by one. No additional GPU work, no resource mutation by the hook. Tests cover initial clear, auxiliary writes, pre/post-seal main-depth mutation and reset with actual WARP texture identities. This is conservative prevention, not evidence of actual game overwrite; native fallback does not undo earlier jitter. No new user diagnostic, private SDK and functional validation outstanding. New CI pending.


## Live depth/motion resource write invalidation

2026-12-05 — CI420 run 47509980359 completed 5/5 on 295aa03. Fix live depth/motion/copy identity join across opaque API writes that do not increment draw ordinals: during stages 1 and 2, reject on observed canonical writes to known source depth, converted depth, incoming motion or corrected motion. Clear pending acquisition and cancel once; unrelated resources remain eligible, and stage 3 isolated private snapshots are not invalidated merely by later native writes. Hook existing combined-route resource-write and depth-clear paths, no added D3D hook, GPU work or SDK call. Extend existing WARP route test with pre-capture depth overwrite, source depth overwrite, unrelated write, corrected/incoming motion overwrite, no double cancellation and post-copy behavior. No claim of complete writer tracking before motion identity is known or across every draw/dispatch; no evidence of these mutations in FC4, no new user diagnostic, private build and game validation pending. New CI pending.


## Native motion output state

2026-12-05 — CI421 run 47510257454 completed 5/5 on 48969fe. Share existing MRT4 RG overwrite validation with private CPU-backed native motion/copy route. Require active sample bit, RG write mask, no blending/logic op/alpha-to-coverage, only RT0, no DSV or OM UAV; actual typed resource, exact shader, adjacency and owner checks remain. Only CPU-backed live route adds this guard; diagnostic and legacy paths unchanged. WARP tests exercise partial mask, blending, extra RTV, DSV and zero sample mask; default valid route already exercised. No GPU dispatch/readback or new hooks. This is output-state provenance, not full raster coverage proof or evidence FC4 uses an incompatible state. No new user diagnostic; SDK compilation and game validation remain outstanding. New CI pending.
