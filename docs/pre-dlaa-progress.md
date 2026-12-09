# DLAA / DLSS qualification progress

Updated 2026-12-09 — repository-wide maturity audit. CI728: 5/5 successful at final inspection, all complete; CI727 was fully green. See [status audit](repository-status-audit-2026-12-09.md) for STATUS-01–10. Current global A61/A62 plan requires base-first correction before launch. No new corpus, private SDK or game run.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Diagnostics and standalone owner rebuild prepared; original archives unresolved |
| A57 | Dither MRT4 | Static proof improved; live bindings unverified |
| A58 | MRT5 motion | Static proof improved; producer semantics unverified |
| A59 | SHA exceptions | Review automated; no exceptions removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling, A04/A15 residual risks, final non-regression and scope correction pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; global plan blocked pending STATUS-02 base-first correction; real game campaign not run |
| A63 | Functional DLAA | Blocked by empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Last measured archive corpus: 23,283 / 34,663 statically classified (67.17%); 96/98 archives complete. Neither is a runtime coverage result. No fresh corpus, game replay, private SDK build or GPU timing in pass 46. Do not convert implementation counts or CI results into a global completion percentage. Next: obtain/reuse compact corpus summary; compare actual classifications and archive errors; correct STATUS-02 base-first qualification scope before any game launch. No further speculative optimization substitutes for actual game evidence. This file is the concise current state; detailed history is in pre-dlaa-project-audit-2026-12-08.md.
