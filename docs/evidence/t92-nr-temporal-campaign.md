# T92 — Isolated NR reset/continuous qualification
Live NR Reset=1 unchanged; explicit private factory only.
Four processes: pre/post x reset every frame/continuous. Six synthetic
FP16 HDR frames each: three static, explicit reset on hard cut, three
static. Zero motion/jitter; exact existing pinned runtime and keys.
Raw NR readback before guard measures invalid/poison, lit, highlights,
changed pixels, mean/max absolute RGB difference in millionths of scene
units. Cut excluded. Post-SR input may vary with SR history. Independent
D3D11 return audit and input preservation on every frame.
Positive means execution only, not proof that the SDK consumed history
or temporal quality. No live changes, no additional menu settings.
Strict parser requires exact reset schedule, 6 raw/6 return/6 SR audits,
bounded metrics and one terminal marker. Use run_neural_execution.ps1
-ConfirmPrivateLicense -NrTemporalCampaign (existing pinned paths).
No repeated Latewarp tests. Private compile/RTX pending; motion/jitter
and game quality remain open. Viewmodel and independent late pose unchanged.
