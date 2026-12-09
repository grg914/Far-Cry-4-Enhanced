# DLAA / DLSS qualification progress

Updated 2026-12-09 — pass 39 (A60). Last confirmed fully green baseline: [CI717](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48335346197), 5/5. CI718 4/5 successful, native Windows pending at inspection. Current change: copy identity validation and reusable jitter proof lifetime; CI pending. No public activation.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Diagnostics and bounded rescan implemented; original archives unresolved |
| A57 | Dither MRT4 | Static proof improved; live bindings unverified |
| A58 | MRT5 motion | Static proof improved; producer semantics unverified |
| A59 | SHA exceptions | Review automated; no exceptions removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation and reusable jitter evidence; profiling and remaining audit pending |
| A61 | Native scene coverage >=99% | Harness tested; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Last measured archive corpus: 23,283 / 34,663 statically classified (67.17%); 96/98 archives complete. Neither is a runtime coverage result. No fresh corpus, game replay, private SDK build or GPU timing in pass 39. Do not convert implementation counts or CI results into a global completion percentage. Next: validate the new CI, verify qualification-only attachment and finish CPU hot-path audit and obtain owner corpus and scene evidence. This file is the concise current state; detailed history is in pre-dlaa-project-audit-2026-12-08.md.
