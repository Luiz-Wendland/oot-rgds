"""Distribution gate for the audited resident-overlay reconstruction."""
import hashlib
import json
import re
from pathlib import Path

from native_asset_pack import PIN
from native_overlay_restore import (
    PREFIX, locations, overlay_recipe_digest, read_audit_digest,
    read_recipe_digest, read_spans,
)


RESERVATION_COUNT = 1006
OVERLAY_SPAN_COUNT = 173
BASELINE_PATH = Path(__file__).resolve().parents[1] / "contracts/native-overlay-baseline.json"
BASELINE_SHA256 = "4c5c8bc6de2ac053482e0d11025ac3fd1704a47b84e53a5186880ad9d02d623d"


def load_baseline():
    raw = BASELINE_PATH.read_bytes()
    if hashlib.sha256(raw).hexdigest() != BASELINE_SHA256:
        raise ValueError("independent overlay baseline was changed; explicit re-audit required")
    baseline = json.loads(raw)
    if (baseline.get("format") != 1 or baseline.get("donor_pin") != PIN or
            baseline.get("initializer_count") != OVERLAY_SPAN_COUNT or
            baseline.get("reservation_count") != RESERVATION_COUNT):
        raise ValueError("invalid independent overlay baseline")
    if (len(baseline.get("initializers", [])) != OVERLAY_SPAN_COUNT or
            len(baseline.get("base_reservations", [])) != RESERVATION_COUNT or
            not re.fullmatch(r"[0-9a-f]{64}", baseline.get("source_audit_sha256", "")) or
            not re.fullmatch(r"[0-9a-f]{64}", baseline.get("source_candidate_sha256", ""))):
        raise ValueError("independent overlay baseline evidence is incomplete")
    return baseline


def baseline_digest(baseline=None):
    if baseline is None:
        return BASELINE_SHA256
    return hashlib.sha256(
        json.dumps(baseline, separators=(",", ":"), sort_keys=True).encode()
    ).hexdigest()


def normalized_initializers(audit_rows):
    rows = [{
        "object": row.get("object"),
        "scope_object": row.get("scope_object", row.get("object")),
        "symbol": row.get("symbol"),
        "section": row.get("section"),
        "size": row.get("size"),
        "sources": row.get("sources"),
        "build_address": row.get("address"),
    } for row in audit_rows]
    return sorted(rows, key=lambda row: (row["object"] or "", row["symbol"] or ""))


def verify_initializer_baseline(audit, baseline=None):
    baseline = baseline or load_baseline()
    if audit.get("candidate_sha256") != baseline["source_candidate_sha256"]:
        raise ValueError("linked-initializer audit is not for the independently pinned build")
    rows = audit.get("file_backed_initializers")
    if not isinstance(rows, list) or audit.get("unmapped_initializers"):
        raise ValueError("linked-initializer audit is incomplete")
    if normalized_initializers(rows) != baseline["initializers"]:
        raise ValueError("overlay symbols, scope/object, sources, sections, sizes, or addresses changed")
    return baseline


def elf_comment(elf):
    matches = [section for section in elf.sections if section.name == ".comment"]
    if len(matches) != 1:
        raise ValueError("missing or ambiguous compiler identity section")
    return [entry.decode("ascii") for entry in elf.section_bytes(matches[0]).split(b"\0") if entry]


def verify_build_baseline(elf, sections, baseline=None):
    baseline = baseline or load_baseline()
    if baseline["compiler_comment"] not in elf_comment(elf):
        raise ValueError("ELF compiler identity differs from independently pinned build")
    actual = sorted(({"name": section.name, "address": section.addr, "size": section.size}
                     for section in sections.values()), key=lambda row: row["name"])
    if actual != baseline["base_reservations"]:
        raise ValueError("ELF base reservation inventory differs from independent baseline")
    return baseline


def verify_counts(reservation_count, elf_span_count, recipe_span_count):
    if reservation_count != RESERVATION_COUNT:
        raise ValueError(
            f"expected {RESERVATION_COUNT} ELF reservations, found {reservation_count}"
        )
    if elf_span_count != OVERLAY_SPAN_COUNT:
        raise ValueError(
            f"expected {OVERLAY_SPAN_COUNT} ELF overlay spans, found {elf_span_count}"
        )
    if recipe_span_count != OVERLAY_SPAN_COUNT:
        raise ValueError(
            f"expected {OVERLAY_SPAN_COUNT} recipe overlay spans, found {recipe_span_count}"
        )


