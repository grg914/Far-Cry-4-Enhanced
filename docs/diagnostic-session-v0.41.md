# v0.41 — active pixel shader discovery

The first actual v0.40 capture succeeded but yielded zero temporal bindings and zero camera samples. The 1473 PS creation records alone cannot identify which shaders execute. See the aggregate audit/dunia-first-capture.json. The autonomous RTX test has already passed; do not repeat it for this diagnostic.

The v0.41 kit adds a separate .active.json inventory. It observes the actual PS binding at the first 100000 nonempty direct draws on the selected immediate context after enabling capture. It counts unknown and null PS bindings separately; known identities retain digest, submitted draw count and first ordinal. For each identity, the first small (at most six elements, one instance) draw with a single full-viewport mip-zero RTV and at least one sampled 2D/2DMS input records target extent/sample count/typed format and slots t0–t7. No texture contents or resource references are retained. The small draw filter is a candidate for full-screen postprocess, not proof of coverage or semantics. The capture is independent of the exact temporal signature gate; no rendering changes. Registry saturation, indirect/deferred work and budget truncation remain limitations. See previous v0.40 documentation in the repository for the existing camera, temporal and compute sidecars.

Use the complete fc4-experimental-diagnostic-v0.41-windows-x64 artifact from a fully successful CI. Close the game and launcher; uninstall previous diagnostic with its matching receipt/tool first. Do not overwrite another mod. On Windows with Python 3:

    python diagnostic_session.py check "C:\Game\Far Cry 4\bin"
    python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 3600

Use only explicitly accepted offline single-player. Load actual gameplay before the marker; keep graphics settings unchanged. Capture, close game and launcher, confirm cleanup. Return the new JSON, .active.json, .camera.csv, .compute.csv, .shaders.csv, .hooks.log and .bridge.log. Also provide the current GamerProfile.xml (RenderProfile AA mode), since the previous report does not establish the actual graphics setting. If report missing, keep logs. Do not repeat an identical v0.40 run. Recovery after closing game:

    python diagnostic_session.py uninstall "C:\Game\Far Cry 4\bin" --confirm-experimental

No DLSS or HDR activated in FC4. No original game files modified.

## Confirmed profile and next controlled AA trial

CI 89 passed: https://github.com/grg914/Far-Cry-4-Enhanced/actions/runs/46991927845#artifacts . User profile and GFXSettings both report AA=6; the latter gives only integer range 0..6, no labels. Do not infer its enum mapping from the menu order. Output 3840x2160 at 144 Hz, FOVScaleFactor=1.5, D3D11, async shader loading enabled; nested quality size 1280x720 is not evidence of internal rendering. Back up the profile, note the initial actual in-game AA label, select TXAA 2x explicitly in the graphics menu if available, apply and exit, keep all other settings unchanged. If unavailable, leave AA unchanged and report its actual label. Then perform the v0.41 capture in the same save, and include the updated GamerProfile.xml with the report. A different mode is a controlled trial, not a direct identical-settings comparison with v0.40. Restore the original setting afterward. No manual enum edits. No RTX retest required.
