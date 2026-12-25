#!/usr/bin/env bash
set -euo pipefail
ulimit -c 0
repo="$(cd "$(dirname "$0")/.." && pwd)"
donor="$(cd "${1:?patched donor checkout}" && pwd)"
if [ -n "${AARCH64_CC:-}" ]; then
    cc="$AARCH64_CC"
    qemu="${QEMU_AARCH64:-qemu-aarch64}"
elif command -v aarch64-linux-gnu-gcc >/dev/null 2>&1; then
    cc="aarch64-linux-gnu-gcc"
    qemu="${QEMU_AARCH64:-qemu-aarch64}"
else
    cc="gcc"
    qemu=""
fi
mkdir -p "$repo/build"
tmp="$(mktemp -d "$repo/build/water-test.XXXXXXXX")"
trap 'rm -rf "$tmp"' EXIT

inc="$("$cc" -print-file-name=include)"
flags=(-std=gnu11 -O2 -fno-pie -fno-toplevel-reorder -fno-builtin -funsigned-char
    -nostdinc -isystem "$inc" -include "$repo/port/native_platform_abi.h"
    -I"$repo/port/abi" -I"$repo/port/abi/freestanding" -I"$donor/port/include" -I"$donor/port/src/gfx"
    -I"$donor/include" -I"$donor/include/libc" -I"$donor/include/audio" -I"$donor/src"
    -DPORT_RGDS_NATIVE -DPORT_RGDS_STATIC_FIXUPS -D_LANGUAGE_C -DF3DEX_GBI_2
    -DCOMPILER_GCC -DNON_MATCHING -DAVOID_UB -DPLATFORM_N64=1 -DPLATFORM_GC=0
    -DPLATFORM_IQUE=0 -DOOT_VERSION=NTSC_1_0 -DOOT_REVISION=0 -DOOT_REGION=REGION_US
    -DLIBULTRA_VERSION=LIBULTRA_VERSION_I -DLIBULTRA_PATCH=1 -DDEBUG_FEATURES=0
    -D_MIPS_SZINT=32 -D_MIPS_SZLONG=64 -D_MIPS_SZPTR=64)

actor="$donor/src/overlays/actors/ovl_En_Encount1/z_en_encount1.c"
reference="$repo/tests/water-reference.c"

# Provenance: materialized donor actor must be the pinned pristine source.
if [ "$(git -C "$donor" rev-parse HEAD)" != "2e5f586466b95fd64eb82914a1fc5e83e3de3f94" ]; then
    echo "FAIL: donor not at pinned commit" >&2; exit 1
fi
if [ "$(sha256sum "$actor" | cut -d' ' -f1)" != "62f8c576132f1d0682a2816481ed3d9992a52a12b082cda67bd1501bf4b7f6fa" ]; then
    echo "FAIL: materialized actor is not the pinned pristine source" >&2; exit 1
fi
if [ -n "$(git -C "$donor" diff -- src/overlays/actors/ovl_En_Encount1/z_en_encount1.c)" ]; then
    echo "FAIL: donor actor has uncommitted diff" >&2; exit 1
fi

# Verify frozen reference provenance and independent mathematical rule.
python3 "$repo/tools/gen-water-reference.py" "$donor" "$reference"

# Verify port/native_water_spawn.c matches pristine donor body except sole predicate edit.
python3 - "$actor" "$repo/port/native_water_spawn.c" <<'PYPROV'
import difflib, pathlib, sys
sig = "void EnEncount1_SpawnStalchildOrWolfos(EnEncount1* this, PlayState* play) {"
d = pathlib.Path(sys.argv[1]).read_text()
p = pathlib.Path(sys.argv[2]).read_text()
s = d.index(sig)
pristine = d[s:d.index("\n}\n", s) + 3].splitlines()
port = p[p.index(sig):].rstrip("\n").splitlines()
diff = [l for l in difflib.unified_diff(pristine, port, lineterm="")
        if (l.startswith("+") or l.startswith("-")) and not l.startswith(("+++", "---"))]
expected = [
    "-                    (floorY < (player->actor.world.pos.y - player->actor.depthInWater))) {",
    "+                    rgds_fix_floor_under_water(floorY, player->actor.world.pos.y, player->actor.depthInWater,",
    "+                                                PortRgds_FixWaterSpawnsEnabled())) {",
]
assert diff == expected, f"unexpected body diff: {diff}"
PYPROV

