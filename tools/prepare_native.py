#!/usr/bin/env python3
"""Prepare a complete OoT native payload from the player's USA 1.0 ROM."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import struct

from native_bundle_format import BOOT_TRUST, ENTRY, HEADER, MAGIC, PAGE_SIZES
from native_external_layout import image, verify_reservations
from native_local_output import new_output
from native_overlay_restore import locations, read_spans
from native_rom_recipe import reconstruct
import native_romfree_auth as portable
from prepare_rom import OUTPUT_SIZE, normalize


def verify_recipe(recipe, runtime, page_size, *, check_portable_trust=True):
    # Require all reservations of this exact ELF, even if an input recipe
    # lies about the absence of unresolved regions or deletes its own rows.
    if recipe.get("format") not in (1, 2) or recipe.get("unresolved") != []:
        raise ValueError("complete audited ROM recipe required")
    elf, sections, loads = image(runtime)
    digest = hashlib.sha256(elf.data).digest()
    if recipe.get("runtime_sha256") != digest.hex():
        raise ValueError("recipe is not bound to this runtime")
    entries = sorted(recipe["ranges"], key=lambda entry: entry["address"])
    actual = [(entry["name"], entry["address"], entry["size"]) for entry in entries]
    expected = [(section.name, section.addr, section.size) for section in sections.values()]
    expected.extend(row[:3] for row in locations(elf, sections, loads, read_spans(elf), page_size, zero=True))
    if actual != sorted(expected, key=lambda row: row[1]):
        raise ValueError("recipe does not cover all runtime reservations exactly once")
    verify_reservations(elf, sections, loads, page_size)
    if recipe["format"] == 2 and check_portable_trust:
        portable.verify_trust(elf, recipe, page_size)
    return elf, digest, entries


def write_bundle(file, entries, rom, runtime_id, page_size, progress_cb=None):
    verified = hashlib.sha256()

    def write(data):
        verified.update(data)
        file.write(data)

    write(HEADER.pack(MAGIC, page_size, len(entries), runtime_id))
    for entry in entries:
        digest = bytes.fromhex(entry["sha256"])
        if len(digest) != 32:
            raise ValueError("invalid linked range digest")
        write(ENTRY.pack(entry["address"], entry["size"], digest))
    total = max(1, len(entries))
    for idx, entry in enumerate(entries, 1):
        data = reconstruct(rom, entry["size"], entry["rom_ops"], entry["sha256"],
                           entry["address"], entry.get("gfx", ()), entry.get("scene", ()),
                           entry.get("vrom", ()))
        write(data)
        if progress_cb is not None:
            progress_cb(idx, total, entry["name"])
    return verified.digest()


def verify_bundle(bundle_path, recipe, runtime, page_size):
    """Verify an existing external-data.bin against the current ELF, recipe, and seal."""
    bundle_path = Path(bundle_path)
    if not bundle_path.is_file():
        return False, "missing"
    if page_size not in PAGE_SIZES:
        return False, "page_size_mismatch"
    try:
        # The portable branch below needs the trust result itself. Avoid
        # verifying the same ELF/manifest pair twice on a valid-cache launch.
        elf, runtime_digest, entries = verify_recipe(
            recipe, runtime, page_size, check_portable_trust=recipe.get("format") != 2)
    except (OSError, ValueError, KeyError, TypeError) as exc:
        return False, f"recipe_mismatch: {exc}"

    if recipe["format"] == 2:
        try:
            identity, manifest = portable.verify_trust(elf, recipe, page_size)
            expected_size = HEADER.size + len(entries)*ENTRY.size + sum(e["size"] for e in entries) + len(manifest)
            if bundle_path.stat().st_size != expected_size:
                return False, "portable cache length mismatch"
            with bundle_path.open("rb") as f:
                portable.verify_cache(f, entries, identity, page_size, manifest)
            return True, "ok"
        except (OSError, ValueError, KeyError, TypeError, struct.error) as exc:
            return False, f"portable cache rejected: {exc}"
    seal = [s for s in elf.sections if s.name == ".rgds_boot_trust"]
    bundle_digest = None
    if seal:
        if len(seal) != 1:
            return False, "elf_mismatch: multiple trust seals"
        sealed_page, sealed_runtime, bundle_digest = BOOT_TRUST.unpack(elf.section_bytes(seal[0]))
        if sealed_page != page_size or not any(sealed_runtime) or not any(bundle_digest):
            return False, "page_size_mismatch"
        runtime_digest = sealed_runtime

    expected_size = HEADER.size + len(entries) * ENTRY.size + sum(e["size"] for e in entries)
    try:
        actual_size = bundle_path.stat().st_size
        if actual_size != expected_size:
            return False, f"truncated ({actual_size} != {expected_size})"
        verified = hashlib.sha256()
        with bundle_path.open("rb") as f:
            hdr = f.read(HEADER.size)
            if len(hdr) != HEADER.size:
                return False, "truncated header"
            verified.update(hdr)
            magic, b_page, count, b_runtime = HEADER.unpack(hdr)
            if magic != MAGIC:
                return False, "corrupt header magic"
            if b_page != page_size:
                return False, "page_size_mismatch"
            if b_runtime != runtime_digest:
                return False, "elf_mismatch"
            if count != len(entries):
                return False, "recipe_mismatch"
            for entry in entries:
                rec = f.read(ENTRY.size)
                if len(rec) != ENTRY.size:
                    return False, "truncated entry table"
                verified.update(rec)
                addr, size, digest = ENTRY.unpack(rec)
                if addr != entry["address"] or size != entry["size"] or digest != bytes.fromhex(entry["sha256"]):
                    return False, "recipe_mismatch"
            for entry in entries:
                remaining = entry["size"]
                h = hashlib.sha256()
                while remaining > 0:
                    chunk = f.read(min(remaining, 1024 * 1024))
                    if not chunk:
                        return False, "truncated payload"
                    verified.update(chunk)
                    h.update(chunk)
                    remaining -= len(chunk)
                if h.hexdigest() != entry["sha256"]:
                    return False, f"corrupt range {entry['name']}"
            if f.read(1):
                return False, "corrupt trailing bytes"
        if bundle_digest is not None and verified.digest() != bundle_digest:
            return False, "elf_mismatch: bundle digest mismatch"
        return True, "ok"
    except (OSError, struct.error) as exc:
        return False, f"io_error: {exc}"


def prepare(recipe, runtime, rom_path, output, page_size, progress_cb=None, replace=False):
    if page_size not in PAGE_SIZES:
        raise ValueError("unsupported target page size")
    elf, runtime_digest, entries = verify_recipe(recipe, runtime, page_size)
    if recipe["format"] == 2:
        identity, manifest = portable.verify_trust(elf, recipe, page_size)
        with rom_path.open("rb") as file:
            rom = normalize(file.read(OUTPUT_SIZE + 1))
        with new_output(output, replace=replace) as file:
            portable.write_bundle(file, entries, rom, identity, page_size, manifest, progress_cb)
        return
    seal = [s for s in elf.sections if s.name == ".rgds_boot_trust"]
    if seal:
        sealed_page, runtime_digest, bundle_digest = BOOT_TRUST.unpack(elf.section_bytes(seal[0]))
        if len(seal) != 1 or sealed_page != page_size or not any(runtime_digest) or not any(bundle_digest):
            raise ValueError("runtime is unsealed or targets a different page size")
    else:
        bundle_digest = None  # Data-only ELF fixtures, not the game's startup.
    with rom_path.open("rb") as file:
        rom = normalize(file.read(OUTPUT_SIZE + 1))

    # Ports may run on a filesystem without hard-link support. Serialize
    # cooperating prepares on the target directory and rename only a
    # completely checked temporary file.
    with new_output(output, replace=replace) as file:
        digest = write_bundle(file, entries, rom, runtime_digest, page_size, progress_cb=progress_cb)
        if bundle_digest is not None and digest != bundle_digest:
            raise ValueError("prepared bundle does not match the runtime's trusted digest")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--runtime", required=True, type=Path)
    parser.add_argument("--recipe", required=True, type=Path)
    parser.add_argument("--rom", required=True, type=Path)
    parser.add_argument("--output", required=True, type=Path)
    parser.add_argument("--force", action="store_true", help="Replace existing output atomically")
    args = parser.parse_args()
    try:
        prepare(json.loads(args.recipe.read_text()), args.runtime, args.rom, args.output,
                os.sysconf("SC_PAGESIZE"), replace=args.force)
    except (OSError, ValueError, KeyError, TypeError, struct.error) as exc:
        parser.exit(1, f"OoT data preparation failed: {exc}\n")
    print("Prepared complete verified native assets.")


if __name__ == "__main__":
    main()
