# T118 — Standalone HUD evidence, no RTX or game launch
Nine original.GamerProfile.xml files from owner test.zip, v0.46 through
v0.53, independently inspected. All show HelpCrosshair=0,
MapIndicatorEnabled=1, MinimapOpacity=1, HudIndicatorsEnabled=0,
InteractionHUDFeedbacksEnabled=1. Historical, not current user state.
No global HUD field proven. A false HelpCrosshair confirms only the
saved native toggle; a true value with invisible reticle implicates
a different runtime/asset/visibility cause. Need current profile after
native re-enable, ideally before/after snapshots.
Add offline audit/hud_profile_evidence.py, report allowlisted fields
only, bounded XML, reject DTD, no account names/paths/whole profile.
Accept one explicit profile or bounded root discovery; retain
multiple candidates without guessing active account. Optional
reticule inventory uses existing FEU parser, retains ambiguity and
LZO missing status. No asset export/patch, no SDK, no launch, no
new setting. Existing T103 preview is still nondeployable.
Tests exercise native keys, ambiguous profile selection, malicious
DTD refusal, FEU inventory and no original modification. The global
HUD native call SetHudVisible is a research lead, not a verified
runtime binding. Do not implement global HUD by overriding these
individual native preferences: it would not hide all HUD and could
damage the user's settings. Actual HUD/réticule repair remains open.
