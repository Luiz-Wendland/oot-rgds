#!/usr/bin/env python3
"""Create deterministic Phase III debug/review archives and distribution hashes.

This tool is an offline packager. Inputs are explicit; no source tree is
recursively archived unless named with --review. ZIP members are normalized.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import sys
import zipfile

EPOCH = (2026, 1, 1, 0, 0, 0)
MAX_FILE = 512 * 1024 * 1024
MAX_TOTAL = 2 * 1024 * 1024 * 1024
MAX_MEMBERS = 10000
SECRET = re.compile(r'(^|[._/-])(secret|credential|token|password|passwd|cookie|private.?key|id_rsa|\.env)([._/-]|$)', re.I)
ROM_NAMES = re.compile(r'(^|/)(baserom|rom|game\.rom|oot-rgds-native/(saves|cache)|saves|cache)(/|\.|$)', re.I)
ROM_SUFFIX = {'.z64','.n64','.v64','.sra','.srm','.sav','.rtc','.ips','.bps','.ppf','.iso','.cue','.bin'}
PRIVATE_SUFFIX = {'.png','.jpg','.jpeg','.webp','.gif','.mp4','.mkv','.wav','.flac','.mp3','.log'}
DEBUG_SUFFIX = {'.map','.txt','.json','.sym','.symbols','.elf','.o','.a','.debug','.dwarf'}
REVIEW_SUFFIX = {'.md','.txt','.json','.csv','.py','.sh','.toml','.yaml','.yml','.diff','.patch'}


def sha(path):
    h=hashlib.sha256()
    with Path(path).open('rb') as f:
        for b in iter(lambda:f.read(1024*1024), b''): h.update(b)
    return h.hexdigest()


def safe_rel(raw):
    p=PurePosixPath(raw)
    if not raw or '\\' in raw or raw.startswith('/') or any(x in ('','.','..') for x in raw.split('/')):
        raise ValueError(f'unsafe archive path: {raw!r}')
    if p.is_absolute() or any(':' in x for x in p.parts): raise ValueError(f'unsafe archive path: {raw!r}')
    return p.as_posix()


def reject_name(name, *, debug=False):
    low=name.lower(); suffix=Path(low).suffix
    if SECRET.search(low): raise ValueError(f'private/credential-like path rejected: {name}')
    if ROM_NAMES.search(low) or suffix in ROM_SUFFIX: raise ValueError(f'ROM/save/cache path rejected: {name}')
    if suffix in PRIVATE_SUFFIX: raise ValueError(f'private media/raw log rejected: {name}')
    allowed=DEBUG_SUFFIX if debug else REVIEW_SUFFIX
    if suffix and suffix not in allowed: raise ValueError(f'file type not permitted: {name}')


def read_regular(path):
    p=Path(path)
    if p.is_symlink() or not p.is_file(): raise ValueError(f'not a regular non-symlink file: {p}')
    if p.stat().st_size > MAX_FILE: raise ValueError(f'file exceeds size limit: {p}')
    return p.read_bytes()


def inspect_zip(path):
    p=Path(path)
    if p.is_symlink() or not p.is_file() or p.suffix.lower()!='.zip': raise ValueError('experimental/reference input must be a regular .zip')
    with zipfile.ZipFile(p) as z:
        if len(z.infolist()) > MAX_MEMBERS: raise ValueError('input ZIP has too many members')
        total=0; seen=set()
        for i in z.infolist():
            n=safe_rel(i.filename.rstrip('/'))
            if n in seen: raise ValueError(f'duplicate ZIP member: {n}')
            seen.add(n)
            mode=(i.external_attr>>16)&0xffff; typ=stat.S_IFMT(mode)
            if typ not in (0,stat.S_IFREG,stat.S_IFDIR): raise ValueError(f'non-regular ZIP member: {n}')
            if typ==stat.S_IFLNK: raise ValueError(f'symlink ZIP member: {n}')
            if not i.is_dir():
                if i.file_size>MAX_FILE: raise ValueError(f'ZIP member too large: {n}')
                total+=i.file_size
                if total>MAX_TOTAL: raise ValueError('ZIP uncompressed size limit exceeded')
                # Package ZIP permits required runtime payload, but not ROM/user data.
                low=n.lower()
                if SECRET.search(low) or ROM_NAMES.search(low) or Path(low).suffix in {'.z64','.n64','.v64','.sav','.srm','.sra','.rtc','.ips','.bps','.ppf'}:
                    raise ValueError(f'forbidden experimental ZIP member: {n}')
                with z.open(i) as f:
                    if f.read(1) and i.file_size==0: raise ValueError(f'bad size metadata: {n}')
        if z.testzip() is not None: raise ValueError('corrupt input ZIP')


def write_zip(target, files):
    # files: relative name -> (bytes, mode); stable order, timestamp, attrs
    target=Path(target); target.parent.mkdir(parents=True,exist_ok=True)
    with zipfile.ZipFile(target,'w',compression=zipfile.ZIP_DEFLATED,compresslevel=9) as z:
        for name,(data,mode) in sorted(files.items()):
            name=safe_rel(name)
            info=zipfile.ZipInfo(name,EPOCH); info.create_system=3
            info.external_attr=(stat.S_IFREG|mode)<<16
            info.compress_type=zipfile.ZIP_DEFLATED
            z.writestr(info,data,compress_type=zipfile.ZIP_DEFLATED,compresslevel=9)


def manifest(files, kind):
    rows=[{'path':n,'bytes':len(d),'sha256':hashlib.sha256(d).hexdigest()} for n,(d,_) in sorted(files.items())]
    body={'schema':1,'kind':kind,'files':rows}
    return (json.dumps(body,indent=2,sort_keys=True)+'\n').encode()


def review_sources(root, selections):
    base=Path(root).resolve(); result={}
    if not selections: raise ValueError('at least one --review selection is required')
    for selection in selections:
        rel=safe_rel(selection); src=base.joinpath(*PurePosixPath(rel).parts)
        if not src.exists(): raise ValueError(f'review input missing: {rel}')
        paths=[src] if src.is_file() else sorted(src.rglob('*'))
        for p in paths:
            if p.is_dir(): continue
            if p.is_symlink() or not p.is_file(): raise ValueError(f'non-regular review input: {p}')
            resolved=p.resolve()
            if not resolved.is_relative_to(base): raise ValueError(f'review input escapes root: {p}')
            name=p.relative_to(base).as_posix(); reject_name(name)
            data=read_regular(p)
            result[name]=(data,0o755 if p.suffix=='.sh' and os.access(p,os.X_OK) else 0o644)
    if not result: raise ValueError('review selection has no files')
    return result


def debug_sources(items):
    out={}
    for item in items:
        if '=' not in item: raise ValueError('--debug must be ARCHIVE/PATH=FILE')
        name,raw=item.split('=',1); name=safe_rel(name); reject_name(name,debug=True)
        if name in out: raise ValueError(f'duplicate debug output: {name}')
        out[name]=(read_regular(raw),0o644)
    if not out: raise ValueError('at least one --debug input required')
    return out


def final_install():
    root_install = Path(__file__).resolve().parents[2] / "INSTALL.md"
    if root_install.is_file():
        return root_install.read_bytes()
    return '''# Ocarina of Time RG DS — Phase III experimental package

Este é um pacote experimental ROM-free para revisão interna; **não é release estável nem
liberado para redistribuição pública**. Forneça sua própria ROM USA 1.0 local; nunca
inclua ou envie ROMs, saves, caches, credenciais ou capturas privadas. Os hashes dos
artefatos estão em `SHA256SUMS`.

## Instalação no BananaOS

1. Feche o jogo. Faça backup da instalação estável `oot-rgds-plus/` e dos dados do usuário.
2. Extraia `oot-rgds-plus-1024-phase3-experimental.zip` no diretório de Ports do BananaOS.
   Mantenha os seis launchers `.sh` ao lado de `oot-rgds-plus-1024-phase3/`; não renomeie a pasta.
3. Coloque sua `baserom.z64` somente na pasta experimental. Não são necessários compilador,
   SDK, ferramentas ou internet no aparelho.
4. Inicie **Ocarina of Time - Optimized 1024** no menu Ports. Os outros perfis são opt-in:
   Reference 1024 (controle), Experimental GLES (clamps exatos + textura constante),
   Direct KMS (DRM/KMS + lower independente, fallback SDL), Max Experimental (combinação)
   e Diagnostic (logs limitados; nunca coleta ROM/save/cache).

## Perfis e coexistência

O preset alvo `NATIVE 1024 — 60 FPS` configura 1024×768 internos, alvo de 60 Hz, lógica
20 Hz, três poses interpoladas e duas telas; **é uma meta de configuração, não uma promessa
de 60 FPS ou scanout físicos**. `Optimized 1024` mantém SDL e todos os flags P3 de
shader/textura/KMS desligados; `Experimental GLES`/`Max Experimental` ativam os caminhos
opt-in; `Direct KMS` tenta KMS e usa SDL como fallback seguro (retry único apenas no código
de saída dedicado de falha de backend). A árvore experimental tem seu próprio
`oot-rgds-native/`; no primeiro uso pode importar uma cópia de saves/config regulares da
árvore estável, com rollback e sem sobrescrever estado experimental existente. Opções
salvas do usuário prevalecem sobre os defaults de instalação nova.

## Rollback

Saia normalmente e inicie a entrada estável **Ocarina of Time**. Para remover o
experimento, preserve saves experimentais desejados e remova apenas
`oot-rgds-plus-1024-phase3/` e os seis launchers; `oot-rgds-plus/` não é modificado pelo
launcher experimental.

## Limites e suporte

O ZIP de referência (`oot-rgds-plus-phase3-reference.zip`) é o pacote legado da baseline
`187bb92` para comparação, não um substituto instalável do pacote Phase 3. Testes
offline/host não estabelecem comportamento físico no RG DS Plus, G6 (licença/proveniência),
scanout, FPS, banda, térmica ou aceitação de fidelidade retail. G6 segue bloqueado e G7
não foi executado. Compartilhe apenas excertos revistos e limitados; nunca envie o
diretório de dados completo.
'''.encode()

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--experimental',required=True,type=Path)
    ap.add_argument('--reference',required=True,type=Path)
    ap.add_argument('--debug',action='append',default=[],metavar='ARCHIVE/PATH=FILE')
    ap.add_argument('--review-root',required=True,type=Path)
    ap.add_argument('--review',action='append',default=[],metavar='RELATIVE_PATH')
    ap.add_argument('--out',required=True,type=Path)
    a=ap.parse_args(); out=a.out
    try:
        inspect_zip(a.experimental); inspect_zip(a.reference)
        debug=debug_sources(a.debug); review=review_sources(a.review_root,a.review)
        out.mkdir(parents=True,exist_ok=True)
        # Never overwrite inputs and reject symlinks in output targets.
        targets=[out/'oot-rgds-phase3-debug-symbols.zip',out/'oot-rgds-phase3-review.zip',out/'INSTALL.md',out/'SHA256SUMS']
        if any(t.is_symlink() for t in targets): raise ValueError('symlink output target refused')
        debug['MANIFEST.json']=(manifest(debug,'debug-symbols'),0o644)
        debug['README.md']=(b'# Phase III debug symbols\n\nOffline symbols and link evidence only. No ROM, game assets, saves, cache, credentials, or private logs are permitted. Match these files to the runtime identity recorded by the accompanying link report.\n',0o644)
        # Rebuild manifest after README is added, excluding self-reference.
        debug['MANIFEST.json']=(manifest({k:v for k,v in debug.items() if k!='MANIFEST.json'},'debug-symbols'),0o644)
        review['MANIFEST.json']=(manifest(review,'review-package'),0o644)
        review['README.md']=(b'# Phase III review package\n\nSelected, sanitized documentation and evidence. Manifest hashes cover selected source files, not this README or manifest. No private logs, ROM, assets, saves, caches, credentials, or captures.\n',0o644)
        write_zip(targets[0],debug); write_zip(targets[1],review)
        install=final_install(); targets[2].write_bytes(install)
        entries=[(a.experimental,'oot-rgds-plus-1024-phase3-experimental.zip'),(a.reference,'oot-rgds-plus-phase3-reference.zip'),(targets[0],targets[0].name),(targets[1],targets[1].name),(targets[2],'INSTALL.md')]
        (out/'SHA256SUMS').write_text(''.join(f'{sha(p)}  {name}\n' for p,name in entries))
        print(f'created {targets[0]}\ncreated {targets[1]}\ncreated {targets[2]}\ncreated {out / "SHA256SUMS"}')
    except (OSError,ValueError,zipfile.BadZipFile,RuntimeError) as e:
        ap.exit(2,f'deliverables failed: {e}\n')

if __name__=='__main__': main()
