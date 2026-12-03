# v0.55 — consolidated focused temporal evidence

CI168 5/5 passed including WARP full-surface statistics, intervening binding
leads and synthetic compiled vertex-position dependencies. This kit is an
experimental read-only rendering diagnostic, NOT DLSS/DLAA or a game release.

Run from the extracted v0.55 kit folder in PowerShell, with the game closed:

    python full_validation.py "C:\Game\Far Cry 4\bin" --focused --dense-surface --frames 1200 --confirm-experimental

One launch only, main Kyrat campaign offline. The tool backs up and temporarily
requests AA off and two-thirds internal resolution through GamerProfile.xml,
then installs three temporary project DLLs after consent. Load a normal
single-player save, choose a scene with fixed geometry and visible moving
objects, press Enter to trigger after the five-second countdown, return to
the game and rotate/walk until capture completes. Close the game completely
and confirm the requested content. Return only the generated results ZIP.
Keep the original output directory for recovery. Do not upload the backup
GamerProfile.xml. On interrupted cleanup use the existing --recover path
with the campaign directory after closing the game.

The optional dense surface mode explicitly requests one full depth/motion
readback (cap 8,388,608 pixels) and bounded direct output-binding leads, no full
images exported. Child-process flags are scoped to the requested focused
launch; inherited stale flags are cleared. The summary distinguishes
requested coverage from successful capture and includes availability of
position dependency candidates and counts if reported. The default mode
does not enable dense readback. No need to repeat the spatial preview, DLC
campaign or standalone RTX test just for this diagnostic.

A successful capture does not establish actual raster jitter, last writer,
dense semantic motion, HDR encoding, native menu registration or DLSS
evaluation. Position dependencies are conservative static candidates.
All activation gates remain disabled. A real game test is required to
interpret any captured candidates. CI169 passed 5/5 (37/37 native Windows tests). Exact validated artifact:
https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/47053525308/artifacts/15694215957 .
Do not use older kits for this option.
