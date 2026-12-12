# Explicit motion normalization for a controlled D3D11 host

The pinned Streamline guide describes normalized motion and mvecScale: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/docs/ProgrammingGuideDLSS.md . Luma FC5 is a design reference for converting encoded motion; no FC5 coefficients are assumed for FC4.

FC4SlCreateNormalizedMotion allocates a caller-owned RG32_FLOAT SRV/UAV texture at the prepared internal resolution. FC4SlNormalizeMotion accepts the actual typed SRV and a caller-owned destination; conversion is a compute dispatch: output = raw RG * scale + bias, independently on each component. The desired output is normalized UV displacement from current to previous location, positive Y down. Source types: RG8/RG16 UNORM/SNORM, RG16_FLOAT, RG32_FLOAT. No implicit swizzle, nonlinear decode, packed sentinel, color transform, MSAA resolve, or camera motion reconstruction.

Only use when independent evidence establishes the affine encoding, dense finite valid values including camera motion, matching frame identity, jitter convention and a safe command boundary. Scale and bias are supplied by the host and are not inferred from DXGI formats. No clamping or per-pixel semantic checks. The shader is cached; output can be reused across frames after prior use is ordered on the same immediate context. Reallocate after size changes. State isolation restores bindings; writes to the destination are not rolled back if the device fails. S_OK means GPU submission, not completion. Failed validation invalidates SDK temporal history in the DLL wrapper; do not consume the destination on failure. Do not normalize again through non-unit mvecScale; the Dunia evidence path must describe the normalized texture, not the original encoded values.

The WARP test checks a synthetic RG8_UNORM source, non-square non-multiple-of-eight dispatch extent, negative scales, bias, readback, alias/size/invalid evidence rejection, cached reuse and state restoration. These are controlled-host tests, not proof of real game encoding. This module is not wired to game hooks. The actual depth convention still needs independent measurement; no depth conversion is enabled.

## Optional full-surface diagnostic (CI164 green)
Existing real v0.53 capture corroborates nine reprojected motion samples,
not dense validity. The focused probe now accepts an opt-in environment
FC4_ENHANCED_DENSE_SURFACE=1 alongside its existing focused camera mode.
At the same matched route boundary copy full typed R32 depth and RG16_FLOAT
motion into private staging (maximum 8,388,608 pixels / 64 MiB logical data).
Read once after the same event, DO_NOT_WAIT, on the owning thread. Report
only pixel counts: depth nonfinite/out-of-range/zero and motion nonfinite/
zero/half-max. No full pixel data exported, no GPU shader or game resource
writes, no per-frame production cost. Allocation or readback failure is
reported separately, preserving the existing nine-pixel diagnostic.
Zero depth/motion and max finite half are observations, not invalid values
by definition. Finiteness does not prove dense correct object motion,
encoding, writer identity, actual raster jitter, or permission to activate.
WARP synthetic fixture injects anomalies outside the sample grid, checks
counts and cap; analyzer validates counts and never upgrades semantic gates.
No new game capture requested until other diagnostic gaps are consolidated.

## Bounded intervening output-binding observations (CI165 green)
The dense opt-in additionally records potential writes to the matched depth,
motion and scene color resources from their acquisition until composition.
Use canonical COM identity on selected direct nonempty Draw RTV0..7 and
Dispatch CS UAV0..7, including larger direct draws and dispatches outside
the ordinary inventory budget. Count per command, not per binding. The
expected motion copy at its validated next ordinal is counted separately.
Limit 10002 observations; record truncation. Reset on rejected route or
segment boundary. No hook additions, production effect or raw full image.
These are potential output bindings only: copy/update/clear/resolve,
indirect/auto draws, deferred lists, OM UAV/DSV/higher CS UAV slots, other
contexts and actual access/coverage are not established. Zero leads is not
proof of last writer. The WARP fixture exercises bound-output detection,
not real shader writes. Analyzer preserves negative activation gates.


## Full native motion pair diagnostic