def verify_provenance_pair(elf, recipe, baseline=None):
    """Verify independent audit and exact recipe digests bound by the sealer."""
    provenance = recipe.get("overlay_provenance")
    if not isinstance(provenance, dict) or provenance.get("format") != 1:
        raise ValueError("missing audited overlay provenance in recipe")
    initializer_audit = provenance.get("linked_initializer_audit")
    if not isinstance(initializer_audit, dict):
        raise ValueError("recipe is missing the linked-initializer audit inventory")
    fixture_baseline = baseline is not None
    baseline = baseline or load_baseline()
    expected_baseline_sha = baseline_digest(baseline) if fixture_baseline else BASELINE_SHA256
    if provenance.get("baseline_sha256") != expected_baseline_sha:
        raise ValueError("recipe is not bound to the independent overlay baseline")
    verify_initializer_baseline(initializer_audit, baseline)
    if baseline["compiler_comment"] not in elf_comment(elf):
        raise ValueError("sealed ELF compiler identity differs from independent baseline")
    inventory = initializer_audit.get("file_backed_initializers")
    if not isinstance(inventory, list) or initializer_audit.get("unmapped_initializers"):
        raise ValueError("linked-initializer audit inventory is incomplete")
    computed_audit_hash = hashlib.sha256(
        json.dumps(initializer_audit, separators=(",", ":"), sort_keys=True).encode()
    ).hexdigest()
    if (computed_audit_hash != provenance.get("initializer_audit_sha256") or
            bytes.fromhex(computed_audit_hash) != read_audit_digest(elf)):
        raise ValueError("ELF overlay table is not bound to the independent initializer audit")
    if overlay_recipe_digest(recipe) != read_recipe_digest(elf):
        raise ValueError("ELF overlay table is not bound to this exact overlay recipe")
    if initializer_audit.get("candidate_sha256") != provenance.get("candidate_runtime_sha256"):
        raise ValueError("linked-initializer audit is for a different unsealed runtime")
    if (provenance.get("span_count") != len(inventory) or
            provenance.get("initializer_count") != len(inventory)):
        raise ValueError("overlay provenance count does not match its audit inventory")
    if not re.fullmatch(r"[0-9a-f]{40}", provenance.get("donor", "")):
        raise ValueError("overlay provenance does not pin the donor revision")
    for key in ("mips_reference_sha256", "private_reference_sha256",
                "candidate_runtime_sha256",
                "initializer_audit_sha256", "sealed_runtime_sha256"):
        if not re.fullmatch(r"[0-9a-f]{64}", provenance.get(key, "")):
            raise ValueError("overlay provenance is missing " + key)
    if provenance["sealed_runtime_sha256"] != hashlib.sha256(elf.data).hexdigest():
        raise ValueError("overlay provenance is not bound to this sealed ELF")
    if recipe.get("runtime_sha256") != hashlib.sha256(elf.data).hexdigest():
        raise ValueError("recipe runtime digest does not match the sealed ELF")

    # The independent post-link audit identifies each resident initializer by
    # object scope, symbol, exact section, address, extent, and source inputs.
    audit_identities = []
    seen = set()
    for row in inventory:
        identity = (row.get("object"), row.get("symbol"), row.get("scope"))
        section = row.get("section")
        if (not all(isinstance(value, str) and value for value in identity) or
                row.get("scope_object", row.get("object")) != row.get("object") or
                identity in seen or not isinstance(section, str) or
                not re.fullmatch(r"ovld_ovl_[A-Za-z0-9_]+", section) or
                type(row.get("address")) is not int or type(row.get("size")) is not int or
                row["size"] <= 0 or not isinstance(row.get("sources"), list) or
                not row["sources"] or any(not isinstance(source, str) or
                                           not source.startswith("assets/")
                                           for source in row["sources"])):
            raise ValueError("invalid or ambiguous linked initializer identity")
        seen.add(identity)
        audit_identities.append((row["address"], row["size"], section))
    return inventory, audit_identities


def verify_distribution_inventory(elf, sections, loads, recipe, page_size):
    """Require the known complete reservation + resident-overlay inventory."""
    spans = read_spans(elf)
    by_name = {row.get("name"): row for row in recipe.get("ranges", [])}
    recipe_spans = [row for row in recipe.get("ranges", [])
                    if row.get("name", "").startswith(PREFIX)]
    verify_counts(len(sections), len(spans), len(recipe_spans))
    verify_build_baseline(elf, sections)
    expected_spans = locations(elf, sections, loads, spans, page_size, zero=True)
    inventory, audit_identities = verify_provenance_pair(elf, recipe)
    expected = [(name, address, size) for name, address, size, *_ in expected_spans]
    actual = sorted(((row.get("name"), row.get("address"), row.get("size"))
                     for row in recipe_spans), key=lambda row: row[1] or -1)
    if actual != expected:
        raise ValueError("recipe overlay spans do not match the ELF restore table")
    table_identities = [(address, size, owner)
                        for _, address, size, _, owner in expected_spans]
    if sorted(audit_identities) != sorted(table_identities):
        raise ValueError("ELF spans differ from audited per-symbol overlay inventory")

    if len(by_name) != len(recipe.get("ranges", [])):
        raise ValueError("recipe contains duplicate range identities")
    for name, address, size, *_ in expected_spans:
        row = by_name.get(name)
        if (row is None or not row.get("rom_ops") or row.get("vrom") or
                not re.fullmatch(r"[0-9a-f]{64}", row.get("sha256", ""))):
            raise ValueError("overlay span lacks ROM reconstruction provenance: " + name)
    return expected_spans
