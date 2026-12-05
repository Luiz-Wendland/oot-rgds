# Native nine-overlay restore/reset integration

`native-overlay-reset-integration.py` is a local integration regression for a
matching sealed player ELF, recipe, authenticated `external-data.bin`, and
donor source. It cross-builds a temporary ARM64 fixture from the production
`native_external_boot.c`/`native_external_load.c` and donor
`overlay_statics.c`; QEMU then authenticates/restores the bundle, snapshots the
nine overlays named by the initializer audit, mutates each complete `.data`
and any present `.bss`, and invokes the donor reset function.

The script uses the production `native_overlay_restore`/`elfmini` readers to
parse the candidate's restore table and to check the candidate/linker ABI before
injection. This intentionally allows different table layouts across source
revisions: select the runtime source tree that produced the supplied sealed
candidate. A mismatch fails before `objcopy` or QEMU.

All copied input and generated code, blobs, linker scripts, and executables live
in a `TemporaryDirectory` and are removed at exit. The repository contains only
the test code and this documentation; do not commit candidate ELFs, recipes,
audits, ROM-derived bundles, or extracted payloads.

Example invocation (replace paths with the matching local inputs):

```sh
python3 tests/native-overlay-reset-integration.py \
  --candidate-elf /private/build/game.elf \
  --recipe /private/build/recipe.json \
  --external-data /private/build/external-data.bin \
  --audit /private/build/audit.json \
  --runtime-root /path/to/matching/source-tree \
  --overlay-statics /path/to/donor/port/src/overlay_statics.c \
  --overlay-table /path/to/donor/port/src_gen/overlay_statics_table.inc \
  --aarch64-cc /path/to/aarch64-linux-gcc \
  --aarch64-objcopy /path/to/aarch64-linux-objcopy \
  --qemu-aarch64 /path/to/qemu-aarch64 \
  --sysroot /path/to/aarch64/sysroot
```

The process sets `RLIMIT_CORE=0` before invoking child processes. It never
installs/deploys the fixture and does not open or modify game saves.


## Native host smoke gate (no QEMU)

Run against the same patched donor used by the ROM-free CI:
```sh
python3 tests/native-overlay-host-fixture.py donor
```
This compiles the real donor overlay_statics.c and the production external
boot/restore translation units, with only a synthetic linker table and
synthetic payload. It exercises authenticated restore before snapshot,
unsealed/missing/tampered bundle rejection without writes, complete .data
restoration including retained non-payload bytes, .bss-only and empty
overlays, unknown VROM, unrelated ranges, repeated resets and cutscene
cache invalidation. It checks the boot ordering in banana_main.c.
The existing ROM-free patched-donor fixture invokes it in CI.

This is not the sealed nine-overlay ARM64 integration above. No production
assets, inventory, trust pin or release baseline are used or modified.
A successful host test does not replace the full matching private ARM64
reference/runtime/recipe audit, real sealed bundle test or clean install.
