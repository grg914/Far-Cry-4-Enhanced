# Mandatory pre-DLAA project audit — pass 01 (2026-12-08)

Baseline: `7460c82b1c6e38bb1eaad19cfeacc435000e2143`. [CI661](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48021859371) completed 3/5: gate Python failed, Windows native 54/55 (native_warp_fc5_reuse failed at line 184), both full-adapter jobs and AVM1 passed. Last fully green CI660. This is a partial audit, not an acceptance report.

## Findings and changes

| ID | Severity | Evidence at baseline | Correction / evidence |
|---|---|---|---|
| A01 | High (temporal correctness) | native-runtime/native_hooks.cpp:2339–2385; NativeMainDepthSelection::present/currentMatchesSelection in native_geometry_frame.hpp:1154–1167. Post-Present readiness alone does not explicitly establish the pre-Present selected-depth join; rearming and history retention use different predicates. | Shared exactGeometryPublication, including coverage, pre-Present selected-depth match and absence of rejection. History confirmation requires it plus existing selected Present success; jitter-only remains on its independent 600+600 threshold. No new admission or GPU work. |
| A02 | Medium (CI regression) | audit/test_private_ngx_trial.py:352 asserts obsolete one-line branch. | Assert the isolated mode exclusion, both dispatches, exact proof wiring and history retention. Source test is not runtime proof. |
| A03 | Medium (CI regression) | native-runtime/warp_fc5_reuse_test.cpp:184,187 expects one native frame to arm. | Check every intermediate frame up to required, immediate reset and eight-frame reacquisition. Keep existing failure assertions; do not lower threshold. |
| A04 | High (open design limitation) | Native draw submissions happen before final coverage/publication proof. | Already submitted shifted draws cannot be undone by Present-time disarming. Audit actual ordering, partial-frame visibility, possible pre-admission and native fallback; no speculative replay or claim of rollback. |
| A05 | Open (thread safety review) | hookPresent computes independent/alternate chain conditions and expires upload mirror inputs around foreign/non-selected Present paths. | Audit ownership, synchronization and lifetime across context, resize, stop and factory adoption. This is a review target, not a demonstrated race. |

## Validation

- Exact local header and test Git blobs `b2a7aa03a8aaaa40bbaa6d237fa3d5f611cd19e5` and `4432f70a0956246e3757b871c6259d3337deb5f7`; GCC C++17 with -Wall -Wextra -Werror -pedantic -O2 passed, UBSan build passed.
- Exhaustive eight boolean combinations of final geometry proof, and warmup transitions; WARP and Python source regressions changed but not executed locally. Full public CI required on new commit. Private NGX SDK compilation/link and target gameplay not performed.
- No new allocation, COM call, resource copy or GPU pass in the change. No measured CPU/GPU or memory gains.

## Audit coverage register (open)

| Area | Status |
|---|---|
| D3D11 hooks, render ownership, resource lifetime, temporal history | Partial: Present/warmup slice only |
| Geometry, shader dependency proof, motion/exposure, water | Open; original exact corpus replay and original water matrices unresolved |
| Adapter/NGX/Streamline, Reflex, HDR, FPS | Open |
| Native UI/Scaleform, Lua, settings and feature availability | Open |
| Native builder, installer, rollback, archive integrity | Open |
| Startup safety, confirmed crash recovery, release separation | Open |
| Dependencies, licenses, security, CI and artifacts | Open |
| Hot-path costs, memory, GPU/CPU and regression profiling | Open; no hardware measurement yet |

Acceptance remains blocked until full offline audit, correction of blocking findings, applicable public/private regression builds and justified optimization are complete. Base campaign DLAA first, DLC second, DLSS 4.5 last. No new user diagnostic or gameplay activation.

## Pass 02 — owner-only Present reads and upload mirror cost

Baseline `a4e1608f39c24ce48bd4ed162bcb7b78287d6d0a`; CI662 completed 5/5, including Windows native and both adapter jobs. A01–A03 corrections pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A05a | High (concurrency) | hookPresent baseline lines 2288, 2313 and 2389 read owner-only route state before the ownership predicate; combinedGeometry is changed by the active route attach/detach functions. Evaluate captureThread first in these branches. This removes those unsynchronized foreign-thread reads; no race reproduction or full race-freedom proof. |
| A06 | Optimization | SizedNativeUploadMirror::update queried immutable buffer descriptor on every matching observation, after watch had validated it. Cache defaultUsage in the retained slot; preserve exact identity and transfer cached metadata with the snapshot on promotion; initialize both empty and replacement slots. Removes one GetDesc per matching update, no new GPU work or allocation; memory layout impact and FPS unmeasured. |

Tests added: Python source-order regression (not a concurrency stress test); native WARP dynamic-buffer synthetic invalid update after exact promotion and DEFAULT upload after promotion. Existing partial, foreign, boundary, eviction and reset checks retained. No new tests executed locally; public CI pending. Windows SDK/private NGX and game not available in this session.

Remaining: quiescence contract during MinHook cleanup/owner transfer and resize, concurrent driver work, deferred command list invalidation, partially shifted raster, other modules. The three mutex-protected upload mirrors still invalidate conservatively on unknown boundaries; no change to their policy. No feature promotion.

## Pass 03 — opaque command lists and route lifetime

Baseline `bfc529f4212b45c52334b2c08454061121ca9659`; CI663 completed 5/5. A05a and A06 pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A07 | High (temporal integrity) | hookExecute baseline 1340–1346 only invalidates upload mirrors and rejects combined geometry. FrameSurfaceProbe may still retain pending inputs or an unpublished result, and NativePublicationGate may retain a matched pair. Invalidate on owner immediate-context execution outside draw/SDK callbacks, cancel pending and unpublished work once, block reacquisition, poison publication until actual Present. No interval increment, no change to original D3D call or mirror invalidation. |
| A08 | Medium (route lifetime) | Combined attach/detach did not clear privateTrialComposed/privateTrialEvaluated. Reset both at each route transition so a new binding cannot inherit a prior acknowledgement. |
| A09 | Open (lifecycle recovery) | FC4Start failure invokes cleanup whose failure may retain native hooks; review callers, especially early selected startup where early.nativeHooks is set only on successful FC4Start. Do not claim quiescence or module unload safety from a failed start alone. |

Regression fixtures: WARP pending capture cancellation, idempotence, exact next interval, unpublished SR result invalidation, publication poisoning after matched compose/blit and before a new pair, recovery after actual boundary; Python checks source wiring. These exercise internal transitions, not a real game command list or concurrent teardown. No local tests executed; public CI pending. No extra GPU operations or allocations. Partial-frame raster cannot be reversed and full coverage of deferred writers is not established. Private NGX build and game verification remain outstanding.

## Pass 04 — failed start ownership and rollback

Baseline `113d4cd08ef8b8959e6bfc27029218aba2e4dee9`; CI664 completed 5/5. A07 and A08 pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A09a | High (lifecycle) | FC4Start baseline initializes MinHook, then calls cleanup on partial hook failures; cleanup can fail. Selected bridge baseline bootstrap.cpp:293–294 sets early.nativeHooks only after successful start, losing cleanup responsibility on failed rollback. BCrypt failure also directly ignored MH_Uninitialize status. FC4StartTracked now reports ownership of this attempt separately, acquires it immediately after MH_Initialize, routes BCrypt and 12 partial failures through common rollback; retained remains true on cleanup failure. Selected bridge records output before checking start status. |
| A09b | High (session isolation) | Diagnostic bootstrap baseline tryAttach sets FC4AttachFailed on refused start; FC4BridgeStop calls FC4Stop even if native session pre-existed. Track bridgeNativeHooks from this attempt and stop only that session. WARP regression proves old owner still receives shader creation after refused bridge start and bridge stop. |

Preserved old FC4Start ABI as wrapper, new tracked export for the bridge (rebuild both DLLs together). No changes to per-draw hot path or external quiescence requirement. WARP tests for pre-acquisition refusal, duplicate start and session isolation; Python source regression for rollback ordering. No direct injection of MinHook disable/remove failure yet, no local Windows tests, no private/game validation. Public CI pending. Other direct start callers, presentation-only failed rollback and host module unload contracts remain open; search index returned no matches and is not evidence of completeness. Continue full audit before feature promotion.

## Pass 05 — remaining startup paths and diagnostic COM retention

Baseline `c2db1c058581e4711d53ab3bba8dd38a9146d59d`; CI665 completed 5/5. A09a/A09b pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A09c | High (private proxy lifecycle) | proxy.cpp:145–147 set privateDiscoveryArmed only after successful FC4Start; generic FC4ProxyStop returned diagnostic bridge status alone even while private hooks were retained. Adopt FC4StartTracked output and refuse generic stop under private lock while private hooks or SDK host are retained. Explicit private stop remains required. |
| A09d | Medium (minimal host lifecycle) | FC4StartPresentationOnly called cleanup on failure but offered no retained-ownership result. Add tracked presentation-only variant with identical ownership semantics; preserve existing ABI wrapper. |
| A10 | Medium (COM lifetime) | PassTrace::ids_ retains up to maxIds canonical texture references; three global traces were reset only on next full start, not confirmed cleanup. Call boundary() on each after successful MH_Uninitialize, before device/context release; no per-frame overhead, no full trace table clearing and no guessed memory savings. |

WARP fixtures: generic private proxy stop refusal then explicit private stop, minimal tracked invalid/success/duplicate startup. Python checks ownership transitions and release ordering, not actual COM refcounts. Existing isolated proxy fixture remains distinct from private SDK build. No local tests executed, public CI pending. Actual MinHook failure injection, concurrent ResizeBuffers versus callbacks, external host quiescence and full COM/VRAM verification remain open. No gameplay activation or release promotion.

## Pass 06 — terminal DXGI failure and resize interval

Baseline `b2beba87ef57e48fca5a24557caba9b3272623a0`; CI666 completed 5/5. A09c/A09d/A10 pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A11 | High (device lifetime) | hookPresent previously suspended only on REMOVED/RESET and on selected or positively classified alternate chain; a same-device secondary failure with nonqualifying flags or failed alternate proof could evade suspension. Terminal HRESULT classification includes HUNG/DRIVER_INTERNAL_ERROR; selected chain or proven canonical same-device loss latches session conflict and selected guard. Pre-Present positive alternate proof is reused even if device queries fail after loss. No new healthy-frame COM query. Owner cancels live interval and unpublished results; foreign thread only latches atomics and logs. Legacy owner work and observer sink now honor sticky context conflict even without active geometry; minimal mode records actual device threading flag. |
| A12 | Medium (temporal lifecycle) | Legacy selected ResizeBuffers incremented FrameSurfaceProbe interval via boundary before original resize despite no Present. Replace with invalidateLiveInterval, clear trial flags, retain pre-call suspension, check returned terminal loss without changing HRESULT. |

Regression: WARP same/different canonical device identity and synthetic terminal/recoverable HRESULT classification; Python verifies ordering of suspend, original call, cancellation and publication. Existing resize guard fixture retained. No actual device removal, no simulated hook failure, no Windows local or private NGX/game validation. No additional GPU command/wait; no quantified performance gain. Unknown-device failures are not attributed to selected device without proof. Scope is observed legacy Present/ResizeBuffers, not Present1/ResizeBuffers1, all D3D API failures or concurrent resize safety; these and A04 remain open. No feature promotion.

## Pass 07 — cached scratch state device affinity

Baseline `05a1f1bacb23ea51b477c8ad1a32ca06c9ed0ea7`; CI667 completed 5/5. A11/A12 pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A13 | High (pipeline/device ownership) | FpsOverlay::initialize and SpatialPreview::initialize returned S_OK on any subsequent device after successful initialization; draw/replace validated the supplied context/device pairing but not the owner of cached scratch state, shaders or views. Retain the initial device on successful initialization and reject a different device before any state swap, allocation or draw. SpatialPreview still consumes attempted producer provenance. Explicit object reset is the recreation boundary; no extra healthy-frame COM query or GPU work. |

WARP tests use two independent devices and real chains, check rejected foreign-device use, preserved primitive topology and counters; FPS fresh object on second device must succeed. Python source ordering checks. Existing HdrPass/D3DFrameExecutor bind their original context/device; no claim of full state restoration, query-side-effect or thread safety audit. Legacy Present/ResizeBuffers are the hooked DXGI methods; Present1/ResizeBuffers1 and actual concurrent resize remain open. No actual hardware device removal, private SDK build or gameplay validation. No quantitative performance claim; public CI pending.

