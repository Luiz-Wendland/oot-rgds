#!/bin/sh
# AARCH64_CC=... QEMU_AARCH64=... AARCH64_SYSROOT=... sh tests/native-external-load.sh
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
: "${QEMU_AARCH64:?Set QEMU AArch64}"
: "${AARCH64_SYSROOT:?Set the AArch64 sysroot}"
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > test.c <<'EOF'
#include "native_external_load.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

extern unsigned char first[4], second[6];
const RgdsExternalRange gRgdsExternalRanges[] = { {first, 4}, {second, 6} };
const size_t gRgdsExternalRangeCount = 2;

#ifdef BOOT_FIXTURE
unsigned char overlay[4] __attribute__((section("ovld_ovl_Test"))) = { 'O', 'V', 'L', 'Y' };
int main(int argc, char **argv) {
    assert(argc == 2);
    int external_overlay = !strcmp(argv[1], "overlay");
    int accepted = external_overlay || !strcmp(argv[1], "sealed");
    memcpy(first, "....", 4);
    memcpy(second, "......", 6);
    if (external_overlay) assert(!memcmp(overlay, "\0\0\0\0", 4));
    assert(PortRgds_ExternalBoot() == (accepted || !strcmp(argv[1], "resident")));
    assert(!memcmp(first, accepted ? "ABCD" : "....", 4));
    assert(!memcmp(second, accepted ? "EFGHIJ" : "......", 6));
    assert(!memcmp(overlay, "OVLY", 4));
    return 0;
}
#else
static unsigned char expected[154];
static const unsigned char id[32] = { [0] = 123, [31] = 77 };
static int exact(const void *data, size_t size, void *unused) {
    (void)unused;
    return size == sizeof(expected) && !memcmp(expected, data, size);
}
static void untouched(void) {
    assert(!memcmp(first, "....", 4) && !memcmp(second, "......", 6));
}
int main(void) {
    const RgdsExternalRange reversed[] = { {second, 6}, {first, 4} };
    unsigned char data[sizeof(expected) + 1];
    FILE* f = fopen("input", "rb");
    assert(f && fread(expected, sizeof(expected), 1, f) == 1 && fclose(f) == 0);
    memcpy(first, "....", 4);
    memcpy(second, "......", 6);
    assert(PortRgds_ExternalBytes(gRgdsExternalRanges, 2) == sizeof(expected));
    assert(PortRgds_ExternalBytes(reversed, 2) == 0);
    memcpy(data, expected, sizeof(expected));
#define RUN(n) PortRgds_ExternalRestore(data, (n), 65536, id, gRgdsExternalRanges, 2, exact, NULL)
    assert(RUN(sizeof(expected) - 1) == RGDS_EXTERNAL_LENGTH);
    assert(RUN(sizeof(expected) + 1) == RGDS_EXTERNAL_LENGTH);
    untouched();
    data[16] ^= 1;
    assert(RUN(sizeof(expected)) == RGDS_EXTERNAL_IDENTITY);
    data[16] ^= 1;
    data[96] ^= 1; /* second destination changed: first must also stay untouched */
    assert(RUN(sizeof(expected)) == RGDS_EXTERNAL_RANGE);
    data[96] ^= 1;
    data[sizeof(expected) - 1] ^= 1;
    assert(RUN(sizeof(expected)) == RGDS_EXTERNAL_PROVENANCE);
    untouched();
    data[sizeof(expected) - 1] ^= 1;
    assert(RUN(sizeof(expected)) == RGDS_EXTERNAL_OK);
    assert(!memcmp(first, "ABCD", 4) && !memcmp(second, "EFGHIJ", 6));
    return 0;
}
#endif
EOF
cat > layout.ld <<'EOF'
SECTIONS {
    .rgds_asset_fixture1 0x30000000 (NOLOAD) : { first = .; . += 4; }
    .rgds_asset_fixture2 0x30010000 (NOLOAD) : { second = .; . += 6; }
}
INSERT AFTER .bss;
EOF
python3 - <<'PY'
from hashlib import sha256
from pathlib import Path
from struct import pack
a, b = b'ABCD', b'EFGHIJ'
identity = bytes([123]) + bytes(30) + bytes([77])
Path('input').write_bytes(pack('<8sII32s', b'RGDSXP1\0', 65536, 2, identity)
                         + pack('<QQ32s', 0x30000000, len(a), sha256(a).digest())
                         + pack('<QQ32s', 0x30010000, len(b), sha256(b).digest())
                         + a + b)
PY
"$AARCH64_CC" -std=c11 -O2 -Wall -Wextra -Werror -fno-pie -no-pie \
  -Wl,-Ttext-segment=0x20000000 -Wl,-T,layout.ld -I"$root/port" \
  test.c "$root/port/native_external_load.c" -o fixture
