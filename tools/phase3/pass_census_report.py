#!/usr/bin/env python3
"""Validate and summarize the opt-in Phase III GLES pass census.

Input is the JSON summary written by rgds_p3_pass_census_write_json* or the
per-pass JSONL stream. Counters are observed GL call/pass counts; model_bytes
are labeled D4 and are not hardware measurements. This tool performs no GPU
measurement and invents no timings/FPS.
"""
import argparse
import json
import sys
from pathlib import Path

SCHEMA = 1
REQUIRED_EVIDENCE = (
    "observed GL call/pass counts",
    "D4",
    "NOT measured",
    "AFBC",
)


class CensusError(ValueError):
    pass


def require(ok, message):
    if not ok:
        raise CensusError(message)


def load_input(path):
    text = Path(path).read_text(encoding="utf-8")
    stripped = text.strip()
    if not stripped:
        raise CensusError("empty census input")
    if stripped.startswith("{"):
        # Could still be multiple JSONL lines; try one object first.
        try:
            obj = json.loads(stripped)
            if isinstance(obj, dict) and "last_passes" in obj:
                return obj, "summary"
        except json.JSONDecodeError:
            pass
    rows = []
    for lineno, line in enumerate(text.splitlines(), 1):
        if not line.strip():
            continue
        try:
            row = json.loads(line)
        except json.JSONDecodeError as exc:
            raise CensusError(f"line {lineno}: invalid JSON: {exc}") from exc
        require(isinstance(row, dict), f"line {lineno}: not an object")
        rows.append(row)
    require(rows, "no JSONL rows")
    require(all(r.get("type") == "pass" for r in rows), "JSONL rows must be type=pass")
    return rows, "jsonl"


def validate_summary(d):
    require(d.get("schema") == SCHEMA, "summary schema must be 1")
    evidence = d.get("evidence")
    require(isinstance(evidence, dict), "missing evidence object")
    require(evidence.get("hardware_timers") == 0, "hardware timers must be disabled")
    require(evidence.get("added_sync_queries_readbacks") == 0,
            "census must not add sync/queries/readbacks")
    blob = json.dumps(d, sort_keys=True)
    for token in REQUIRED_EVIDENCE:
        require(token.lower() in blob.lower(), f"missing evidence disclaimer token: {token}")
    passes = d.get("passes")
    require(isinstance(passes, dict), "missing passes object")
    require(passes.get("total", 0) >= 0, "passes.total invalid")
    require(isinstance(d.get("last_passes"), list), "missing last_passes list")
    require(passes.get("total", 0) >= len(d["last_passes"]),
            "last_passes exceeds passes.total")
    # Ring is capped at 64; total can exceed it. Every stored pass sequence
    # must be strictly increasing and 1-based.
    seqs = [p.get("seq") for p in d["last_passes"]]
    require(all(isinstance(s, int) and s >= 1 for s in seqs),
            "last_passes seq must be positive integers")
    require(all(a < b for a, b in zip(seqs, seqs[1:])), "last_passes seq not ordered")
    hist = d.get("last_passes", [])
    if hist:
        require(passes.get("total", 0) >= hist[-1].get("seq", 0),
                "passes.total smaller than last recorded seq")
    compose = d.get("compose")
    require(isinstance(compose, dict), "missing compose object")
    require(compose.get("layers", 0) == compose.get("plain_layers", 0) +
            compose.get("effect_layers", 0), "compose layer partition mismatch")
    fbo = d.get("fbo")
    require(isinstance(fbo, dict), "missing fbo object")
    require(fbo.get("binds", 0) >= fbo.get("transitions", 0),
            "fbo binds smaller than transitions")
    require(fbo.get("binds", 0) >= fbo.get("redundant_binds", 0),
            "fbo binds smaller than redundant binds")
    decal = d.get("decal")
    require(isinstance(decal, dict), "missing decal object")
    require(decal.get("entries", 0) == decal.get("alias_entries", 0) +
            decal.get("noalias_entries", 0), "decal entry partition mismatch")
    clears = d.get("clears")
    require(isinstance(clears, dict), "missing clears object")
    require(clears.get("invalidate_color_calls", 0) >=
            clears.get("compose_full_overwrites", 0),
            "invalidate color calls smaller than compose full overwrites")
    draws = d.get("draws")
    require(isinstance(draws, dict), "missing draws object")
    require(draws.get("total", 0) == draws.get("batches", 0) +
            draws.get("immediate", 0), "draw partition mismatch")
    targets = d.get("targets")
    require(isinstance(targets, dict), "missing targets object")
    require(len(targets.get("role_names", [])) == len(targets.get("binds", [])),
            "target role/bind arrays mismatch")
    model = d.get("model_bytes_d4")
    require(isinstance(model, dict), "missing model_bytes_d4 object")
    require("NOT measured" in model.get("evidence", ""),
            "model bytes evidence must state NOT measured")
    return True


