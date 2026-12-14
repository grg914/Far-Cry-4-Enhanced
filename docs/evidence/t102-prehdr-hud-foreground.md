# T102 — Pre-HDR HUD witnesses and native foreground leads
Base T101 2a70f0e. T100 CI 5/5. Astra's T99 foreground/HUD compositors
and the exact SDR pixel witness are retained. No inferred masks.
The actual Dunia backbuffer is still SDR before the alternate DX12 HDR
conversion. Previously route.sdrCandidate() rejected any HDR request,
including diagnostics. Now the explicit capture opt-in may inspect that
typed RGBA8/BGRA8 game surface, with matching route/frame/target and
existing guides/query checks. Mark diagnosticOnly, log pre_hdr_sdr.
Neither successful pixel comparison nor no-HUD witness can authorize
private dispatch or publication in this route. No scRGB claim or HDR
layer reconstruction. No new copy in normal non-capture operation.
Correct a stale HUD-source role lead: an unclassified draw (or known
role with unsupported RTV/DSV/MRT) writing a tracked producer target
clears its metadata. Unrelated targets preserve it. Run only during
existing bounded diagnostic frames; no suppression or replay of draws.
Weapon FOV archive keys and four exact historical HUD vertex identities
are not opaque mesh coverage. Record up to 16 distinct actual vertex
shader identities (and PS digest when present) from the sight/bow/laser
roles, or main-depth draws with restricted depth viewport range.
Log actual DSV/main identity relationship, depth-write state, RT count/
format, viewport index/min/max and draw ordinal. Restricted range is
a candidate regardless of Z convention, not a foreground classifier.
No raw addresses, original shader bytes, guessed depth threshold or
live weapon mask. Next use the concrete shader/route evidence to
identify a separable native foreground producer and validate coverage.
WARP regression verifies HDR diagnostic admission and publication
refusal, unknown producer write and unrelated target, viewport bounds.
Private RTX/game not executed. CI pending. 45 settings preserved.