# Compile donor with BIND (weak symbol) so port candidate provides strong definition.
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -ffunction-sections -DRGDS_WATER_SPAWN_BIND -include "$repo/port/native_water_spawn.h" -c "$actor" -o "$tmp/donor.o"
# Compile donor WITHOUT BIND for negative binding control.
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -ffunction-sections -c "$actor" -o "$tmp/donor-nobind.o"
# Port candidate: strong definition + real -MMD -MP header dependency check.
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -std=gnu90 -Werror=implicit-function-declaration -ffunction-sections -MMD -MP -c "$repo/port/native_water_spawn.c" -o "$tmp/port.o"

# Verify exact ELF symbol bindings & real native_build_contract header deps.
python3 - "$repo" "$donor" "$tmp/donor.o" "$tmp/donor-nobind.o" "$tmp/port.o" "$tmp/port.d" <<'PYELF'
import sys
from pathlib import Path
repo, donor = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
sys.path.insert(0, str(repo / "tools"))
from elfmini import Elf
from native_build_contract import REQUIRED_HEADERS, check_dependency

donor_o, nobind_o, port_o, port_d = map(Path, sys.argv[3:7])

def sym_map(path):
    return {s[0]: s for s in Elf(path).symbols() if s[0]}

ds = sym_map(donor_o)
ns = sym_map(nobind_o)
ps = sym_map(port_o)

target = "EnEncount1_SpawnStalchildOrWolfos"
assert target in ds and ds[target][5] and ds[target][3] == 2 and ds[target][4] == 2, ds.get(target)
for untouched in ("EnEncount1_Init", "EnEncount1_Update", "EnEncount1_SpawnLeevers", "EnEncount1_SpawnTektites"):
    assert untouched in ds and ds[untouched][5] and ds[untouched][3] == 2 and ds[untouched][4] == 1, ds.get(untouched)
assert "rgds_water_spawn_fix" not in ds, "unexpected bogus import rgds_water_spawn_fix"
assert target in ns and ns[target][5] and ns[target][3] == 2 and ns[target][4] == 1, ns.get(target)
assert target in ps and ps[target][5] and ps[target][3] == 2 and ps[target][4] == 1, ps.get(target)

# Validate check_dependency directly against the real -MMD -MP output.
count = check_dependency(port_d.read_text(), repo, repo, port_o,
                         repo / "port/native_water_spawn.c",
                         tuple((donor / p).resolve() if not Path(p).is_absolute() else Path(p)
                               for p in REQUIRED_HEADERS["native_water_spawn"]))
assert count > 0
PYELF

# Frozen reference: independent mathematical rule (never calls rgds_fix_floor_under_water).
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -ffunction-sections -c "$reference" -o "$tmp/reference.o"
# Differential fixture: candidate vs independent reference, callback sees true depth, mathematical rule.
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -std=gnu90 -Werror=implicit-function-declaration -ffunction-sections -I"$repo/port" -I"$donor/include" -I"$donor/src" -c "$repo/tests/native-water-spawn.c" -o "$tmp/test.o"
"$cc" -static -no-pie -Wl,--gc-sections -Wl,-Map="$tmp/test.map" "$tmp/donor.o" "$tmp/port.o" "$tmp/reference.o" "$tmp/test.o" -o "$tmp/test"

# Confirm linker actually selected port.o (non-zero address) and discarded donor.o's weak copy.
python3 - "$tmp/test.map" "$tmp/port.o" "$tmp/donor.o" <<'PYMAP'
import re, sys
from pathlib import Path
text = Path(sys.argv[1]).read_text()
port_o, donor_o = sys.argv[2], sys.argv[3]
sec = ".text.EnEncount1_SpawnStalchildOrWolfos"
lines = text.splitlines()
selected, discarded = [], []
for i, line in enumerate(lines):
    if sec in line:
        chunk = line + " " + (lines[i + 1] if i + 1 < len(lines) else "")
        m = re.search(r"(0x[0-9a-fA-F]+)\s+(0x[0-9a-fA-F]+)\s+(\S+)", chunk)
        if not m:
            continue
        addr, _size, obj = int(m.group(1), 16), int(m.group(2), 16), m.group(3)
        if obj == port_o:
            selected.append(addr)
        elif obj == donor_o:
            discarded.append(addr)
