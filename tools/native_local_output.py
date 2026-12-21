"""Publish complete local preparation outputs on filesystems such as exFAT."""
from contextlib import ExitStack, contextmanager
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


def cleanup_stale_temps_locked(directory, prefix=".rgds-prepare-"):
    """Remove orphan temps while holding each matching destination lock."""
    directory = Path(directory)
    if not directory.is_dir():
        return 0
    temps = [entry for entry in directory.iterdir()
             if entry.name.startswith(prefix) and entry.is_file()]
    lock_paths = {path.name[1:-5]: path for path in directory.glob(".*.lock")}
    assigned = {}
    for entry in temps:
        matches = [target for target in lock_paths
                   if entry.name.startswith(f"{prefix}{target}-")]
        if matches:
            assigned.setdefault(max(matches, key=len), []).append(entry)

    # Writers hold only one destination lock. A stable order also makes this
    # safe if that changes later, and avoids lock-order cycles with recovery.
    removed = 0
    with ExitStack() as locks:
        for target in sorted(assigned):
            lock_path = lock_paths[target]
            lock = locks.enter_context(lock_path.open("a+b"))
            fcntl.flock(lock, fcntl.LOCK_EX)
        for target, entries in assigned.items():
            for entry in entries:
                # Recheck the name/type after waiting; the writer may already
                # have atomically renamed it while recovery waited.
                if entry.is_file():
                    try:
                        entry.unlink()
                        removed += 1
                    except OSError:
                        pass
        # Temps without a persistent lock are orphans: an active new_output()
        # always creates/opens its lock before creating a temp.
        assigned_names = {entry.name for entries in assigned.values() for entry in entries}
        for entry in temps:
            if entry.name not in assigned_names and entry.is_file():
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
