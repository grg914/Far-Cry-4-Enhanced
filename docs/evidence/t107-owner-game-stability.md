# T107 — Owner T106 game evidence, capture admission and chromatic guard
Owner report FC4-NeuralExecution-61757231cd98-e40e996b.zip: compile
true, 4/4 cases positive, 12 frames each, 48/48, dedicated trace valid.
All 8 group baselines matched; regression_detected=true. Keep live NR
reset-only. Pre static raw mean changes 50937/25083 micro with continuous
versus 0/0 reset; guarded final RGB fingerprints equal on static groups.
Jitter final mean changes post +273/+98 micro; no quality approval.
T106 game exited 0, published 14911, max consecutive 6157, misses128,
fallbacks16, no backend failures or device removal. DX12 DirectComposition
format10 3840x2160 composition=1 hdr=1 frames156001 expanded14845.
sources=0 is last sample, not lifetime count. Reflex Boost applied=2 but
latency report zero, no latency evidence. NR 0% 51.23 FPS p50 19.472,
25% 35.14 FPS p50 28.253, 100% 36.34 FPS p50 27.171. Not controlled
benchmark; all nonzero mixes invoke full NR. No visible face improvement
per owner, screenshots different viewpoints and capture encoding.
Log menu_nr_guard strength=4 limit=3 highlights=0 then highlights=2
then 1: limit stayed 40%, not original 10%. Cannot attribute solely to
highlight selector. Old independent per-channel clipping can distort
the raw correction direction. New guard bounds the entire RGB delta
by strictest relative channel bound and protects candidate peaks as
well as native neighborhood; retains alpha, signed channel bounds and
0% exact bypass. Not proven to remove flicker or improve face detail,
may reduce NR effect further; not an HDR vendor encoding fix. WARP
CPU/GPU parity and portable directional/candidate rejection tests.
Fix proven capture failure: launch explicit capture but saved Latewarp
Off (all zero), no camera/foreground/HUD/FinalBlit reference markers
in owner log. Decouple capture flag from live preference, existing
incompatible mode refusal and publication gates retained. User need
not enable Frame Warp. No activation.
Menu: native input dispatch previously ran before event registration;
register before and after update, deduplicate exact page/dispatcher,
associate synchronous request with page identity rather than global
bool, log capacity refusal. A plausible source of missed clicks, not
verified in game. No new native addresses or row IDs.
Native reticule toggle owner report unresolved; no global HUD option
assumed, no reticule asset or JSON supplied. Keep existing native
settings untouched. Need reticule inventory and game capture with
corrected explicit flag. No proprietary data added, no private build
or new RTX test performed here. Main untouched.
