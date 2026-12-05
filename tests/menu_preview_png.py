#!/usr/bin/env python3
"""Convert only synthetic 320x240 RG DS menu fixture frames to PNG."""
import pathlib
import struct
import sys
import zlib

WIDTH, HEIGHT = 320, 240
HEADER = b"P6\n320 240\n255\n"


def chunk(kind, data):
    body = kind + data
    return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))


def convert(path):
    raw = path.read_bytes()
    if not raw.startswith(HEADER) or len(raw) != len(HEADER) + WIDTH * HEIGHT * 3:
        raise ValueError(f"unexpected fixture frame: {path.name}")
    rgb = raw[len(HEADER):]
    rows = b"".join(b"\0" + rgb[y * WIDTH * 3:(y + 1) * WIDTH * 3] for y in range(HEIGHT))
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", WIDTH, HEIGHT, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(rows, 9)) + chunk(b"IEND", b"")
    path.with_suffix(".png").write_bytes(png)


if __name__ == "__main__":
    for frame in sorted(pathlib.Path(sys.argv[1]).glob("*.ppm")):
        convert(frame)
