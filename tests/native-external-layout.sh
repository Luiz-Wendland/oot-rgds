#!/bin/sh
# Usage: AARCH64_CC=/path/to/aarch64-linux-gcc sh tests/native-external-layout.sh
set -eu
: "${AARCH64_CC:?Set the AArch64 Linux GCC path}"
ld=${AARCH64_CC%gcc}ld
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > fixture.s <<'EOF'
.text
.global _start
_start:
    mov x8, #93
    mov x0, #0
    svc #0
.section .rgds_asset_fixture, "aw"
.balign 16
.xword 0x0123456789abcdef
.xword 0x0fedcba987654321
.section .ordinary, "aw", %nobits
.skip 8
EOF
"$AARCH64_CC" -c fixture.s -o fixture.o
link() {
  file=$1 addr=$2 type=$3 flags=$4 extra=$5
  cat > layout.ld <<EOF
PHDRS { program PT_LOAD FLAGS(5); payload PT_LOAD FLAGS($flags); }
SECTIONS {
  .text 0x20010000 : { *(.text) } :program
  .rgds_asset_fixture $addr $type : { *(.rgds_asset_fixture) } :payload
  $extra
  /DISCARD/ : { *(.ordinary) }
}
EOF
  "$ld" -z max-page-size=0x10000 -T layout.ld -o "$file" fixture.o
}
check() {
  python3 "$root/tools/native_external_layout.py" --private-elf private.elf \
    --runtime-elf "$1" --page-size "$2"
}
reject() {
  if check "$1" "$2" > rejection.log 2>&1; then
    echo "Invalid layout accepted: $1" >&2
    exit 1
  fi
  grep -F "$3" rejection.log
}
link private.elf 0x30000000 '' 6 ''
link runtime.elf 0x30000000 '(NOLOAD)' 6 ''
check runtime.elf 4096
check runtime.elf 65536
reject private.elf 65536 'require matching data extent'
link shifted.elf 0x30010000 '(NOLOAD)' 6 ''
reject shifted.elf 65536 'require matching data extent'
link executable.elf 0x30000000 '(NOLOAD)' 7 ''
reject executable.elf 65536 'not writable non-executable'
link mixed.elf 0x30000000 '(NOLOAD)' 6 '.ordinary (NOLOAD) : { *(.ordinary) } :payload'
reject mixed.elf 65536 'payload page also contains .ordinary'
printf '%s\n' 'Native external layout gate passed its AArch64 fixtures'

PYTHONPATH="$root/tools" python3 -B - <<'PY'
import hashlib
from pathlib import Path
from unittest.mock import patch

from native_bundle_format import ENTRY, HEADER, MAGIC
from prepare_native import prepare

runtime = Path("runtime.elf")
rom = Path("synthetic.z64")
out = Path("native-data.bin")
content = bytes(range(16))
rom.write_bytes(content)
image_digest = hashlib.sha256(runtime.read_bytes()).digest()
range_digest = hashlib.sha256(content).digest()
recipe = {
    "format": 1, "unresolved": [], "runtime_sha256": image_digest.hex(),
    "ranges": [{
        "name": ".rgds_asset_fixture", "address": 0x30000000, "size": len(content),
        "sha256": range_digest.hex(), "rom_ops": [[0, 0, len(content), 1]],
    }],
}
with patch("prepare_native.normalize", side_effect=lambda data: data):
    for invalid in (dict(recipe, ranges=[]), dict(recipe, unresolved=["missing"]),
                    dict(recipe, runtime_sha256="00" * 32)):
        try:
            prepare(invalid, runtime, rom, out, 4096)
        except ValueError:
            pass
        else:
            raise AssertionError("incomplete or mismatched recipe accepted")
        assert not out.exists()
    prepare(recipe, runtime, rom, out, 4096)
    wanted = HEADER.pack(MAGIC, 4096, 1, image_digest) + ENTRY.pack(0x30000000, 16, range_digest) + content
    assert out.read_bytes() == wanted
    try:
        prepare(recipe, runtime, rom, out, 4096)
    except FileExistsError:
        pass
    else:
        raise AssertionError("existing bundle overwritten")
    assert out.read_bytes() == wanted
print("PASS: player-side preparation requires complete runtime geometry and preserves existing output")
PY
