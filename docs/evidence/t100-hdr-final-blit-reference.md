# T100 — HDR Final Blit reference, independent of Latewarp
Base T99 e935859, CI 49291809637 5/5, 81 native Windows tests.
Historical owner archive test.zip, nested FC4-AA-283-20261204-232030.zip
AA-OFF.json.active.json: Final Blit vertex SHA-256
1d73a1a98682adcc439fcfa622f2cb4ed59dead75198b4ebca43e6256bbe1021,
triangle strip (5), no GS/HS/DS, no vertex viewport index output,
viewport zero and one full-size, other three empty. T85/T91 producer
and consumer joins previously could not promote reference with 5 viewports.
Recheck exact VS identity AND DXBC reflection position output/no viewport
index, actual bound shader, no later stages and triangle-strip topology.
Require existing exact PS, same-frame compose-resource join, actual
backbuffer, source format, viewport zero, no depth, overwrite blend,
scissor off, full sample mask bit and query epoch. This is a stronger
reference candidate for existing approximate HDR reconstruction, not
proof of raster coverage, isolated HUD or live warp.
Ordinary scaled Enhanced/Hybrid HDR can now request the same join even
with Latewarp diagnostics off. Query hooks included in full scaled
runtime, cheap per-query overhead remains to measure. Tags established
at shader creation; ordinary D3D11 native/Moteur paths unchanged.
Track writes/opaque execution during HDR capture, clear at frame
boundary; diagnostic 32-frame budget independent of HDR reference.
Do not promote BGRA/multi-viewport capture to Frame Warp publication.
WARP tests exercise viewport/GS/topology rejection and live shader
reflection. No private build or RTX/game execution here.
Correct T99 documentation: T84 owner's report verified synthetic affine
HDR range, not native HDR or latest build. No change to 45 menu settings,
NR temporal policy, native pose producer, viewmodel or reticule.

The archived final draw has four vertices and zero start; the HDR promotion requires a non-indexed Draw(4,0), not any small draw. Shader creation shares one digest with existing quality tagging; render-owner checks precede reads of the HDR frame-local flag. Ordinary quality query observers are now installed at startup so dynamic HDR enabling cannot retroactively claim unobserved query state.
