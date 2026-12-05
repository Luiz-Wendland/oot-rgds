# Installation — Ocarina of Time RG DS Plus

Technical review candidate for Anbernic RG DS Plus on BananaOS (AArch64,
0.6.0 SDK; earlier builds played on 0.6.0.1). No ROM or prepared cache included.
Not a compatibility guarantee for other devices/firmware. Python 3 and the
firmware SDL2/GLES libraries are required; no kernel changes are needed.

## Install or update

1. Close the game. Back up the existing oot-rgds-plus directory, especially
   the ROM, oot-rgds-native/config, oot-rgds-native/saves and the active
   oot-rgds-native/oot-native.sram (including backups), if present.
2. If downloading a GitHub Actions artifact, extract its outer archive,
   then the inner oot-rgds-plus-p2-candidate.zip into the BananaOS Ports
   directory. Keep the supplied Ocarina of Time.sh and oot-rgds-plus/
   together. Overwrite only supplied package members; do not delete the
   existing data tree or mix the ELF and recipe from different builds.
3. Place your own matching USA 1.0 N64 ROM, named baserom.z64, alongside
   game.elf inside oot-rgds-plus/. The first launch verifies and prepares
   assets locally. Keep the device powered during preparation.
4. Use Ocarina of Time in Ports. An unchanged valid cache skips rebuilding;
   an updated runtime can legitimately require a new verified cache.
   Do not delete your saves or settings to repair the cache.

## Play and settings

F2 + Start opens settings. L/R changes tabs, D-pad navigates, A edits,
B goes back/cancels, Start applies. F1 + Start exits normally.
Original: 320x240/20 target. Recommended: 320x240/60 target.
My setup: your last applied non-factory image settings. No preset resets
volume, controls or gameplay preferences. The higher resolutions are
optional, and presentation targets are not guaranteed physical FPS.

Save normally in the game, then exit before removing the SD card.
Do not run two instances against the same data directory. No save states
or autosave in the normal package.

## Troubleshooting and final acceptance

Check oot-rgds-plus/oot-rgds-native/logs/launch.log for a failed launch.
Record the firmware version, build identity and resolution. Do not upload
the ROM, cache, full game data directory or saves. Share only necessary
logs after checking them for personal paths.
Verify cold/warm start, lower touch, menu and personal-preset recall,
one explicit save/reload and lid close/open. Report any regression.
The exact device test and redistribution review are separate from CI.
See THIRD_PARTY_NOTICES.md for credits and licensing limitations.
