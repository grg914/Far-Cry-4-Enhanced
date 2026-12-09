# DLAA / DLSS qualification progress

Updated 2026-12-09 — owner corpus console received; CI729 5/5. Both JSON files generated, 2 archives incomplete. Compact JSON pending; no rescan. STATUS-02 still blocks game qualification.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Owner scan executed; 2/98 incomplete, exact diagnostics pending |
| A57 | Dither MRT4 | Static proof improved; live bindings unverified |
| A58 | MRT5 motion | Static proof improved; producer semantics unverified |
| A59 | SHA exceptions | Review automated; no exceptions removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling, A04/A15 residual risks, final non-regression and scope correction pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Latest owner console: 23,286 / 34,663 classified (67.18%), 96/98 archives complete, 30 hash-dependent. Prior detailed summary: 23,283 / 34,663 (67.17%). Neither is runtime coverage. Compact JSON not inspected; no new game or SDK proof. Next: receive existing summary, compare exact results, correct STATUS-02 before game launch. No repeat scan.
