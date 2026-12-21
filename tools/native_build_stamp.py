#!/usr/bin/env python3
"""Generate a private source/build identity; never includes ROM data or paths."""
import argparse
import hashlib
import json
import subprocess
from pathlib import Path
from native_workspace import BASE_NAME, BASE_TREE, baseline_input

def git(root,*args):
    return subprocess.check_output(['git','-C',str(root),*args],stderr=subprocess.DEVNULL)

def native_digest(root):
    files=[root/'Makefile.native',root/'donor.lock']
    base=root/BASE_NAME
    if base.is_file():
        files.append(base)
    for folder in ('port','tools'):
        files.extend(p for p in (root/folder).rglob('*')
                     if p.is_file() and p.suffix in ('.c','.h','.patch','.py','.sh'))
    h=hashlib.sha256()
    for p in sorted(files):
        name=p.relative_to(root).as_posix().encode()
        data=p.read_bytes()
        h.update(len(name).to_bytes(8,'little'));h.update(name)
        h.update(len(data).to_bytes(8,'little'));h.update(data)
    return h.hexdigest()

def render(root,donor,plan=None):
    baseline_input(donor, BASE_TREE, root)
    try:
        native=git(root,'rev-parse','HEAD').decode().strip()
    except subprocess.CalledProcessError:
        native='archive'
    donor_head=git(donor,'rev-parse','HEAD').decode().strip()
    # Only the tracked donor diff, not ignored ROMs or extracted assets.
    diff=hashlib.sha256(git(donor,'diff','--no-ext-diff','--no-color','--binary','HEAD','--')).hexdigest()
    source=native_digest(root)
    asset=hashlib.sha256(plan.read_bytes()).hexdigest() if plan else 'none'
    identity=f'native={native} source_sha256={source} donor={donor_head} donor_diff_sha256={diff} plan_sha256={asset}'
    return ('const char gPortVersion[] = '+json.dumps('rgds-native-'+source[:12])+';\n'
            'const char gRgdsBuildIdentity[] = '+json.dumps(identity)+';\n')

def write_if_changed(out,content):
    if out.is_file() and out.read_text()==content:
        return
    out.parent.mkdir(parents=True,exist_ok=True)
    temp=out.with_suffix('.new')
    temp.write_text(content)
    temp.replace(out)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--root',type=Path,required=True)
    p.add_argument('--donor',type=Path,required=True)
    p.add_argument('--plan',type=Path)
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    write_if_changed(a.out,render(a.root.resolve(),a.donor.resolve(),a.plan))

if __name__=='__main__':
    main()
