# Deferred output extent at early Streamline initialization
The exported FC4SlStartProjectDeferred initializes the SDK before graphics creation without a guessed desktop/backbuffer size. Same verified DLLs, explicit project GUID/version and manual hooking policy as the existing controlled-host API. BindDevice remains required. BindPresentation reads the actual single-sample backbuffer extent and validates device identity before the owning pointer is upgraded. An explicit-size session rejects a mismatch before upgrade. A deferred session fixes the first extent exactly once through Session::setInitialOutput, while still device_bound. Query/prepare and evaluation cannot proceed without valid dimensions. Existing resize transaction remains unchanged.
The new lifecycle path is tested by SDK mock calls with zero initial extent, late binding, invalid/repeated sizes and incorrect phase. The CI123 regression was a reused WARP test fixture mutated by an earlier resize; reset frame indices, render/output extents, scene size and raster jitter for the isolated test, without weakening assertions.
No automatic game startup integration yet. The proxy must initialize before graphics, bind the real device, upgrade the owning factory result before use and handle render-thread ownership and shutdown. These steps are not replaced by setting beforeGraphics=true on an already running game. No hardware session requested.
One-time explicit startup ownership transfer: FC4SlTransferStartupOwner checks the old owner, a live same-process target thread, quiescent host contract, presentation_bound/prepared phase and absence of an executor. Release/acquire publication makes earlier session writes visible on the new owner; the former owner cannot call again. This is not a thread scheduler, a graphics barrier, or automatic selection of Dunia's render thread. The host must synchronize lifetime and guarantee the target waits. After the transfer the new owner performs prepare/evaluation/resize/shutdown; no migration after first executor. Cross-platform two-thread regression and invalid DLL export tests added. NVIDIA's integration guide specifies serialized initialization/device calls and evaluation on the rendering thread: https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuide.md and ProgrammingGuideDLSS.md.

## Typed connection to the native D3D11 forwarding bridge
The bridge now accepts an explicitly opened FC4SlHandle and the three exact
FC4Streamline export pointers (FC4SlStartProjectDeferred, FC4SlBindDevice,
FC4SlBindPresentation). The host supplies its own project ID/version and
chooses the next real graphics creation; no SDK dependency in native bridge.
Start runs before the forwarded system creation, device bind after success,
combined swapchain upgrade before the caller receives its owning pointer.
Split creation still requires the explicit owning factory result via
FC4BridgeBindEarlyPresentation before first use. Native HRESULT is preserved;
the caller must inspect FC4BridgeReadEarlyStatus and use the returned pointer,
including failure (never revive a possibly obsolete COM reference).
Failure is one-shot; host manages SDK shutdown, upgraded references and close,
then explicitly clears bridge state. No concurrent graphics calls or
automatic device selection, thread migration, SDK loading or proxy
configuration. Diagnostic bridge is mutually exclusive. New WARP regression
uses typed mock callbacks and real native D3D11 creation: combined success,
each of three optional failures, and split creation. No NVIDIA runtime or
original game executed. This connection is a controlled host integration,
not proof of the actual Dunia primary device/factory route.

Follow-up: full-adapter Windows compiles three exact function-pointer type
assertions against the native bridge header. WARP adds the edge case where
an SDK error consumes the owning chain reference (returned pointer null),
and native device creation failure followed by a valid creation (no SDK
retry). In such an error, native HRESULT alone is insufficient to use the
chain; host must inspect the returned pointer and early status. Do not
wire this into an uncontrolled game caller until ownership/failure behavior
is established.

Cross-module CI test (optional FC4_NATIVE_BRIDGE_BUILD): build the native
bridge from the same commit, load the repository SDK fixture via the real
RuntimeLibrary, and drive the real Session from the native bridge callbacks
with a WARP device and actual 3840x2160 swapchain. Verify the deferred extent
and 2560x1440 SDK fixture recommendation, prepare and shutdown. This does
not call the production FC4SlOpen pins on a fixture, run DLSS evaluation or
claim RTX compatibility. The full-adapter Windows job now includes this
integration; other jobs unchanged.
