#!/usr/bin/env python3
"""Offline safety/determinism fixture for tools/phase3/make_deliverables.py."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/phase3/make_deliverables.py"


def zip_file(path, members):
    with zipfile.ZipFile(path, "w", compression=zipfile.ZIP_DEFLATED) as z:
        for name, data in sorted(members.items()):
            z.writestr(name, data)


def run(*args, success=True):
    p = subprocess.run([sys.executable, str(TOOL), *map(str, args)],
                       capture_output=True, text=True)
    assert (p.returncode == 0) == success, (p.returncode, p.stdout, p.stderr)
    return p


def main():
    with tempfile.TemporaryDirectory(prefix="phase3 deliverables fixture ") as td:
        base = Path(td)
        experimental = base / "experimental input.zip"
        reference = base / "reference input.zip"
        zip_file(experimental, {"bundle/game.elf": b"synthetic runtime",
                                "bundle/README.md": b"package"})
        zip_file(reference, {"reference/README.md": b"reference"})
        review = base / "review tree with spaces"
        (review / "reports").mkdir(parents=True)
        (review / "reports/summary.md").write_text("# reviewed\n")
        (review / "tools/check.py").parent.mkdir()
        (review / "tools/check.py").write_text("print('safe')\n")
        (review / "reports/private.log").write_text("must not leak")
        (review / "ROM.z64").write_bytes(b"must not leak")
        debug_file = base / "link report.json"
        debug_file.write_text('{"status":"synthetic"}\n')
        out1, out2 = base / "out one", base / "out two"
        common = ["--experimental", experimental, "--reference", reference,
                  "--review-root", review, "--review", "reports/summary.md",
                  "--review", "tools", "--debug",
                  f"runtime/link-report.json={debug_file}"]
        run(*common, "--out", out1)
        run(*common, "--out", out2)
        for name in ("oot-rgds-phase3-debug-symbols.zip",
                     "oot-rgds-phase3-review.zip", "INSTALL.md", "SHA256SUMS"):
            assert (out1 / name).read_bytes() == (out2 / name).read_bytes(), name
        with zipfile.ZipFile(out1 / "oot-rgds-phase3-review.zip") as z:
            names = set(z.namelist())
            assert "reports/summary.md" in names and "tools/check.py" in names
            assert not any("private.log" in n or "ROM.z64" in n for n in names)
            manifest = json.loads(z.read("MANIFEST.json"))
            for row in manifest["files"]:
                assert hashlib.sha256(z.read(row["path"])).hexdigest() == row["sha256"]
        with zipfile.ZipFile(out1 / "oot-rgds-phase3-debug-symbols.zip") as z:
            assert "runtime/link-report.json" in z.namelist()
            assert not any(n.endswith(".z64") for n in z.namelist())
        sums = (out1 / "SHA256SUMS").read_text().splitlines()
        assert len(sums) == 5
        for line in sums:
            digest, name = line.split("  ", 1)
            src = {"oot-rgds-plus-1024-phase3-experimental.zip": experimental,
                   "oot-rgds-plus-phase3-reference.zip": reference}.get(name, out1 / name)
            assert hashlib.sha256(src.read_bytes()).hexdigest() == digest

        badreview = base / "bad review"
        badreview.mkdir()
        (badreview / "api_token.txt").write_text("not a credential")
        run("--experimental", experimental, "--reference", reference,
            "--review-root", badreview, "--review", "api_token.txt",
            "--debug", f"runtime/link-report.json={debug_file}",
            "--out", base / "reject-secret", success=False)
        badzip = base / "traversal.zip"
        zip_file(badzip, {"../escape.txt": b"bad"})
        run("--experimental", badzip, "--reference", reference,
            "--review-root", review, "--review", "reports/summary.md",
            "--debug", f"runtime/link-report.json={debug_file}",
            "--out", base / "reject-path", success=False)
    print("phase3 deliverables fixture: PASS (determinism, hashes, spaces, filtering, traversal)")


if __name__ == "__main__":
    main()
