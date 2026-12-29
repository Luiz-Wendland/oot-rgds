#!/usr/bin/env python3
"""Local-only donor extraction and experimental full native compile.

Never uploads, runs, installs, or packages the executable. Creates a fresh
detached worktree or explicitly resumes a clean, pinned pre-patch worktree.
On failure, keeps the worktree and diagnostics for the developer to continue.
"""
import argparse
import hashlib
import os
from pathlib import Path
import subprocess
import zipfile

from check_rom import RETAIL, identify
from mips_toolchain import resolve_prefix
from native_workspace import materialize

ROOT = Path(__file__).resolve().parents[1]
PIN = '2e5f586466b95fd64eb82914a1fc5e83e3de3f94'
SIZE = 32 * 1024 * 1024

def read_retail(path):
    path = Path(path)
    if path.suffix.lower() == '.zip':
        with zipfile.ZipFile(path) as z:
            entries = [i for i in z.infolist() if not i.is_dir()
                       and i.filename.lower().endswith('.z64') and i.file_size == SIZE]
            if len(entries) != 1:
                raise ValueError('ZIP must contain exactly one 32 MiB .z64 candidate')
            # Never extract archive paths. Read only the selected ROM.
            with z.open(entries[0]) as f:
                data = f.read(SIZE + 1)
    else:
        if path.stat().st_size != SIZE:
            raise ValueError('expected 32 MiB retail ROM')
        with path.open('rb') as f:
            data = f.read(SIZE + 1)
    if (len(data) != SIZE or data[:4] != bytes.fromhex('80371240')
            or data[0x3e:0x40] != b'E\x00'
            or hashlib.md5(data).hexdigest() != RETAIL):
        raise ValueError('ROM does not match pinned USA 1.0 retail dump')
    return data

def run(args, cwd):
    subprocess.run([str(x) for x in args], cwd=cwd, check=True)

def output(args, cwd):
    return subprocess.check_output([str(x) for x in args], cwd=cwd, text=True).strip()

