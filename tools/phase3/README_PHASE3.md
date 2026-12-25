# Phase 3 profiles and flags (experimental)

All profiles target the internal **1024×768** resolution at **60 Hz** with
three interpolation poses per 20 Hz logic update on both RG DS panels. The
original RG DS model masks 1024×768 in the runtime (its panels are 640×480);
on that model the existing fallback path applies and the saved preference is
not rewritten. No profile enables automatic resolution reduction, frame skip
or automatic quality reduction. There are six fixed profiles, not a Cartesian
combination of flags; every launcher exports its complete flag set.

| Launcher (Ports menu) | `RGDS_P3_PROFILE` | Backend | Notes |
|---|---|---|---|
| `Ocarina of Time - Optimized 1024.sh` | `optimized` | SDL | **Recommended default.** Audio-first ON, predictive budget OFF, exact effects path. |
| `Ocarina of Time - Reference 1024.sh` | `reference` | SDL | Exact reference policy toggles: audio-first OFF, budget ON, explicit compose clear/keep depth/raw registers ON. |
| `Ocarina of Time - Experimental GLES.sh` | `experimental_gles` | SDL | Opt-in experimental shader/texture flags. |
| `Ocarina of Time - Direct KMS.sh` | `direct_kms` | Direct KMS (opt-in) | Launcher retries exactly once with SDL if the backend fails; never loops. |
| `Ocarina of Time - Max Experimental.sh` | `max_experimental` | Direct KMS + SDL fallback | Experimental shader flags, explicit predictive budget, KMS opt-in. |
| `Ocarina of Time - Diagnostic.sh` | `diagnostic` | SDL | Input/SDL tracing and bounded log collection under `oot-rgds-native/logs/diagnostic/`. |

## Effective environment flags exported by every launcher

Existing runtime flags (consumed now by the current runtime):

| Variable | Optimized | Reference | Experimental GLES | Direct KMS | Max Experimental | Diagnostic |
|---|---|---|---|---|---|---|
| `RGDS_P2R_AUDIO_FIRST` | 1 | 0 | 1 | 1 | 1 | 1 |
| `RGDS_P2R_BUDGET` | 0 | 1 | 0 | 0 | 1 | 0 |
| `RGDS_P2R_PRIME_MS` | 32 | 32 | 32 | 32 | 32 | 32 |
| `RGDS_P2R_COMPOSE_CLEAR` | 0 | 1 | 0 | 0 | 0 | 0 |
| `RGDS_P2R_KEEP_UPPER_DEPTH` | 0 | 1 | 0 | 0 | 0 | 0 |
| `RGDS_P2R_RAW_REGISTERS` | 0 | 1 | 0 | 0 | 0 | 0 |
| `RGDS_P2_GPU_PROBE` | exact | exact | exact | exact | exact | exact |

Phase 3 / planned flags (exported now; inert until the owning module is
integrated, never a claim of working hardware support):

| Variable | Meaning / owner | Optimized | Reference | Experimental GLES | Direct KMS | Max Experimental | Diagnostic |
|---|---|---|---|---|---|---|---|
| `RGDS_P3_PROFILE` | selected profile (launcher/settings) | optimized | reference | experimental_gles | direct_kms | max_experimental | diagnostic |
| `RGDS_P3_NATIVE_DEFAULT` | fresh-install 1024×768/60 default (settings) | 1 | 1 | 1 | 1 | 1 | 1 |
| `RGDS_P3_SHADER_EXACT` | exact shader/effects path (shader/GLES team, planned consumer) | 1 | 1 | 0 | 1 | 0 | 1 |
| `RGDS_P3_TEXTURE_CONST` | experimental texture path (shader/GLES team, planned consumer) | 0 | 0 | 1 | 0 | 1 | 0 |
| `RGDS_DISPLAY_KMS` | direct KMS backend (display/KMS team, planned consumer) | 0 | 0 | 0 | 1 | 1 | 0 |
| `RGDS_P3_DIAG` | diagnostic marker / log collection (launcher + profile module) | 0 | 0 | 0 | 0 | 0 | 1 |
| `RGDS_INPUT_TRACE` | existing input trace | inherited/marker | inherited/marker | inherited/marker | inherited/marker | inherited/marker | 1 |
| `RGDS_DIAG_TRACE` | existing setup UI SDL trace marker | inherited | inherited | inherited | inherited | inherited | 1 |

`direct_kms` and `max_experimental` set `RGDS_DISPLAY_KMS=1`. If `game.elf`
exits nonzero (except shell/signal codes 126/127/129/130/143) the launcher logs
`display backend failure ... retrying once with SDL fallback`, sets
`RGDS_P3_FALLBACK_ACTIVE=1` and `RGDS_DISPLAY_KMS=0`, logs effective
`display_effective=sdl fallback=1`, and runs the game one more time. There is
no loop. Until the KMS module lands, the baseline runtime ignores the variable
and runs normally through SDL.

## Effective settings query and logs

`port/rgds_settings.h` exposes `rgds_settings_effective()` returning the
effective resolution, target Hz, logic Hz (20), interpolation poses (3 for
60 Hz), panels (2), audio-first, predictive-budget, exact-effects, and explicit
zero dynamic-resolution/frame-skip/auto-reduction fields. When a Phase 3
profile is active, loading or applying settings writes a line:

```text
[settings] effective profile=optimized requested=optimized resolution=1024x768 preset=3 target=60 logic_hz=20 interpolation_poses=3 two_panels=1 effects_exact=1 audio_first=1 budget_admission=0 dynamic_resolution=0 frameskip=0 auto_reduction=0 native_default=1
```

The core launcher also logs `[launcher] profile requested=... effective=...
display_requested=... display_effective=... fallback=...` with all effective
flags, and `port/p3_profile.c/.h` provides the same requested/effective
profile table for runtime integration and tests. `RGDS_P3_PROFILE` is
normalized fail-closed: an unknown request logs a warning and uses `optimized`.

## Limitations

* This is an experimental package with the reference baseline runtime in
  offline packaging tests until the final Phase 3 runtime is integrated.
* `RGDS_DISPLAY_KMS`, `RGDS_P3_SHADER_EXACT` and `RGDS_P3_TEXTURE_CONST` need
  the display/KMS and shader/GLES modules from the other Phase 3 teams to have
  observable effects; they are documented contracts, not fabricated features.
* No profile claims measured physical FPS, fidelity approval or public release
  readiness. Target 60 Hz and 3 poses are scheduling targets, not a guarantee
  of panel scanout.
* Diagnostic collection writes only bounded text logs and hashes; never ROM,
  saves, cache or credentials.
