"""Publish complete local preparation outputs on filesystems such as exFAT."""
from contextlib import contextmanager
import fcntl
import os
from pathlib import Path
import tempfile


def cleanup_stale_temps(directory, prefix=".rgds-prepare-"):
    """Remove leftover temporary files from interrupted preparations."""
    directory = Path(directory)
    if not directory.is_dir():
        return 0
    removed = 0
    for entry in directory.iterdir():
        if entry.name.startswith(prefix) and entry.is_file():
            try:
                entry.unlink()
                removed += 1
            except OSError:
                pass
    return removed


def _fsync_dir(directory):
    try:
        dfd = os.open(str(directory), os.O_RDONLY)
    except OSError:
        return
    try:
        os.fsync(dfd)
    except OSError:
        pass
    finally:
        os.close(dfd)


@contextmanager
def new_output(path, replace=False):
    # Serializes cooperating preparations. The lock is retained so another
    # process can never lock a different inode while this one is active.
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    lock_path = path.parent / ("." + path.name + ".lock")
    temp_prefix = f".rgds-prepare-{path.name}-"
    with lock_path.open("a+b") as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        # Holding LOCK_EX guarantees no active writer uses this prefix.
        cleanup_stale_temps(path.parent, prefix=temp_prefix)
        if not replace and os.path.lexists(path):
            raise FileExistsError(f"output already exists: {path}")
        fd, temp = tempfile.mkstemp(prefix=temp_prefix, dir=path.parent)
        try:
            with os.fdopen(fd, "wb") as file:
                yield file
                file.flush()
                os.fsync(file.fileno())
            os.replace(temp, path)
            _fsync_dir(path.parent)
        finally:
            if os.path.lexists(temp):
                os.unlink(temp)