"$QEMU_AARCH64" -L "$AARCH64_SYSROOT" ./fixture
printf '%s\n' 'ARM64 external loader: both ranges restored; rejected inputs left both untouched'

build_boot() {
  "$AARCH64_CC" -std=c11 -O2 -Wall -Wextra -Werror -fno-pie -no-pie -DBOOT_FIXTURE \
    -Wl,-Ttext-segment=0x20000000 -Wl,-T,layout.ld -I"$root/port" "$@" \
    test.c "$root/port/native_external_load.c" "$root/port/native_external_boot.c" "$root/port/native_external_auth.c" "$root/port/native_external_file.c"
}
run() {
  "$QEMU_AARCH64" -L "$AARCH64_SYSROOT" "$@"
}
digest() {
  sha256sum "$1" | cut -d' ' -f1 | xxd -r -p
}
le32() {
  printf '%02x%02x%02x00' "$(($1 & 255))" "$((($1 >> 8) & 255))" "$((($1 >> 16) & 255))" | xxd -r -p
}

build_boot -o resident
build_boot -Wl,--defsym=__rgds_external_boot=gRgdsExternalBootTrust -o unsealed
run ./resident resident
run ./unsealed rejected 2> boot.log
grep -F 'trust record is not sealed' boot.log

page_size=$(getconf PAGESIZE)
cp input original
le32 "$page_size" | dd of=original bs=1 seek=8 conv=notrunc status=none
digest unsealed | dd of=original bs=1 seek=16 conv=notrunc status=none
{ le32 "$page_size"; digest unsealed; digest original; } > trust
"${AARCH64_CC%gcc}objcopy" --update-section .rgds_boot_trust=trust unsealed sealed

run ./sealed rejected 2> boot.log
grep -F 'external-data.bin rejected' boot.log
ln -s original external-data.bin
run ./sealed rejected 2> boot.log
grep -F 'external-data.bin rejected' boot.log
rm external-data.bin
mkfifo external-data.bin
run ./sealed rejected 2> boot.log
grep -F 'external-data.bin rejected' boot.log
rm external-data.bin
cp original external-data.bin
run ./sealed sealed

printf 'WXYZ' | dd of=external-data.bin bs=1 seek=144 conv=notrunc status=none
printf 'WXYZ' > forged-range
digest forged-range | dd of=external-data.bin bs=1 seek=64 conv=notrunc status=none
run ./sealed rejected 2> boot.log
grep -F 'loader error 5' boot.log
cp original external-data.bin
dd if=/dev/zero of=external-data.bin bs=1 seek=16 count=32 conv=notrunc status=none
run ./sealed rejected 2> boot.log
grep -F 'loader error 2' boot.log
cp original external-data.bin
truncate -s 153 external-data.bin
run ./sealed rejected 2> boot.log
grep -F 'loader error 4' boot.log
cp original external-data.bin
printf '\0' >> external-data.bin
run ./sealed rejected 2> boot.log
grep -F 'loader error 4' boot.log

cp original external-data.bin
wrong_page=65536
if [ "$page_size" -eq "$wrong_page" ]; then wrong_page=4096; fi
{ le32 "$wrong_page"; digest unsealed; digest original; } > wrong-trust
"${AARCH64_CC%gcc}objcopy" --update-section .rgds_boot_trust=wrong-trust unsealed wrong-page
run ./wrong-page rejected 2> boot.log
grep -F 'kernel page size differs' boot.log
printf '%s\n' 'ARM64 external boot: resident bypass, sealed restore, and fail-closed input checks passed'

mkdir prepared
cat > reference.ld <<'EOF'
SECTIONS {
    .rgds_asset_fixture1 0x30000000 : { first = .; BYTE(65) BYTE(66) BYTE(67) BYTE(68) }
    .rgds_asset_fixture2 0x30010000 : { second = .; BYTE(69) BYTE(70) BYTE(71) BYTE(72) BYTE(73) BYTE(74) }
}
INSERT AFTER .bss;
EOF
"$AARCH64_CC" -std=c11 -O2 -fno-pie -no-pie -DBOOT_FIXTURE \
  -Wl,-Ttext-segment=0x20000000 -Wl,-T,reference.ld -I"$root/port" \
  test.c "$root/port/native_external_load.c" "$root/port/native_external_boot.c" "$root/port/native_external_auth.c" "$root/port/native_external_file.c" -o reference
PYTHONPATH="$root/tools" python3 -B - "${AARCH64_CC%gcc}strip" "$page_size" <<'PY'
import hashlib
import json
import copy
from pathlib import Path
import sys
from unittest.mock import patch