## Pass 08 — predicated resolve and query isolation

Baseline `23e9f21f6fc5aad8cf7c0c21d927d0019f09f863`; CI668 completed 5/5. A13 passes public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A14 | High (resource validity) | src/d3d11_bridge.cpp:15–26 issued ResolveSubresource without GetPredication, then checked only device removal. D3D11 SetPredication explicitly covers Resolve; the void command can be skipped without a device error. Reject a bound predicate before allocation/submission, preserve caller state and output. |
| A15 | High (open boundary proof) | Microsoft SwapDeviceContextState explicitly leaves asynchronous objects unaffected, including active queries. StateScope header already requires a safe boundary; FPS, spatial/HDR and executor/NGX scratch scopes are not proof of query exclusion. Document limitation; no speculative hook or false closure. |

References: https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-setpredication ; https://learn.microsoft.com/en-us/windows/win32/api/d3d11_1/nf-d3d11_1-id3d11devicecontext1-swapdevicecontextstate .

WARP smoke regression: real MSAA texture, refusal for both predicate values preserving output and predicate, unpredicated resolve and readback, scratch-state predicate and CS UAV binding restoration with idempotent restore. Does not prove UAV hidden counter preservation or actual SDK behavior. One GetPredication per eligible resolve, no added GPU submission/wait; actual call frequency and overhead unmeasured. No local Windows test or private SDK/game validation; public CI pending. GitHub indexed code search returned no resolveColor matches, so actual production callers not established. Continue active-query boundary proof (including deferred commands), stream-output and UAV counters, SDK lifecycle and remaining full-project audit. No promotion.

## Pass 09 — hidden UAV counters, active query witness and SDK exclusion

Baseline `f77f12713d7440d2bfa624b18da500ac60640835`; CI669 completed 5/5. A14 and previous binding-restoration tests pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A15 | High (open boundary proof) | Add WARP regression of StateScope with caller pipeline-statistics query active during isolated compute dispatch. Read back actual append UAV counters seeded at 7 and 11; expect 7 and 12 and restored original binding, plus nonzero caller CSInvocations. This tests independent counters and demonstrates query non-isolation, not a general guarantee for aliasing, SO or opaque SDK work. |
| A16 | High (SDK exclusivity) | private-ngx/ngx_frame_session.cpp startup excluded three Streamline DLLs but render checked only interposer. Share the complete predicate, reject before save/evaluate, retain terminal fallback. No claim of atomic loader exclusion or full module enumeration. |

Microsoft references: https://learn.microsoft.com/en-us/windows/win32/api/d3d11_1/nf-d3d11_1-id3d11devicecontext1-swapdevicecontextstate ; https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-copystructurecount . WARP readback and bounded query poll are test-only; no additional production GPU command/wait. Two additional module lookups on eligible NGX render; performance unmeasured. Source regression is not private SDK execution. NGX release/shutdown requires caller quiescence, not demonstrated; deferred query tracking and SO offsets remain open. No local Windows/private SDK/game validation; public CI pending. No activation or promotion.

## Pass 10 — exception-safe teardown and temporal discontinuities

Baseline `1bd20d68e80a68d7ca9d4a1b0ad62364a4eb6b94`; CI670 4/5 at inspection, native Windows still running. CI669 last fully green.

| ID | Severity | Evidence and change |
|---|---|---|
| A17 | High (SDK lifecycle) | Session::beginResize and shutdown previously did not set a terminal phase before release; thrown SDK callbacks could escape while phase remained prepared. Poison phase/history before teardown; catch exceptions and retain pending owners, no duplicate release after a successful step. Caller quiescence contract unchanged. |
| A18 | High (temporal correctness) | Streamline Session checked monotonically increasing IDs but not missing intervals; reject gap without explicit reset before save. Missing native callback returned without invalidating prior publication; invalidate on Streamline and NGX owner paths, without calling absent callback or mutating foreign-owner NGX state. |

Portable mock regressions: cleanup exceptions at resize/shutdown, no subsequent rendering, retry retains ownership, completed release not repeated, gap reset and consecutive frame success, missing fallback invalidates prior evaluation. NGX source ordering regression. SDK exception side effects unknown; retry behavior is a host-state contract, not proof of idempotent vendor cleanup. No new GPU operations/allocations/COM calls. No measured performance gain, no local SDK/game validation. Active GPU queries, SO offsets, hardware/private quiescence proof and other audit areas remain open. Public CI pending. No activation.

## Pass 11 — compute shader registry lookup

Baseline `082b2e0bc134ba11dddeef3f3cab635dc45c947e`; CI671 completed 5/5, CI670 also confirmed 5/5. A17/A18 public tests pass.

| ID | Severity | Evidence and change |
|---|---|---|
| A19 | Optimization | native_hooks.cpp:593,806,861 performed linear scans of up to 1024 retained compute entries, under mutex. Keep dense rows/report indices and add a bounded 2048-slot uint16_t index; hash only selects a bucket, equality always checks the retained shader pointer. No extra retained identity, heap allocation or GPU operation. Reset alongside rows before reuse. |

Static tradeoff: 4096 bytes fixed CPU storage, at most 50% occupancy, bounded probing; worst-case clustered probes still linear. Portable capacity/collision/duplicate/null/miss/reset fixture and synthetic comparison count; WARP checks alternate or deduplicated shader creation, null dispatch and stable report indices. No runtime reflection cache change, no measured performance benefit or VRAM savings, no private SDK/game execution. Public CI pending. No activation; partial raster and query boundary proof remain open.

## Pass 12 — creation-local DXBC reflection reuse

Baseline `245d5c480936cd655bdeaae73cadea0cf391bba9`; CI672 completed 5/5. A19 index tests pass public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A20 | Optimization | PS creation classified the same bytecode through independent D3DReflect calls for temporal, depth/prepass, geometry linkage, color slots, material, coverage and selected trace layout. CS creation reflected for candidate and trace. Share a lazy synchronous creation-local object, retaining the original per-consumer size cap and exact pointer/size binding. No persistent cache or new admission rule. Failed reflection is cached only for that call and stays conservative. |

Static cost: up to seven PS calls (temporal reflection, depth/prepass, geometry linkage, color slots, material, coverage, trace) and two CS calls become at most one in these hook paths. Material disassembly and descriptor queries remain. No GPU command, new retained identity, persistent allocation or extra per-draw work. WARP equivalence and wrong-input tests plus existing integration fixtures; Windows validation pending. No measured startup or FPS gain, private SDK/game validation or activation. Vertex/GS/DS reflection, A04/A15, security and packaging remain open.

## Pass 13 — creation-local reflection across raster and tessellation stages

Baseline `afcdf7904a9328295220401f1b489dfe4693acf1`; CI673 completed 5/5, A20 public Windows tests passed.

| ID | Severity | Evidence and change |
|---|---|---|
| A21 | Optimization | VS creation called camera, upstream link, projection link and viewport output reflection independently; GS used viewport, camera and link; DS used viewport, upstream tessellation, camera and final link. Reuse one lazy reflection across each creation while retaining all original size/stage/resource/dependency policies. HS already reflects once; no extra call eliminated. |

Static maxima on eligible hooks: VS 4→1; GS 3→1; DS 4→1; HS unchanged at 1. Disassembly and per-policy reflection queries remain separate. No persistent cache, per-draw work or GPU submission. WARP camera-layout fixtures compare shared VS/GS/DS metadata, reject wrong stage and bytecode, and prove stable-clip vs strict DS policy stays independent on a shared object. No measured startup/FPS benefit or private SDK/game validation. Public CI pending. Registry memory, partial raster (A04), active GPU queries (A15), packaging/security remain open. No promotion.

## Pass 14 — paged geometry metadata storage

Baseline `c68e107a872e51797596667331a4e9c7df6b2833`; CI674 4/5 at inspection, native Windows still running. CI673 last fully green.

| ID | Severity | Evidence and change |
|---|---|---|
| A22 | Optimization | GeometryStageLinks nine bounded registries were already lazy but allocated a full metadata array on first accepted shader. Allocate dense pages of 64 rows on demand, use the existing exact-key dense index with 16-bit row identifiers, retain first metadata and COM identity. Capacity and mutex contract unchanged, no eviction. |

For occupancy n and capacity C, requested heap storage (excluding allocator overhead) is ceil(n/64)*64*sizeof(Entry)+4*C bytes once initialized, vs C*sizeof(Entry). The fixed page directory is additional object storage; full occupancy costs more than the old table, especially bool metadata. No allocation on lookup or duplicate; no per-draw GPU work. Nothrow allocation refusal and mismatch rollback, reset releases all pages and owners. Portable fake-owner tests and WARP reset/re-register tests. No measured process memory, VRAM or FPS gain, private SDK/game validation. Public CI pending; partial raster and active GPU queries remain open. No activation.

## Pass 15 — paged camera and vertex identity registries

Baseline `90511205cc711b5e4172d2e579e8f880006527ab`; CI675 completed 5/5. A22 passed public tests. CI674 also confirmed 5/5.

| ID | Severity | Evidence and change |
|---|---|---|
| A23 | Optimization | CameraCapture and raster camera registries allocated full arrays on first accepted shader; VertexIdentityRegistry embedded all 8192 rows. Use the tested 64-row paged store for all four, preserving capacity, exact retained identity, first-write semantics, conflicting GS/DS digest rejection, counters and reset. Allocation failure remains conservative. |

WARP real VS identity fixture tests unknown, duplicate, reset and re-registration; camera fixture exercises reuse after reset with a new digest, existing GS/DS tests preserved. No new GPU operations or bytecode retention. Page/index overhead remains a tradeoff, particularly at full capacity; no measured process-memory or FPS gain. Initial review of D3DFrameExecutor storage reuse shows existing mechanisms; no texture mutation in this pass. Public CI pending. Private SDK/game, partial raster and active-query boundary proof, packaging/security remain open. No promotion.

## Pass 16 — texture allocation, copy traffic and canonical resource sets

Baseline `00795453ea215b55e326e03d36b9f67f4114995e`; CI676 completed 5/5. A23 passes public CI.

| ID | Severity | Evidence and change |
|---|---|---|
| A24 | Optimization / conservative identity validation | D3DFrameExecutor stageHandoff, stageDuniaSplitPostFx and renderImpl compared all texture pairs via repeated canonical IUnknown queries. Resolve each non-null identity once in a bounded stack array; retain identities for the duration of the check and reject a failed identity query. Optional nulls remain ignored, alias rejection and route checks remain intact. No persistent cache, allocation of textures or additional GPU work. |

Full non-null sets of 7, 8 and 5 textures reduce pairwise identity QI calls from 42/56/20 to 7/8/5 respectively; pointer comparisons remain quadratic but bounded. Counts exclude other descriptor, destination and reconstruction checks; no measured CPU or FPS gain. WARP adds valid-descriptor color/output and handoff source/destination alias refusal with no SDK evaluation; existing split/direct/fallback fixtures retained. Public CI pending.

Texture inventory: NativeDlaaSession::attachImpl preallocates the FP16 color fallback (8 bytes/pixel), R32 depth (4), RG16 motion (4), optional reconstructed RG16 motion (4), FP16 SDK output (8 output bytes/pixel), optional private SR post-FX BGRA8 + R8 (5 output bytes/pixel). At 3840x2160 native resolution, incoming-motion input storage is 158.20 MiB and output is 63.28 MiB, total 221.48 MiB of logical payload, excluding driver alignment, SDK internal allocations and game textures. Native attachment intentionally preallocates fallback before callbacks/geometry; do not remove it speculatively. Split depth/motion copies preserve early values across later engine writes (existing WARP fixture). Eligible direct scene already skips color copy; typeless/unmatched scene retains typed FP16 copy. At 4K, depth+motion copies move 63.28 MiB payload per frame, 126.56 MiB logical read+write traffic; fallback color adds the same amount. At 60 FPS that is about 7.42 GiB/s logical traffic for each copy group, not measured VRAM bus traffic. No format or resource lifetime changes. No real GPU timing, local residency measurement, private SDK/game validation, or activation. A04/A15 and distribution/security remain open.

## Pass 17 — nonblocking readback and predication integrity

Baseline `0b19d88b893eb07211612c80d606aa3088c9ef0f`; CI677 4/5 at inspection, native Windows still running. CI676 last fully green.

