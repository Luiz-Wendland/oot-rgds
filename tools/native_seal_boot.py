#!/usr/bin/env python3
"""Developer-only: seal startup trust after complete ROM reconstruction."""
import argparse
from collections import Counter
from contextlib import redirect_stdout
import hashlib
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile

from elfmini import SHF_ALLOC, SHF_EXEC, SHF_WRITE, SHT_PROGBITS
from native_bundle_format import BOOT_TRUST, PAGE_SIZES
from native_external_layout import image, verify
from native_gfx_fixups import dynamic_relocations
from native_local_output import new_output
from native_overlay_restore import (
    AUDIT_DIGEST, COUNT, LIMIT, MAX_SEALED_SPANS, PREFIX, RECIPE_DIGEST,
    SPAN, locations, overlay_recipe_digest, read_spans, table,
)
from native_overlay_gate import (
    BASELINE_SHA256, baseline_digest, load_baseline, verify_build_baseline,
    verify_initializer_baseline,
)
from prepare_native import verify_recipe, write_bundle
from prepare_rom import OUTPUT_SIZE, normalize


class Discard:
    def write(self, data):
        return len(data)


def prepare_overlay_spans(elf, sections, loads, original, original_sections, original_loads,
                          recipe, audit, page_size, baseline_sha256):
    items = sorted((entry["name"], entry["address"], entry["size"]) for entry in recipe["ranges"]
                   if entry["name"].startswith(PREFIX))
    if audit is None:
        if items:
            raise ValueError("overlay restore requires the linked initializer audit")
    else:
        findings = audit["linked_initializers"]
        if audit["missing_object_or_depfile"] or findings["unmapped_initializers"]:
            raise ValueError("overlay restore audit contains unmapped inputs")
        if findings["candidate_sha256"] != hashlib.sha256(elf.data).hexdigest():
            raise ValueError("overlay audit is for a different player link")
        expected = sorted((row["address"], row["size"]) for row in findings["file_backed_initializers"])
        if expected != [(address, size) for _, address, size in items]:
            raise ValueError("ROM recipe does not cover exactly the audited resident initializers")
        if items:
            from native_asset_pack import PIN
            symbol_rows = {}
            scope = ""
            for name, address, size, kind, _, index in elf.symbols():
                if kind == 4:
                    scope = name
                elif kind == 1 and size and 0 < index < len(elf.sections):
                    section = elf.sections[index]
                    symbol_rows.setdefault((scope, name, address, size, section.name), 0)
                    symbol_rows[(scope, name, address, size, section.name)] += 1
            seen_symbols = set()
            for row in findings["file_backed_initializers"]:
                identity = (row["scope"], row["symbol"], row["address"], row["size"], row["section"])
                if (identity in seen_symbols or symbol_rows.get(identity) != 1 or
                        not row.get("object") or
                        row.get("scope_object", row.get("object")) != row.get("object") or
                        not row.get("sources")):
                    raise ValueError("overlay audit symbol identity differs from the unsealed ELF")
                seen_symbols.add(identity)
            if len(seen_symbols) != len(findings["file_backed_initializers"]):
                raise ValueError("duplicate overlay initializer identity in linked audit")
            provenance = recipe.get("overlay_provenance", {})
            linked_audit = provenance.get("linked_initializer_audit")
            audit_digest = hashlib.sha256(
                json.dumps(findings, separators=(",", ":"), sort_keys=True).encode()
            ).hexdigest()
            if (provenance.get("format") != 1 or provenance.get("donor") != PIN or
                    provenance.get("baseline_sha256") != baseline_sha256 or
                    provenance.get("private_reference_sha256") != hashlib.sha256(original.data).hexdigest() or
                    provenance.get("candidate_runtime_sha256") != findings["candidate_sha256"] or
                    linked_audit != findings or
                    provenance.get("initializer_audit_sha256") != audit_digest or
                    provenance.get("initializer_count") != len(expected) or
                    provenance.get("span_count") != len(items)):
                raise ValueError("recipe overlay provenance does not match the linked audit")
    section = table(elf)
    if read_spans(elf) or len(items) > MAX_SEALED_SPANS or (items and section is None):
        raise ValueError("missing or non-empty overlay restore table, or too many spans")
    data = bytearray(elf.data)
    sources = {}
    if items:
        spans = [(address, size) for _, address, size in items]
        targets = locations(elf, sections, loads, spans, page_size)
        originals = locations(original, original_sections, original_loads, spans, page_size)
        if items != [row[:3] for row in targets]:
            raise ValueError("invalid overlay recipe entry name")
        relocations = tuple(dynamic_relocations(elf))
        if any(reloc < address + size and address < reloc + 8
               for address, size in spans for reloc in relocations):
            raise ValueError("dynamic relocation overlaps an overlay restore span")
        COUNT.pack_into(data, section.off, len(spans))
        for index, (target, source) in enumerate(zip(targets, originals)):
            name, address, size, dest, owner = target
            previous = source[3]
            if owner != source[4] or original.data[previous:previous + size] != elf.data[dest:dest + size]:
                raise ValueError("overlay initializer differs between the two links: " + name)
            sources[name] = original.data[previous:previous + size]
            SPAN.pack_into(data, section.off + COUNT.size + index * SPAN.size, address, size)
            data[dest:dest + size] = bytes(size)
        if audit is not None:
            findings = audit["linked_initializers"]
            digest_offset = section.off + COUNT.size + len(spans) * SPAN.size
            audit_digest = hashlib.sha256(
                json.dumps(findings, separators=(",", ":"), sort_keys=True).encode()
            ).digest()
            AUDIT_DIGEST.pack_into(data, digest_offset, audit_digest)
            RECIPE_DIGEST.pack_into(data, digest_offset + AUDIT_DIGEST.size,
                                    overlay_recipe_digest(recipe))
    return data, sources


