#!/usr/bin/env python3
"""Generate a tiny deterministic baseline 4:2:0 JPEG, no game assets/dependencies."""
import sys
from pathlib import Path

def marker(code, payload):
    return bytes((255, code)) + (len(payload) + 2).to_bytes(2, "big") + payload

def jpeg():
    # DC categories 0..11 at length four, AC EOB at length one.
    dc = bytes([0, 0, 0, 12] + [0] * 12 + list(range(12)))
    ac = bytes([1] + [0] * 15 + [0])
    out = bytearray(b"\xff\xd8")
    out += marker(0xe0, b"JFIF\0\x01\x01\x00\x00\x01\x00\x01\x00\x00")
    out += marker(0xdb, bytes([0] + [1] * 64))
    out += marker(0xc0, bytes([8, 0, 240, 1, 64, 3, 1, 0x22, 0, 2, 0x11, 0, 3, 0x11, 0]))
    out += marker(0xc4, bytes([0]) + dc + bytes([0x10]) + ac)
    out += marker(0xda, bytes([3, 1, 0, 2, 0, 3, 0, 0, 63, 0]))
    bits = []
    pred = [0, 0, 0]
    def block(c, value):
        diff = value - pred[c]
        pred[c] = value
        n = abs(diff).bit_length()
        bits.append(f"{n:04b}")
        if n:
            bits.append(f"{diff if diff >= 0 else diff + (1 << n) - 1:0{n}b}")
        bits.append("0") # EOB
    for my in range(15):
        for mx in range(20):
            y = (68 if mx < 10 else 132) if my < 7 else (196 if mx < 10 else 228)
            for _ in range(4):
                block(0, 8 * (y - 128))
            block(1, 0)
            block(2, 0)
    stream = "".join(bits)
    stream += "1" * (-len(stream) % 8)
    for i in range(0, len(stream), 8):
        v = int(stream[i:i+8], 2)
        out.append(v)
        if v == 255:
            out.append(0)
    out += b"\xff\xd9"
    return out
Path(sys.argv[1]).write_bytes(jpeg())
