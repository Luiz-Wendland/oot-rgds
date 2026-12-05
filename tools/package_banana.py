#!/usr/bin/env python3
"""Stage and build an audited BananaOS Ports review candidate without ROM data."""
import argparse
import hashlib
from pathlib import Path
import shutil
import tempfile
import zipfile

from audit_package import audit_dir, prep_closure
from native_local_output import new_output

ROOT = Path(__file__).resolve().parent.parent


def build_zip(elf, recipe, output):
    with tempfile.TemporaryDirectory() as tmp:
        stage = Path(tmp)
        app = stage / "oot-rgds-plus"
        prep = app / "prep"
        prep.mkdir(parents=True)

        launcher = stage / "Ocarina of Time.sh"
        shutil.copy2(ROOT / "tools/run-oot-banana.sh", launcher)
        launcher.chmod(0o755)

        game = app / "game.elf"
        shutil.copy2(elf, game)
        game.chmod(0o755)

        rec = app / "recipe.json"
        shutil.copy2(recipe, rec)
        rec.chmod(0o644)

        notices = app / "THIRD_PARTY_NOTICES.md"
        shutil.copy2(ROOT / "THIRD_PARTY_NOTICES.md", notices)
        notices.chmod(0o644)
        guide = app / "INSTALL.md"
        shutil.copy2(ROOT / "docs/INSTALL.md", guide)
        guide.chmod(0o644)

        for name in prep_closure():
            dst = prep / name
            shutil.copy2(ROOT / "tools" / name, dst)
            dst.chmod(0o644)

        report = audit_dir(stage)

        with new_output(output) as raw:
            with zipfile.ZipFile(raw, "w", compression=zipfile.ZIP_DEFLATED, compresslevel=6) as zf:
                for path in sorted(stage.rglob("*")):
                    rel = path.relative_to(stage).as_posix()
                    if path.is_dir():
                        info = zipfile.ZipInfo(rel.rstrip("/") + "/", date_time=(2026, 1, 1, 0, 0, 0))
                        info.external_attr = (0o040755 << 16) | 0x10
                        zf.writestr(info, b"")
                    else:
                        info = zipfile.ZipInfo(rel, date_time=(2026, 1, 1, 0, 0, 0))
                        mode = 0o755 if path in (launcher, game) else 0o644
                        info.external_attr = (0o100000 | mode) << 16
                        zf.writestr(info, path.read_bytes())

    digest = hashlib.sha256(output.read_bytes()).hexdigest()
    return report, digest


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--elf", type=Path, required=True)
    p.add_argument("--recipe", type=Path, required=True)
    p.add_argument("--output", type=Path, required=True)
    args = p.parse_args()
    try:
        report, digest = build_zip(args.elf, args.recipe, args.output)
    except (OSError, ValueError) as exc:
        p.exit(1, f"Package build failed: {exc}\n")
    print(f"Built candidate ZIP: {args.output} (sha256={digest})")
    print(f"Audit: {report}")


if __name__ == "__main__":
    main()
