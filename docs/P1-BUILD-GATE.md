# P1 full-build stop gate

Do not start P1.5 while P1.4 is only ROM-free validated.

At source 26f4debf8c81e7acf8b5651af999da6775271ba5, workflow run
47454637798 completed both jobs. The ARM64 census compiled 322/718
translation units; 396 required generated inputs, and the partial link
had 1656 unresolved references outside linker-script names. The result
is **partial**, not a private link or a device pass. Previous red run
47453975931 failed applying the patch series; 444f2e2 fixed it.
These observations do not automatically validate newer commits.

## Diagnostic versus approval

The CI job is explicitly ROM-free diagnostics. Its report contains
source_commit and validation.status, complete_source_census and
full_build_verified (always false). Expected missing generated
inputs emit a warning and only exit zero in explicit diagnostic mode.
The CLI default fails closed on blocked coverage (2), and actual
compilation/partial-link failures exit 1 even in diagnostic mode.
No generated assets, fake headers or symbol stubs are added to hide
blockers. Full source coverage alone still cannot prove a game link.

## Real local private build

From the exact P1 checkout, use the previously approved BananaOS
0.6.0 ARM64 compiler, SDL flags, pinned donor and MIPS tools. Use your
own USA 1.0 ROM (the existing build script validates MD5 and size).
The fresh worktree must be outside both repositories; no remote ROM
transfer, token creation, upload, installation or QEMU.

```sh
python3 tools/native_p0_candidate.py collect \
  --workspace "$HOME/dev/oot-p1-private" \
  --donor "$HOME/dev/oot-3ds-reference" \
  --rom "$OOT_USA10_ROM" \
  --cc "$BANANA_CC" --objcopy "$BANANA_OBJCOPY" \
  --sdl-cflags="$BANANA_SDL_CFLAGS" --sdl-libs="$BANANA_SDL_LIBS" \
  --jobs 8
```

Use --mips-binutils-prefix if required. This is the existing complete
private build pipeline, not the census: actual extraction, MIPS
reference, asset plan, full ARM64 link and matching external-player
link with loader-table verification. Autosave is disabled as in P0.
After successful links and SDK/identity checks it records
linked-build.json locally, before the independent inventory review.
No receipt is produced by a ROM-free build. A failure after receipt
creation still blocks packaging; do not ignore it. Check the exact
source and frozen hashes independently:

```sh
python3 tools/native_p0_candidate.py verify-link \
  --workspace "$HOME/dev/oot-p1-private"
```

This verifies the frozen files, matching source/donor/build stamp,
layout and approved compiler comment. It is local build evidence,
not a signed remote attestation. Do not share private binaries, ROM,
assets, audit or recipes. Share only the printed revision, code-object
count, runtime hash, failed stage and sanitized diagnostics.

Even a private link pass does not approve a ZIP or device play. The
original independent baseline and counts remain unchanged, and a
new binary requires the existing review/seal procedure in
P0-PRIVATE-CANDIDATE.md. After link/provenance acceptance, validate
boot, save selection, Kokiri, both screens/touch, shadows, fog,
transparency, and actual 320x240 60 FPS with GPU_ACTIVE on the device.
Do not progress P1 by citing a green diagnostic job alone.

## First complete private link (P1.4 source)

Private input repository workflow [47456437422](https://github.com/Luiz-Wendland/oot-private-input/actions/runs/47456437422) completed successfully for exact source af1fcbe7a18aca7118ee6846097cee34238d2af8 (tree c942591474780d871c35b61e2699477b8fff61b1). The isolated build branch reconstructed all 287 source files and the original commit, verified the USA 1.0 MD5, pinned BananaOS 0.6.0 firmware, Bootlin compiler identity and target SDL link, then used the existing complete private collector. It reports 720 code objects, runtime SHA-256 52b9d96ae622635dbc6a0a9e8ed64fb5f98ddec6b9b31e3ce6f7f6bc2461b4b5, private_full_link_verified, and collection independent_review_required, exit 0. Neither private ELF nor ROM or audit was uploaded; temporary output was removed. This is a full-link result for that source, not a package, physical boot or FPS result.

The separate donor visual run [47458485433](https://github.com/Luiz-Wendland/oot-rgds-native/actions/runs/47458485433) failed with both center and corner D24=0 in the SHOW_ACTORS mask fixture. The pinned donor src/code/z_rcp.c initializes the blend color to alpha 8; the synthetic display lists had omitted that command, so the new inclusive register-driven threshold legitimately accepted alpha zero. The follow-up fixture restores the actual setup command and explicitly tests reference zero and 75 (above the outer mask alpha 74), direct and replay, before testing both normal masks. No production behavior is changed. This failure must not be ignored; run the full real-donor GLES test on the current branch before further graphics changes. Keep the historic baseline untouched.