| ID | Severity | Evidence and change |
|---|---|---|
| A25 | High (diagnostic evidence integrity) | ConstantCapture::submit and CameraCapture::observe issued CopyResource followed by an event without checking the current predicate. D3D11 predication can skip the copy while the event completes. Refuse any bound predicate before submitting the copy or consuming a camera sample, retaining the armed state and original predicate. No new query object, GPU command, wait or flush. One GetPredication per otherwise eligible capture. |

WARP regressions bind a real occlusion predicate with both comparison values, verify refusal, preserved predicate and value, no sample consumption, then unpredicated capture and existing byte equality checks. Public CI pending. No claim about actual skipped-copy contents, hardware timing or private SDK validation. Reference: https://learn.microsoft.com/en-us/windows/win32/api/d3d11/nf-d3d11-id3d11devicecontext-setpredication .

Synchronization inventory: ConstantCapture, CameraCapture and FrameSurfaceProbe use DONOTFLUSH for event polling and DO_NOT_WAIT for read maps; live staging routes reject unavailable data without reusing earlier frames. GPUProbe uses a bounded eight-slot pool, at most five queries per slot, no waits/flushes and opt-in timing. Native hooks forward original game Map flags unchanged. Private NGX auto-activation has a one-shot explicit Flush and event polling with Sleep(1) and a nominal 250 ms deadline (driver and scheduler overhead not bounded by this deadline); keep the completion check, not proof of exclusive submission or universal teardown quiescence. Dense diagnostic scans can process entire depth/motion textures synchronously on CPU even after nonblocking maps; at 4K two 4-byte surfaces represent 63.28 MiB of payload. No CPU/GPU duration or game FPS measurement. No change to update strategy or SDK lifetime. A04/A15, deferred query coverage, security/distribution remain open; no promotion.

## Pass 18 — distribution security and diagnostic installer hardening

Baseline `ade2e7cff3ad703e6216bab7027cad58e7331909`; CI678 4/5 at inspection, native Windows still running. CI677 last fully green.

| ID | Severity | Evidence and change |
|---|---|---|
| A26 | Medium (local diagnostic installation integrity) | diagnostic_session.py previously followed ordinary file checks with unbounded read_bytes, repeated unbounded DLL reads during installation, accepted malformed metadata shapes or duplicate keys, and could interrupt rollback when an already copied file disappeared. Use bounded regular-file reads with lstat/fstat identity and size/mtime checks, refuse hardlinks and Windows reparse-point files, parse manifest/receipt strictly with 4096-byte cap and duplicate-key rejection, and continue rollback conservatively on missing/changed files. No change to the three-name allowlist or exclusive-create policy. |

Tests cover malformed/oversized manifests and receipts, duplicate keys, boolean schema, hardlink refusal and preservation, and disappearing-file rollback. Public CI pending. Security model: trusted local kit/receipt, caller-exclusive directories; SHA256 checks consistency, not publisher authenticity. These checks do not guarantee atomicity against concurrent directory replacement or unlink races, validate ancestor reparse points, or defend against a malicious manifest paired with altered DLLs. Do not run untrusted diagnostic kits. No SDK or activation changes.

Initial distribution inventory: workflow main push/manual only, contents read, checkout credentials not persisted, Actions pinned to full commits; archived MTASC/Ruffle bytes SHA256 pinned. Apt dependencies and hosted images are not fully reproducible/pinned. RuntimeLibrary verifies pinned DLL bytes with retained read handle, absolute path and restricted LoadLibraryEx flags; bootstrap loads system D3D11; neither proves transitive dependency authenticity or all preloaded module identities. Private staging requires explicit local-use attestation, exact pinned names and bytes, no distribution authorization. Diagnostic kit uses explicit public file allowlist; manifest currently hashes only three DLLs, not all scripts; no signature or independent provenance claim. Further audit of dependency closure, artifact contents and release signing remains open. No real game or private SDK validation, no promotion.

## Pass 19 — CPU storage and pixel identity lookup

Baseline `8e31b49c6d469eb7a29284b6bc8b2e027e50e10b`; CI679 5/5. Owner explicitly prioritizes runtime stability/performance and temporal rendering, not distribution. Further packaging/security-only work deferred.

| ID | Type | Evidence and change |
|---|---|---|
| A27 | CPU metadata storage / lookup optimization | Native pixel identity table embedded 4096 full PixelIdentity rows (including usage observations), with a 4096-slot linear-probe table at up to 100% load. Reuse PagedShaderRows with 64-row pages and 8192 uint16 index entries at maximum 50% load. Allocate only on shader creation; draw lookups and usage updates do not allocate. Retain first immutable metadata and COM identity, keep 4096 accepted-row cap and existing mutex/owner contract. Unknown on capacity/allocation failure, no promotion. Reset releases pages, index and references on quiescent teardown. |

Payload memory before: 4096*sizeof(PixelIdentity). After: ceil(N/64)*64*sizeof(PixelIdentity) + 16384 bytes for the index when allocated, plus small fixed page directory. At 64 registered rows, payload capacity is 1/64 of original plus index; at full occupancy the index adds 16 KiB. No real RSS, heap fragmentation or FPS measurements. Active-row API keeps capacity/return convention, but enumeration order changes from hash slots to dense creation order (documented; no persistent index identity); report only visits a snapshot of populated row count, not 4096 slots. Tests extend generic page storage for mutable non-key payload, duplicate preservation, dense enumeration and reset; WARP active PS inventory checks dense index, unused/out-of-bounds refusal and existing draw counters. Public CI pending. No private SDK/game test, activation changes or deferred-query/raster-proof resolution.

## Pass 20 — COM ownership and terminal diagnostic staging

Baseline `2eb36a1953a013e048eaeab6009bf2f6d0ef71f1`; CI680 4/5 at inspection, native Windows still running. CI679 5/5.

| ID | Type | Evidence and change |
|---|---|---|
| A28 | Resource lifetime / bounded diagnostic capture | FrameSurfaceProbe one-shot diagnostic depth budget is eight attempts, but armed dense staging remained allocated after final rejection/expiry with no possible retry. Retire the exhausted capture after route cleanup: terminal unavailable state, release dense/sparse depth and motion staging, event and matrix/geometry staging; keep independently armed split color/luminance resources. Never retire pending/successful capture or live per-Present retry route. |

Logical dense allocation cap is 64 MiB (two four-byte surfaces, up to 8,388,608 pixels); 3840x2160 pair is 63.28 MiB. Releasing references does not guarantee immediate driver residency reclamation, especially for queued copies. Tests exercise seven failures then valid eighth route, eight rejected depth attempts in legacy and split diagnostics, retained independent split color eligibility, and final accepted depth whose incomplete route expires at boundary. Public CI pending. No SDK lifetime or functional route activation changes.

Ownership inventory: D3DFrameExecutor input storage is replaced transactionally and release is owner/quiescence/pending guarded; NativeDlaaSession removes callbacks before freeing binding, explicitly quarantines on missing detach; NgxFrameSession retains failed teardown state rather than releasing SDK-dependent storage prematurely; CameraCapture frees completed/failed per-sample staging, releases retained links at boundaries; PassTrace releases occupied identity references at boundaries; upload mirrors have bounded retained identities. Intentional quarantine is not a normal-path leak and must not be removed without stronger lifetime guarantees. No live-object debug-layer report, hardware VRAM/RSS or game measurements. Distribution-only work remains deferred.

## Pass 21 — local D3D11 state-query consolidation

Baseline `06cd459630bc5d398c3686b03f010c26681544de`; CI681 4/5 at inspection, native Windows still running. CI680 5/5.

| ID | Type | Evidence and change |
|---|---|---|
| A29 | CPU driver-call reduction | observeActivePixel, observeConsumer, observePixelPrepass and D3DFrameExecutor::publishHandoff used separate count/data RSGetViewports calls. Read the complete 16-slot bounded set once and require exactly one actual viewport. Active pixel inventory reads PS SRV slots 0..7 in one call instead of eight; preserve per-view classification and release every returned COM reference. Reuse the immutable RTV descriptor already fetched in the accepted diagnostic observation. No cross-draw state caching, no shader/viewport/route relaxation. |

Per eligible path: viewport reads 2->1, inventory SRV reads 8->1, repeated output RTV descriptor 2->1. These are call counts, not measured timing; a complete viewport array replaces the single-element data query. WARP helper tests cover null context, zero, one, two and maximum viewport count and output preservation on refusal. Existing inventory/handoff regressions remain. No change to discovery's separate existing candidate selection, GPU work, synchronization or SDK state isolation. Public CI pending. Broader PS/VS and OM snapshot sharing requires proof that intervening callbacks do not mutate bindings. No real game or private SDK performance measurement; distribution deferred.

## Pass 22 — registry mutex critical-section reduction

Baseline `011a2f8f88d70c63ad04aaf4523f29625be2014c`; CI682 5/5.

| ID | Type | Evidence and change |
|---|---|---|
| A30 | CPU contention / lock scope | observeActivePixel held the global shader registry mutex across geometry observation, D3D viewport/RTV/SRV getters, resource classification and COM releases. Keep mutex only for paged identity lookup, then update owner-only usage and inspect current D3D state outside it. Published rows are stable, append-only and not erased until exclusive quiescent cleanup; creation threads read immutable keys and fill new rows only. Move pixel coverage-only reflection before the global mutex, retaining the same input predicates. |

WARP regression concurrently creates a second synthetic shader on a device worker while selected owner submits 128 draws of the original shader; requires exact active pixel draw counts, no unknown draws, and refusal of nonowner inventory reads. Driver may deduplicate repeated shader creation; this is a concurrency regression, not a measured stress bound or race detector. No mutex removal from shared registries, no new cache, no change to temporal proofs. Existing lifecycle requires no concurrent D3D work during cleanup; do not relax this precondition. Remaining: PassTrace layout reflection and export under global mutex, vertex registry reflection, upload mirror per-call lock acquisition, adoption lock around hook/device operations. Camera upload mirror preserves invalidation on foreign writes; no try-lock/drop of required evidence. No lock wait measurements or real game/SDK validation. Public CI pending.

## Pass 23 — native upload hook routing

Baseline `d4897735071d7173812b0aa9db4d87b267febf75`; CI683 5/5.

| ID | Type | Evidence and change |
|---|---|---|
| A31 | Hot-path lock/scan reduction | Map, Unmap, resource invalidation and UpdateSubresource publication formerly called all three sized upload mirrors (80+20+20 slots). Route using immutable resource dimension and ByteWidth only. Textures/unknown sizes visit none; matching size visits exactly one mirror. Preserve failed/foreign/partial-write invalidation, Map/Unmap publication ordering, owner checks, scene-writer ledger, camera diagnostic comparison and all-mirror invalidation on opaque command lists and boundaries. Reuse immutable size across original Unmap, recheck ownership on both sides. |

Per mirrored operation: three mutex acquisitions and up to 120 slot comparisons become zero or one mutex and up to 80/20 slots; Unmap 6->0/2. Adds GetType and, for buffers, GetDesc; first-upload discovery may query descriptor separately. No claim of measured net CPU or FPS gain. WARP tests exercise null/texture/unrelated size, all three sizes, isolated invalidation, foreign update, failed map and actual mapped-byte publication before/after Unmap. No cross-draw binding cache, no owner check bypass, no SDK activation change. Broader Draw fast paths deferred because preselection discovery and ordinals are needed even with observation disabled. Public CI pending; distribution deferred.

## Pass 24 — same-frame temporal matrix reuse

Baseline `73805d50190d8372c0fc7fd934d78c14681ff923`; CI684 5/5.

| ID | Type | Evidence and change |
|---|---|---|
| A32 | Temporal CPU work reduction | assembleDuniaFrameConstants -> convertDuniaTemporal -> cameraMatrices already derives and verifies clipToPrevClip against the native witness. Split incoming motion reconstruction repeated the same cameraMatrices computation. A private implementation takes the exact assembled matrix for the synchronous same-frame path; public reconstruction still computes independently. Keep per-component finite/native witness comparisons, projection jitter validation, descriptor/identity/ownership checks, shader arithmetic and original input isolation. No cross-frame cache. |

