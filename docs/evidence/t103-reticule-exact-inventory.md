# T103 — Exact reticule placement inventory and source-pinned preview
Base T102 92170ea. T99 identified h_reticule.feu / CRC64
95366a52efbcfdcd; the actual private FEU is not available here.
T99 guessed a small set of four directional names. Add --inventory
to list literal named simple PlaceObject2 instances, parent sprite,
depth, character, frame, known unsupported timeline tags and action
tag counts; retain imports and tag counts. At most 4096 named
placements and timelines. Not a complete AVM1 runtime analysis.
No write in inventory mode, no archive priority inference.
An explicit --selection JSON on one unpacked --movie requires exact
original SHA256, sprite (null=root), and four distinct literal
depth/character/name triples. No automatic matching by texture or
geometry; still requires a simple single-frame timeline with four
exact placements, no unsupported placement/removal, no reused depth,
no duplicate sprite ID. Only the same alpha-zero edit used by Astra.
Preserve unrelated instances and all other bytes except tag lengths.
Refuse stale source, ambiguous/invalid selection, mixed archive
variants; no game install or menu binding. Script behavior/visual
meaning remain unproven. Existing heuristic remains available.
Run locally:
python audit/reticule_preview.py --data-dir "<data_win32>" --inventory
or
python audit/reticule_preview.py --movie "<h_reticule.feu>" --inventory
Then an explicitly reviewed private selection can be used with
--movie ... --selection ... --private-preview <new directory>.
Tests cover arbitrary literal names, center/scope unchanged, source
mismatch, wrong depth/character/name/sprite, duplicate JSON keys,
unsupported timeline and duplicate sprite. No new game settings.
CI pending; no actual FEU inspection or private game activation.
