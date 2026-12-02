# v0.46 — supervised full validation campaign

Use the complete kit from the successful v0.46 CI. Close the game and launcher. Extract the ZIP to a new folder, open PowerShell there:

    python full_validation.py "C:\Game\Far Cry 4\bin" --confirm-experimental

The script finds GamerProfile.xml in Documents/My Games/Far Cry 4, or asks for its exact path if ambiguous. You can specify --profile "full path". Keep the normal save(s); gameplay may autosave. Disable profile/cloud sync conflicts before testing. One explicit consent covers temporary profile edits and matching temporary DLL cleanup. No original game binary or save files edited by the script. Use offline SOLO only. Never enter PvP, Overrun or co-op with the diagnostic installed.

One campaign, up to ten launches: main Kyrat baseline, Valley of the Yetis baseline, Escape from Durgesh Prison solo baseline, optional Hurk Deluxe and Syringe mission, then Kyrat AA mode 0 request, nested quality resolution request, experimental root subresolution request, FOV 1.75 request, Ultra quality request. Same Kyrat save/landmark for all main phases. Each phase starts from the same original profile. Skip unavailable content rather than mislabeling a report. No need to repeat the standalone RTX test. Use 1200 Present intervals by default, five-second countdown after pressing Enter. Keep playing during the capture. Confirm content identity after closing each game. FOV and quality judgments are observations, not verified engine settings.

At 3840x2160 the default internal extent requested is 2560x1440 (or half if nested fields already match). These are hypotheses; engine may ignore them. AA 0 is also a hypothesis. Ultra only changes existing recognized fields, not beyond-stock LOD. Existing profile must be custom with supported XML shape, no preexisting experimental root fields. If the profile does not meet prerequisites, stop rather than guess.

The tool writes a backup and recovery.json locally before any profile changes, restores the original bytes and verifies SHA-256, and removes only the diagnostic DLLs matching its receipt after the game is closed. It never includes the original profile or recovery.json in the ZIP. Preserve the campaign directory until restoration is verified. For interrupted cleanup:

    python full_validation.py "C:\Game\Far Cry 4\bin" --confirm-experimental --recover "path to fc4-validation folder"

If a launch fails or capture times out, close the game, keep the logs, and continue/skip as instructed. If interrupted while game remains open, recovery is manual; never force-close game. Return only fc4-validation-*.zip (review logs before sharing). Not a final DLSS build: identity traces and shader declarations cannot establish depth/motion encoding, jitter or HUD separation by themselves; no Reflex/HDR/DLSS activation. Multiplayer compatibility untested. All reports labelled by user confirmation rather than assumed campaign identity. Full validation of final integrated rendering requires a future actual integrated build; this campaign consolidates currently implementable diagnostic tests.