def check_resume(donor, work):
    # Only resume setup/reference: never discard partially applied patches.
    registered = output(['git', 'worktree', 'list', '--porcelain', '-z'], donor)
    if 'worktree '+str(work) not in registered.split('\0'):
        raise ValueError('resume worktree is not registered in the pinned donor')
    if output(['git', 'rev-parse', 'HEAD'], work) != PIN:
        raise ValueError('resume worktree HEAD is not the pinned donor')
    if output(['git', 'status', '--porcelain', '--untracked-files=no'], work):
        raise ValueError('resume requires unmodified tracked donor files (pre-patch only)')
    rom = work/'baseroms/ntsc-1.0/baserom.z64'
    if rom.is_symlink() or not rom.is_file():
        raise ValueError('resume requires the existing private retail ROM')
    if rom.resolve() != rom:
        raise ValueError('resume ROM path must not traverse symlinks')
    run(['git', 'check-ignore', str(rom.relative_to(work))], work)
    read_retail(rom)
    return rom

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--donor', type=Path, required=True)
    p.add_argument('--worktree', type=Path, required=True)
    p.add_argument('--rom', type=Path, required=True)
    p.add_argument('--resume', action='store_true', help='reuse clean pinned pre-patch worktree after setup failure')
    p.add_argument('--mips-binutils-prefix', default=os.environ.get('MIPS_BINUTILS_PREFIX') or None,
                   help='host MIPS prefix (e.g. /local/bin/mips-linux-gnu-); auto-probe if omitted')
    p.add_argument('--stage', choices=['prepare', 'code', 'assets', 'elf'], default='elf')
    p.add_argument('--cc')
    p.add_argument('--objcopy')
    p.add_argument('--sdl-cflags')
    p.add_argument('--sdl-libs')
    p.add_argument('--libdrm-include', default=os.environ.get('PHASE3_LIBDRM_INC') or None,
                   help='libdrm header tree for the opt-in KMS module (default: $PHASE3_LIBDRM_INC or sdk/libdrm beside the worktree)')
    p.add_argument('--jobs', type=int, default=min(os.cpu_count() or 1, 8))
    a = p.parse_args()
    donor, work = a.donor.resolve(), a.worktree.resolve()
    if a.worktree.is_symlink() or donor == work or donor in work.parents or ROOT in work.parents:
        p.error('choose a worktree outside both source repositories')
    if a.resume and not work.is_dir():
        p.error('--resume requires an existing worktree')
    if not a.resume and work.exists():
        p.error('choose a fresh worktree or use --resume for a pre-patch setup failure')
    if any(any(c.isspace() for c in str(v)) for v in (ROOT, donor, work)):
        p.error('native make paths must not contain whitespace (ROM path may)')
    if a.jobs < 1:
        p.error('jobs must be positive')
    if a.stage != 'prepare' and not all((a.cc, a.objcopy, a.sdl_cflags, a.sdl_libs)):
        p.error('code/elf stages require compiler, objcopy and target SDL flags')
    try:
        if output(['git', 'rev-parse', PIN+'^{commit}'], donor) != PIN:
            raise ValueError('pinned donor unavailable')
        if a.stage != 'prepare':
            triplet = output([a.cc, '-dumpmachine'], ROOT)
            if not triplet.startswith('aarch64') or 'linux' not in triplet:
                raise ValueError('expected AArch64 Linux cross compiler')
        data = read_retail(a.rom)
        prefix = resolve_prefix(a.mips_binutils_prefix)
        print('Verified host MIPS binutils:', prefix, flush=True)
        os.umask(0o077)
        if a.resume:
            rom = check_resume(donor, work)
            print('Resuming private pre-patch worktree:', work, flush=True)
        else:
            run(['git', 'worktree', 'add', '--detach', work, PIN], donor)
            print('Private worktree:', work, flush=True)
            rom = work/'baseroms/ntsc-1.0/baserom.z64'
            if rom.exists() or rom.is_symlink():
                raise ValueError('refuse to overwrite donor ROM')
            run(['git', 'check-ignore', str(rom.relative_to(work))], work)
            with rom.open('xb') as f:
                f.write(data)
        del data
        print(identify(rom), flush=True)
        # Use the donor's documented asset pipeline before applying native
        # patches. It may require the donor's N64 build dependencies.
        mips = 'MIPS_BINUTILS_PREFIX='+prefix
        run(['make', 'setup', 'VERSION=ntsc-1.0', mips], work)
        run(['make', 'VERSION=ntsc-1.0', 'COMPARE=0', mips, '-j'+str(a.jobs)], work)
        decompressed = work/'baseroms/ntsc-1.0/baserom-decompressed.z64'
        if 'decompressed' not in identify(decompressed):
            raise ValueError('unexpected decompressed ROM')
        tree = materialize(work)
        print('Donor assets generated privately; verified native tree:', tree, flush=True)
        if a.stage == 'prepare':
            return 0
        make=['make','-f',ROOT/'Makefile.native','-j'+str(a.jobs),
              'CC='+a.cc,'OBJCOPY='+a.objcopy,
              'SDL_CFLAGS='+a.sdl_cflags,'SDL_LIBS='+a.sdl_libs]
        if a.libdrm_include:
            make.append('PHASE3_LIBDRM_INC='+str(Path(a.libdrm_include).resolve()))
        if a.stage=='code':
            run(make+['native-code'],work)
        else:
            layout=work/'build/rgds-native-layout'
            plan=work/'build/rgds-native-plan'
            run(make+['native-assets','BUILD='+str(layout.relative_to(work))],work)
            manifest=layout/'asset-manifest.txt'
            manifest.write_text(output(['make','-s','-f',ROOT/'Makefile.native',
                                        'native-asset-manifest','CC='+a.cc],work)+'\n')
            reference=work/'build/ntsc-1.0/oot-ntsc-1.0.elf'
            run(['python3',ROOT/'tools/native_asset_pack.py','plan',
                 '--donor',work,'--manifest',manifest,'--cc',a.cc,
                 '--object-root',layout,'--out',plan,'--reference',reference],work)
            if a.stage=='elf':
                # Separate object root: no cached object compiled with the
                # original VROM constants can enter the second-pass link.
                run(make+['native-elf','RGDS_ASSET_PLAN='+str(plan)],work)
        print('Development compile stage succeeded. No runtime or release validation.', flush=True)
        return 0
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.CalledProcessError) as e:
        p.exit(1, f'Native bring-up stopped: {e}\nWorktree (if created) preserved at {work}.\n')

if __name__ == '__main__':
    raise SystemExit(main())
