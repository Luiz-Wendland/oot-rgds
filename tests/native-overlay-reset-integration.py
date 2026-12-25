#!/usr/bin/env python3
"""Exercise authenticated external restore followed by all audited overlay resets.

All generated files, including copied candidate data, stay in a private temporary
directory. Inputs must be a matching sealed ELF/recipe/bundle and the donor/runtime
source trees used to create that candidate.
"""
import argparse
import hashlib
import json
from pathlib import Path
import re
import resource
import shutil
import subprocess
import sys
import tempfile


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def run(command, *, cwd, timeout):
    print("+", " ".join(map(str, command)), flush=True)
    subprocess.run(command, cwd=cwd, check=True, timeout=timeout)


def parse_args():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--candidate-elf", required=True, type=Path)
    parser.add_argument("--recipe", required=True, type=Path)
    parser.add_argument("--external-data", required=True, type=Path)
    parser.add_argument("--audit", required=True, type=Path)
    parser.add_argument("--runtime-root", required=True, type=Path,
                        help="matching source tree with port/ and production tools/")
    parser.add_argument("--overlay-statics", required=True, type=Path,
                        help="donor port/src/overlay_statics.c")
    parser.add_argument("--overlay-table", required=True, type=Path,
                        help="donor port/src_gen/overlay_statics_table.inc")
    parser.add_argument("--aarch64-cc", required=True)
    parser.add_argument("--aarch64-objcopy", required=True)
    parser.add_argument("--qemu-aarch64", required=True)
    parser.add_argument("--sysroot", required=True, type=Path)
    parser.add_argument("--expected-overlays", type=int, default=9)
    parser.add_argument("--timeout", type=int, default=180)
    return parser.parse_args()