assert len(selected) == 1 and selected[0] != 0, f"port.o not linked at nonzero addr: {selected}"
assert all(a == 0 for a in discarded), f"donor.o weak copy was not discarded: {discarded}"
PYMAP

if [ -n "$qemu" ]; then "$qemu" "$tmp/test"; else "$tmp/test"; fi

# Negative binding control: linking pristine donor WITHOUT BIND + port.o MUST fail with multiple definition.
if LC_ALL=C "$cc" -static -no-pie -Wl,--gc-sections "$tmp/donor-nobind.o" "$tmp/port.o" "$tmp/reference.o" "$tmp/test.o" -o "$tmp/nobind" 2>"$tmp/nobind.log"; then
    echo 'FAIL: link without RGDS_WATER_SPAWN_BIND unexpectedly succeeded' >&2; exit 1
fi
grep -q "multiple definition" "$tmp/nobind.log" || {
    cat "$tmp/nobind.log" >&2
    echo 'FAIL: expected multiple definition without RGDS_WATER_SPAWN_BIND' >&2; exit 1
}

# Negative behavioral control 1: fixture must reject the temporary depth mutation defect.
python3 - "$repo/port/native_water_spawn.c" "$tmp/broken.c" <<'PYBAD'
import sys
from pathlib import Path
s = Path(sys.argv[1]).read_text()
needle = '    Player* player = GET_PLAYER(play);'
assert s.count(needle) == 1
Path(sys.argv[2]).write_text(s.replace(needle, needle + '\n    player->actor.depthInWater = -player->actor.depthInWater;'))
PYBAD
"$cc" "${flags[@]}" -I"$repo/port" -DNDEBUG -std=gnu90 -ffunction-sections -c "$tmp/broken.c" -o "$tmp/broken.o"
"$cc" -static -no-pie -Wl,--gc-sections "$tmp/donor.o" "$tmp/broken.o" "$tmp/reference.o" "$tmp/test.o" -o "$tmp/broken"
if [ -n "$qemu" ]; then
    if "$qemu" "$tmp/broken"; then
        echo 'FAIL: fixture accepted a temporary depth mutation' >&2; exit 1
    fi
else
    if "$tmp/broken"; then
        echo 'FAIL: fixture accepted a temporary depth mutation' >&2; exit 1
    fi
fi

# Negative behavioral control 2: flipping '+' to '-' in rgds_fix_floor_under_water must fail.
mkdir -p "$tmp/badinc"
cp "$repo/port/native_water_spawn.c" "$tmp/badinc/native_water_spawn.c"
cp "$repo/port/native_water_spawn.h" "$tmp/badinc/native_water_spawn.h"
python3 - "$repo/port/rgds_fix_rules.h" "$tmp/badinc/rgds_fix_rules.h" <<'PYBADRULE'
import sys
from pathlib import Path
s = Path(sys.argv[1]).read_text()
old = "return floor_y < (enabled ? actor_y + depth : actor_y - depth);"
assert s.count(old) == 1
Path(sys.argv[2]).write_text(s.replace(old, "return floor_y < (enabled ? actor_y - depth : actor_y - depth);"))
PYBADRULE
"$cc" "${flags[@]}" -I"$tmp/badinc" -I"$repo/port" -DNDEBUG -std=gnu90 -Werror=implicit-function-declaration -ffunction-sections -c "$tmp/badinc/native_water_spawn.c" -o "$tmp/badrule-port.o"
"$cc" -static -no-pie -Wl,--gc-sections "$tmp/donor.o" "$tmp/badrule-port.o" "$tmp/reference.o" "$tmp/test.o" -o "$tmp/badrule"
if [ -n "$qemu" ]; then
    if "$qemu" "$tmp/badrule"; then
        echo 'FAIL: fixture accepted flipped rgds_fix_floor_under_water sign' >&2; exit 1
    fi
else
    if "$tmp/badrule"; then
        echo 'FAIL: fixture accepted flipped rgds_fix_floor_under_water sign' >&2; exit 1
    fi
fi

echo 'PASS: water spawn differential, weak/strong ELF binding, linker map ownership, provenance, header deps, and all negative controls'
