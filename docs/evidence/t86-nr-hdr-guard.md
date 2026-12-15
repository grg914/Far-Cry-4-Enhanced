# T86 — Bound experimental NR edits before HDR scene publication
Owner T84 game report: hybrid Pre-SR active, runtime 310.9.16, 4952 successful
evaluations, zero backend failures, requested HDR/DX12 presenter E_ACCESSDENIED;
actual visual halos, flickering and overexposure. Scene is HDR even when output
presenter is SDR. Raw NR is not certified as scene-linear photometric output.
Current NR reset=1 on every frame; no proven continuous temporal/jitter ABI.
Do not guess reset=0. Separate issue for later isolated qualification.
New private GPU pass for HDR Pre-SR and Post-SR: NR writes distinct poisoned
FP16 scratch, then compute bounds edits relative to unmodified reference.
RGB max per-channel change 2.5% (0.25 strength * 0.10 per-channel bound),
smooth fade for abs RGB peak 0.5..1; >=1 exact passthrough, zero channels
unchanged, signed reference retained and alpha copied from reference.
Invalid/poison candidate uses clean pixel; invalid reference not silently
repaired. This is an intentionally conservative provisional envelope,
not vendor HDR encoding, not proven temporal fix. It does not test raw NR
quality and may suppress desired enhancements; no promise of eliminating
flicker. Separate raw resource, descriptor setup once per size generation,
UAV clear and barriers, synchronous queue retirement; no new NGX context,
no per-frame CPU readback, no changes to LDR or SR-only paths, settings,
Reflex or presentation. Additional GPU pass and FP16 allocation cost.
Portable regression covers bright/dark/signed/nonfinite/alpha and bound.
Private D3D12 compilation and actual RTX/game test pending. Public CI does
not execute this private shader. No original logs or private assets committed.
Reference conceptual comparison: wilsjo2 OptiScaler-DLSSNR-PreSR-Multipass
docs/DEFERRED-NR-DLSS.md (clean SR reference, separate edits, alpha preservation).
No upstream code imported; our per-pixel conservative envelope is different.
