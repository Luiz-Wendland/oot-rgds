# Phase 3 — Profiles, NATIVE 1024 default, launchers and packaging

Date: 2026-12-25. Branch: `p3/profiles` (base `187bb92`), worktree
`/home/luiz/dev/oot-rgds-phase3/work/wt-profiles`. No hardware, SSH, physical
test, system installation or publication was used.

## 1. NATIVE 1024 — 60 FPS fresh-install default

`port/rgds_settings.c/.h`:

* Fresh options file with a Phase 3 profile active (`RGDS_P3_PROFILE` exported
  by every Phase 3 launcher, or `RGDS_P3_NATIVE_DEFAULT=1`) selects:
  * internal resolution **1024×768** (`RGDS_RESOLUTION=3`, preset index 3);
  * presentation target **60 Hz** (`RGDS_FPS=2`), logic fixed at 20 Hz,
    **3 interpolation poses** per update;
  * two panels (`two_panels=1`), exact effects path, **audio-first ON**,
    **predictive budget OFF**, **dynamic resolution=0**, **frameskip=0**,
    **auto-reduction=0**.
* Stored as the existing `Custom` image (`{1024×768, 60, None, dither=1}`) so
  all existing preset names/labels (`Original`, `Balanced`, `Custom`,
  `Performance`, `Quality`) and existing option IDs/keys are unchanged.
  Compatibility with 20/30/60 Hz and 320/480/640/1024 sizes is preserved.
* **Existing `options.txt` always wins**: load parses saved values over the
  new defaults and never writes the file during load. All unrelated controls,
  audio, remap and filter values are preserved.
* **Legacy/host behavior without the profile env is unchanged** (480×360/60
  Balanced default). This is intentional so existing P2/stable fixtures and
  the `p2_candidate_gate.py` contract remain green; every Phase 3 launcher
  exports the activation env, so a fresh Phase 3 installation gets 1024×768/60.
* Effective query API: `rgds_settings_effective(struct RgdsSettingsEffective *)`,
  `rgds_settings_native_default_active()`, `rgds_settings_effective_profile_name()`
  and `rgds_settings_log_effective()`. When a profile is active, load/apply logs
  `[settings] effective profile=... resolution=1024x768 preset=3 target=60 logic_hz=20 interpolation_poses=3 two_panels=1 effects_exact=1 audio_first=1 budget_admission=0 dynamic_resolution=0 frameskip=0 auto_reduction=0 native_default=1`.
* Model masks: `rgds_settings_set_resolution_mask(0x0f)` (Plus) exposes 1024;
  `0x07` (Original) masks 1024 and keeps 320/480/640 available. Existing
  `platform_settings.c` fallback behavior is untouched: an unavailable saved
  1024 preference on Original is preserved on disk and the effective session
  mode falls back to a prepared 320×240 mode.

## 2. Operational profiles

Source of truth: `tools/phase3/profile_table.py`, mirrored by
`port/p3_profile.c/.h` and the six static launchers in
`tools/phase3/launchers/`.

| Profile | Launcher (Ports menu) | Backend | Notes |
|---|---|---|---|
| `optimized` (recommended) | `Ocarina of Time - Optimized 1024.sh` | SDL | 1024×768/60, audio-first 1, budget 0, exact effects path (`RGDS_P3_SHADER_EXACT=1`, `RGDS_P3_TEXTURE_CONST=0`, `RGDS_P2_GPU_PROBE=exact`). |
| `reference` | `Ocarina of Time - Reference 1024.sh` | SDL | Exact reference toggles: audio-first 0, budget 1, compose clear 1, keep upper depth 1, raw registers 1. |
| `experimental_gles` | `Ocarina of Time - Experimental GLES.sh` | SDL | Experimental shader/texture flags (`RGDS_P3_SHADER_EXACT=0`, `RGDS_P3_TEXTURE_CONST=1`) opt-in. |
| `direct_kms` | `Ocarina of Time - Direct KMS.sh` | Direct KMS opt-in | `RGDS_DISPLAY_KMS=1`; launcher retries once with SDL on backend failure. |
| `max_experimental` | `Ocarina of Time - Max Experimental.sh` | Direct KMS + SDL fallback | Experimental shader flags + KMS opt-in + explicit `RGDS_P2R_BUDGET=1`. |
| `diagnostic` | `Ocarina of Time - Diagnostic.sh` | SDL | `RGDS_P3_DIAG=1`, `RGDS_INPUT_TRACE=1`, `RGDS_DIAG_TRACE=1`; bounded logs copied under `oot-rgds-native/logs/diagnostic/`. |

Every launcher exports the complete flag set (no Cartesian combinations),
including existing runtime flags (`RGDS_P2R_AUDIO_FIRST`, `RGDS_P2R_BUDGET`,
`RGDS_P2R_PRIME_MS=32`, `RGDS_P2R_COMPOSE_CLEAR`, `RGDS_P2R_KEEP_UPPER_DEPTH`,
`RGDS_P2R_RAW_REGISTERS`, `RGDS_P2_GPU_PROBE=exact`) and:

