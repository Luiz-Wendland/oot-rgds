#!/usr/bin/env python3
"""Verify a user's own OoT US 1.0 dump, without copying or publishing it."""
import argparse
import hashlib
from pathlib import Path

RETAIL = '5bd1fe107bf8106b2ab6650abecd54d6'
DECOMPRESSED = '6829a16db1a34e8ce989847cd8da8d9a'

def identify(path):
    with Path(path).open('rb') as f:
        header=f.read(64)
        if len(header)!=64 or header[:4]!=bytes.fromhex('80371240'):
            raise ValueError('expected big-endian z64; byte-swapped dumps are not accepted')
        if header[0x3e]!=ord('E') or header[0x3f]!=0:
            raise ValueError('expected USA revision 1.0, not USA 1.1/1.2 or another region')
        f.seek(0)
        md5=hashlib.file_digest(f,'md5').hexdigest()
    if md5==RETAIL and Path(path).stat().st_size==33554432:
        return 'USA 1.0 compressed retail (ntsc-1.0)'
    if md5==DECOMPRESSED:
        return 'USA 1.0 decompressed (ntsc-1.0)'
    raise ValueError('ROM checksum does not match either pinned donor US 1.0 checksum')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('rom',type=Path);a=p.parse_args()
    try: print(identify(a.rom))
    except (ValueError,OSError) as e:p.exit(1,f'ROM rejected: {e}\n')
if __name__=='__main__':main()
