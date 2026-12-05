"""Preflight the real host MIPS binutils used by the pinned donor."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

TOOLS = ('as', 'ld', 'objcopy', 'objdump', 'nm', 'strip')
CANDIDATES = ('mips64-ultra-elf-', 'mips64-elf-', 'mips64-',
              'mips-linux-gnu-', 'mips64-linux-gnu-')

def local_prefix():
    cache = Path(os.environ.get('XDG_CACHE_HOME') or Path.home()/'.cache')
    return str((cache/'oot-rgds-native/mips-binutils-2.40/bin').resolve() /
               'mips-linux-gnu-')

def check_prefix(prefix):
    if not prefix or any(c.isspace() for c in prefix):
        raise ValueError('MIPS binutils prefix must be nonempty and contain no whitespace')
    commands = {}
    for name in TOOLS:
        found = shutil.which(prefix + name)
        if not found:
            raise ValueError('missing executable: ' + prefix + name)
        commands[name] = str(Path(found).absolute())
    def run(name, *args):
        subprocess.run([commands[name], *map(str, args)], check=True,
                       stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    try:
        with tempfile.TemporaryDirectory(prefix='oot-mips-check-') as tmp:
            root = Path(tmp)
            src, obj, linked = root/'probe.s', root/'probe.o', root/'linked.o'
            src.write_text('.text\n.globl probe\nprobe:\n  nop\n')
            # Same architecture/ABI flags as the pinned donor.
            run('as', '-march=vr4300', '-32', '-no-pad-sections', '-o', obj, src)
            run('ld', '-r', '-o', linked, obj)
            with linked.open('rb') as f:
                h = f.read(20)
            if h[:6] != b'\x7fELF\x01\x02' or h[18:20] != b'\x00\x08':
                raise ValueError('MIPS probe did not produce big-endian ELF32/EM_MIPS')
            run('objdump', '-f', linked)
            run('nm', linked)
            run('strip', '-g', linked)
            run('objcopy', '-O', 'binary', linked, root/'probe.bin')
    except subprocess.CalledProcessError as e:
        raise ValueError('MIPS toolchain probe failed: ' +
                         (e.stderr or b'').decode(errors='replace').strip()) from e
    return str(Path(prefix).absolute()) if '/' in prefix else prefix

def resolve_prefix(explicit=None):
    if explicit is not None:
        return check_prefix(explicit)
    errors = []
    for prefix in (local_prefix(), *CANDIDATES):
        try:
            return check_prefix(prefix)
        except (OSError, ValueError) as e:
            errors.append(str(e))
    raise ValueError('No usable MIPS binutils. Run bash tools/bootstrap_mips.sh '
                     'or supply --mips-binutils-prefix. Tried: ' + '; '.join(errors))