from elfmini import Elf
from native_overlay_restore import PREFIX
from native_asset_pack import PIN
from native_seal_boot import seal
from prepare_native import prepare
from native_external_layout import image
from native_overlay_restore import locations, read_spans
from native_overlay_gate import (
    baseline_digest, elf_comment, normalized_initializers, verify_provenance_pair,
)
from native_overlay_gate import verify_counts

strip, page = sys.argv[1], int(sys.argv[2])
reference, runtime = Path("reference"), Path("unsealed")
out = Path("prepared/player.elf")
rom = b"ABCDEFGHIJOVLY"
recipe = {"format": 1, "unresolved": [], "ranges": [
    {"name": ".rgds_asset_fixture1", "address": 0x30000000, "size": 4,
     "rom_ops": [[0, 0, 4, 1]], "sha256": hashlib.sha256(rom[:4]).hexdigest()},
    {"name": ".rgds_asset_fixture2", "address": 0x30010000, "size": 6,
     "rom_ops": [[0, 4, 6, 1]], "sha256": hashlib.sha256(rom[4:10]).hexdigest()},
]}
try:
    seal(runtime, reference, dict(recipe, ranges=recipe["ranges"][:1]), rom, strip, out, page)
except ValueError:
    assert not out.exists()
else:
    raise AssertionError("incomplete recipe was sealed")
scope = ""
overlay_symbol = None
for name, addr, size, kind, _, index in Elf(runtime).symbols():
    if kind == 4:
        scope = name
    elif name == "overlay" and kind == 1 and size == 4:
        overlay_symbol = (scope, addr, size, Elf(runtime).sections[index].name)
assert overlay_symbol is not None
scope, address, overlay_size, overlay_section = overlay_symbol
audit = {"missing_object_or_depfile": [], "linked_initializers": {"unmapped_initializers": [],
          "candidate_sha256": hashlib.sha256(runtime.read_bytes()).hexdigest(),
          "file_backed_initializers": [{"object": "fixture.o", "scope_object": "fixture.o",
              "symbol": "overlay",
              "scope": scope, "address": address, "size": overlay_size,
              "section": overlay_section, "sources": ["assets/overlays/Test/test.inc.c"]}]}}
runtime_elf, runtime_sections, _ = image(runtime)
reference_elf, reference_sections, _ = image(reference)
fixture_baseline = {
    "format": 1, "donor_pin": PIN, "compiler_comment": elf_comment(runtime_elf)[0],
    "source_candidate_sha256": audit["linked_initializers"]["candidate_sha256"],
    "initializer_count": 1,
    "initializers": normalized_initializers(
        audit["linked_initializers"]["file_backed_initializers"]
    ),
    "reservation_count": len(runtime_sections),
    "base_reservations": sorted(
        ({"name": s.name, "address": s.addr, "size": s.size}
         for s in runtime_sections.values()), key=lambda row: row["name"]
    ),
}
assert fixture_baseline["base_reservations"] == sorted(
    ({"name": s.name, "address": s.addr, "size": s.size}
     for s in reference_sections.values()), key=lambda row: row["name"]
)
recipe["overlay_provenance"] = {
    "format": 1, "donor": PIN,
    "baseline_sha256": baseline_digest(fixture_baseline),
    "mips_reference_sha256": "a" * 64,
    "candidate_runtime_sha256": audit["linked_initializers"]["candidate_sha256"],
    "linked_initializer_audit": audit["linked_initializers"],
    "initializer_audit_sha256": hashlib.sha256(
        json.dumps(audit["linked_initializers"], separators=(",", ":"), sort_keys=True).encode()
    ).hexdigest(),
    "initializer_count": 1, "span_count": 1,
}
try:
    seal(runtime, reference, recipe, rom, strip, out, page, audit,
         baseline_override=fixture_baseline)
except ValueError:
    assert not out.exists()
else:
    raise AssertionError("resident initializer omitted from the recipe")
recipe["ranges"].append({"name": PREFIX + f"{address:08x}", "address": address, "size": 4,
                         "rom_ops": [[0, 10, 4, 1]], "sha256": hashlib.sha256(rom[10:]).hexdigest()})
bound = seal(runtime, reference, recipe, rom, strip, out, page, audit,
             baseline_override=fixture_baseline)
assert bound["overlay_provenance"]["mips_reference_sha256"] == "a" * 64
assert bound["overlay_provenance"]["private_reference_sha256"] == hashlib.sha256(
    reference.read_bytes()
).hexdigest()
sealed, sections, loads = image(out)
assert len(locations(sealed, sections, loads, read_spans(sealed), page, zero=True)) == 1
verify_provenance_pair(sealed, bound, fixture_baseline)
for invalid_spans, label in (
    ([(address, 4), (address, 4)], "duplicate span"),
    ([(address, 4), (address + 2, 2)], "overlapping span"),
):
    try:
        locations(sealed, sections, loads, invalid_spans, page, zero=True)
    except ValueError:
        pass
    else:
        raise AssertionError(f"overlay location gate accepted {label}")
