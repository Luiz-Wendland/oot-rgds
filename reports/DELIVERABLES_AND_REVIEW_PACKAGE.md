# Phase III deliverables and review package

## Scope

`tools/phase3/make_deliverables.py` is an offline, deterministic packager. It
creates:

* `oot-rgds-phase3-debug-symbols.zip` — explicitly selected map/link report,
  symbols and debug objects, with a manifest and README.
* `oot-rgds-phase3-review.zip` — explicitly selected documentation, reports,
  sanitized evidence and tools, with a manifest and README.
* `SHA256SUMS` — hashes for experimental ZIP, reference ZIP, both generated
  archives and the final `INSTALL.md`.
* `INSTALL.md` — top-level BananaOS installation, profiles, coexistence and
  rollback guide.

It normalizes ZIP timestamps, ordering, metadata and compression, rejects
symlink/non-regular inputs, traversal and absolute paths, duplicate members,
oversized files/archives, ROM/save/cache/credential names and disallowed
private media/raw-log/review file types. Review files are opt-in by path;
directories are traversed only when explicitly selected. The experimental and
reference ZIPs are inspected without extracting them. ZIP inputs must be
regular files and their members must pass the boundary scan.

## Verification performed

The fixture is synthetic and runs wholly offline in a temporary directory
(including names with spaces). It checks deterministic byte-identical outputs,
manifest and SHA256SUMS digests, safe filtering, and rejection of traversal
and credential-like names:

```sh
python3 tests/phase3_deliverables_fixture.py
```

This is packaging-tool validation only. It does not build or validate a game
runtime, inspect physical device behavior, establish G6 compatibility, prove
performance/fidelity, or certify redistribution rights.

## Final command for the lead

Run after the final experimental ZIP has been built and independently verified.
Replace the reference path with the checked-in/read-only reference artifact
location and curate the selected review paths. Debug paths on the left side of
`=` become archive paths. The command does not build or modify `dist/`.

```sh
python3 tools/phase3/make_deliverables.py \
  --experimental dist/oot-rgds-plus-1024-phase3-experimental.zip \
  --reference reference/oot-rgds-plus-reference.zip \
  --debug runtime/runtime.map=work/player-integration-3/runtime.map \
  --debug runtime/link-report.json=work/player-integration-3/link-report.json \
  --debug runtime/game.sym=work/player-integration-3/game.sym \
  --review-root . \
  --review reports/DELIVERABLES_AND_REVIEW_PACKAGE.md \
  --review reports/BUILD_REPORT.md \
  --review reports/GATES_G0_G7_STATUS.md \
  --review reports/LICENSE_AND_PROVENANCE_STATUS.md \
  --review tools/phase3/make_deliverables.py \
  --review tests/phase3_deliverables_fixture.py \
  --review tools/phase3/INSTALL_PHASE3.md \
  --review tools/phase3/README_PHASE3.md \
  --out dist/final
```

The requested `reference/`, `dist/` and `work/player-integration-3/` inputs
were not present in this worktree at implementation time. Consequently the
command above is a lead-side template and was not run; supply real final
artifacts and confirm their provenance before execution. Do not use a
reference-baseline experiment as if it were the integrated Phase III runtime.

## Requirements and limitations

* Final experimental and reference ZIPs must exist and pass their own project
  verifier/provenance checks before this packager is used.
* Explicit debug input must be limited to useful runtime map, link report,
  symbol and debug-object files. Never pass ROM/assets, user state, raw
  captures, credentials, or private logs. The allowlist is suffix-based and
  complements, but does not replace, human review.
* Review selections must be documentation, reports, evidence and tooling that
  are cleared for distribution. Avoid raw hardware/user logs and donor-derived
  source whose redistribution status is unresolved. A file not selected is
  not included.
* Host fixture success is not a physical BananaOS/RG DS Plus test, not G6
  validation, and not evidence of scanout, performance, or fidelity.
* The archive tool enforces path, type, symlink, size and filename boundaries;
  it cannot identify every secret or copyrighted asset from arbitrary bytes.
  Inspect the resulting manifests and archives before delivery.