One cameraMatrices invocation removed per successful split incoming-motion preparation: three wide matrix inversions and four wide matrix multiplications (including inverse residual), plus widen/narrow operations. Other convention/history calculations remain. WARP regression compares full RG16_FLOAT surface bytes against independent public reconstruction on both copy and direct scene fixtures, including zero sentinel camera branch and object vectors. No new public bypass. Native binding still deliberately copies color (allowDirectScene=false); do not infer native scene lifetime safety from mocked synchronous SDK calls. Early depth/motion snapshots preserve pre-overwrite identities/data and are retained. No GPU dispatch/copy reduction claimed, no measured CPU time/FPS, no real game/private SDK validation. CI pending. Distribution deferred.

## Pass 25 — failed geometry interval and publication evidence

Baseline `6bd8e438b4cd5f0061a5f4a260b1d4d365b9e055`; CI685 5/5, including full-surface motion equivalence.

| ID | Type | Evidence and change |
|---|---|---|
| A33 | Temporal fallback / provenance | A known invalid geometry seal could leave the live acquisition pending until Present because nativeDlaaDraw returned at the geometry gate, and the non-four-vertex branch ran before that gate. At the next selected direct Draw, retire an in-flight acquisition if geometry readiness/fault/seal or existing functional coverage checks fail. A competing depth pair discovered at compose rejects and retires the acquisition immediately. Cancel once, prohibit reacquisition until real boundary, preserve native compose/blit observation for requalification. Count present_join only on retainHistory (exact final geometry/depth proof plus selected Present), not merely a joined publication. |

WARP extends live-route fixtures for valid checks, duplicate refusal, no compose or same-interval reacquisition, and next-boundary recovery. Python source wiring checks cancellation order and strict join counter. Existing campaign validator already requires zero history discards; stricter counter does not retroactively certify old reports. No new shader admissions, no change to the eight-frame or 600+600 gates. No additional GPU copy, wait or replay. This is cancellation of pending inputs, NOT rollback of already submitted shifted geometry (A04 remains open). Active asynchronous query exclusion (A15), deferred commands, complete raster coverage and original water matrices still require proof. No new corpus or game measurements in this pass; private SDK/game validation unavailable here. Public CI pending. Distribution deferred.

## Pass 25.2 — observed asynchronous query exclusion (A15 partial)

Baseline `1ae63250e0a17e81c95c223eadf98372b21f7c6d`; CI686 5/5. Add A34: private native-upload mode observes selected immediate-context Begin/End (base slots 27/28) before/after forwarding respectively. Track up to 64 retained canonical identities, allow unmatched EVENT/TIMESTAMP End (end-only), latch unknown on other unmatched End, duplicate Begin, invalid identity or capacity exhaustion. No reset at Present or route transitions. Atomic read on eligible private paths, mutex only on query observations. Suppress extra live capture/compose, private SR replacement and full native-mode FPS overlay while observed queries are active or tracking unknown; cancel pending acquisition before further direct Draw inspection. Original native calls and native publication discovery continue. Keep projection/viewport geometry policy unchanged; A04 remains open. No new GPU commands, waits, GetData or Flush. Hook rollback/factory capacity updated. WARP exercises actual paired overlapping statistics/occlusion and end-only event/timestamp; synthetic duplicate/unmatched/overflow; Python checks wiring (not live hook integration). Limitations: only selected immediate context and native-upload mode, not presentation-only or other diagnostic paths. No proof of queries begun before installation, deferred/opaque execution, concurrent submissions or SDK-internal work. Existing opaque command-list interval poisoning retained. Do not close A15 or certify global query exclusion. Private SDK/game untested, CI pending. No measured overhead. Distribution deferred.

## Pass 25.3 — sticky selected raster refusal (A04 partial)

Baseline `486be47a9a2b65d87401190832c4feb88e2ec98d`; CI687 3/5 at inspection, both Windows jobs pending. A35 closes an inconsistency between A34 query exclusion and jitter admission: observed active/unknown queries could block extra temporal GPU work while selected geometry still received a shift. On private native-upload projection and viewport paths, after existing proven nonwriter/overlay exemptions and before any geometry callback, require the observed query boundary to be clear. Hard-reject the logical interval if not, cancel pending acquisition, forward original draw normally; subsequent clear query state cannot reauthorize jitter or seal before the real boundary. Apply the same check to functional native preflight and jitter-only geometry; explicit unjittered evaluation and noninjecting coverage-only projection census retain their existing behavior. WARP real occlusion query drives the shared frame predicate before first admission and after a successful seal for both projection and viewport, checks sticky refusal and warmup reset; Python checks hook ordering. No new GPU work or wait; no actual hook integration proof or FC4 test. A04 remains open: earlier submitted shifted draws cannot be undone; no full-frame pre-admission/replay or complete geometry proof. A15 also remains partial (pre-installation and deferred queries). No private SDK build or feature promotion; CI pending.

## Pass 25.4 — prevalidated raster admission (A04 partial)

Baseline `c52515e0f653d0ea51a9d0101d7f28ae821775fd`; CI688 4/5 at inspection, native Windows pending. A36: both combined geometry paths previously checked canAttempt/canLate before the adapter and repeated admission identity resolution after the callback had potentially issued the original draw. Prepare a stack-local noncopyable retained canonical depth identity immediately before preflight/actual callback, require compatible begun/sealed/late state, no prior miss or mismatched depth, and available coverage count. Commit exactly once on successful preflight or consistent actual submission, recheck interval/state/count, and only then count jitter_ok. Failed or inconsistent issued draws still cannot be repeated. Keep existing early policy checks, native camera witness, exemptions and observation-only census. No extra GPU command or wait; replace post-callback identity resolution with pre-callback resolution, not a claim of net CPU gain. WARP exercises rejected prior miss, abandoned ticket, successful paired early commits and late commit, double commit, intervening rejection and old interval; source tests verify ordering. Tickets are synchronous stack-local only, not replayable frame transactions. No proof of arbitrary callback state mutation or full-frame rollback; A04/A15 remain partial. Private SDK/game validation unavailable, CI pending. No activation or distribution change.

## Pass 25.5 — scoped jitter substitution reentrancy (A37)

Baseline `33c561a5e7387cd5736af2c812c4004dd8a5eb2d`; CI689 4/5 at inspection, native Windows pending. The projection adapter restored the vertex/geometry/domain b0 from mutable source_ after the synchronous callback; a reentrant invalidate could clear it, and a reentrant prepare/upload could replace the cache. Restore from the locally retained vb and original range; guard the synchronous substitution against nested draw, prepare, drawFromUpload and invalidate (no-op while submitting). Owner check precedes upload diagnostic mutation. Viewport helper also rejects nested invocation on the same thread, including zero-offset submissions. No additional D3D getters, GPU commands or waits on ordinary draws. Tests intentionally violate the draw-only callback contract, verify nested refusals, retained binding, outer single draw and subsequent reuse, including zero-offset viewport restoration. Existing callback contract remains required: cannot detect arbitrary external D3D mutation, count unhooked submissions, or undo a draw. Guard is not a general concurrent access mechanism. A04/A15 remain partial, no feature promotion; private SDK and actual game untested. CI pending.

## Pass 25.6 — structural color-writer stage requirements (A38)

Baseline `530cb20e57a23b945efdb835bf7ec30f07fd43c6`; CI690 5/5. Secondary/no-main-depth draws already contribute last-writer records through recordSceneDraw, and opaque API/UAV writes invalidate provenance. Found a narrow structural false positive: sceneWriterRasterState accepted fullscreen-shaped topology/viewport/overwrite state even with no bound VS or PS or with SO targets. Require both raster shaders and no stream-output bindings (release every returned reference). Existing caller still requires exact typed HDR output, writer digest, no DSV/UAV, slot and extent conditions. WARP fixture now binds actual compiled VS/PS, rejects both missing stages, each separately absent stage and bound stream output, then rechecks existing scissor/viewport/topology behavior after unbinding. No change to shader allowlists, secondary geometry admission or SDK activation. Adds three state queries on the structural candidate path (not every draw), no GPU submission/wait; no performance measurement. Structural last-writer evidence is not full raster coverage, shader discard/vertex-position proof, upstream color dependency proof or transparent/particle/water motion proof. A04/A15 remain open. No real game or private SDK execution; CI pending.

## Pass 26.1 — correct A38 regression before functional qualification

Baseline `362fc6874a875d238bcbe803830d8b160cbd8329`; CI691 run 48052267815 completed 4/5. Native Windows compiled, 56/57 CTest passed; native_warp_fc5_reuse failed at line 476 (sceneWriterRasterState with five viewports after ClearState and no shaders), while native_warp_hooks passed. A39 updates the independent FC5-reuse fixture with actual compiled VS/PS, adds negative missing-stage checks and links d3dcompiler for that test. The existing five/two viewport checks remain; no relaxation of A38 and no production source change. CI pending.

### Base campaign DLAA readiness checkpoint (not acceptance)

| Evidence | Status / boundary |
|---|---|
| Public regression baseline | CI690 5/5; CI691 4/5; fix A39 pending. |
| Standalone RTX DLAA | Historical audit/rtx-hardware-validation.json: dlaa_k, 16 evaluations, 14 publications, 2 native fallbacks, finite RGB, 1080p and 720p, resize/shutdown. Synthetic host only; CI228 artifact hashes not independently compared. |
| Actual game projection | docs/private-ngx-validation-gates.md CI560 owner trial: 3720 Presents, 20864 preflight successes, 2501 seal refusals, zero seals/jitter/evaluation/compose; no DLC launched. Historical build, not proof of current coverage. |
| Raster coverage, motion, original water matrices | A04 and A15 partial, no complete proof of every contributing pass or pre-install/deferred query isolation; original water pair remains unresolved. |
| Private build | Current private SDK compilation/link and exact artifact/runtime verification not performed in this session. |
| Grouped campaign | Owner requires one comprehensive guided run/return ZIP, after offline gates; existing coverage, jitter-only and publication validators are not visual acceptance. No new user launch requested. |
| Hardware acceptance | Need actual base-game visual/stability evidence (static/moving camera, foliage/water/transparency, motion, UI, resize and fallback) plus measured timings/memory and exact commit/binary provenance. No FPS improvement claimed. |

Do not mark offline audit complete solely because public CI becomes green; open evidence and lifecycle constraints remain. Do not promote native-menu availability, DLC, DLSS SR or release. Distribution security work deferred per owner. Next: check all CI692 jobs, then audit remaining evidence gates and archived exact corpus before grouping a private build/test plan.

## Pass 26.2 — qualification progress integrity (A40)

Baseline `8855daa9737aaf45331cbd8f6192c5260d28b3cb`; CI692 5/5. Recovered owner FC4-Corpus-Summary-20261208-080058.json: source 4867dedfb0cff22b0bd8eec13b93da5825ab3fe1, 34663 unique shaders, 29324 pixel, 925 compute, 2427 camera projection candidates, 1799 camera-layout unproven, 28917 unknown, 30716 unknown/unproven, 11.3868% classified candidate (summary definition), 27 hash-dependent, zero native-parity structural candidates. Analyzer-source match, engine archive precedence, runtime pairs and raster admission all explicitly unverified. These static counts are not runtime draw coverage; exact original water matrices are not present in the recovered summary. No full 516061008-byte corpus reprocessing or fresh game data in this pass.

A40: shared strict bounded cumulative progress parser for qualification, not observational summary. Refuse malformed, duplicate, oversize, missing required keys, descending required counters and nonincreasing Present; accept physical ring reordering and legitimate gaps without joining them. Functional publication now requires the latest consecutive successful window(s), not an old streak before subsequent failure. Jitter-only and owner-labelled coverage aggregate verify all retained rows, not just latest totals; coverage preflight retains its historical qualifying-window semantics. Add regressions for late failure/recovery, counter reset, duplicate/truncation and earlier forbidden counters. No native code change, no new admission, no weaker thresholds. Limits: log collection currently filters malformed progress lines before report generation, cannot attest unsampled tail or overwritten ring slots, and no binary authenticity/game visual proof. Private SDK/game unavailable; CI pending. No extra user launch requested.

## Pass 26.3 — raw progress integrity and exact water-pair metadata (A41)