| Flag | Status / owner |
|---|---|
| `RGDS_P3_PROFILE` | Phase 3 launcher/settings/profile module (active). Unknown values fail closed to `optimized`. |
| `RGDS_P3_NATIVE_DEFAULT` | Phase 3 settings fresh-install selector (active). |
| `RGDS_P3_DIAG` | Phase 3 launcher log collection + profile module (active); diagnostic trace marker. |
| `RGDS_P3_SHADER_EXACT` | Planned shader/GLES team contract; exported, inert until integrated. |
| `RGDS_P3_TEXTURE_CONST` | Planned shader/GLES team contract; exported, inert until integrated. |
| `RGDS_DISPLAY_KMS` | Planned display/KMS team contract; exported, inert until integrated (baseline runtime ignores it and runs SDL). |

`port/p3_profile.c/.h` provides `rgds_p3_profile_resolve()` /
`rgds_p3_profile_resolve_env()` / `rgds_p3_profile_format()` recording
`requested`/`valid`/`effective` profile, resolution/target/logic/poses/panels,
display requested/effective, fallback and all effective flags. The core
launcher writes the equivalent `[launcher] profile ...` line at start and on
fallback.

### SDL fallback (no loop)

`direct_kms` / `max_experimental` export `RGDS_DISPLAY_KMS=1`. If the game
exits nonzero (excluding shell/signal codes 126/127/129/130/143), the core
launcher logs `display backend failure status=...; retrying once with SDL
fallback`, sets `RGDS_P3_FALLBACK_ACTIVE=1` and `RGDS_DISPLAY_KMS=0`, logs
`display_requested=kms display_effective=sdl fallback=1`, and runs the game
one more time. The fallback-marker check prevents any retry loop; a second
failure returns its status.

## 3. Launcher, coexistence and first boot

`tools/phase3/phase3-launch.sh` + `tools/phase3/coexist.py` + launchers:

* Fixed experimental root `ports/oot-rgds-plus-1024-phase3/`; refuses symlinked
  root/data, alias to stable `oot-rgds-plus/`, unexpected root name and
  symlinked/non-directory data subpaths before writes.
* Stable `oot-rgds-plus/` is never written. On first launch, if the
  experimental data dir has no save/config state, regular saves (`oot-native.sram`,
  `saves/oot-native.sram`, `.bak.1..3`, legacy `.bak`) and `config/options.txt`
  are copied read-only from stable with atomic temp + hash verify + fsync +
  manifest (`phase3-seed-manifest.json`); failure rolls back only files created
  in that attempt. Existing experimental state is never overwritten.
* Preserves the preparation flow: `prep/prep_ui.py` (ROM `baserom.z64`,
  decompressed cache, `external-data.bin`, recipe/runtime verification, UI),
  `prep_storage.py --sync-saves`, bounded `launch.log` rotation, GPU governor
  restore, panel helper and input-trace marker semantics. No compiler, SDK,
  tools or Internet required on device (bundled Python scripts + Bash utils).
* Missing runtime/recipe exits 2 with log; missing/wrong/incompatible ROM and
  invalid cache flow through the real `prep_ui.py` (status 2, `cache ROM=...`
  logged, failed ROM does not overwrite invalid cache).
* `DIAGNOSTIC` collects bounded text logs/hashes into `logs/diagnostic/`
  (dir 0700, files 0600, ≤256 KiB each), including on prep failure; never ROM,
  saves, cache or credentials.
* `tools/run-oot-banana.sh` was intentionally **not modified**, preserving the
  stable/P2 package flow and existing launcher fixtures.

## 4. Packaging

* `tools/phase3/pack_phase3.py` accepts either:
  * `--elf <sealed game.elf> --recipe <recipe.json> [--seal-report <json>]`, or
  * `--runtime <unsealed runtime.fixed> --link-report <link-report.json> --strip <aarch64-linux-strip>`
    (reuses `native_romfree_package.seal`/`reference_contract`; verifies the
    link receipt and allows a receipt committed at an ancestor of HEAD).
  Output: `--output oot-rgds-plus-1024-phase3-experimental.zip` and optional
  `--report <new-json>`; `--runtime-basis reference-baseline` records that the
  test build used the baseline runtime.
* `tools/phase3/verify_phase3_zip.py` verifies archive integrity, exact member
  closure (no duplicates/traversal/symlink/extra), permissions (755 launchers,
  game.elf, core, coexist; 644 docs/prep/recipe), reviewed source byte match,
  launcher env mapping vs `profiles.json`/profile table, shell/Python syntax,
  ELF AArch64 little-endian ET_EXEC, ROM-free sealed trust/recipe rebinding
  (`native_romfree_package.audit_sealed`), recipe/runtime hash, ranges,
  `NEEDED` whitelist, no `RPATH`/`RUNPATH`/`SONAME`, and absence of
  ROM/save/cache/log/options files. It extracts in a temp path with spaces.