try:
    verify_counts(1006, 0, 0)
except ValueError:
    pass
else:
    raise AssertionError("1006 reservations without overlay initializers were accepted")

def reject(changed, label):
    try:
        verify_provenance_pair(sealed, changed, fixture_baseline)
    except ValueError:
        return
    raise AssertionError(f"sealed provenance gate accepted {label}")

# Same-sized symbol substitution is still a different independently audited
# inventory, even if a caller recomputes the JSON hash.
changed = copy.deepcopy(bound)
changed["overlay_provenance"]["linked_initializer_audit"]["file_backed_initializers"][0]["symbol"] = "forged"
changed["overlay_provenance"]["initializer_audit_sha256"] = hashlib.sha256(
    json.dumps(changed["overlay_provenance"]["linked_initializer_audit"],
               separators=(",", ":"), sort_keys=True).encode()
).hexdigest()
reject(changed, "same-sized symbol substitution")

for field, value, label in (
    ("object", "different.o", "object substitution"),
    ("scope_object", "different.o", "object-scope substitution"),
    ("sources", ["assets/overlays/Test/other.inc.c"], "source substitution"),
):
    changed = copy.deepcopy(bound)
    changed["overlay_provenance"]["linked_initializer_audit"]["file_backed_initializers"][0][field] = value
    changed["overlay_provenance"]["initializer_audit_sha256"] = hashlib.sha256(
        json.dumps(changed["overlay_provenance"]["linked_initializer_audit"],
                   separators=(",", ":"), sort_keys=True).encode()
    ).hexdigest()
    reject(changed, label)

changed = copy.deepcopy(bound)
changed["overlay_provenance"]["linked_initializer_audit"]["file_backed_initializers"][0]["scope"] = "different.o"
changed["overlay_provenance"]["initializer_audit_sha256"] = hashlib.sha256(
    json.dumps(changed["overlay_provenance"]["linked_initializer_audit"],
               separators=(",", ":"), sort_keys=True).encode()
).hexdigest()
reject(changed, "ELF scope substitution")

changed = copy.deepcopy(bound)
changed["ranges"][-1]["sha256"] = "0" * 64
reject(changed, "incompatible linked-byte hash")

changed = copy.deepcopy(bound)
changed["ranges"][-1]["address"] += 8
reject(changed, "incompatible address")

changed = copy.deepcopy(bound)
changed["overlay_provenance"]["linked_initializer_audit"]["file_backed_initializers"].pop()
changed["overlay_provenance"]["initializer_audit_sha256"] = hashlib.sha256(
    json.dumps(changed["overlay_provenance"]["linked_initializer_audit"],
               separators=(",", ":"), sort_keys=True).encode()
).hexdigest()
reject(changed, "internally rehashed but incomplete inventory")

changed = copy.deepcopy(bound)
changed["overlay_provenance"]["private_reference_sha256"] = "f" * 64
reject(changed, "recipe from another build")
changed = copy.deepcopy(bound)
changed["overlay_provenance"]["mips_reference_sha256"] = "f" * 64
reject(changed, "recipe from another MIPS reference")

changed = copy.deepcopy(bound)
changed["runtime_sha256"] = "f" * 64
reject(changed, "recipe runtime digest from another build")

changed = copy.deepcopy(bound)
changed["ranges"][-1]["size"] += 1
reject(changed, "incompatible span size")

# Resident data must be zero in the sealed ELF; restore bytes in a disposable
# fixture copy and ensure the same validator rejects them.
dirty = Path("prepared/dirty.elf")
raw = bytearray(out.read_bytes())
owner = next(s for s in sealed.sections if s.name == overlay_section)
raw[owner.off + address - owner.addr:owner.off + address - owner.addr + 4] = b"OVLY"
dirty.write_bytes(raw)
dirty_elf, dirty_sections, dirty_loads = image(dirty)
try:
    locations(dirty_elf, dirty_sections, dirty_loads, read_spans(dirty_elf), page, zero=True)
except ValueError:
    pass
else:
    raise AssertionError("resident overlay bytes were accepted in sealed ELF")

Path("cart").write_bytes(rom)
with patch("prepare_native.normalize", side_effect=lambda data: data):
    prepare(bound, out, Path("cart"), out.parent / "external-data.bin", page)
out.chmod(0o700)
PY
(cd prepared && run ./player.elf overlay)
printf '%s\n' 'PASS: ARM64 startup restored reserved assets and scrubbed in-place overlay data'