def seal(unsealed, reference, recipe, rom, strip, output, page_size, overlay_audit=None,
         *, baseline_override=None):
    with redirect_stdout(sys.stderr):
        verify(reference, unsealed, page_size, require_loader_table=True)
    elf, reserved, loads = image(unsealed)
    baseline = baseline_override if baseline_override is not None else load_baseline()
    baseline_sha256 = (baseline_digest(baseline) if baseline_override is not None
                       else BASELINE_SHA256)
    verify_build_baseline(elf, reserved, baseline)
    records = [s for s in elf.sections if s.name == ".rgds_boot_trust"]
    if len(records) != 1:
        raise ValueError("missing or ambiguous startup trust section")
    record, = records
    if (record.type != SHT_PROGBITS or record.flags & (SHF_ALLOC | SHF_EXEC | SHF_WRITE) != SHF_ALLOC or
            record.size != BOOT_TRUST.size or any(elf.section_bytes(record))):
        raise ValueError("expected an empty read-only startup trust section")
    aliases = Counter(address for name, address, *_ in elf.symbols() if name == "__rgds_external_boot")
    if aliases != {record.addr: 1}:
        raise ValueError("runtime did not enable the startup restore path")

    original, sections, original_loads = image(reference)
    verify_build_baseline(original, sections, baseline)
    provenance = recipe.get("overlay_provenance", {})
    private_reference_sha256 = hashlib.sha256(original.data).hexdigest()
    if provenance.get("private_reference_sha256") not in (None, private_reference_sha256):
        raise ValueError("recipe is bound to a different private ARM64 reference")
    if not re.fullmatch(r"[0-9a-f]{64}", provenance.get("mips_reference_sha256", "")):
        raise ValueError("recipe is missing the MIPS ROM-provenance reference identity")
    provenance["private_reference_sha256"] = private_reference_sha256
    if overlay_audit is None:
        raise ValueError("independent linked-initializer audit required for distribution seal")
    verify_initializer_baseline(overlay_audit["linked_initializers"], baseline)
    data, overlay_sources = prepare_overlay_spans(
        elf, reserved, loads, original, sections, original_loads,
        recipe, overlay_audit, page_size, baseline_sha256
    )
    runtime_id = hashlib.sha256(data).digest()
    bound = dict(recipe, runtime_sha256=runtime_id.hex())
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        stage = Path(tmp) / "runtime.elf"
        stage.write_bytes(data)
        _, _, entries = verify_recipe(bound, stage, page_size)
        for entry in entries:
            name = entry["name"]
            source = overlay_sources[name] if name in overlay_sources else original.section_bytes(sections[name])
            if hashlib.sha256(source).hexdigest() != entry["sha256"]:
                raise ValueError("recipe digest disagrees with the private reference: " + name)
        bundle = write_bundle(Discard(), entries, rom, runtime_id, page_size)
        trust = BOOT_TRUST.pack(page_size, runtime_id, bundle)
        data[record.off:record.off + record.size] = trust
        stage.write_bytes(data)
        subprocess.run([strip, "--strip-all", str(stage)], check=True)
        bound["runtime_sha256"] = hashlib.sha256(stage.read_bytes()).hexdigest()
        stripped, _, _ = verify_recipe(bound, stage, page_size)
        if [stripped.section_bytes(s) for s in stripped.sections if s.name == record.name] != [trust]:
            raise ValueError("stripping changed the startup trust record")
        with new_output(output) as file:
            file.write(stripped.data)
            os.fchmod(file.fileno(), 0o700)
    if overlay_sources:
        bound["overlay_provenance"]["sealed_runtime_sha256"] = hashlib.sha256(
            output.read_bytes()
        ).hexdigest()
    return bound


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", type=Path, required=True)
    parser.add_argument("--private-fixed", type=Path, required=True)
    parser.add_argument("--recipe", type=Path, required=True)
    parser.add_argument("--rom", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--strip", required=True, help="target strip tool")
    parser.add_argument("--page-size", type=int, choices=PAGE_SIZES, required=True)
    parser.add_argument("--overlay-audit", type=Path, required=True,
                        help="independently generated linked initializer audit for the unsealed runtime")
    args = parser.parse_args()
    try:
        with args.rom.open("rb") as file:
            rom = normalize(file.read(OUTPUT_SIZE + 1))
        bound = seal(args.runtime, args.private_fixed, json.loads(args.recipe.read_text()), rom,
                     args.strip, args.output, args.page_size,
                     json.loads(args.overlay_audit.read_text()) if args.overlay_audit else None)
    except (OSError, ValueError, KeyError, TypeError, struct.error, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"Startup seal rejected: {exc}\n")
    print(json.dumps(bound, separators=(",", ":"), sort_keys=True))


if __name__ == "__main__":
    main()
