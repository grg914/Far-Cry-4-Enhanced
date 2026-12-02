# v0.40 — compute/pixel dependency diagnostic

**Diagnostic only. DLSS and HDR remain inactive.** This kit extends v0.38 with the Luma-inspired compute discovery and direct command ordering documented in [the technical audit](luma-reference-and-source-audit.md). It observes up to 1024 compute shader identities and 100000 nonempty direct dispatches. The bounded producer ring temporarily retains at most 32 resource identities, releases them at selected successful Present or pause/teardown, and correlates a previous compute UAV with a pixel shader's motion SRV. Matching depth resource identity is reported separately.

The companion .compute.csv lists first-dispatch descriptors and counts, not captured pixels. The offline analyzer automatically reads this adjacent file if present, validates its schema and bounds, aggregates repeated shader digests and cross-references the JSON producer observations. Missing inventory remains unknown; even a matching submitted digest does not establish the last writer, true motion semantics, or GPU completion. Indirect and deferred commands and unobserved writes remain outside coverage. Presentation intervals are not engine frame IDs.

## Reversible procedure

Use only the artifact fc4-experimental-diagnostic-v0.40-windows-x64 from a fully successful Native runtime validation run. Extract all files into a new trusted folder. Do not mix DLLs from different versions. Python 3 required. Close all game/launcher processes and remove an older diagnostic with its original uninstall tool and receipt. Do not overwrite original files.

    python diagnostic_session.py check "C:\Games\Far Cry 4\bin"

For an explicitly accepted offline single-player session only:

    python diagnostic_session.py guided "C:\Games\Far Cry 4\bin" --confirm-experimental --frames 3600

Load actual gameplay before triggering. Follow prompts and confirm cleanup after closing the game and launcher. Preserve the report JSON and its adjacent .compute.csv, .shaders.csv, .bridge.log and .hooks.log. If no report is produced, retain the logs instead of repeating the same procedure blindly. Recovery:

    python diagnostic_session.py uninstall "C:\Games\Far Cry 4\bin" --confirm-experimental

Offline analysis:

    python analyze_runtime_report.py fc4-report-EXAMPLE.json

The native rendering path remains unchanged. No NVIDIA binaries or game assets are included. Actual internal resolution control, camera/depth/motion encoding, final output handoff, HUD separation and RTX evaluation remain unverified. The prior v0.37 instructions remain in the repository.

## New in v0.40: later consumer evidence

The report now includes consumer_links: a bounded search of up to 64 nonempty direct draws after an eligible temporal RTV observation, inspecting the first 16 pixel SRV slots. It records a unique identity match, the consumer SHA-256, the input slot and distinct full-viewport target. The analyzer identifies candidates whose destination matches the observed backbuffer size. This is not last-writer, HUD-boundary or shader semantic proof. Temporary retention of up to 4096 pixel shader identities and a single pending output texture is intentional; performance/compatibility in FC4 remain untested. No changes to shader bytecode, draw suppression or native resolution. Use this distinct capture only if earlier v0.33/v0.34 reports are insufficient: it can obtain compute dispatch inventory, real candidate usage and producer/consumer links that earlier reports could not record. Do not repeat older identical trials.

The standalone RTX smoke kit is a separate artifact, not a game DLL installation. See the repository's docs/rtx-smoke.md and ETAT_AVANCEMENT.txt.

## v0.40: pixel prepass and accurate sample count

Includes the exact depth/motion-only pixel prepass identity correlation from CI 70. The reader now records actual Texture2DMS SRV descriptors instead of treating them as missing; no resolve, conversion or DLSS evaluation is attempted. The single constant-buffer capture is reserved for an exact match with nonempty, single-sample motion and scene descriptors. The analyzer preserves the temporal shader digest independently from the pixel producer digest and rejects duplicate command ordinals. WARP tests use actual 4x MSAA views and reject non-base mip views. No new ABI relative to CI 70, but always install a complete matched kit. This is the preferred distinct capture, rather than older v0.38. No native renderer activation or profile edits.

## Separate PC subresolution experiment (offline staging)

The kit includes subresolution_experiment.py. See docs/subresolution-experiment.md in the repository. It generates separate baseline, quality-field and explicitly experimental console-derived root-field variants in a new folder, never writes the supplied profile or the game. Compare actual observations of identical shader digests in separate controlled sessions; the XML is not proof that the renderer accepts these fields. No automatic profile installation or DLSS activation.

## Upstream depth descriptors (updated v0.40 kit)

