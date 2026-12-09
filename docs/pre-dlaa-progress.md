# DLAA / DLSS qualification progress

Updated 2026-12-09 — pass 37 (A60). Last fully green baseline: [CI716](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48334130864), `029d8520def17317bf71e836b5870a38a912bf46`, 5/5. Current change: extended DXGI resize guards and suspension rejection; CI pending. No public activation.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Diagnostics and bounded rescan implemented; original archives unresolved |
| A57 | Dither MRT4 | Static proof improved; live bindings unverified |
| A58 | MRT5 motion | Static proof improved; producer semantics unverified |
| A59 | SHA exceptions | Review automated; no exceptions removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize; profiling and remaining audit pending |
| A61 | Native scene coverage >=99% | Harness tested; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Last measured archive corpus: 23,283 / 34,663 statically classified (67.17%); 96/98 archives complete. Neither is a runtime coverage result. No fresh corpus, game replay, private SDK build or GPU timing in pass 37. Do not convert implementation counts or CI results into a global completion percentage. Next: validate the new CI, finish qualification-only allocation/copy audit and obtain owner corpus and scene evidence. This file is the concise current state; detailed history is in pre-dlaa-project-audit-2026-12-08.md.
