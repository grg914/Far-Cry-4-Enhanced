# DLAA / DLSS qualification progress

Updated 2026-12-09 — owner compact corpus received and analyzed. CI730 4/5 successful at inspection, not fully validated; CI729 5/5. STATUS-02 still blocks game qualification.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Owner summary inspected; patch_chn 7 entry refusals, fcc_main 55 subarchives unsupported |
| A57 | Dither MRT4 | 608 strict chroma, 121 buffer passes overall; dither live bindings unverified |
| A58 | MRT5 motion | Zero mixed-motion current/previous/strict chroma candidates; producer semantics unverified |
| A59 | SHA exceptions | 30 exact: 13 plain replacement candidates, 5 dither, 12 required/unmeasured; none removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling, A04/A15 residual risks, final non-regression and scope correction pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Latest inspected compact report: 23,286/34,663 (67.1783%), 96/98 archives, 30 exact exceptions, 1,140 parity candidates (1,122 unclassified). All observed shaders from complete shadersobj.fat. No real game or SDK evidence. Next: STATUS-02, then targeted blocker evidence; no global rescan. Full local JSON not yet received.
