# DLSS controlled-host modes

Quality K, experimental Quality M, Balanced K and Performance M are exposed as project settings. Staging still produces native/off effective rendering. The C API retains its original entry points (Quality by default) and adds StartMode and FinishResizeMode with stable numeric modes 0, 1, 2. SDK mode/preset selection uses the pinned 2.14.16 header; recommended sizes come from the SDK, not hardcoded ratios. Only the mock uses synthetic ratios. The M flag applies only to Quality; Balanced uses K and Performance uses M.

To change mode, stop submissions and complete outstanding GPU work, call BeginResize, then FinishResizeMode with the same upgraded chain (the output extent need not change). Recreate internal targets using returned optimal size and invalidate temporal history. Old frames and reused indices are rejected. A subsequent ordinary resize preserves the selected mode. This is a controlled-host contract, not a game menu hook.

References: https://github.com/NVIDIA-RTX/Streamline/blob/625db07d4bca5abc67d781c42af7e7fb0761f1b6/include/sl_dlss.h and pinned ProgrammingGuideDLSS.md. DLAA K (wrapper mode 3) is available in the controlled adapter; no Frame Generation or automatic activation. No RTX image-quality validation.

## DLAA
Explicit SDK eDLAA with preset K and exact nonzero native input/output extent. Other modes retain strict smaller geometry. Separate textures and every temporal, HUD and safety gate remain mandatory. Direct controlled publication and allocation support native geometry. Deferred upscaling-consumer route remains strict. No game activation. Mock tests cover mode change and fail-closed evidence. No additional capture during v0.46.