None of the twelve temporal_scene RDEF signatures declares a named depth input. Producer records now preserve descriptors of the actual upstream depth and output views at compute submission, and depth, motion and output at pixel prepass submission. If the output identity matches a later temporal input, the JSON can report these descriptors even without a direct sampled-depth slot. The analyzer requires all descriptors in a group, checks output extent/sample count against the later matched input, and separately reports depth/scene extent correspondence. View formats may differ for typeless aliases. No extra retained texture references, pixel readback, semantic proof, or last-writer tracking. Older JSON without these optional fields remains readable. Rebuild both native DLLs and bridge together; use a matched kit from successful CI.

## DXGI lifetime safeguard

Producer identity retention rejects DXGI back buffers and resources with unknown usage, using IDXGIResource::GetUsage and DXGI_USAGE_BACK_BUFFER. The final consumer destination remains inspectable via a transient reference only. WARP exercises a draw to an actual backbuffer followed by ResizeBuffers without Present. Capture failure reports are accepted with or without an earlier submission marker; pending/ready still require one. No new hook or ABI change. The test is not proof of compatibility with every driver or wrapper.

## Opt-in vertex camera capture

The updated diagnostic adds a CreateVertexShader hook to discover CViewportShaderParameterProvider / ProjectionMatrix via reflection (used float4x4, row or column storage). The existing explicit constant-capture consent/marker arms a separate camera observer. At most eight samples, two distinct shader digests per observed Present interval, 100000 inspected nonempty direct draws. Each sample copies the actual bound VS constant buffer (up to 64 KiB, including D3D11.1 binding range checks) to private staging, polls without flush or wait, exports only the reflected 64-byte matrix as 16 binary32 hex words with digest, ordinal, interval, range, storage and viewport to .camera.csv. Pending/failed rows have no words. No game memory addresses, no shader bytecode, no buffer writes. Different cameras (shadow, HUD, scene) may match; these are candidates, not proof of main camera or jitter. No FC5 offsets. The additional hook and readbacks are not yet tested in FC4. Return the adjacent .camera.csv with the JSON and other logs.

## Offline camera analysis

The standard analyze_runtime_report.py now reads the adjacent .camera.csv if present. It checks chronological ordinals, sample/range limits and matrix words, converts storage to logical rows and tests both mathematical orientations without choosing one as fact. Finite positive-Z perspective candidates may yield candidate near/far, aspect, FOV and apparent projection-center offsets in pixels. Two captures of the same digest/slot/layout/viewport with stable projection coefficients but differing subpixel offsets are marked as a relative jitter lead, NOT an absolute jitter baseline or proof of the main camera. Same reported presentation interval and earlier command ordinal are a proximity link only. All activation flags remain false. Return JSON, .camera.csv, .compute.csv, .shaders.csv and logs together. Older reports without the sidecar remain compatible.

## Extended camera evidence (updated v0.40)

When the same reflected constant buffer also declares USED float4x4 InvProjectionMatrix, ViewRotProjectionMatrix or ViewRotProjectionMatrix_Previous, the camera collector exports their explicitly reflected non-overlapping ranges and 16 words each. It performs no additional GPU copy and keeps the eight-sample budget. Missing/unused optional fields stay absent. The extended CSV remains readable by the updated analyzer, which also accepts original v0.40 files. It checks both products of projection and inverse against identity and compares current/previous view-rotation projection across adjacent observed intervals with matching shader/layout/viewport. These are numerical consistency candidates, not evidence of absolute jitter or engine-frame identity. ABI FC4CameraSample expanded: rebuild all consumers; use complete artifacts only.

## Scene geometry correlation

The analyzer also lists scene_geometry_links for ready perspective candidates with viewport-aspect agreement, a zero-origin viewport exactly matching a known native-size or smaller single-sample temporal scene, exact temporal shader signature, nonempty direct draw, and earlier or equal ordinal in the same interval. Links with consistent inverse projection are listed first, then smaller command distance. Equal extents do not prove camera identity, data provenance, or GPU execution; the list is a prioritization aid only. Shadows with the same extent can still match. No change to collection or activation policy.

## Camera target identity lead

The two-per-interval quota now distinguishes identical vertex shader digests used with different viewports; exact digest + viewport duplicates are still rejected. If the captured draw has a single full-extent mip-zero single-sample RTV, its canonical COM identity is retained until the first matching later accepted temporal scene SRV, Present or pause. DXGI backbuffers and unknown usage are excluded. The CSV adds scene_consumer_ordinal (0 when no match); the analyzer joins it to the exact observed temporal command and checks interval and extent. The result scene_identity_links is stronger than size matching but does not prove last writer, shader color encoding, main camera, or GPU execution. Multiple RTVs and intervening writes are not tracked. WARP uses distinct equal-size textures and an actual matching SRV, plus same-shader different viewport. Old sidecar headers remain supported. ABI changed; use a complete matched kit.

## Next required step

Follow [the hardware validation protocol](validation-materielle.md). Preserve the .camera.csv alongside the other logs. No further speculative engine activation before actual observations.
