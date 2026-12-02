# v0.41 — active pixel shader discovery

The first actual v0.40 capture succeeded but yielded zero temporal bindings and zero camera samples. The 1473 PS creation records alone cannot identify which shaders execute. See the aggregate audit/dunia-first-capture.json. The autonomous RTX test has already passed; do not repeat it for this diagnostic.

The v0.41 kit adds a separate .active.json inventory. It observes the actual PS binding at the first 100000 nonempty direct draws on the selected immediate context after enabling capture. It counts unknown and null PS bindings separately; known identities retain digest, submitted draw count and first ordinal. For each identity, the first small (at most six elements, one instance) draw with a single full-viewport mip-zero RTV and at least one sampled 2D/2DMS input records target extent/sample count/typed format and slots t0–t7. No texture contents or resource references are retained. The small draw filter is a candidate for full-screen postprocess, not proof of coverage or semantics. The capture is independent of the exact temporal signature gate; no rendering changes. Registry saturation, indirect/deferred work and budget truncation remain limitations. See previous v0.40 documentation in the repository for the existing camera, temporal and compute sidecars.

Use the complete fc4-experimental-diagnostic-v0.41-windows-x64 artifact from a fully successful CI. Close the game and launcher; uninstall previous diagnostic with its matching receipt/tool first. Do not overwrite another mod. On Windows with Python 3:

    python diagnostic_session.py check "C:\Game\Far Cry 4\bin"
    python diagnostic_session.py guided "C:\Game\Far Cry 4\bin" --confirm-experimental --frames 3600

Use only explicitly accepted offline single-player. Load actual gameplay before the marker; keep graphics settings unchanged. Capture, close game and launcher, confirm cleanup. Return the new JSON, .active.json, .camera.csv, .compute.csv, .shaders.csv, .hooks.log and .bridge.log. Also provide the current GamerProfile.xml (RenderProfile AA mode), since the previous report does not establish the actual graphics setting. If report missing, keep logs. Do not repeat an identical v0.40 run. Recovery after closing game:

    python diagnostic_session.py uninstall "C:\Game\Far Cry 4\bin" --confirm-experimental

No DLSS or HDR activated in FC4. No original game files modified.