2026-12-05 — CI317 run 47459248519 completed 4/5 (same native_warp_compute SegFault; geometry retry WARP passed), CI318 run 47459363473 completed 5/5 on 1cb776d, restoring green baseline. CI306 nine incoming pixels all zero. Extend explicit native-temporal diagnostic with full incoming RG16_FLOAT copy before exact matrix draw and corrected RG16_FLOAT copy before validated adjacent copy draw. Reuse exclusive dense staging storage, two four-byte surfaces capped at 8,388,608 pixels/64 MiB logical; allocation/read failure preserves sparse report. Existing eight-attempt route budget bounds provisional copies; one accepted output copy. After existing event, owner-thread DO_NOT_WAIT map, count finite zero/nonzero/nonfinite input and exact finite nonzero equality (signed zero equivalent), unequal or nonfinite corrected, peak half magnitude per axis. No full images or coordinates exported. Parser validates partitions, finite peak and extent; numerical passthrough candidate only, not actual object-motion or SDK proof. WARP injected off-grid cases and Python malformed report tests, old records readable. New CI pending. Transient diagnostic memory and one full CPU scan, not a performance benchmark; no production effect. Next grouped test for nonzero motion, actual geometry offsets, FP16 producer and ownership. No activation.


## Jitter-aware native camera fallback (controlled GPU path)

2026-12-05 — CI359 run 47486360153 completed 5/5 on 0f278b6. Use existing exact motion PS static evidence (zero pair -> camera fallback; nonzero passthrough) and CI306/335-short numerical corroboration. Implement private SDK-input D3D11 camera-motion reconstruction compute: incoming RG16_FLOAT before native fallback, raw projective R32 depth, exact frame and typed resource checks, compare independent unjittered engine matrix against camera-derived clipToPrevClip, remove current raster jitter from pixel-center coordinates before reprojection and subtract the unjittered current UV. Nonzero object vectors copied unchanged to RG32_FLOAT, no global bias, no engine resource writes. Explicit dense/route/object/raster/depth attestation required, invalid camera pixel yields defensive zero (not validation of dense data). State restored, cached shader/CB, caller-owned output. WARP fixture tests nonzero passthrough, FOV change and nonzero jitter across odd extent, rejection and state restoration. This is a controlled GPU component, not yet connected to live incoming/depth acquisition or NGX; additional compute/output cost not measured, consider native PS equivalent only after exact sampler/contract proof. Actual full geometry coverage, D3D11.1 writer coverage, jitter policy, live route composition, private compile and kit remain open. No new user diagnostic. CI pending.

For a raster pixel center p, define u=(p-jitter)/extent. Transform clip=(2*u.x-1,1-2*u.y,depth,1) by the independently corroborated unjittered current-to-previous matrix; output previous UV minus u. Apply this only when both original incoming components are exactly zero. Do not apply a uniform correction to already reconstructed vectors: that would incorrectly alter the nonzero object branch. No default activation.


## Shared viewport motion convention

2026-12-05 — CI445 run 47521134218 5/5 on 95e577f. CI446 launched on 07d6d3f, no wait before independent development. Add explicit object-vector convention to private GPU reconstruction: previous-minus-current UV with unjittered previous varying and current viewport displacement -> add jitter/extent ONLY to original nonzero object branch; detect zero sentinel first, do not reclassify compensated zero. Zero input uses existing unjittered camera reprojection. Require separately attested preservation of zero sentinel and explicit convention; reject unknown convention. No global bias to native motion, no new dispatch/readback, existing default unchanged. WARP fixture tests both signs, exact cancelling FP16 vector, moving object and zero-camera branch on non-square extent. Sentinel collision/quantization and mixed producers remain live blockers; no automatic assertion of game semantics, no hook activation. C28020 open; new CI pending; no user diagnostic.


## Private camera-only input isolation (Pass87)

