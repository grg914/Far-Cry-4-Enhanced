# Targeted publication analysis (3DMigoto, not deployed)

CI191 passed. Existing v0.55 evidence shows persistent bands with the spatial preview disabled. The actual final blit UV and source provenance remain unverified.

Reuse upstream [3DMigoto configuration reference](https://github.com/bo3b/3Dmigoto/blob/master/Dependencies/d3dx.ini), which supports per-shader frame-analysis options and selective resource dumps. Historical FC4 fixes are documented in the upstream releases; compatibility with the user's current executable is not verified.

The existing offline scanner now supports `--publication-map`, which reverse-maps only the two exact runtime SHA256 identities to the FNV1 zero-seed shader identifiers used by the earlier successful correlation. It does not recompute the twelve already established mappings. If private original shader data becomes available, use the existing scanner with that flag, locally; no game launch required. Only metadata is emitted. Missing matches and target collisions are reported; global FNV collisions are not checked. Do not treat a mapping as authorization to replace a shader.

A subsequent capture, only if necessary and authorized, should use a compatible existing tool with no competing proxy, native resolution, offline single player, and selective observation of the producer/final blit. Preserve original draw calls and avoid clear_rt, handling=skip, global DDS dumps and changes to root resolution. Confirm actual shader hash mode and bytecode identity, bound VS, viewports, sampler and source/output resource descriptions. Do not publish original shader bytecode, textures, full captures or game binaries.

Native menu remains separately blocked on verified host ABI; the prior complete file-backed string scan is closed. No new tests on the user's PC are requested in this commit.

## Next decisive offline input

CI192 Linux gate passed, including the synthetic reverse-map regression; Windows jobs were pending when checked. No original shader archive is currently accessible in this session. From a current repository checkout, with the game closed, use PowerShell:

```powershell
python audit/camera_shader_audit.py --fat "C:\Game\Far Cry 4\data_win32\shadersobj.fat" --publication-map > FC4-publication-map.json
```

Adjust only the local path if the original archive is elsewhere. Return the JSON only. If the blit is absent, do not repeat the same scan. Neither the prior twelve-role mapping nor a new in-game capture is requested. This input does not prove the UV fault or enable deployment.

## Received mapping — complete

CI192 passed. User report `audit/dunia-publication-map.json` confirms both original resource keys. No further full shader scan is needed. The new `--publication-disassembly` mode reads only these two records, checks both hashes and calls the [official Microsoft D3DDisassemble API](https://learn.microsoft.com/en-us/windows/win32/api/d3dcompiler/nf-d3dcompiler-d3ddisassemble) using the Windows system DLL. Private assembly output is not for the repository. Pixel shader semantics alone cannot verify the upstream VS or runtime viewport state.

```powershell
python audit/camera_shader_audit.py --fat "C:\Game\Far Cry 4\data_win32\shadersobj.fat" --publication-disassembly > "$HOME\Desktop\FC4-publication-assembly.json"
```

Do not repeat the earlier mapping. No game launch or proxy installation required.

## Original disassembly received — closed

Both exact pixel shaders were successfully disassembled on the user's PC. See `audit/dunia-publication-semantics.json` for derived metadata only. The final blit samples t0 with s0 from interpolated TEXCOORD0.xy, with no UV transformation or constant buffer. The producer includes tone mapping, sRGB-like transfer, LUT and a second luminance target. Its output must not be tagged as pre-tonemap linear HDR. Source coverage, bound VS, viewport selection and sampler state remain runtime evidence gaps; the original PS does not establish the UV fault. The spatial preview now rejects blend/logic operations and partial writes instead of replacing these with default overwrite. Root subresolution remains quarantined. No repeat mapping/disassembly, no new gameplay test requested. Existing final_blit_state observation is the next relevant runtime evidence, not a new global scanner.

## Next runtime observation (native resolution only, after CI validation)

The existing guided diagnostic now accepts `--publication-trace`. This explicitly narrows the existing exact pass trace to the two confirmed pixel shaders, skips unrelated compute events and general discovery, and collects VS identities via the existing registry. Other legacy diagnostic hooks and the usual overall trace limits remain. It neither changes GamerProfile.xml nor enables the spatial replacement. The launcher clears stale publication/spatial/focused flags; publication cannot be combined with focused trials. No new DLL or parallel capture subsystem. Use the new CI artifact only after all checks pass; do not use the old downloaded v0.55 kit. This is a native-resolution baseline, not a reproduction of the quarantined bands. Inspect the resulting `.active.json` for exact pass events, bound VS digest, viewport and sampler. It may still miss the target due to the trace budget, registry limits or unsupported draw forms. No proof of actual UVs or source coverage until separately established.

```powershell
python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 1200 --publication-trace
```

Use only normal offline single player and stock resolution; do not manually activate root subresolution. Confirm the existing temporary DLL installation/removal prompts. Do not repeat the two offline extractions. No test requested until CI passes.

## Native reference received (CI196/197 passed)

The actual native-resolution report is summarized in `audit/dunia-publication-native-reference.json`. The three sampled producer draws write multisampled 2x color and luminance targets, unlike the 1x v0.55 subresolution trial. The exact original blit shader was created but did not occur in the bounded trace or active inventory. The VS/viewport/sampler for that blit therefore remain unavailable. A ResolveSubresource route or another presentation path is a hypothesis, not a recorded event. Do not repeat this exact capture. First investigate the MSAA-specific route using the existing evidence. Spatial preview was off. The user reported no FPS display because the supplied launch command omitted the opt-in. If a later diagnostic is justified, append `--fps-only` to restore the FPS display; do not change the release default or relaunch solely for that display. Cleanup is not demonstrated by these report sidecars. Prior map/disassembly are complete.

## Bounded MSAA resolve observation

Microsoft documents `ID3D11DeviceContext::ResolveSubresource` as a same-size conversion from multisampled to single-sampled data, not an upscale. The existing publication-trace opt-in now also installs a resolve hook (no hook in normal mode); it forwards every original call unchanged. `pass_trace.resolve_leads` records up to 12 matching submissions whose source identity was the exact producer's RT0 in the same segment, with whole typed BGRA8 resources, same dimensions, source >1 sample and destination 1 sample, and transient comparison to the selected chain's actual buffer. No destination retained, no readback, no replacement. A submitted call is not GPU completion or last-writer proof. Typeless resources, shader resolves, other contexts, subresources and indirect paths are not covered. WARP fixture exercises same-segment identity and rejection after boundary. No new user capture requested while CI pending.

## Resolve trace validation

CI199 failed both MSVC builds (C2397 narrowing conversions); CI200 contains explicit casts and offline provenance validation. A new separate WARP test invocation uses the existing render-discovery fixture with the publication opt-in, checks that an actual 2x MSAA resolve produces the expected 256 BGRA pixels through the detour, exercises factory and Present hook coexistence, then checks the API again after FC4Stop. This is a synthetic forwarding test, not confirmation of the original game's resolve path. The test has not yet run at commit time. For a later authorized game capture include `--fps-only` (the prior user explicitly noted the missing counter). Do not request a duplicate capture while builds are pending.

## CI201 validated — one decisive native reference

CI200 and CI201 passed all five jobs each, including WARP forwarding. Use the exact [CI201 artifact](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47210335406/artifacts/15776668066), not the CI196 kit of the same name. Keep the native 3840x2160 configuration from the prior reference. One offline single-player session, with FPS explicitly enabled as requested:

```powershell
python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 1200 --publication-trace --fps-only
```

Confirm temporary DLL cleanup after closing the game. Return the primary JSON and `.active.json` only. The prior CI196 capture could not observe ResolveSubresource; this one has a different decisive measurement. If resolve_leads is empty, do not repeat this same capture. No root subresolution or replacement. No native menu or DLSS activation claimed.

## Existing native reference: shader-based resolve leads (CI206 follow-up)

Original CI196 active JSON reread locally; SHA256 matches committed reference. d44dfe8a... observed 41 draws, first/fullscreen ordinal 9983435, slot1 BGRA8 3840x2160 2x, slot0 R32_FLOAT 1x, output RGBA8 1x. e2e8aff3... observed 41 draws, first/fullscreen ordinal 9983454, output BGRA8 2x, two 1x inputs. The producer's first observed ordinal is 9984110; these first binding snapshots cannot establish a same-frame route and the alternate writer is not proven connected. Both identities already belonged to the general exact registry. Extend publication opt-in to include them, no new hook or shader replacement. Offline analyzer links the candidate consumer only to the latest observed matching RT0 of the exact/alternate producer in the same segment using ID and descriptor, not descriptor alone; rejects a later observed competing pixel writer. No proof of actual access, last writer, or activation. Original private assembly file and both decoded UTF-8 assembly hashes also rechecked and match stored metadata. CI205 and CI206 green. CI201 requested resolve API capture remains valid; do not repeat it before reviewing results. New kit only if a distinct shader-route observation is needed.

## CI201 native MSAA result (report c9f92ed1)

Eight user files read and SHA256 computed; normalized evidence in audit/dunia-publication-ci201.json. 3/3 exact producer events 7311959/7314597/7317234; same 4K RT0 BGRA8 2x, RT1 R8 2x and 5 viewports as CI196. Zero resolve_leads, no final blit observed, identity_dropped=0. No proof of absence outside exact typed whole-resource criteria. FPS overlay drawn log present; user visual confirmation and cleanup receipt not supplied. Two prior candidate descriptors reproduced, but their first observed commands precede the producer (7311673/7311692). Do not assert a final shader route. CI207 green. Added bounded publication tail: only after exact producer RT0 identity in current segment; up to 128 inspections per segment and existing 32-event discovery cap, accepts any direct nonempty draw with matching PS SRV slots 0..15 or selected backbuffer RTV, no duplicate ordinal, no new detour, no state changes, cap counters in JSON. Synthetic WARP verifies matching source and backbuffer/boundary; native publication opt-in now disables spatial replacement even if inherited flag set. Not exhaustive: excludes indirect draws, untracked slots, copy/typeless resolves and later writes, no activation. Do not repeat CI201. New observation is materially different; wait for CI validation before requesting. Original private ASM hashes independently verified from actual mounted bytes and UTF-8 strings, all three match existing metadata.

## CI208 validated; next distinct publication-tail capture

CI208 run47216235649 passed all 5 jobs; exact diagnostic artifact https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47216235649/artifacts/15778173181 (commit82cdc9322161c900f489d584489d849ce00afb51). Use the exact kit rather than CI201 of identical artifact name. Same native 3840x2160 and same settings, offline single player, one capture: `python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 1200 --publication-trace --fps-only`. Return primary JSON, active JSON, bridge log and cleanup receipt if available; no need for duplicate shader/camera inventories unless analysis warrants. Close game and launcher before confirming cleanup. This capture observes previously uninstrumented post-producer binding consumers and backbuffer draws, not a repeat of CI201's resolve-only hypothesis. New offline analyzer publication_binding_paths uses latest observed writer per ID, same-segment and exact view descriptor, one representative path per output, rejects overwritten/unrelated/cross-segment paths. It is not a real dependency graph or proof of access/last writer. No native runtime change beyond validated CI208; analyzer CI pending. If tail is limited/empty, investigate omitted copy/indirect/typeless paths, no blind repeat. No activation allowed.

## CI208 user result — native MSAA publication binding route found

Original eight files read in Python; hashes and normalized data in audit/dunia-publication-ci208.json. In segments 1/2/3 producer 130fccec RT0 id10 BGRA8 4K2x -> next command e1be180844d58da6459ac83ba031cbe6284c28eba1a70145b8eff58d9509c5e2 PS t0 same identity and descriptor, backbuffer mask1, both 5 viewports. Ordinals 2268976/7, 2271461/2, 2273946/7. Shader inventory 788 bytes, 80 active draws; later backbuffer draws exist. This is a native MSAA publication binding candidate, not verified actual sample algorithm, viewport coverage or safe replacement. No hardware resolve leads. CI209 green. Add new exact identity to existing selection/reflection/raster metadata, do not alter SpatialPreview's old single-sample whitelist. Replace tail reverse scan with current producer index, clear on boundary, release only occupied identity slots. WARP extends actual synthetic identity/raster checks. No renderer changes. Do not repeat CI208. Next offline exact DXBC disassembly of this new shader only (reuse existing inspector); no guessed bytecode or FNV.

Performance regression user-reported (same settings 90+ previously, 60-70 now). Instrumented 1199 intervals, avg 74.516 FPS, p50/p95/p99 12.9066/15.3561/16.073 ms, max295.1305ms, 1% low24.1786, last699 avg73.0378. Tail only87 inspections in three segments, not evidence of sustained cause. No prior comparable timing baseline, cannot attribute to overlay or hooks or game. Close game/launcher, confirm kit DLL removal; compare stock without diagnostic if playing normally. No additional capture requested. Existing FPS-only overlay runtime distinct from diagnostic and not activated automatically. CI next pending.

## Native MSAA removal target — CI210 follow-up

CI210 native Windows failed native_warp_spatial_preview (37/38); fixture left slot t0 null after the new MSAA metadata test, despite following spatial preview expecting its original SRV. Restore original `in` binding; probable cause from code inspection, CI confirmation pending. No weakening of assertions. CI208 raw files rechecked: all eight hashes match saved normalized evidence, exact producer/consumer three pairs confirmed. New `--native-msaa-disassembly` uses existing archive parser and inspector; one scan for new SHA256 e1be1808... (788 bytes), checks exact size and SHA, disassembles once with existing Windows system D3DDisassemble, computes actual FNV, counts identical occurrences. No re-scan for the two previous shaders, no fabricated resource key. Offline only, no game launch. Command from repository root: `python audit/camera_shader_audit.py --fat "C:\Game\Far Cry 4\data_win32\shadersobj.fat" --native-msaa-disassembly > "$HOME\Desktop\FC4-native-msaa-assembly.json"`. Only send private output; do not commit original shader assembly. CI pending. DLSS/DLAA target primary sample count=1, exclusive primary AA, preserve native fallback and secondary MSAA until verified; no automatic XML AA changes, no blind multisample resource descriptor substitution. No FPS gain claimed. No additional game capture requested.

CI211: gate, native Windows (including corrected WARP), full-adapter Windows and Ubuntu passed; AVM1 pending at consultation. New offline disassembly tool synthetic test passed gate. The exact private original MSAA assembly is still needed. From updated repository root, run the single command already documented above with --native-msaa-disassembly. No game launch, no DLL install, no repeat of CI208. Only the new private JSON is needed. New adapter options-cache change is independent, tests pending; no measured performance recovery.

CI212 passed all five jobs, including the offline audit gate and native WARP. CI211 was cancelled in AVM1 only. The same private native MSAA assembly JSON remains the only new offline collection requested; no game launch or repeated capture. No activation or shader replacement authorized by these results.

### Exact native programmable MSAA resolve — private evidence received

CI213 passed 5/5. The new private JSON was read and hashed locally; see `audit/dunia-native-msaa-semantics.json` for metadata only. The exact CI208 PS e1be1808... is a two-sample programmable resolve: integer absolute pixel position, two sample loads from t0, equal RGBA mean, no UV/sampler or additional effect. The three prior adjacent producer-consumer bindings place this at post-tonemap publication, NOT proof of primary scene MSAA. A single-sample same-size source would need integer-coordinate loading under original raster coverage, not binding Texture2D to the old Texture2DMS shader or replacing it by a full copy without coverage proof. Added independent WARP test in existing fixture comparing synthetic two-sample resolve and mono-sample load against CPU ramp, full and offset viewport/scissor with untouched sentinel outside draw. CI pending; no actual game shader or code replacement, no FPS gain claimed. Producer MRT0/MRT1 and any DSV must have compatible sample counts; audit other readers and primary scene separately before changing allocations. Root quarantine remains. Do not request the new JSON or repeat previous captures. No new game launch requested.

### Native single-sample branch reuse and controlled post-FX targets

CI214 succeeded; all five CI215 jobs succeeded. Comparing exact CI208 bindings with v0.55 `observations.final_blits` shows the same post-FX producer, BGRA8 and R8 outputs, three adjacent pairs, and a different native consumer: 2x at 4K versus 1x at 2560x1440 with AA=0 plus root subresolution. This is not an isolated AA comparison; bands remain and the v0.46 native 4K AA-off lead only documents R8 1x and the blit prefix, not a complete MRT route. Prefer the original engine's mono-sample branch; no blind resource descriptor edit or custom full-screen replacement. `createSingleSamplePostFxTargets` in the existing D3D11 backend transactionally creates output-sized BGRA8/R8 1x RTV/SRV pair for a controlled host, checks dimensions and format support, and never binds, intercepts or overwrites existing resources. Reuse across frames; WARP test binds both views and checks descriptors. No DSV is created; any native DSV and luminance readers must be independently verified. The pair is SDR post-tonemap, not a DLSS input. No integration or performance claim; new CI pending, root quarantine remains, no further user capture requested.

### Bounded producer raster evidence

CI217 passed all five jobs. Prior summaries retained producer viewport count, not full producer geometry and shader stages. Reuse PassTrace, collect `producer_raster_state` only on exact 130fccec with tracked RT0 and no selected backbuffer binding: viewport words, scissors, sampler, topology, optional registered VS digest, GS/HS/DS/DSV presence. Existing final_blit_state is unchanged. Analyzer validates role/provenance and exposes `producer_raster_states`, retaining old-report compatibility. New Python and synthetic WARP tests; no actual game capture, no draw modification or viewport routing proof. A subsequent targeted collection, if required, must use this materially extended trace after CI success, not repeat CI208. No activation or performance claim.
