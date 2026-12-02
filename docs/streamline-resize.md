# Controlled-host resize lifecycle

Adds a two-stage resolution change API, rather than restarting Streamline.
The host must stop submitting frames and ensure GPU work has completed
before BeginResize. This releases the previous viewport's DLSS resources
and prevents evaluation and output allocation while suspended. The host
releases its own old targets, resizes the existing upgraded swapchain, and
calls FinishResize. The wrapper checks the same caller-owned interface,
device COM identity, and actual single-sample backbuffer extent without
retaining the backbuffer. It queries optimal render dimensions again and
prepares new DLSS options. Old-sized frames are rejected, the next valid
frame must reset temporal history, and frame indices cannot be reused across
resize. Failed resource release is fail-closed and can be retried at shutdown.
The API does not issue ResizeBuffers, wait for GPU work, change the game's
resolution, replace the swapchain, or publish output. A failed host resize can
resume using the existing actual backbuffer. It assumes same chain lifetime
and owning render thread, with host attestation of quiescence. Real game
integration still requires a verified safe render boundary. No new capture
or original assets are required for these development tests.

Reference: NVIDIA Streamline ProgrammingGuideDLSS.md (optimal settings,
resource release, viewport/frame token consistency).

## Follow-up validation

Initial preparation now verifies the upgraded swapchain's actual single-sample backbuffer against the output dimensions passed to Start, using the same device/extent inspection as FinishResize. A mismatch fails before setting DLSS options; no backbuffer reference is retained. The session fixture clears its previous scenario's trace and tests restoration/native fallback when a mock SDK call throws. The WARP frame test recreates real D3D11 input/output textures across a controlled session resize, checks rejection of stale dimensions and repeated frame tokens, requires history reset, and verifies restored pipeline state. This is synthetic frame validation, not a real swapchain resize or RTX evaluation. The geometry test explicitly retains assertions in Release. No game hook or default activation changes.

## Optional internal target allocation

FC4SlCreateRenderTargets creates a caller-owned single-sample FP16 scene color, RG16F motion, R32 typeless depth with D32 DSV/R32 SRV, and isolated FP16 output, with the recommended internal size and actual output size of the prepared session. All textures and views are allocated as a transaction and no live bundle is overwritten. No allocation is made per frame; the caller recreates the bundle after a mode/size transition and releases old resources after quiescence. The host must still fill the correct scene, motion and depth data and configure the engine viewport/projection. Allocation is not proof of engine resolution separation. The controlled WARP test binds/clears the new targets, verifies typed views, recreates them after resize, and passes them through mock evaluation/publication. No original engine allocation or settings are changed.
