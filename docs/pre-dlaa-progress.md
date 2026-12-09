# DLAA / DLSS qualification progress

Updated 2026-12-09 — pass 71, documented DXBC LOD masks and resource swizzles accepted offline. CI753 (48389900457) 5/5 success on c00715e. CI754 (48399935091) was 4/5 successful at inspection; Windows job remained in progress. Pass 71 CI is pending.

| ID | Scope | Implementation / evidence |
|---|---|---|
| A53 | Plain MRT4 | Public CI passed; private experimental only |
| A54 | CPU upload invariance | Public CI passed; actual owner capture pending |
| A55 | Runtime refusal prioritization | Public CI passed; new session report pending |
| A56 | FAT recovery | Owner summary inspected; patch_chn 7 entry refusals, fcc_main 55 subarchives unsupported |
| A57 | Dither MRT4 | 608 strict chroma, 121 buffer passes overall; dither live bindings unverified |
| A58 | MRT5 motion | Owner corpus: zero mixed-motion current/previous/strict chroma candidates; 112 first LOD and 422 MAD refusals. Pass 51 extends independent LOD; pass 52 adds exact fused MAD dependency form (CI736 5/5). Pass 60 adds exact reciprocal lane placement and tagged temporary MOV transport. Pass 61 extends exact ordered temporary pair arithmetic (CI745 verified). Pass 69 tracks exact raw previous clip copies (CI753 5/5 verified). Pass 71 broadens only documented independent Texture2D LOD syntax. Actual operands, replay and producer semantics unverified |
| A59 | SHA exceptions | 30 exact: 13 plain replacement candidates, 5 dither, 12 required/unmeasured; none removed |
| A60 | Full audit and optimization | In progress: temporal cancellation, VRAM accounting, DXGI resize, qualification-only allocation removal, copy identity validation, reusable jitter evidence, immutable pixel metadata lookup, sampled CPU callback timing (Windows fix CI722 green); actual profiling, A04/A15 residual risks (pass 50 endpoint checks, pass 53 observed Begin epoch, pass 54 nonlogical Present retention, pass 58 synchronous draw admission witness, pass 59 temporal call witness, pass 62 observed context mutation across original Present), pass 55 separate resize return/60-Present witness, pass 56 observed post-suspension temporal attempt refusal; pass 57 separate same-build resize/fallback acceptance protocol implemented; pass 63 shared ordered publication markers and physically bounded progress; pass 64 immediate sticky fault evidence (CI748 fixture regression, pass65 CI749 verified 5/5); pass66 excludes private render intervention during original Present; pass67 independent-device retention uses scoped witness (CI751 gate regressions corrected; CI752 and CI753 both 5/5 verified); pass70 PSSetShader mutation gap corrected (CI754 in progress); pass71 LOD syntax correction pending CI; final non-regression and actual acceptance pending |
| A61 | Native scene coverage >=99% | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; base-only plan 7 scenes, scope CI732 passed; real game 0/7 |
| A62 | 600 native + 600 jittered frames | Harness tested; deliberate-pause resume CI724 passed; stricter evidence CI725 passed; base-only plan 7 scenes, scope CI732 passed; real game 0/7 |
| A63 | Functional DLAA | Same-build handoff implemented, CI733 verified; blocked by A60 and empirical prerequisites |
| A64 | Functional DLSS | Blocked by DLAA and independent render-resolution qualification |

Latest inspected compact report: 23,286/34,663 (67.1783%), 96/98 archives, 30 exact exceptions, 1,140 parity candidates (1,122 unclassified). All observed shaders from complete shadersobj.fat. No real game or SDK evidence. CI752 and CI753 are 5/5 verified; CI754 was 4/5 with Windows pending; pass71 CI pending. Next: verify CI754/CI755, obtain actual per-digest operands through existing evidence if available, continue A60 residual review, then base A61/A62/A63; no global rescan. Latest full corpus JSON not received; older metadata-only JSON is not a replay input.