* ZIP layout: six launchers at Ports root + `oot-rgds-plus-1024-phase3/` with
  `game.elf`, `recipe.json`, `prep/`, `THIRD_PARTY_NOTICES.md`, `INSTALL.md`
  (Phase 3), `README-PHASE3.md`, `profiles.json`, `phase3-launch.sh`,
  `phase3_coexist.py`.

### Reference-runtime test note (important)

No final Phase 3 runtime is available in this worktree. The packaging test
therefore uses the **read-only reference baseline runtime**
`/home/luiz/dev/oot-rgds-phase3/reference/baseline-player/runtime.fixed` and
`link-report.json` (plus SDK `aarch64-linux-strip`) sealed into a temporary
directory. It asserts the reference files and
`dist/oot-rgds-plus-phase3-reference.zip` hashes unchanged and records
`runtime_basis="reference-baseline"` + the note in the build report. Sealed ELF
sha256 is the expected baseline `23e3520b401223d3fe5763f132f8661c7a3de22c1ebf32c8f5d8ef7551c8f553`
(asset sections 1006, overlay spans 173, recipe ranges 1179, page 4096, NEEDED
only `ld-linux-aarch64.so.1`, `libSDL2-2.0.so.0`, `libc.so.6`, `libm.so.6`).
This is packaging verification, **not** final runtime reconstruction, device
acceptance or release approval.

## 5. Tests run

All passed offline on 2026-12-25 in this worktree:

* `make test` (all existing fixtures green; log `/tmp/opencode/p3-make-test.log`).
* `python3 tests/prep_launcher_fixture.py`
* `python3 tests/prep_ports_probe_fixture.py`
* `python3 tools/p2_candidate_gate.py`
* `python3 tests/p3_profiles_settings_fixture.py` — new default, existing
  config preservation (bytes unchanged), effective query/log, 20/30/60 and
  four sizes, Plus/Original masks + platform fallback.
* `python3 tests/p3_profiles_module_fixture.py` — C profile table equals
  launcher/Python table, requested/effective, unknown fail-closed, fallback.
* `python3 tests/p3_profiles_launcher_fixture.py` — all six launcher env maps,
  dirs/log lines, stable-save seed without stable changes, KMS→SDL fallback
  exactly once and failure no-loop, diagnostic collection, prep failure/ROM
  message, symlink alias refusal, coexistence rollback.
* `python3 tests/p3_profiles_package_fixture.py` — reference-runtime packaging
  in temp with spaces in paths, ZIP verify, tamper rejection (extra ROM, altered
  launcher, missing ELF, recipe hash, mode, traversal), clean extraction with
  modes, real `prep_ui.py` missing-ROM and wrong-ROM/invalid-cache flows,
  sealed `--elf/--recipe` path, reference files untouched.

## 6. What the lead should run for the final package

After the runtime team delivers the sealed Phase 3 runtime + recipe (or unsealed
runtime + link receipt + strip):

```bash
# Preferred: seal from final link receipt (or use --elf/--recipe for sealed inputs)
python3 tools/phase3/pack_phase3.py \
  --runtime /path/to/final-runtime.fixed \
  --link-report /path/to/final-link-report.json \
  --strip /path/to/aarch64-linux-strip \
  --runtime-basis phase3-runtime \
  --output /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-build-report.json

python3 tools/phase3/pack_phase3.py \
  --elf /path/to/game.elf --recipe /path/to/recipe.json \
  --runtime-basis phase3-runtime \
  --output /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-build-report.json

python3 tools/phase3/verify_phase3_zip.py \
  /path/to/oot-rgds-plus-1024-phase3-experimental.zip \
  --report /path/to/phase3-verify-report.json
```

Then rerun `make test`, the three existing launcher/gate checks above, and the
four `tests/p3_profiles_*_fixture.py` tests.

## 7. Pending integration / limitations

* Replace the reference-baseline packaging test runtime with the final Phase 3
  runtime when available; device-only testing (panels, actual 1024×768/60 FPS,
  KMS, shader flags) remains open.
* Other teams must consume/provide `RGDS_DISPLAY_KMS`, `RGDS_P3_SHADER_EXACT`,
  `RGDS_P3_TEXTURE_CONST` in their modules; until then those profile flags are
  documented inert contracts. `port/p3_profile.c` is not yet in
  `Makefile`/`Makefile.native` (owned by another agent); add it there and call
  `rgds_p3_profile_resolve_env`/`format` at boot if runtime-level profile log is
  desired (launcher and settings effective logs already exist).
* Original RG DS masks 1024×768; existing platform fallback yields 320×240
  effective while preserving the saved preference. A model-aware fresh default
  (e.g. 640×480 on Original) would require updating `platform_settings.c` or
  reordering board detection before settings load, outside this task's allowed
  scope.
* No public release approval, physical validation or FPS claim is made.
