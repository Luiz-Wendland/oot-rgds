#!/bin/sh
# Proof of one external-payload ABI, not a game build or release script.
# AARCH64_CC and AARCH64_SYSROOT must be absolute paths.
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
: "${AARCH64_SYSROOT:?Set the GCC sysroot}"
: "${QEMU_AARCH64:?Set the QEMU AArch64 executable}"
prefix=${AARCH64_CC%gcc}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > payload.h <<'EOF'
#include <stdint.h>
struct Fixture {
    const char* self_pointer;
    const uint32_t* runtime_pointer;
    char rom_derived_marker[32];
};
_Static_assert(sizeof(struct Fixture) == 48, "expected LP64 fixture layout");
extern struct Fixture fixture;
extern const uint32_t runtime_word;
EOF
cat > runtime.c <<'EOF'
#include "payload.h"
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

const uint32_t runtime_word = UINT32_C(0x41AB71C0);
int main(int argc, char** argv) {
    const struct Fixture* p = &fixture;
    long page = sysconf(_SC_PAGESIZE);
    FILE* f;
    if (argc != 2 || page <= 0 || (uintptr_t)p % page != 0 || sizeof(*p) > (size_t)page) return 2;
    /* Copy only into the linker-reserved data page; never map executable bytes. */
    f = fopen(argv[1], "rb");
    if (!f) return 3;
    size_t n = fread((void*)p, 1, sizeof(*p), f);
    int next = fgetc(f);
    int ok = n == sizeof(*p) && next == EOF && !ferror(f);
    if (fclose(f) || !ok) return 4;
    if (mprotect((void*)p, (size_t)page, PROT_READ)) return 5;
    /* Verify both relocations before dereferencing either pointer. */
    if (p->self_pointer != p->rom_derived_marker || p->runtime_pointer != &runtime_word) return 6;
    if (*p->self_pointer != 'R' || *p->runtime_pointer != UINT32_C(0x41AB71C0)) return 7;
    return 0;
}
EOF
cat > reserve.ld <<'EOF'
SECTIONS {
  .rgds_external 0x30000000 (NOLOAD) : ALIGN(0x10000) {
    fixture = .;
    . += 0x10000;
  }
}
INSERT AFTER .bss;
EOF
"$AARCH64_CC" -O2 -Wall -Wextra -Werror -fno-pie -no-pie \
  -Wl,-Ttext-segment=0x20000000 -Wl,-T,reserve.ld runtime.c -o runtime
"${prefix}readelf" -W -S runtime | grep -E '\.rgds_external[[:space:]]+NOBITS[[:space:]]+0000000030000000'
# 'Player preparation' for this fixture only: synthetic bytes, never a ROM.
printf '%s' 'ROM-FREE-FIXTURE-SIDECAR-8c92ce' > input
cat > payload.c <<'EOF'
#include "payload.h"
__attribute__((section(".fixture_data")))
struct Fixture fixture = { fixture.rom_derived_marker, &runtime_word, MARKER };
EOF
addr=$("${prefix}nm" runtime | awk '$3 == "runtime_word" {print "0x" $1}')
test -n "$addr"
"$AARCH64_CC" -fno-pie "-DMARKER=\"$(cat input)\"" -c payload.c -o data.o
"${prefix}ld" -Tdata=0x30000000 --section-start=.fixture_data=0x30000000 \
  --defsym="runtime_word=$addr" -e fixture -o private-fixture.elf data.o
"${prefix}objcopy" -O binary -j .fixture_data private-fixture.elf private-fixture.bin
python3 - <<'PY'
from pathlib import Path
marker = Path("input").read_bytes()
assert marker not in Path("runtime").read_bytes()
assert marker in Path("private-fixture.bin").read_bytes()
PY
# Re-create a fresh installation; only the runtime and freshly prepared data go in.
mkdir install
cp runtime private-fixture.bin install/
cd install
run() {
  "$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./runtime "$@"
}
expect_failure() {
  want=$1
  shift
  got=0
  run "$@" || got=$?
  test "$got" -eq "$want"
}
run private-fixture.bin
expect_failure 3 missing.bin
head -c 8 private-fixture.bin > short.bin
expect_failure 4 short.bin
cp private-fixture.bin extra.bin
printf 'x' >> extra.bin
expect_failure 4 extra.bin
cp private-fixture.bin wrong-address.bin
printf '\001' | dd of=wrong-address.bin bs=1 seek=0 conv=notrunc 2>/dev/null
expect_failure 6 wrong-address.bin
printf '%s\n' 'External ARM64 data fixture passed (positive and four negatives)'
