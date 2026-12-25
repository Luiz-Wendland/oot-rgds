# Ocarina of Time RG DS — Phase 3 experimental 1024 package

This is an **experimental Phase 3 package**, installed beside the stable
`oot-rgds-plus/` installation. It contains no ROM, saves, cache or credentials.
Provide your own matching USA 1.0 N64 ROM (`baserom.z64`). Never upload your
ROM, saves, cache or full data directory.

## Install into BananaOS Ports

1. Exit any running game and make an independent backup of the existing
   `oot-rgds-plus/` folder, including the ROM, saves and `oot-rgds-native/`.
2. Extract `oot-rgds-plus-1024-phase3-experimental.zip` into the BananaOS
   Ports directory. It creates:

   ```text
   Ocarina of Time - Optimized 1024.sh      (recommended)
   Ocarina of Time - Reference 1024.sh
   Ocarina of Time - Experimental GLES.sh
   Ocarina of Time - Direct KMS.sh
   Ocarina of Time - Max Experimental.sh
   Ocarina of Time - Diagnostic.sh
   oot-rgds-plus-1024-phase3/
     game.elf
     recipe.json
     INSTALL.md
     README-PHASE3.md
     THIRD_PARTY_NOTICES.md
     profiles.json
     phase3-launch.sh
     phase3_coexist.py
     prep/
   ```

   Keep the six launchers beside `oot-rgds-plus-1024-phase3/`. The package
   folder name is fixed; the stable `oot-rgds-plus/` folder is never written.
3. Place your own USA 1.0 `.z64` ROM as
   `oot-rgds-plus-1024-phase3/baserom.z64`. Keep the device powered during
   first-run verification/preparation. No compiler, SDK or Internet is needed
   on the device; preparation uses the bundled Python scripts and cache.
4. Launch **Ocarina of Time - Optimized 1024** from the Ports menu. The
   recommended profile is 1024×768 at 60 Hz with SDL, 3 poses per 20 Hz logic
   update, exact effects path, audio-first ON, predictive budget OFF and no
   automatic resolution/frame-skip reduction. Other profiles are opt-in
   experimental choices described in `README-PHASE3.md`.

## Coexistence with the stable installation and saves

The experimental tree is isolated:

```text
oot-rgds-plus-1024-phase3/
  baserom.z64                 (your ROM; never copied into the package)
  game.elf
  recipe.json
  oot-rgds-native/
    config/options.txt
    oot-native.sram
    saves/oot-native.sram
    saves/oot-native.sram.bak.1..3
    cache/
    logs/
      launch.log
      diagnostic/               (Diagnostic profile only; bounded text logs)
```

* The stable `oot-rgds-plus/` tree is opened read-only at most. The
  experimental launcher never writes package files, saves, config or cache into
  it.
* On the first experimental launch, if `oot-rgds-plus-1024-phase3/oot-rgds-native`
  has no save/config state and a stable install has regular saves/config, those
  files are copied into the experimental tree with atomic temp-file, hash
  verification, fsync and rollback of newly created files on failure. A record
  is written to `oot-rgds-native/phase3-seed-manifest.json`. Once experimental
  state exists, no import or overwrite is performed.
* `config/options.txt` is never rewritten on load. Existing user settings
  (resolution, controls, audio, custom image) win over the new NATIVE 1024
  defaults; only a fresh experimental installation with no options file starts
  at 1024×768/60.
* Rollback is simple: exit the game normally and launch the stable
  `Ocarina of Time.sh` from Ports; or delete/restore the experimental folder
  from your independent backup. Never delete saves to repair a cache.
* The canonical save is `oot-rgds-native/saves/oot-native.sram`; the active
  image is `oot-rgds-native/oot-native.sram`. The normal preparation code
  rotates up to three previous canonical images. Use the game's normal exit and
  do not run two instances against the same data directory.

## ROM and cache diagnostics

* Missing `baserom.z64`: the preparation UI reports `ROM NOT FOUND` and exits
  with status 2; the launcher logs `preparation failed status=2`.
* Wrong byte order/region/revision or checksum mismatch: the preparation UI
  reports `WRONG ROM`/`INCOMPATIBLE ROM` and exits with status 2; the cache is
  not touched.
* A valid existing cache is verified before launch and reused without
  reconstruction. Interrupted preparation is recovered safely; an outdated or
  corrupt cache is rebuilt only after the ROM is verified.
* Phase 3 test/build evidence uses the reference baseline runtime until the
  final Phase 3 runtime is integrated; this package is not a physical-device or
  public-release certification.

See `README-PHASE3.md` for profiles, flags, planned module flags and
limitations. Share only reviewed log excerpts from `logs/launch.log` or
`logs/diagnostic/`; never share the ROM, saves, cache or the whole folder.