CI787 (48436381663) on fdf5c33 completed 5/5. CI788 (48436736822) on 66fe73326299ae7a4ecd69fb108a48c4d2020de0 5/5 at inspection, all jobs completed successfully. Concurrent 1fd1f2e preserved: report validation of reverse-Z/unjittered motion flags, explicit vector layout. Owner supplied Luma-Framework; upstream main still 30c4045a47edc1a175646bd8a0e18b89778f91e5 (same prior audit). Reviewed FC5 PrepareInputs, Watch Dogs 2 DecodeMotionVector, Borderlands 2 MotionVectorFill, Batman Arkham Knight UnjitterMVs, core DLSS lifecycle and custom MIT license. FC5 nonlinear encoding, WD2 exclusion markers/sign/depth gather, Borderlands half-max marker/scene-alpha depth, Batman uniform jitter delta are game-specific, not FC4 evidence. Existing FC4 zero-sentinel/object path, unjittered reprojection and negative-W defense cover relevant principles. Original targeted adaptation: camera-only diagnostic validates incoming identity, extent, owner and frame but binds null t1 for unused object data; explicit shader branch reads Incoming only in mixed mode. No strict mixed-vector semantic change, new dispatch/readback, ABI or dependency. Extend real WARP fixture for contaminated input (NaN/Inf), all odd-sized FP16 pixels, missing/stale input rejection, native PS SRV restoration, static camera with two opposite raster offsets within 1e-6 UV. No upstream code copied; no assertion previous binding caused actual game refusal or performance gain. No private SDK/game execution; first publication and mixed object semantics unverified. New CI pending.


## Direct DLAA opt-in hybrid (E15)

The direct-DLAA proxy now has an explicit private `-MotionHybrid` switch (`FC4_DIRECT_MOTION_HYBRID=1`), OFF by default. At the identified engine motion-pass draw, it copies typed PS t1 into a private same-frame R16G16_FLOAT texture before later engine reuse. The existing prepare compute reads that copy: raw exact (0,0), including signed zero, selects the camera reprojection; finite nonzero vectors are preserved and receive `+rasterJitter/renderExtent` only for the statically audited current-viewport-shifted convention; NaN/Inf is zeroed and does not trigger camera fallback. Missing or rejected t1 keeps the previous camera-only path. The compute state scope now preserves both CS SRV slots. The no-jitter trial also passes zero jitter to the camera compute when the raster viewport was not shifted.

The shared HLSL source is `direct-dlaa/motion_hybrid_shader.hpp`; `warp_direct_dlaa_test` exercises object motion, camera translation, signed-zero sentinel, a nonzero vector that cancels to zero after correction, NaN, a one-component-zero object vector, no-correction and camera-only cases on an odd 9x7 extent. This is an opt-in experimental route, not a proven FC4 motion contract. The nine-shader static audit does not prove the actual MRT4 producer set, current live b0 values, dense coverage, exact jitter convention/sign, or per-pixel sentinel meaning. No default activation, main merge, user trial or performance claim. `MotionProbe` remains a separate diagnostic switch.


## E16-MV — producer identity gate and provenance mask

The direct hybrid path now requires the incoming t1 resource's canonical COM identity to match an MRT4 resource observed in the same frame from one of the nine exact SHA-256 producer shaders. The runtime uses the existing 32-bit shader ID only as a fast filter and confirms the full private producer tag; it records at most eight target identities per producer and frame. This is a bounded binding-identity gate, not proof of actual shader writes, per-pixel coverage, or semantic correctness. It fails closed to camera-only when no same-frame match exists.

Optional `-MotionValidity` (requires `-MotionHybrid`) writes an R32_UINT provenance texture that is not passed to NGX: 0 invalid camera/depth, 1 camera-only, 2 native zero-sentinel followed by camera fallback, 3 finite native object vector, 4 invalid/nonfinite/out-of-range native vector. It is OFF by default because it adds a full-resolution write and allocation. WARP verifies the provenance classes, raw sentinel-before-jitter ordering, invalid vectors, >4 UV guard, same-frame identity matching and gate reset. CI998 validates E15 before this E16-MV change; new CI is pending.