def main():
    args = parse_args()
    # Inherit this limit in compiler/objcopy/QEMU children; failed fixtures must
    # never leave multi-gigabyte core files in the user's home or temporary tree.
    resource.setrlimit(resource.RLIMIT_CORE, (0, 0))

    runtime = args.runtime_root.resolve()
    sys.path.insert(0, str(runtime / "tools"))
    from elfmini import Elf
    from native_overlay_restore import read_spans, table as overlay_table

    candidate_path = args.candidate_elf.resolve()
    recipe_path = args.recipe.resolve()
    bundle_path = args.external_data.resolve()
    audit_path = args.audit.resolve()
    donor_source = args.overlay_statics.resolve()
    donor_table_path = args.overlay_table.resolve()
    for path in (candidate_path, recipe_path, bundle_path, audit_path,
                 donor_source, donor_table_path):
        if not path.is_file():
            raise SystemExit(f"required input is not a file: {path}")
    for path in (runtime / "port/native_external_boot.c",
                 runtime / "port/native_external_load.c",
                 runtime / "port/native_external_load.h",
                 runtime / "tools/elfmini.py",
                 runtime / "tools/native_overlay_restore.py"):
        if not path.is_file():
            raise SystemExit(f"runtime source tree is incomplete: {path}")
    boot_modules = []
    if '#include "native_external_auth.h"' in (runtime / "port/native_external_boot.c").read_text():
        for name in ("native_external_auth.c", "native_external_auth.h",
                     "native_external_file.c", "native_external_file.h"):
            path = runtime / "port" / name
            if not path.is_file():
                raise SystemExit(f"modular runtime source tree is incomplete: {path}")
            if path.suffix == ".c":
                boot_modules.append(str(path))
    if not (donor_source.parent.parent / "src_gen/overlay_statics_table.inc").is_file():
        raise SystemExit("overlay_statics.c's ../src_gen include is missing")
    if donor_table_path != (donor_source.parent.parent / "src_gen/overlay_statics_table.inc").resolve():
        raise SystemExit("--overlay-table must be overlay_statics.c's ../src_gen include")

    candidate = Elf(candidate_path)
    recipe = json.loads(recipe_path.read_text())
    audit = json.loads(audit_path.read_text())
    try:
        restore_section = overlay_table(candidate)
    except ValueError as error:
        raise SystemExit(
            f"candidate/runtime overlay restore ABI mismatch: {error}; "
            "supply a sealed ELF produced for this runtime source tree") from error
    if restore_section is None:
        raise SystemExit("candidate ELF has no production overlay restore table")
    spans = read_spans(candidate)
    if not spans:
        raise SystemExit("candidate production overlay restore table contains no spans")
    span_set = set(spans)

    from native_overlay_gate import verify_provenance_pair

    try:
        inventory, _ = verify_provenance_pair(candidate, recipe)
    except ValueError as error:
        raise SystemExit(f"candidate provenance rejected: {error}") from error
    if audit.get("linked_initializers") != recipe["overlay_provenance"]["linked_initializer_audit"]:
        raise SystemExit("supplied audit does not match the candidate's sealed recipe")

    overlay_sections = sorted({
        row.get("section", "") for row in inventory
        if row.get("section", "").startswith("ovld_ovl_")
    })
    if len(overlay_sections) != args.expected_overlays:
        raise SystemExit(
            f"audit names {len(overlay_sections)} overlays, expected {args.expected_overlays}: "
            f"{overlay_sections}")

    # Obtain VROM identities from the donor's own generated table; do not
    # duplicate the overlay list or VROM constants in this regression.
    table_text = donor_table_path.read_text()
    table_rows = {}
    row_re = re.compile(
        r"^\s*\{\s*(0x[0-9a-fA-F]+),\s*"
        r"__start_ovld_ovl_(\w+),\s*__stop_ovld_ovl_\2,\s*"
        r"__start_ovlb_ovl_\2,\s*__stop_ovlb_ovl_\2\s*\},",
        re.MULTILINE,
    )
    for vrom_text, name in row_re.findall(table_text):
        if name in table_rows:
            raise SystemExit(f"duplicate VROM row for donor overlay {name}")
        table_rows[name] = int(vrom_text, 16)

    by_name = {section.name: section for section in candidate.sections}
    overlays = []
    linker_symbols = []
    for section_name in overlay_sections:
        name = section_name[len("ovld_ovl_"):]
        if name not in table_rows:
            raise SystemExit(f"donor VROM table has no row for {section_name}")
        data = by_name.get(section_name)
        if data is None or data.size == 0:
            raise SystemExit(f"candidate ELF lacks non-empty {section_name}")
        if data.type != 1:  # SHT_PROGBITS, as required for snapshotted .data
            raise SystemExit(f"{section_name} is not file-backed PROGBITS")
        bss = by_name.get(f"ovlb_ovl_{name}")
        if bss is not None and bss.type != 8:  # SHT_NOBITS
            raise SystemExit(f"ovlb_ovl_{name} is not NOBITS")
        overlays.append((name, table_rows[name], data, bss))
        linker_symbols += [
            f"__start_ovld_ovl_{name} = 0x{data.addr:x};",
            f"__stop_ovld_ovl_{name} = 0x{data.addr + data.size:x};",
        ]
        if bss is not None:
            linker_symbols += [
                f"__start_ovlb_ovl_{name} = 0x{bss.addr:x};",
                f"__stop_ovlb_ovl_{name} = 0x{bss.addr + bss.size:x};",
            ]

    recipe_ranges = recipe.get("ranges", [])
    recipe_pairs = [(row.get("address"), row.get("size")) for row in recipe_ranges]
    missing_spans = [pair for pair in spans if pair not in recipe_pairs]
    if missing_spans:
        raise SystemExit(f"overlay spans are missing from recipe: {missing_spans[:5]}")
    external = [
        row for row in recipe_ranges
        if (row.get("address"), row.get("size")) not in span_set
    ]
    expected_bundle_pairs = spans + [
        (row["address"], row["size"]) for row in external
    ]
    if expected_bundle_pairs != sorted(expected_bundle_pairs):
        raise SystemExit("production overlay spans + recipe ranges are not address sorted")
    if any(a + n > b for (a, n), (b, _) in
           zip(expected_bundle_pairs, expected_bundle_pairs[1:])):
        raise SystemExit("production overlay spans + recipe ranges overlap")
    if not external:
        raise SystemExit("recipe has no non-overlay external ranges")

    with tempfile.TemporaryDirectory(prefix="oot-overlay-reset-") as temp_name:
        temp = Path(temp_name)
        # Boot opens this relative pathname. Copy only into disposable scratch;
        # no candidate/bundle/proprietary artifact is installed in the worktree.
        shutil.copyfile(bundle_path, temp / "external-data.bin")

        (temp / "ranges.inc").write_text("".join(
            f"    {{ (void *)(uintptr_t)0x{row['address']:x}ULL, "
            f"{row['size']}ULL }},\n" for row in external
        ))
        (temp / "linker.ld").write_text(
            "SECTIONS {\n  " + "\n  ".join(linker_symbols) +
            "\n}\nINSERT AFTER .bss;\n")

        overlay_rows = []
        for index, (name, vrom, data, bss) in enumerate(overlays):
            data_blob = temp / f"overlay-data-{index}.bin"
            data_blob.write_bytes(candidate.section_bytes(data))
            bss_addr, bss_size = (bss.addr, bss.size) if bss else (0, 0)
            overlay_rows.append(
                f'  {{"{name}",0x{vrom:x},0x{data.addr:x},0x{bss_addr:x},'
                f'{data.size},{bss_size},"{data_blob.name}"}},'
            )

        c_source = r'''#define _GNU_SOURCE
#include "native_external_load.h"
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

void PortOverlayStatics_Init(void);
void PortOverlayStatics_Reset(uintptr_t vromStart);
void Cutscene_ForgetNormalizedRange(void *start, void *end) {
    (void)start; (void)end;
}
typedef struct { uintptr_t address; size_t size; } TestSpan;
typedef struct {
    const char *name; uintptr_t vrom, data, bss;
    size_t data_size, bss_size; const char *blob;
} TestOverlay;
const RgdsExternalRange gRgdsExternalRanges[] = {
#include "ranges.inc"
};
const size_t gRgdsExternalRangeCount =
    sizeof(gRgdsExternalRanges) / sizeof(gRgdsExternalRanges[0]);
static const TestSpan spans[] = {
__SPAN_ROWS__
};
static TestOverlay overlays[] = {
__OVERLAY_ROWS__
};
static void load_section(uintptr_t address, size_t size, const char *path) {
    FILE *file = fopen(path, "rb");
    assert(file);
    assert(fseek(file, 0, SEEK_END) == 0);
    assert((size_t)ftell(file) == size);
    rewind(file);
    assert(fread((void *)address, 1, size, file) == size);
    assert(fclose(file) == 0);
}
int main(void) {
    void *window = mmap((void *)0x20000000, 0x20000000,
        PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE,
        -1, 0);
    assert(window == (void *)0x20000000);
    for (size_t i = 0; i < sizeof(overlays) / sizeof(overlays[0]); ++i) {
        load_section(overlays[i].data, overlays[i].data_size, overlays[i].blob);
        if (overlays[i].bss_size)
            memset((void *)overlays[i].bss, 0, overlays[i].bss_size);
    }
    /* The fixture must start from the candidate's actual scrubbed .data image,
       not from pre-populated expected bundle bytes. */
    for (size_t i = 0; i < sizeof(spans) / sizeof(spans[0]); ++i) {
        const unsigned char *p = (const unsigned char *)spans[i].address;
        for (size_t j = 0; j < spans[i].size; ++j) assert(p[j] == 0);
    }
    assert(PortRgds_ExternalBootRequired());
    assert(PortRgds_ExternalBoot() == 1);
    PortOverlayStatics_Init();
    unsigned char **snapshots = calloc(
        sizeof(overlays) / sizeof(overlays[0]), sizeof(*snapshots));
    assert(snapshots);
    for (size_t i = 0; i < sizeof(overlays) / sizeof(overlays[0]); ++i) {
        snapshots[i] = malloc(overlays[i].data_size);
        assert(snapshots[i]);
        memcpy(snapshots[i], (const void *)overlays[i].data,
               overlays[i].data_size);
    }
    for (size_t i = 0; i < sizeof(overlays) / sizeof(overlays[0]); ++i) {
        memset((void *)overlays[i].data, (int)(0xa0 + i),
               overlays[i].data_size);
        if (overlays[i].bss_size)
            memset((void *)overlays[i].bss, (int)(0x50 + i),
                   overlays[i].bss_size);
        PortOverlayStatics_Reset(overlays[i].vrom);
        assert(memcmp((const void *)overlays[i].data, snapshots[i],
                      overlays[i].data_size) == 0);
        for (size_t j = 0; j < overlays[i].bss_size; ++j)
            assert(((const unsigned char *)overlays[i].bss)[j] == 0);
        printf("PASS %s VROM=%08lx data=%zu bss=%zu\n", overlays[i].name,
               (unsigned long)overlays[i].vrom, overlays[i].data_size,
               overlays[i].bss_size);
    }
    printf("PASS authenticated restore (%zu ranges), then reset of %zu audited overlays\n",
           gRgdsExternalRangeCount + sizeof(spans) / sizeof(spans[0]),
           sizeof(overlays) / sizeof(overlays[0]));
    return 0;
}
'''
        span_rows = "".join(
            f"  {{0x{address:x}ULL,{size}ULL}},\n" for address, size in spans
        )
        c_source = c_source.replace("__SPAN_ROWS__", span_rows)
        c_source = c_source.replace("__OVERLAY_ROWS__", "\n".join(overlay_rows))
        (temp / "integration.c").write_text(c_source)

        port = runtime / "port"
        unsealed = temp / "integration.unsealed"
        fixture = temp / "integration"
        compile_command = [
            args.aarch64_cc, "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
            "-fno-pie", "-no-pie", "-Wl,-Ttext-segment=0x10000000",
            f"-Wl,-T,{temp / 'linker.ld'}",
            "-Wl,--defsym=__rgds_external_boot=gRgdsExternalBootTrust",
            f"-I{port}", f"-I{temp}", str(temp / "integration.c"),
            str(port / "native_external_load.c"),
            str(port / "native_external_boot.c"), *boot_modules, str(donor_source),
            "-o", str(unsealed),
        ]
        run(compile_command, cwd=temp, timeout=args.timeout)

        # ABI check is performed with the production ELF and overlay-table
        # readers before objcopy. It catches mixed-generation source/artifacts.
        linked = Elf(unsealed)
        linked_restore = overlay_table(linked)
        linked_trust = next(
            (s for s in linked.sections if s.name == ".rgds_boot_trust"), None)
        candidate_trust = next(
            (s for s in candidate.sections if s.name == ".rgds_boot_trust"), None)
        restore_symbols = [
            row for row in linked.symbols()
            if row[0] == "gRgdsOverlayRestore" and row[3] == 1
        ]
        if linked_restore is None or candidate_trust is None or linked_trust is None:
            raise SystemExit("candidate or fixture lacks required boot sections")
        if linked_restore.size != restore_section.size:
            raise SystemExit(
                f"overlay table ABI mismatch: candidate={restore_section.size}, "
                f"linked={linked_restore.size}")
        if len(restore_symbols) != 1 or restore_symbols[0][2] != linked_restore.size:
            raise SystemExit(
                f"gRgdsOverlayRestore symbol/section mismatch: {restore_symbols}, "
                f"section size={linked_restore.size}")
        if linked_trust.size != candidate_trust.size:
            raise SystemExit(
                f"boot trust ABI mismatch: candidate={candidate_trust.size}, "
                f"linked={linked_trust.size}")
        if len(read_spans(candidate)) != len(spans):
            raise SystemExit("production overlay reader returned inconsistent spans")
        print(
            f"ABI PASS: overlay table {linked_restore.size} bytes "
            f"(symbol {restore_symbols[0][2]}), trust {linked_trust.size} bytes, "
            f"{len(spans)} production-parsed spans")

        trust_file = temp / "boot-trust.bin"
        table_file = temp / "overlay-restore.bin"
        trust_file.write_bytes(candidate.section_bytes(candidate_trust))
        table_file.write_bytes(candidate.section_bytes(restore_section))
        run([
            args.aarch64_objcopy,
            "--update-section", f".rgds_boot_trust={trust_file}",
            "--update-section", f".rgds_overlay_restore={table_file}",
            str(unsealed), str(fixture),
        ], cwd=temp, timeout=args.timeout)
        injected = Elf(fixture)
        if len(read_spans(injected)) != len(spans):
            raise SystemExit("injected fixture restore table failed production reader")

        print(f"candidate sha256: {sha256(candidate_path)}")
        print(f"recipe sha256:    {sha256(recipe_path)}")
        print(f"bundle sha256:    {sha256(bundle_path)}")
        print(f"audit sha256:     {sha256(audit_path)}")
        run([args.qemu_aarch64, "-L", str(args.sysroot.resolve()), str(fixture)],
            cwd=temp, timeout=args.timeout)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
