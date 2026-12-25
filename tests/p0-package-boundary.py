#!/usr/bin/env python3
"""Exercise the exact archive boundary before the private ELF audit."""
from pathlib import Path
import shutil
import stat
import sys
import tempfile
import warnings
import zipfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from audit_package import (
    audit_dir, check_package_tree, check_runtime_permissions, check_zip_members,
    expected_members, MAX_RUNTIME_BYTES,
)


def reject(fn, label):
    try:
        fn()
    except ValueError:
        return
    raise AssertionError("accepted " + label)


with tempfile.TemporaryDirectory(prefix="rgds-package-boundary-") as tmp:
    root = Path(tmp) / "tree"
    root.mkdir()
    files, dirs, sources = expected_members()
    for d in sorted(dirs):
        (root / d).mkdir()
    for f in files:
        if f in sources:
            shutil.copyfile(sources[f], root / f)
        else:
            (root / f).write_bytes(b"synthetic")
    assert set(check_package_tree(root)) == {
        Path(f).name for f in sources if "/prep/" in f
    }
    launcher = root / "Ocarina of Time.sh"
    game = root / "oot-rgds-plus/game.elf"
    launcher.chmod(0o755)
    game.chmod(0o755)
    check_runtime_permissions(root)
    for path, other in ((launcher, game), (game, launcher)):
        path.chmod(0o644)
        reject(lambda: audit_dir(root), f"non-executable {path.name}")
        other.chmod(0o755)
        path.chmod(0o755)
        check_runtime_permissions(root)
    for name in ("private.dat", "oot-rgds-plus/extra.txt",
                 "oot-rgds-plus/prep/extra.py"):
        p = root / name
        p.write_bytes(b"synthetic")
        reject(lambda: check_package_tree(root), name)
        p.unlink()
    link = root / "oot-rgds-plus/game.elf"
    link.unlink()
    link.symlink_to(root / "oot-rgds-plus/recipe.json")
    reject(lambda: check_package_tree(root), "symlink at required path")
    link.unlink()
    link.write_bytes(b"synthetic")
    src = root / "oot-rgds-plus/prep/prepare_rom.py"
    original = src.read_bytes()
    src.write_bytes(original + b"\n# extra")
    reject(lambda: check_package_tree(root), "altered preparation source")
    src.write_bytes(original)
    src.unlink()
    reject(lambda: check_package_tree(root), "missing required source")
    src.write_bytes(original)

    def archive(extra=None, omit=None, special=None, wrong_size=None, fake_large=False):
        path = Path(tmp) / "archive.zip"
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            with zipfile.ZipFile(path, "w") as z:
                for name in sorted(files):
                    if name == omit:
                        continue
                    info = zipfile.ZipInfo(name)
                    info.create_system = 3
                    mode = stat.S_IFLNK if name == special else stat.S_IFREG
                    info.external_attr = (mode | 0o644) << 16
                    payload = sources[name].read_bytes() if name in sources else b"synthetic"
                    if name == wrong_size:payload += b"!"
                    z.writestr(info, payload)
                if extra is not None:
                    z.writestr(extra, b"synthetic")
        with zipfile.ZipFile(path) as z:
            if fake_large:z.getinfo("oot-rgds-plus/game.elf").file_size=MAX_RUNTIME_BYTES+1
            check_zip_members(z)

    archive()
    for name in ("../outside", "/absolute", "oot-rgds-plus//game.elf",
                 "oot-rgds-plus/../game.elf", "private.dat",
                 "oot-rgds-plus/prep/extra.py", "oot-rgds-plus/game.elf"):
        reject(lambda: archive(extra=name), "ZIP member " + name)
    reject(lambda: archive(omit="oot-rgds-plus/game.elf"), "missing ELF")
    reject(lambda: archive(special="oot-rgds-plus/game.elf"), "ZIP symlink")
    reject(lambda: archive(wrong_size="Ocarina of Time.sh"), "reviewed source size drift")
    reject(lambda: archive(fake_large=True), "oversize declared payload")

print("PASS: exact package file closure, reviewed source bytes, archive names/types and duplicate rejection")