## E16-MV-B3 — failure containment and producer-tag caching

The sampled-producer boolean is named `sampleNow` to avoid colliding with the `ProducerSample` record. The producer tag is now cached when the pixel shader binding changes, so the opt-in hybrid does not lock the shader registry for every draw. Allocation of the optional native-motion copy now disables the hybrid and preserves camera-only DLSS on failure; allocation of the optional R32_UINT provenance mask disables only the mask. These are fail-closed fallbacks. CI999 identified the compile collision; CI1000 validates the correction.


## E17-MV — asynchronous validity histogram

When `-MotionValidity` is enabled with `-MotionHybrid`, the proxy now writes the R32_UINT provenance mask only every 120 frames, then runs a 16x16 GPU reduction. It reads back only a compact structured histogram using a staging buffer and `D3D11_MAP_FLAG_DO_NOT_WAIT`; no full mask, pixel coordinates or raw per-pixel values are exported. The four explicit counters are invalid camera/depth, camera-only, native-zero/camera fallback and native object; invalid-native is derived from total pixels. The optional mask is capped at 8,388,608 pixels (4K UHD). Mask/histogram allocation failure disables only the diagnostic and preserves DLSS. WARP verifies odd 19x17 extents, exact 65/65/65/64/64 category counts, asynchronous polling and restoration of CS shader/SRV/UAV state. The mask remains off by default; no game coverage or performance measurement is claimed.


E17-MV-C2: the WARP state-restoration test binds independent sentinel SRV and UAV resources, because D3D11 automatically unbinds overlapping views. The histogram's actual runtime path is unchanged.


E17-MV-C3: the histogram WARP input now uses D3D11_USAGE_DEFAULT, matching the private runtime provenance texture; immutable and dynamic inputs remain intentionally refused by the production histogram.


E17-MV-C4: use `(std::numeric_limits<UINT>::max)()` in the Windows build to avoid the SDK `max` macro expansion. No histogram semantics change.


E17-MV-C5: CI1004 passed 5/5, native Windows CTest 61/61 including the WARP histogram test; full-adapter Windows CTest and Linux adapter build passed. This is automated evidence only. No game run, native producer pixel coverage, jitter contract or FPS impact is verified.


## E18-MV — independent jitter-correction switch

`-MotionJitterCorrection` (environment `FC4_DIRECT_MOTION_JITTER_CORRECTION=1`) is an opt-in submode requiring `-MotionHybrid`. Without it, native nonzero object vectors pass through without the hypothesized `+J/extent` adjustment. With it, the correction is applied only after the raw zero-sentinel test. Both modes are covered by the WARP shader fixture. The default is OFF and the correct sign/scale remains unverified until a controlled in-game A/B.


## E18-MV / MV-D1 — independently gated native object jitter

E18-MV / MV-D1 — CI1006 (run 48983291990) verified 5/5 jobs on b2cd2eb; Windows native CTest 61/61. `-MotionJitterCorrection` / `FC4_DIRECT_MOTION_JITTER_CORRECTION=1` requires `-MotionHybrid`, is OFF by default, and applies +J/extent only after the raw zero-sentinel check. WARP covers corrected and uncorrected shader paths; no live sign/scale/viewport convention proof, no game capture or performance measurement. MotionHybrid and MotionValidity remain opt-in. Current branch includes E16 same-frame exact-shader/MRT4 identity gate, E17 asynchronous provenance histogram and E18 independent jitter correction. Main remains untouched; current branch has no mip-bias toggle (the reported -0.58 Quality / -0.94 Performance implementation remains on main). Next: keep branch camera-only by default; obtain Claude's -SansMipBias support on main, then coordinate a non-destructive merge of current main into this branch immediately before one controlled factorial A/B trial (CameraOnly/Hybrid × jitter correction off/on × mip bias on/off × motion blur on/off). Do not start trial before branch contains the exact current main base; no rebase, no main edits, no user run yet.
