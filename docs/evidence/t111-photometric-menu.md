# T111 — Explicit experimental photometric NR menu
Base T110 fbd6b9e. Existing IDs 0..44 unchanged; append five persisted
controls 45..49 (50 total): rendering method Classic/Photometric,
internal model intensity, local structure, local tone (0..100%),
skin structure (Auto or 0..100%). Default Classic; model defaults
match T109 (1,1,0,-1), old INI unchanged. Method switch requests
existing clean restart on Hybrid Menu; live tuning captured atomically
per frame and resets SR once on change. No change to NR temporal reset
policy. Separate from existing output mix, variation bound, protection.
Select T109 encode/resolve only by explicit opt-in on active NR Pre/Post
in supported Quality Enhanced/Hybrid scene-linear routes. Moteur LDR
keeps Classic and reports requested/effective; no double tone mapping.
No Reflex/Frame Warp dependency. No new mode admission, no new SDK
requirements. Standalone campaign keeps deterministic T109 tuning.
Private RTX proof still pending; existing T106 does not qualify this
path. Model keys observed in community source, no guarantee driver
honors all of them. Fixed white 1, no adaptive exposure or model scale.
Do not advertise production quality. Portable all-pair persistence
and tuning tests; actual game private compile still required.
