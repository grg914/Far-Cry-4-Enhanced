# DLAA / DLSS qualification progress

Updated 2026-12-09 — pass 46, owner setup note. [CI725](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48340532499) and [CI726](https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/48341110585) both 5/5. Standalone corpus analyzer validated by public CI. Owner PowerShell execution policy and CMake discovery issues documented in AGENTS.md and pre-dlaa-qualification.md. Owner corpus not yet collected. Documentation only; no public activation.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Diagnostics and standalone owner rebuild prepared; original archives unresolved |
| A57 | Dither MRT4 | Static proof improved; live bindings unverified |
| A58 | MRT5 motion | Static proof improved; producer semantics unverified |
| A59 | SHA exceptions | Review automated; no exceptions removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling and final non-regression pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Last measured archive corpus: 23,283 / 34,663 statically classified (67.17%); 96/98 archives complete. Neither is a runtime coverage result. No fresh corpus, game replay, private SDK build or GPU timing in pass 46. Do not convert implementation counts or CI results into a global completion percentage. Next: after the latest green CI, execute audit/run_shader_corpus.ps1 on the game PC, send compact summary; compare actual shader classifications and archive errors before private build or scene qualification. No further speculative optimization substitutes for actual game evidence. This file is the concise current state; detailed history is in pre-dlaa-project-audit-2026-12-08.md.