Baseline `768c1ef628972a194de3aee3c894f881b5a0b522`; CI693 5/5. A41: collect_trial_report previously filtered malformed progress records and sorted sample numbers before qualification (including unbounded integer conversion on malformed input). Preserve physical order, all records including blanks/invalid ASCII, and an invalid empty sentinel when the LF terminator is absent. Strip only record padding and optional CR; qualification already sorts after strict bounded parsing in A40. Other diagnostic logs unchanged. Regression covers reordered valid data, CRLF, malformed/blank/non-ASCII records, missing LF, oversized numeric token and observational summary retained independently. No native runtime change. No raw log authenticity, fixed-slot framing or unsampled tail attestation; CI pending.

Targeted owner corpus FC4-Corpus-20261208-080058.json (516061008 bytes, source reported 4867dedfb0cff22b0bd8eec13b93da5825ab3fe1) retrieved by exact digest and line range, not a new full-corpus replay. VS 131e8014d9cadc879a8360604a022d6f3ff441398b16f7c5ce7c4120bf49073c (lines 1342601 onward): 5204 bytes, SM4.0, camera_layout_unproven, dependency_failure=0, generic_camera_rows=false, position_rows=263882790666504 (3,8,44-47), other_rows=280 (3,4,8). Reflected b0 928-byte viewport provider, used camera direction/FOV, distances, position/distance scale and current ViewRotProjectionMatrix at offset704; b1 world matrix, b2 mesh decompression, b3 128-byte water-reflection provider uses WaterLevelAdjustment at offset112, not WaterReflectionTransform at48. VS outputs SV_Position and TEXCOORD0.x. PS 89dc982887cfe6bb1f73fef0e83fcbbc8316cd425065619e2b138c87db881ba0 (lines 9935198 onward): 512 bytes, SM4.0, no_color_output_candidate, empty outputs and buffers, declared TEXCOORD0.x input used. Metadata proves neither runtime bindings nor absence of discard/stencil/depth effects nor original float values. Do not infer a different reflection projection from the provider name. Existing camera witness and exact water pair capture remain required, no new admission or SDK activation. No user launch or private build in this pass; unresolved water matrices and full raster proof remain blockers.

## Pass 26.4 — offline original camera pair discriminator (A42)

Baseline `6712d5a7265e5166f119518aa3978dcc73ea5226`; CI694 4/5 at inspection, native Windows pending. A42 adds audit/camera_pair_audit.py: parse the exact original pair from raw trial trace (not trust duplicated parsed report), retain source/interval/shader identity, decode IEEE754 words, report bit and numeric differences including signed zero, nonfinite and extent failures, combined Z/W equality and least-squares X/Y scale plus homogeneous W shift with coefficient residuals and pure-shift residual. Column-major layout matches deriveDuniaNativeCamera. Degenerate fits unavailable. Pixel conversions are fitted NDC shifts only, not a pixel-error bound, not equivalence or admission. CLI read-only, <=4MiB, output JSON and report SHA256, no raw matrices exported in derived result. Synthetic tests exercise focal scaling vs shift, signs, changed depth, signed zero, invalid pair, nonfinite, wrong extent, degenerate basis. No actual original water pair available in current session. No new shader admission or runtime change.

Private build review: existing private-ngx/build_private_proxy.ps1 requires authorized local SDK, Windows x64 MSVC, Git/CMake/Python, exact eight SDK blob pins in private CMake, pinned MinHook/Streamline, clean source and fresh build directory, private binary hash receipt. Existing audit/private_runtime_preflight.py checks pinned runtime separately. Public adapter CI does not build the private SDK proxy. No access to owner Windows SDK/checkouts; no private compilation or game run. Next validate CI and use actual original pair when available; no new user launch requested here.

## Pass 26.5 — staged base-only private qualification (A43)

Baseline `d8aa8b370b2a6a186bb7c80b491a1636805e7848`; CI695 5/5. Add explicit --base-dlaa-qualification to private runner, no default change and no DLC. One base-only sequence uses existing independent native coverage (600/570 gate), jitter-only (600+600 runtime gate), and projection publication (latest 600 joins) validators. Each stage retains separate process/install/owner consent/rollback; stop on cancellation, bad numeric evidence, abnormal exit, incomplete cleanup, unavailable/crash event check, remaining conflicts, changed source/build, unconfirmed owner visual observation, or any captured/malformed original water pair requiring offline review. Absent water trace is not proof of coverage. Pin source plus three proxy SHA256 and exact NGX runtime SHA256 across stages; actual run validates before install and attaches identity to report. Aggregate one JSON including individual reports, derived water analysis and explicit stop reason, always nondeployable/game_verified=false/activation_allowed=false. Old individual and grouped commands unchanged, except identity attached to actual reports. Tests mock three successful stages and early stops; no actual private build/game execution. No changes to native code, no autonomous launch or gate relaxation. Existing stage-A threshold 95% is a preliminary gate, not 99% scene campaign target or full-frame proof; no automatic promotion, no guarantee of safe rollback of already submitted jitter. No user command requested yet; A04/A15 remain open. CI pending.

## Pass 26.6 — sticky abort after actual functional raster submission (A44)

Baseline `7516081c3463009e11c7a98d4d5bfa132007d5b2`; CI696 5/5. Functional private projection/viewport warmup previously rearmed after eight native intervals even following an actually issued shifted draw whose interval failed to publish. Track actual synchronous trampoline issuance (not just successful jitter_ok), including inconsistent callback result; at real logical Present latch experimentalFailed when any such draw was issued and exact coverage/publication or composition fails. Disarm and block further geometry and private temporal evaluation for that route lifetime, cancel pending inputs via existing checks; report geometry_rejected once on transition if not already rejected, plus debug marker. Pre-injection failures may still requalify after eight native frames. Dedicated jitter-only 600+600 and coverage paths unchanged; resize/device loss existing suspension unchanged. Reset only through existing route lifecycle. No new GPU work, locks or waits. Portable warmup fixture tests both projection/viewport, initial native failure/recovery, successful shifted interval, next native-only failure, sticky failure with later native proof, reset, and missing composition; source checks verify wiring. No rollback of earlier draws, no proof of all scene producers, A04 remains partial, A15 unchanged. CI pending; actual private build/game not executed. No new user launch requested in this pass.

## Pass 26.7 — opaque deferred query proof and A44 source fixture repair (A45)

Baseline `03a427ff8ed1f4d7a6cc80ab45d1ee220f44b78b`; CI697 gate failed two source-string checks, test_explicit_dlaa_and_sr_share_isolated_camera_and_result and test_pending_geometry_refusal_precedes_temporal_work. Both expected old warmup/validity expressions. Update assertions to verify new experimental wrapper, its viewport/projection delegation and sticky validity predicate; retain old joins/history assertions. Other jobs: Linux adapter, AVM1, Windows adapter succeeded; native Windows pending at inspection.

