# T87 — Live NR guard controls
Preserve IDs 0..41; append 42 intensity (0/25/50/75/100), 43 per-channel
limit (5/10/20/40%), 44 highlights (strong/standard/light). Shared settings
for all routes using experimental NR; no independent NR SDK strength key.
Defaults 25%, 10%, standard = T86 HDR envelope. Highlight fade intervals
in input RGB units: .25..75, .5..1, .75..1.5 (strong start .25 end .75).
The limit multiplies strength and fade. Cannot disable protection entirely.
Applies to LDR FP16 Moteur as well (previously raw NR, now guarded).
One atomic packed snapshot per evaluation; four D3D12 root constants;
no new per-frame allocation, no environment races, no SDK preset guess.
0% skips NR evaluation and copies reference through private same-size
resources; retains allocated feature, transport and guide work; mode Off
requires restart for complete cost removal. Settings change resets SR
history once; NR remains reset-only, no claim of temporal fix.
Save/migrate via existing INI validation. Tests cover row IDs, round-trip,
defaults/ranges and 60 guard combinations. No change to 42 existing IDs,
native non-NR paths or Reflex. Actual private shader compile/RTX/game
not run here. Public CI pending.