def summarize_summary(d):
    return {
        "schema": d["schema"],
        "source_kind": "summary",
        "enabled": bool(d.get("enabled", 0)),
        "mode": d.get("mode"),
        "passes": d.get("passes"),
        "pose_calls": d.get("pose_calls"),
        "pose": d.get("pose"),
        "hidden": d.get("hidden"),
        "fbo": d.get("fbo"),
        "clears": d.get("clears"),
        "decal": d.get("decal"),
        "lazy_canonical": d.get("lazy_canonical"),
        "draws": d.get("draws"),
        "records": d.get("records"),
        "compose": d.get("compose"),
        "uploads": d.get("uploads"),
        "reads": d.get("reads"),
        "model_bytes_d4": {k: v for k, v in d.get("model_bytes_d4", {}).items()
                           if k != "evidence"},
        "model_bytes_evidence": d.get("model_bytes_d4", {}).get("evidence"),
        "last_pass_count": len(d.get("last_passes", [])),
        "last_pass_kinds": [p.get("kind_name") for p in d.get("last_passes", [])],
        "claims": {"hardware_timers": False, "model_bytes_are_measured": False},
    }


def summarize_jsonl(rows):
    kinds = {}
    for row in rows:
        require(row.get("schema") == SCHEMA, "JSONL row schema must be 1")
        require(isinstance(row.get("seq"), int) and row["seq"] >= 1,
                "JSONL row seq invalid")
        require("kind_name" in row and "role_name" in row,
                "JSONL row missing kind/role name")
        kinds[row["kind_name"]] = kinds.get(row["kind_name"], 0) + 1
    return {
        "schema": SCHEMA,
        "source_kind": "jsonl",
        "rows": len(rows),
        "first_seq": rows[0]["seq"],
        "last_seq": rows[-1]["seq"],
        "kind_histogram": kinds,
        "claims": {"hardware_timers": False, "model_bytes_are_measured": False},
    }


def markdown(summary):
    lines = [
        "# GLES pass census summary",
        "",
        f"- source_kind: `{summary.get('source_kind')}`",
        "- model bytes: D4 uncompressed attachment model, NOT measured",
        "- hardware timers/sync/readbacks added: no",
        "",
    ]
    if summary.get("source_kind") == "summary":
        p = summary["passes"]
        lines += [
            "## Passes",
            f"- total: {p.get('total')}",
            f"- canonical: {p.get('canonical')} / upper: {p.get('upper')} "
            f"(eager {p.get('upper_eager')}, lazy {p.get('upper_lazy')}) "
            f"/ preview: {p.get('preview')}",
            f"- lazy canonical: {p.get('lazy_canonical')}, hidden: {p.get('hidden_canonical')}",
            f"- compose: {p.get('compose')} (scanout upper {p.get('compose_scanout_upper')}, "
            f"lower {p.get('compose_scanout_lower')})",
            "",
            "## Target/FBO",
            f"- binds: {summary['fbo'].get('binds')} "
            f"(transitions {summary['fbo'].get('transitions')}, "
            f"redundant {summary['fbo'].get('redundant_binds')})",
            f"- DEC entries/exits: {summary['decal'].get('entries')}/"
            f"{summary['decal'].get('exits')} "
            f"(alias {summary['decal'].get('alias_entries')})",
            f"- depth discards: {summary['clears'].get('depth_discards')}",
            f"- compose clears: {summary['clears'].get('compose_clears')}, "
            f"full-overwrite hints: {summary['clears'].get('compose_full_overwrites')}",
            "",
            "## Work",
            f"- draws: {summary['draws'].get('total')} "
            f"(batches {summary['draws'].get('batches')}, "
            f"triangles {summary['draws'].get('triangles')})",
            f"- compose layers: {summary['compose'].get('layers')} "
            f"(plain {summary['compose'].get('plain_layers')}, "
            f"effect {summary['compose'].get('effect_layers')})",
            f"- bottom uploads: {summary['uploads'].get('bottom_uploads')} "
            f"(bytes {summary['uploads'].get('bottom_upload_bytes')})",
            "",
        ]
    else:
        lines += [
            f"- rows: {summary.get('rows')} (seq {summary.get('first_seq')}..{summary.get('last_seq')})",
            f"- kinds: `{json.dumps(summary.get('kind_histogram'), sort_keys=True)}`",
            "",
        ]
    return "\n".join(lines)


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("input", help="census summary JSON or per-pass JSONL")
    ap.add_argument("--json-out", type=Path)
    ap.add_argument("--markdown", action="store_true")
    args = ap.parse_args(argv)
    try:
        data, kind = load_input(args.input)
        if kind == "summary":
            validate_summary(data)
            summary = summarize_summary(data)
        else:
            summary = summarize_jsonl(data)
    except CensusError as exc:
        print(f"FAIL pass_census_report: {exc}", file=sys.stderr)
        return 2
    if args.json_out:
        args.json_out.write_text(json.dumps(summary, indent=2, sort_keys=True) + "\n",
                                 encoding="utf-8")
    print(markdown(summary) if args.markdown else json.dumps(summary, indent=2, sort_keys=True))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