A45: Microsoft ExecuteCommandList documentation (https://learn.microsoft.com/en-us/windows/desktop/api/d3d11/nf-d3d11-id3d11devicecontext-executecommandlist) documents deferred query operations and runtime validation; it does not provide a query inventory for the opaque list. In selected immediate context with native upload observation enabled, excluding internal overlay calls, latch query evidence unknown before forwarding every opaque list, even before route attachment. No reset on Present or paired End; only existing quiescent hook teardown. Existing per-interval geometry/mirror/publication invalidations unchanged. No additional GPU work or waits, one mutex on observed playback, not each draw. WARP fixture records a real valid deferred statistics Begin/End list and executes it; observer remains blocked even after a subsequent valid immediate query pair. Source check verifies guard and ordering. Deliberately conservative: even benign command lists will block experimental native-upload interventions; if FC4 uses them, need separate evidence/classification before reconsidering this policy. Not proof of pre-hook queries, unknown contexts, arbitrary SDK work or concurrent submission safety; A15 partial, A04 partial. No private build or game run; CI pending. No feature promotion.

## Pass 26.8 — observable qualification blockers (A46)

Baseline `364af497cc9e86a546bf5c5c3844cd668e0159f4`; CI698 4/5 at inspection, native Windows pending. A46 preserves distinct sticky query-observation loss bits (invalid Begin 1, duplicate 2, capacity 4, unmatched paired End 8, opaque playback 16) until existing quiescent reset. Sample absolute loss mask and functional raster-abort latch, plus count of blocked query snapshots (not frames), in the existing 3072-byte progress ring. Worst-case label budget remains below record size; no extra GPU ops, allocations, waits or per-draw lock. WARP asserts exact/combined masks and reset. Python strict diagnostic parser rejects missing, malformed, out-of-range or nonmonotone bit evidence; historical reports lack fields and remain unknown. Base staged runner now reports distinct query_proof_lost/shifted_raster_aborted stop reasons, and requires blocker telemetry before proceeding after a successful numeric gate. Coverage-only may deliberately observe opaque playback without mutation; this stop avoids a futile subsequent jitter trial. Existing individual numeric validators unchanged, no new admission. New tests exercise diagnostic parser and early stage stops. Sampled telemetry cannot establish absence of an unsampled tail, pre-hook queries, or full raster coverage; bitmask indicates proof loss, not actual unsafe GPU state. A04/A15 partial. No private compilation/game execution; next verify CI699 and finalize owner handoff, no new launch requested in this pass.

## Pass 26.9 — review of Claude's corpus critique (A47)

Baseline `cb68151fc7c159c3e2f4ea4c99104bc7f52bd352`; CI699 4/5, native WARP 56/57. Capacity observer test expected bit 4 even after ending an untracked 65th query: correct to expect 4 before End, then 4|8 after all Ends. No weakening of loss tracking. Repository tree currently has no tracked blob above 5,000,000 bytes. Ignore FC4-Corpus*.json at all levels; CI gate checks every committed blob and case-insensitive corpus basename, including docs-only pushes (remove paths-ignore). CI is detection after push, not prevention of public upload; no history rewrite. Unit tests cover size boundary, nested corpus names and spaces.

Claude review: 4867ded corpus predates later checkerboard lane/centroid/mixed-motion fixes. Current materialNativeParity already uses per-lane dependency tracking and opcode/line diagnostics; intentionally narrow ftoi/and(1)/ieq proof, bounded separate dither/motion patterns. Add synthetic exact in-place Metal motif regression plus surviving raw integer lane escape negative test. Do not generalize arbitrary integer operations/table indexing: need semantics, actual single-sample raster proof and original DXBC replay. No new admission. Strengthen existing prepareDuniaRasterJitter test to compare all unpatched words bitwise (including signed zero and several shifts), not empirical game capture. Patch indices 176..183,212..213 only. No accessible raw matched jitter-on/off CB capture or 19 complete disassemblies found in this session; do not claim replay. Existing coverage_campaign_audit already reports per owner-labelled scene sealed/observed ratios, weighted census pairs and 99% target, all_pairs_observed=false. Corpus percentages secondary. Installed DLC presence/precedence not proved. Current scan preserves fixed FAT/DAT decoder failure reasons; old report cannot recover actual exception details. Source commit and analyzer SHA256 recorded but analyzer_source_match_verified remains false; actual Windows recompile/re-extract and exact binary provenance required. No fresh corpus statistics, no game launch or private build; CI pending. Prioritize original archive replay, then runtime evidence, not generic permissive taint expansion.


## Pass 27.0 — align offline exact vertex camera evidence (A48)

Baseline `6c99a38b6022baae027541ea1d1197bcce5be0b3`; CI700 completed successfully. The refreshed owner corpus reports water VS 131e8014d9ca as camera_layout_unproven, but CameraCapture::geometryCandidateForShader already recognizes its exact archived digest and row set (3,8,44..47), and the exact two grass variants (8,39,44..47). The previous offline classifier counted only generic rows, not these additional-row exceptions. Extract the unchanged digest/row predicate into camera_capture.hpp and use it in both paths; classify exact VS exceptions separately as hash_dependent_camera_candidate and retain the flag in compact blocker reports. No change in runtime admission, no generic widening, no change to GS/DS, no new motion or raster proof. Existing registry tests plus explicit helper positives/negatives and Python counting regression. CI pending. Original water projection equality and live VS/PS bindings remain unproved; no game execution or private SDK build. New corpus counts require re-extraction; static metadata is not draw coverage.


## Pass 27.1 — parity refusal triage and independent LOD (A49)

Baseline `69bbd8497998dcb0cf8f4d316d1777f8c0ae0e13`; CI701 5/5. Streamed refreshed owner corpus (34,663 exact digests): 1,016 structural parity candidates still unknown, all screenProof (6), including 611 plain and 405 dither. 668 full float4 MRT0..3 and 348 full float4 MRT0..4. These signatures are not motion or chroma semantics; retain separate admission. Add compact summary counters for exact output shape and refusal, with malformed/missing metadata bucket and tests. Exact original d6cf42d4437b disassembly from private blocker report has SM4.1 independent parallax LOD on interpolant-derived UV before the parity sequence; it also has an unresolved if/break loop. Recognize only independent legacy lod in the non-mixed structural diagnostic, static declared float Texture2D/default sampler, scalar temporary destination, no tagged or raw screen coordinates, no loop. Tests cover synthetic independent motif, tainted coordinates, resource declaration/indirection, output and loop rejection. No generic material or runtime admission change, no full original DXBC replay and no claim that d6cf42 now passes. Existing exact SM4.0 material contract remains unchanged. CI pending; no game/private SDK execution.


## Pass 27.2 — independent conditional control flow (A50)

Baseline `134d55a6d1be79de366dda678ed63ec5165730db`; CI702 5/5. Reopened original private blocker disassembly: d6cf42d4437b has a parallax loop with independent if_nz r2.y / mov / break / endif before ftoi SV_Position; conditional break must not terminate the other path. Add one bounded non-mixed conditional region (if_z/if_nz, optional else, endif), only before any parity or noise evidence, with empty temporary tags on entry and no sensitive instruction in either arm. Independent unconditional break within an arm records the existing exact loop-exit evidence but closes only that arm; reject further instructions until endif. No nested branch, branch-local loop/ret/discard/implicit sample/LOD, conditional break opcode inside branch or branch after grid evidence. Preserve loop backedge and exit equality. Add positive and negative synthetic tests, separate branch telemetry in offline JSON and compact summary, no original bytecode or disassembly committed. Structural candidate only; no runtime material admission change, no full original shader replay or actual game/private SDK test. CI pending.


## Pass 27.3 — strict MRT4 chroma selector evidence (A51)

Baseline `9561196da52b94fe45c156550517df2551fa982b`; CI703 5/5. Reopened owner corpus and original Metal disassembly: 668 unknown four-output structural candidates span 76 combinations of shader version, dither and reflected buffer names/sizes (not full binding proof). Metal's exact IEQ writes r0.x, later arithmetic overwrites r0.y, MOVC selects o0.y. Existing broad parity diagnostic clears the equality tag and does not constrain its subsequent use; this is insufficient as a generic chroma admission proof. Add optional strictly offline selector mode retaining tag 22, requiring exactly one equality and exactly one o0.y writer, direct MOVC with predicate selector and independent data operands; reject other uses, other output writes to Y, overwrites that remove the predicate, sensitive loop operations and mixed mode. Preserve default detector and runtime classification. Offline JSON records selector evidence, compact summary counts only full float4 MRT0..3 plus structural proof; tests exercise positive Metal motif and negative escape/overwrite/signature cases. No new admission, no claim of actual YCoCg color semantics, actual texture/CB bindings, dither invariance or full original replay. CI pending; private game/SDK not run.


## Pass 27.4 — joined MRT4 buffer reflection evidence (A52)

Baseline `218cee77a793e0ea9298ae4b02f2af0573100721`; CI704 5/5. Add offline-only reflectNativeChromaBuffers following strict selector proof: exact four full float MRTs, no interfaces/sample-frequency, static single bindings, textures/samplers only besides CBs, known material families and exact sizes from existing audited table (without digest identity), plain b0 or dither b0/b1/b2. Dither requires existing invariant camera b0 proof, used _ViewportSize at 832/16, exact 16-byte CDitheringEffect. Distinguish descriptor/resource/material/camera/dither/missing failures and unavailable older telemetry. Compact summary counts only joined structural+selector+MRT4+buffer proof. Compiled HLSL reflection fixtures and Python regressions; no changed runtime policy or new admitted shaders. Resource identity/alias, actual upload values, reciprocal viewport, selected chroma values and dither behavior are not proven by reflection; no fresh corpus replay, game or SDK. CI pending.


## Pass 27.5 — private plain MRT4 admission (A53)

Baseline `edde6d8305de7aa7f63a1354d70c38bf6fb0461d`; CI705 5/5. Add digest-independent creation-time candidate only for strict chroma selector + existing plain material buffer families + exact SM4.0 input/output contract (position v0 XY, unused clip0, ordinary varyings) and no dither. Only existing screenProof refusals enter this fallback; exact digest and compensated routes retain priority. Registry stores expected material b0 byte size; private draw and synchronous host independently check distinct source/material identities, exact allocation/zero-based range, device and single full viewport. Existing stage linkage, single-sample OM, motion/depth/stencil refusal, upload freshness and private trial gates remain. Append private draw ABI field; rebuild matching DLLs. Offline evidence flag distinct from class, no fresh corpus count. WARP binding fixture positive and negative. No public activation, no dither/MRT5 expansion, no original replay or game/private SDK run. Extra disassembly at creation and mutable state queries only for new candidate draws; no new GPU submission/readback/wait. CI pending; actual semantic/visual and coverage validation still required.


## Pass 28 — live CPU upload bitwise invariance (A54)

Baseline `6b53146784046480f7e86456f981835aa772a202`; A53 CI706 5/5, manual-only artifact export at one-day retention. Prioritize Claude's empirical invariance recommendation over expanding dither/MRT5. Compare all 240 binary32 words (960-byte allocation including 32-byte tail) from the actual fresh CPU mirror against the complete scratch payload before any Map; only 176..183 and 212..213 may differ, only 212..213 in split compensated PS. Reject otherwise; retain original controlled allocation path. New bounded trace records first successful fresh preparation per preflight/submitted mode, exact epoch/interval/ordinal and changed word bitmask (no raw data/addresses), strict report parser refuses malformed or forbidden changes. Tests flip sign bit independently at every index, including padding, and check parser. Not a GPU readback or independent two-run camera observation; no game capture yet, no additional shader admission/activation. CI pending.


## Pass 29 — runtime-weighted refusal prioritization (A55)

Baseline `36b5be99dfdf2f0e7cd1b3211b8bf6617d51cc24`; CI708 5/5. Existing native-only census records stage 5 ordinary observations, stage 7 opaque-count draws, and stage 6 additional successful preflight observations. Do not sum these as unique draws or divide refusal events by census observations: coverage selection and final GS/DS versus upstream VS identities can differ. Add per-scene exact-pair refusal ranking across stages, corpus classifications, selected-depth ordinary/opaque/preflight observations separately, cumulative share including dropped refusal events in denominator, and per-scene missing/overflow/stale snapshot diagnostics. No inferred frame impact, acceptance rate, or activation. Synthetic tests demonstrate double-count avoidance, missing traces, overflow and absent digest handling. No fresh owner game session or corpus replay; CI pending.


## Pass 30 — A56 archive recovery evidence

Baseline `714e82a5ed5b615b6408a4b84cf98ac3e9471637`. Owner summary 20261208-140706: 96/98 complete, patch_chn 1820 resources and seven size exclusions, fcc_main unsupported. No original FAT/DAT headers available here. Add bounded index diagnostics (header fields, size/zero footer, large entry sizes and bounds), opt-in 256/512 MiB corpus-only decoding, exact classic LZO end marker. Unsupported archive variants remain refused; no guessed stride or DLC verification. Tests exercise unsupported subarchives and large entry metadata. Owner must rescan original installation to establish recovery; memory budget is per resource, not total process RAM.


## Pass 31 — A57/A58 strict dither and mixed-motion diagnostic

Five original owner dither disassemblies have the same sequence: normalized/tiled position, Texture2D sample, scalar MAD with cb2[0].xy, round_ne, subtract cb2[0].z, less-than zero, discard_nz. Retain sample taint (including unused channels) and require this exact chain and sole discard sink in strict selector mode. Default diagnostic and existing digest admission unchanged. Combined previous/current motion plus strict chroma evidence now independently reported; incomplete previous-term proof cannot enter strict mode. These are necessary static conditions only; live noise texture/sampler/viewport, previous producer and motion target still require proof. No general dither or MRT5 runtime admission. Synthetic negative tests for escaped noise, inverted discard, wrong buffer and absent discard; actual corpus replay pending.


## Pass 32 — A59 exception review and A60 targeted audit

Keep every exact exception until the same original shader and its runtime evidence pass the generic route. Add machine-readable review of structurally replaceable plain entries, dither/live-binding and mixed-motion/producer prerequisites, and remaining exact identities. No deletion. Cross-layer review: incomplete archive absence cannot attest removal; report comparison now states this explicitly. Fix strict dither fixture's resource declaration and test combined previous/current motion and chroma selector negative cases. Increase bounded offline campaign corpus read ceiling to 1 GiB because the owner corpus is near 512 MiB; high RAM use remains possible. This is a targeted audit of new qualification paths, not proof of full project correctness or completion of all performance optimization. CI pending.


## Pass 33 — A61/A62 bounded grouped qualification harness

Add opt-in owner-run pre-DLAA-only campaign: 12 scene labels, all native coverage-only sessions before any jitter-only session; stop on failure, immutable build identity, clean rollback/crash checks, numeric gates and human observation. A61 requires contiguous 594/600 plus cumulative 99%; A62 existing 600+600 runtime gate plus ordered nonzero CPU patch preflight/submission witnesses. No NGX evaluation/publication or release activation. Existing base qualification behavior unchanged. Synthetic gate tests and guide; real sessions not executed. A61/A62 are prepared, not passed. A60 full-project optimization still requires empirical measurements and broader verification.


## Pass 34 — A60/A61/A62 qualification integrity

Baseline `8557a9c11a257051334b3d40d339edbaf5c88d71`: CI713 5/5. Audit native gate semantics: nativeFrames is resettable until armed; the generic monotonic parser wrongly rejected legitimate pre-arm resets. Permit only that resettable field in jitter-only, constrain streaks and growth to sampled Present deltas, reject impossible phase ordering/total and resets after arming. Coverage deltas must satisfy seals <= observed scene <= Presents even outside qualification windows. New A61 additionally rejects copy joins. Join camera patch sample PID/TID to exact runtime mode/completion marker and preserve framing for patch/camera evidence; existing unreadable evidence is distinguished from absent logs. Regression fixtures cover legitimate reset, impossible growth, post-arm reset, foreign process, torn and oversized logs. No runtime admission or activation changes. Public CI pending; real Windows SDK/game remains unavailable.


## Pass 35 — A60 temporal provenance and publication invalidation

Baseline `d3eae76b2a238b3f740a40114cac5a687542e472`: CI714 5/5. Native camera-motion reconstruction formerly accepted three zero frame identities because equality alone passed; require a positive native frame for incoming motion and its split capture (generic controlled zero-index paths unchanged). NativeDlaaSession cancellation now invalidates pending and provisional published identity together, including failed same-owner capture and failed Present; private SR final color requires current evaluated index, no pending capture, matching publication interval and bounded frame-base arithmetic. Compile-time regression covers stale, reset, pending, mismatched index and overflow; Python guards the callback wiring; WARP adds zero-identity refusal and invalid projective-depth fallback versus valid object-vector preservation. No claim of dense validity from fallback, no new shader admission or live activation. Public CI pending; private SDK and game not executed.


## Pass 36 — A60 texture accounting and callback regression

Baseline `810aeda297332179f0d27c2aa914b38c96642249`: CI715 full-adapter Windows test exposed changed capture cancellation semantics. Keep fail-closed cancellation and update WARP route regression to require old matrix/camera rejection, new interval recovery, and correct detach high-water. Add bounded native texture plan (16/20 bytes per render pixel, 8 per output pixel, optional 5 per output pixel for private post-FX). Assert actual executor logical storage matches its plan before callback installation. Capture adapter local DXGI budget/usage/headroom twice at combined attachment, not on draws; report optional memory trace. Query failure is diagnostic, no new arbitrary budget threshold. SDK initialization may precede these snapshots. No measured residency, performance gain or reduced allocation claimed. Resize hook already suspends on selected-chain ResizeBuffers before forwarding; no SDK teardown or GPU wait in hook. ResizeBuffers1 and cross-thread/real game verification remain to audit. CI pending.


## Pass 37 — A60 DXGI extended resize protection

Baseline `029d8520def17317bf71e836b5870a38a912bf46`: CI716 5/5. Guard both ResizeBuffers and ResizeBuffers1 (where IDXGISwapChain3 is supported), before forwarding; exact canonical COM identity avoids missing an alternate interface of the selected chain. A partial hook setup cannot activate the private route; created hooks remain owned for ordinary cleanup. Permanent suspension, no rearm, no extra GPU wait or SDK teardown. Qualification rejects explicit suspension even after a successful numeric window. WARP guard-policy tests and source-level ordering regressions; actual private hook execution with ResizeBuffers1 still unverified. CI pending. Maintain the new concise progress tracker in docs/pre-dlaa-progress.md at each subsequent pass.


## Pass 38 — qualification-only allocation removal

Baseline `c6035f0286dd6bd2c6fa5b1a6cd3b112bbfe131f` (CI717 pending at start; last complete CI716). Coverage-only and jitter-only previously created the full NGX feature and native session despite the runtime prohibiting evaluation. Explicit private automatic qualification modes now attach the existing combined geometry/discovery route directly with rejection-only capture/compose/word sinks and no private output callback; no NGX start or NativeDlaaSession texture allocation. Retain the two 960-byte jitter scratch buffers, all raster/coverage guards and native publication observations. Matching qualification-only detach uninstalls the route before destroying host. A61/A62 gate requires same PID/TID no-SDK host marker and rejects unexpected callback/SDK start. Source wiring and report regression tests, including previous suspension regression. At native 4K this eliminates 232243200 logical bytes of adapter textures (221.48 MiB) relative to the former path, excluding unknown SDK savings; not measured residency. SDK DLLs/build receipt remain required by the existing launcher; no runtime SDK/game test yet. Functional evaluation routes unchanged. CI pending.


## Pass 39 — A60 copy identity and reusable upload evidence

Baseline `e5d4a166e57fbc9c83afaa3c08700daa5cd78ce5`: CI717 5/5; CI718 four jobs passed, native Windows pending at inspection. Keep early depth/motion copies and existing direct typed-scene route: removing required snapshots would expose overwritten inputs. Reuse distinctResources for canonical source/destination validation in full and split snapshot paths; bounded per-resource QueryInterface instead of cross-product queries, reject internal aliases or unknown identity. No GPU copy removed. Fix evidence lifetime: preparedAudit belongs to the current verified scratch payload; lastPatchAudit is published only after successful preflight/submission, including valid reused generation. Reset prepared proof on invalidation and require matching epoch on reuse. Tests cover reused evidence, rejected changed jitter and subsequent valid reuse, and aliasing internal color through an SRV. No weakened fresh-upload/bound-state checks, no new shader admission. No measured timing, private SDK build or game qualification. CI pending.


## Pass 40 — A60 immutable pixel metadata hot-path lookup

Baseline `7ccd600fd4c3173c38bc168f78549d66ecffb0a0`: CI718 5/5; CI719 3/5 successful, two Windows jobs pending at inspection. Reuse the color-output slot mask from the existing pixel digest lookup under the same registry mutex. The selected material path previously performed three separate locked identity lookups (digest/flags, raster mask, callback mask); now one supplies all immutable values. The three preliminary GS/DS material branches similarly reuse their own bound shader's metadata (two lookups to one). No cache across draws, no registry pointer escapes the lock, unknown/null identities retain unknown mask, all actual resource/raster checks and adapter rechecks retained. Source-wiring regression verifies default and lock scope and all four paths; existing WARP material tests remain. These are bounded reductions in registry lookups, not measured CPU or FPS gains. No GPU copy removed, no new admission/activation. CI pending; real corpus, authorized private build and A61/A62 remain pending.


## Pass 41 — bounded CPU callback timing

Baseline `2a2cef3be360a53711aac79d7c23dec23f8bb6be`: CI719 5/5; CI720 three jobs green at inspection. Add owner-only QPC sample every 128 projection callbacks per phase in A61/A62, no GPU queries or per-draw I/O. Separate preflight and submission attempts; issued submissions include the synchronous original Draw CPU call, not GPU execution. Count valid/invalid/rejected samples, elapsed ticks and peak. At first eight 600-Present milestones emit paired cumulative snapshots; optional strict parser checks identity, cadence, counters and consistency. Missing timing never qualifies or disqualifies a scene. Portable arithmetic and report regression tests. Existing evaluation GPU timing remains separate; no new SDK execution or performance claims. Profiling is limited to adapter callbacks, not whole hook or total frame cost. Actual game measurements and private build remain unavailable. CI pending.


## Pass 42 — A60 Windows non-regression and timing report consistency

Baseline `7e10cf6ed9c48a1371790ecd723dbc9174b9f251`: CI720 5/5; CI721 failed both Windows compilations (MSVC C2589/C2059 at callback_timing.hpp due to the Windows function-like max macro). Parenthesize numeric_limits::max and compile the portable regression with a simulated max macro, rather than changing project-wide Windows header policy. Harden cumulative timing parser: new rejected observations cannot exceed newly valid samples; new elapsed ticks must fit the added sample count and peak; a new peak must be witnessed by a newly measured interval. Optional diagnostics only, never qualification evidence. Reviewed direct qualification attach/detach and runtime mode checks at source level; private SDK compilation and actual game remain untested. No change to shader admission, raster mutation, GPU queries, or DLSS activation. CI pending.


## Pass 43 — reproducible corpus collection and identity checks

Baseline `6c0ae1fbdc34bc46a4619e8781e8be110167791c`, CI722 three jobs green at inspection. Add clean tracked-source check, bounded streaming analyzer hash before and after scanning, analyzer self-test, and final identity check before output. No claim of build attestation or protection against transient changes. Owner PowerShell wrapper builds only the offline analyzer from the clean checkout and pinned local MinHook, writes outside game/repo, retains partial report on incomplete scan and supports old corpus/blocker comparison. No SDK start, game modification or launch; wrapper not run on Windows here. Unit tests cover source and executable changes. No fresh corpus, archive recovery or runtime coverage measured. CI pending.


## Pass 44 — resumable A61/A62 qualification, not failed-scene bypass

Baseline `48e3db699410d5bf39547b2d9460fe76b90f7cbc`: CI722 5/5, CI723 3/5 green at inspection. Explicit pause only between fully numeric-passed, visually confirmed, rolled-back scenes. Schema 2 grouped report records requested scene and local session identity. Resume requires same source, private build DLL/runtime hashes, same local installation-path binding, owner confirmation of unchanged game data/settings/driver/test conditions, original verified game executable hashes and no conflicting DLLs. Re-read each original local session JSON, compare to saved row, recalculate numeric gate, enforce contiguous ordered prefix and unique session IDs. No resume from failed, cancelled, anomalous or old-schema reports; source updates invalidate old campaign. Tests cover identity changes, reordered/missing/changed evidence and numeric rejection. This is local consistency checking, not cryptographic attestation of owner observations or hardware/asset identity. No new runtime changes, shader admission, SDK execution or game test. CI pending.


## Pass 45 — strict qualification marker evidence

Baseline `81881f0dcc7711a941bc13c671ceb374fcc05cb5`: CI723 5/5, CI724 three jobs green at inspection. Preserve complete framing of runtime and host marker files, reject torn/blank/non-ASCII marker records, malformed process identities and contradictory evaluation/compose logs even when unreadable. Coverage-only also rejects explicit modified-submission markers. Retain earlier numeric, process identity, rollback and owner-observation gates; no runtime or shader admission changes. Tests cover torn marker collection and contradictory logs. Remaining empirical blockers are actual FAT/DAT corpus, authorized Windows private SDK build and real scene coverage/jitter results. CI pending. No game or SDK execution here.


## Pass 46 — standalone owner corpus build

Baseline `5057039bae834da0fc4c9763791d1fce1feb456a`: CI724 5/5, CI725 three jobs green at inspection. Add explicit FC4_CORPUS_ONLY CMake path sharing the existing analyzer target and link libraries, Windows MSVC x64 only, early return before runtime/MinHook targets. Owner wrapper no longer requires MinHook checkout, rejects bin instead of game root, and retains all identity/scan checks. Dedicated Windows CI configures and builds this isolated target before fetching MinHook, executes the analyzer self-test and parses the PowerShell wrapper. No runtime code or shader admission changed. Private SDK not needed for this read-only corpus collection. CI pending; owner must execute scan to obtain archive/candidate evidence. No game modification or test here.


## Pass 47 — owner corpus evidence and targeted next blockers

CI730 4/5 successful at inspection, not fully validated; CI729 5/5.

Owner compact summary received and fully inspected (44,213 bytes, SHA-256 6b53f2b054defc736e4c83e819c5f02e02b9d3ff394d9ce2e7a3e05909b71e0b); source 7af78e7651fd78b748e59e925db8c6f1ef980e66, analyzer SHA-256 41e87a57d98b6dc8f252454118318e3def1d03cded43cbe4dc0a59795a82c74e, self-test and boundary checks true, analyzer-source attestation false. 893,242 resources scanned, 98 archives / 2 incomplete. All 34,663 observed unique shaders are in fully scanned shadersobj.fat. 23,286 classified (67.1783%), 11,377 unproven; prior 23,283, +3 hash-dependent vertex camera candidates (water/grass exact identities; aggregate category comparison, no full-corpus per-digest comparison). PS class distribution unchanged: 19,643 invariant, 9,422 unknown, 232 no-color, 18 exact material, 9 exact motion. Structural parity 1,140/7,236 attempts vs prior 1,034 (+106); 1,122 still unclassified (721 MRT4, 401 MRT5), all refusal 6. Strict MRT4 chroma 608, buffer proof 121 (469 material, 18 missing). Mixed motion isolated-current/previous UV/strict chroma/constant ZW all zero; first failures mad 422, lod 112. Exact digest review 13 plain replacement candidates, 5 dither live-binding required, 12 exact still required/unmeasured (3 VS +9 PS motion); none removed. These categories are overlapping diagnostics, not admissions or live coverage.

Archive evidence: patch_chn.fat flat v9, 1,820/1,827 resources; 7 refusals share a broad size/bounds label. Only one entry is reported larger than 128 MiB, raw 412,304,188 bytes in DAT, above current 256 MiB limit. Reader also labels zero length and invalid decoded length as oversized, and diagnostic computes decoded size differently for raw entries; cannot attribute all seven to large size or claim 512 MiB will recover all. fcc_main.fat FAT2 v9, 55 subarchives, 128,219 subentries, header declares 118,852 entries; 4,941,672-byte FAT, 9,875,839,728-byte DAT, flat layout unsupported. Do not guess nested layout. Installed DLC, precedence, runtime pairs, raster admission and activation all unverified. No full rescan; if archive work is required, target only the remaining archives with a verified layout and distinct entry reasons. For further per-shader analysis use existing full local JSON (not yet supplied), not another scan. Next autonomous task STATUS-02 base-first qualification design, then target actual runtime-weighted blockers/remaining A60 risks. No new shader admission, private SDK/game test or measured performance.


## Pass 48 — base-first numeric qualification scope (STATUS-02)

CI731 4/5 successful at inspection, pending; CI730 5/5. Scope correction: fourteen numeric sessions (seven base 3D scenes x coverage/jitter), no DLC. Explicitly defer base_menus_map/base_cinematics visual/stability checks to A63, never mark them passed. Schema 3 binds exact numeric and deferred scene sets; old global checkpoints refused, same-build/installation/report/strict-gate checks unchanged. Historical twelve-label census and older 95% runner preserved as diagnostic-only. 594/600, cumulative 99%, 600+600 and all safety gates unchanged. Tests cover scope, wrong schema, DLC injection, deferred visual claims and ordering. No runtime changes or owner launch; A63 same-build nonredundant publication handoff and visual/stability criteria still need implementation. A60 risks remain open. No global rescan. CI pending.


## Pass 49 — same-build A63 handoff from completed base qualification

CI732 5/5 successful at inspection (complete); CI731 5/5. Explicit --base-functional-from mode uses the same clean source, exact proxy/NGX hashes, installation path and owner-confirmed unchanged conditions. Re-read all 14 original ordered A61/A62 reports and recalculate existing gates, reject incomplete, paused, old schema, altered/duplicate rows. No automatic launch or repeated numeric stages. Separate explicit owner audit-readiness confirmation (not proof of audit closure), private projection launch only, require clean exit/rollback, crash check, no observed query-loss/raster abort, no camera mismatch, strict same-owner geometry/compose/Present markers plus successful host NGX start and latest 600 joined Presents. Explicit human checklist of all base 3D scene types, menus/map/HUD, actual cinematic, artifacts and display/exit. Owner observations do not attest GPU/model quality or per-scene functional publication. Resize remains a fail-closed refusal; independent resize/fallback/stability acceptance and A60 risks still open. Report remains game_verified/deployable/activation_allowed false; no DLC. Historical diagnostic modes retained, not substitute for strict handoff. No new runtime code, scan, SDK compilation or game launch. Regression fixtures added; CI pending.


## Pass 50 — final observed query isolation at Present (A04/A15 partial)

CI733 4/5 successful at inspection, pending; CI732 5/5. Found final interval acceptance checked selected depth/coverage/rejection but not nativeQueries.clear() after composition. Snapshot observed query state on render owner immediately before/after original Present; require both for shared nativeGeometryPublicationVerified (functional rearm, jitter-only exact gate, retained DLAA history), coverage seal counting, and private SR history confirmation. No new D3D calls, waits, GPU queries or allocations; two owner-thread atomic reads when native uploads enabled. Preserve original game Present and query calls; no rollback of already-issued raster/compose, no proof of pre-hook or transient/deferred query state. Existing sticky opaque-list and active-query checks remain unchanged. Native portable truth table expanded from 8 to 32 combinations and issued-raster abort regression for each unsafe boundary; Python source wiring updated. No new shader admission, no real game/SDK or performance proof. A04/A15 remain partial. Next verify CI, examine actual MRT5 proof blockers from available corpus, not repeat scans.


## Pass 51 — independent LOD in offline mixed-motion MRT5 proof (A58 partial)

Baseline `0a70fe66eef4137cb53e4056813b3ae3890ccdeb`. CI733 5/5 verified; CI734 5/5 successful at inspection, all completed. A58 targeted MRT5: 112 first mixed-motion LOD refusals in owner compact summary, 422 MAD; the ordinary independent LOD proof explicitly excluded mixedMotion despite common checks for position, offset and tracked previous clip/current UV. Remove only that mode exclusion; keep declared float Texture2D/default sampler, scalar temporary destination, plain independent coordinates, no control flow or output writes. Previous clip exclusion is established only in the separate previous-register proof; current-only mode is not a previous-producer proof. New portable fixtures exercise independent LOD before/after motion, current-only and combined strict chroma, plus raw position, previous clip, offset, tagged current/previous UV, overwritten proof lane, wrong/dynamic resource, sampler and destination refusals. The modified mixed path is used by offline_shader_corpus.cpp; no shader admission, exact digest removal, GPU work or runtime activation. No actual corpus replay or count improvement claimed: full per-digest JSON is not accessible in this session; no repeat global scan requested. No local checkout (network unavailable); new tests not executed locally. Public CI for new commit pending; A04/A15, private SDK and game remain open. Next discriminate MAD/LOD using original existing per-digest evidence and resolve remaining A60 risks.

Priorité propriétaire 2026-12-09 : corpus actualisé (déjà reçu, pas de rescan global), blocages shaders ciblés, A60 risques résiduels/non-régression, A61/A62 campagne principale, A63 DLAA réel dans Kyrat, DLC pipeline commun, A64 DLSS 4.5 Quality (résolution interne/bandes/performances), autres fonctionnalités (menu natif, FOV, Reflex, HDR, AF16x, modules), release intégrée et installateur réversible. Les critères et dépendances de sécurité restent obligatoires.


## Pass 52 — exact fused MAD current-motion dependency proof (A58 partial)

Baseline `83b3dee91f8497e196faa8dee2744e18eff572f8`. CI734 5/5 verified; CI735 5/5 successful at inspection, all completed. Pass 52 (A58): 422 first mixed-motion MAD refusals in owner compact summary, but no operands in that summary. Project file search found the older 20261208-080058 full corpus, not the current full per-digest report or original assembly. Do not assert the cause or a recovered count. Add only a mathematically defined offline MAD alternative for previous UV minus compensated current pixel times the exact cb0[52].zw reciprocal extent. Require negative tagged current XY (after exact cb0[53] subtraction), positive exact reciprocal, plain previous term, separately proven previous UV in strict mode, exactly one normalization and final motion term, and the existing output/taint rules. MAD versus separate MUL/ADD can differ in rounding and zero sentinel; no numerical equivalence or producer/target proof. Synthetic fixtures cover direct/commuted/temporary form, current-only versus full previous/chroma proof, sign/swizzle/buffer/prior/output/overwrite and duplicate normalization refusals. No general arithmetic relaxation, runtime admission, SHA removal, GPU work, private SDK or game test. Local git DNS failed; new tests added but not executed locally. No global rescan or owner launch. A58 remains partial; next prioritize actual per-digest evidence when available and A04/A15 residual safety/acceptance.


## Pass 53 — observed Begin epoch across final Present (A04/A15 partial)

CI736 (48352106369) 5/5 completed, all jobs inspected; baseline 07fc23fa97aa06a2297945702a5eca6ca473d956. Pass 53 A04/A15: both Present endpoint query checks could miss an entire observed paired Begin/End within origPresent. Add a saturating uint64 Begin epoch to the existing mutex-protected observer (atomic snapshot, no wrap), reset only during existing quiescent teardown; require clear and unchanged epoch after original Present. Retain earlier clear check, native HRESULT, logical boundary selection, all query loss bits and existing publication/warmup/coverage/SR history gates. End-only EVENT/TIMESTAMP without an active interval does not advance the epoch. WARP fixture drives a real occlusion Begin/End, tests endpoint-clear/old-witness refusal, fresh-witness acceptance, issued-raster abort, end-only EVENT, opaque loss and reset; source wiring regression updated. No new hook, COM ownership change, GPU command, query, wait or allocation in production. Two additional atomic reads per observed owner Present and bounded epoch update on Begin, no measured performance. This does not establish an unsafe query actually occurred in FC4, nor detect a transient pair wholly outside the sampled call, pre-install/deferred/internal/foreign-context queries, or concurrent submission; existing serialized contract required. Nonlogical TEST/alternate preservation unchanged. Previously issued shifted draws remain irreversible, A04/A15 partial; A60 not closed. No local tests executed, private SDK/game unavailable. New public CI pending. Next audit selected-chain nonlogical Present/resize fallback and remaining prequalification gates, then authorized base-first qualification; no global rescan or diagnostic launch.


## Pass 54 — nonlogical Present retention requires final query witness (A04/A15 partial)

CI736 5/5 verified; CI737 5/5 successful at inspection, all completed. Baseline 666030cb2d162f50d347a47355e75538b4264ab2. Pass 54 A04/A15: prior pass added observed Begin epoch but same-device alternate Present and selected viewport TEST still ignored the failed query witness; alternate also retained on S_OK despite changed post-call selected-chain/conflict/resize state. Share one retention predicate: exact S_OK, candidate, stable selected chain and post-call safety, both query witnesses. Capture selected identity before original call, preserve original HRESULT and positive prior alternate identity for device-loss handling. Only report alternate_ignored if actually preserved. On refusal use existing conservative interrupted-boundary/expireInputs path (not a successful logical frame); independent-device path unchanged. WARP truth table 16 Boolean combinations x 6 HRESULT values and Python wiring regression. No new GPU calls, waits, hooks, COM retention or allocation; existing serialized owner contract still required. Not evidence FC4 actually invokes these problematic paths. Does not undo issued raster, attest pre-hook/deferred/internal queries or provide resize/recovery game acceptance; A04/A15/A60 remain open. New tests not executed locally, private SDK/game unavailable. New public CI pending. Next audit real qualification harness fallback/resize acceptance and remaining A60 blockers without repeating historical runs or global corpus scan.


## Pass 55 — actual resize return and selected Present recovery witness (A60 partial)

CI737 5/5 verified; CI738 5/5 successful at inspection, all completed. Baseline 796e83f8586ee82097d161cd6f21f46e220a7d14. Pass 55 A60: resize suspension marker alone did not distinguish successful native ResizeBuffers/ResizeBuffers1 from a failed call. Preserve original HRESULT and pre-call permanent suspension; record first actual return in separate bounded trial.ngx-resize.log, then only after exact S_OK on the same selected render owner, observe 60 successful selected ordinary Presents with suspension still latched, active route and no context conflict. A failed selected Present resets the streak; other-chain/TEST calls do not count. Foreign-thread transition records HRESULT but cannot arm the owner witness. No extra GPU commands, new hooks, COM ownership, allocation or wait. Portable witness fixtures, Python strict ordered PID/TID correlation with the original suspension marker, malformed/torn/missing/foreign/failed-return cases and source-order regression added. This is observational evidence only: no proof of actual new extent, image quality, post-resize absence of all extra work, exact pixel fallback, subsequent resize outcomes, final tail, concurrent callbacks or complete teardown. First transition only, not automatic rearm. Existing A61/A62/A63 rejection of suspension unchanged; no new owner launch, no repeat numeric campaigns. Independent fallback acceptance remains open; next define separate same-build acceptance with positive real resize and no post-suspension temporal work, then close remaining offline blockers. Local tests not run; private SDK/game unavailable; new CI pending.


## Pass 56 — resize witness intervention refusal and CI739 index correction (A60 partial)

CI738 verified 5/5; CI739 4/5 successful at inspection, gate failed (test_resume_prompt_consistency: pass55 index heading differed from journal), all jobs completed. Baseline 4a2a2c943fa875e81631859cfcd61d6a8aa3fc24. Correct the exact handoff index heading to match the existing journal; do not relax the consistency test. New resize evidence: observe eight existing temporal intervention entrypoints (depth route, two liveDraw sites, SR replacement, two preflight and two submission callbacks), latch refusal on any observed attempt after permanent resize suspension and emit separate one-shot native_resize_temporal_attempt_after_suspend marker. Diagnostic only, does not change callback semantics. The portable witness cannot rearm after observed activity; owner-only recovery cannot arm from insideDraw/overlayInternal, and a Present already entered before the resize returns is not counted. Reject any present or unreadable resize log in A61/A62/A63 regardless of missing main suspension marker. Strict resize parser refuses activity before or after positive marker, null/malformed logs. Portable and Python regression fixtures added; original native HRESULT, existing suspension and qualification thresholds unchanged. Eight extra latch checks at observed temporal entrypoints and one owner witness read at Present, no measured cost; no new GPU work, waits or hooks. Scope is these observed entry attempts, not all GPU commands or SDK-internal activity, not proof of zero in-flight work or native pixels, actual changed extent, concurrent callbacks, unsampled final tail or clean teardown. A60 remains open; no owner launch or scan. Local tests not executed. Private SDK/game evidence absent. New CI pending; next independent same-build fallback acceptance and remaining offline blockers.


## Pass 57 — independent same-build resize fallback acceptance (A60 partial)

CI740 5/5 successful at inspection, all jobs completed; CI739 documentation regression resolved. Baseline 298ae8b9e394403d25a9d35a4982f46822fedad5. Add explicit --base-resize-from mode after completed base A63. Re-read original complete A61/A62 and A63 local reports, exact source/build/runtime hashes and installation binding, ordered nonduplicate session identities, visual confirmations and numerical gates; refuse incomplete or changed evidence before launch/installation. Require unchanged conditions and one independent base projection functional session, not a repeated numeric campaign or an automatic launch. In this session require actual projection submission, compose and joined Present markers in write order before the unique selected resize suspension, exact S_OK native resize return and 60 selected Presents on same PID/TID, nonzero sampled jitter/compose/join, clean exit, rollback, crash check, no observed query/raster abort or invalid camera evidence, and absence of observed post-suspension temporal attempt. Keep normal A63 no-resize and latest 600 joined Present gate; independent resize gate does not repeat the 600-frame requirement, since A63 is revalidated. Explicit owner confirmations of pre-resize stability, actual extent change once, stable recovered native gameplay/HUD and normal exit; new report never promotes game_verified/deployable/activation_allowed or native pixel equivalence. Python regressions include ordered/correlated recovery, failed HRESULT, activity, missing/contradictory evidence, changed A63 report and no launch on refusal. No runtime changes, new hook, allocation or GPU work. Actual extent, native pixel equivalence, internal/in-flight GPU work, final unsampled tail, hardware stability/performance and teardown remain unverified; owner visual claims not cryptographic evidence. No local tests or game launch. Independent acceptance protocol implemented, actual pass pending. Next verify CI and resolve remaining A60 offline blockers; no global corpus rescan or intermediate owner diagnostic.
