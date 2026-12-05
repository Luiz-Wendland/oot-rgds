# Close P0 with a frozen private candidate

Use the existing local BananaOS 0.6.0 ARM64 Bootlin SDK, pinned MIPS donor
toolchain, and your own verified USA 1.0 ROM. No QEMU, remote ROM transfer,
installed game, or save access is required for this procedure. Do not use
Ubuntu's ROM-free census compiler as a replacement for the target SDK.
Use a clean checkout of `feat/unified-candidate` and a fresh private
workspace outside both source repositories.

## 1. Collect

```sh
python3 tools/native_p0_candidate.py collect \
  --workspace "$HOME/dev/oot-p0-candidate-private" \
  --donor "$HOME/dev/oot-3ds-reference" \
  --rom "$OOT_USA10_ROM" \
  --cc "$BANANA_CC" --objcopy "$BANANA_OBJCOPY" \
  --sdl-cflags="$BANANA_SDL_CFLAGS" --sdl-libs="$BANANA_SDL_LIBS" \
  --jobs 8
```

If MIPS binutils are not automatically found, supply
`--mips-binutils-prefix` with the previously verified host prefix.
The command uses the existing full extraction, two-pass plan, private
native-elf and native-external-player paths. Autosave is not compiled
in. It checks the build stamp, link parity, compiler identity, and the
1,006 + 173 counts, then derives every region from the retail ROM and
compares overlay bytes against both links. All outputs remain in the
private workspace. On error it stops and preserves the first failing stage.

## 2. Independent review (mandatory for a new build hash)

Read private `review.json`, `audit.json`, `coverage.json`, both recipe
observations and `collected.json`. These are NOT approval. Review removed,
added, changed and relocated initializer/reservation identities separately.
Address relocation and source commit changes do not justify discarding
per-symbol identity checks. Do not infer provenance from count equality.

If complete and independently approved, a separate review commit may
update ONLY the pinned baseline contract and the BASELINE_SHA256 value in
the existing gate. Keep prior known-good evidence historical, not fabricated.
Do not weaken counts or verification, and do not copy observed records
blindly. A change to other production files requires a fresh collection.
Freeze the unsealed ELF from step 1: rebuilding after the review commit
would embed a different source SHA and invalidate its approval.

## 3. Finish only the approved frozen candidate

```sh
python3 tools/native_p0_candidate.py finish \
  --workspace "$HOME/dev/oot-p0-candidate-private" \
  --strip "$BANANA_STRIP"
```

This rehashes the collection, requires the exact approved inventory and
candidate SHA through the production gates, independently regenerates the
overlay recipe, seals and audits the private ZIP, and extracts it in a
new local directory. The actual packaged preparation scripts reconstruct
and verify the complete payload from only the retail ROM. There are no
developer-generated caches in that extraction. It requires a 4 KiB page
Linux host, matching the pinned BananaOS target. The output result.json
records hashes and audit counts, not physical success.

Do not push or attach the private ELF, ROM, build tree, recipe, audit,
payload, ZIP, maps or captures. Share only the source revision, stage,
counts, hashes and sanitized diagnostics. Even a successful finish leaves
the physical clean-install/boot, two-screen touch, audible audio, save
and performance checks, and redistribution-rights review pending.
Do not replace the approved physical installation.

