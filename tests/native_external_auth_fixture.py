#!/usr/bin/env python3
"""Independent hashlib oracle for the exact C verifier, no assets or linker."""
import ctypes
import hashlib
import os
from pathlib import Path
import random
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix="rgds-auth-oracle-") as tmp:
    lib = Path(tmp) / "auth.so"
    subprocess.run(shlex.split(os.environ.get("CC", "cc")) + [
        "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2", "-fPIC", "-shared",
        "-fsanitize=undefined", "-fno-sanitize-recover=undefined",
        str(ROOT / "port/native_external_auth.c"), "-o", str(lib)
    ], check=True)
    auth = ctypes.CDLL(str(lib)).rgds_external_authenticate
    auth.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
    auth.restype = ctypes.c_int
    rng = random.Random(0x52474453)
    lengths = list(range(0, 257)) + [511, 512, 513, 4095, 4096, 4097, 65535, 65536, 65537, 1048576]
    for size in lengths:
        data = rng.randbytes(size)
        digest = hashlib.sha256(data).digest()
        source = ctypes.create_string_buffer(data)
        good = ctypes.create_string_buffer(digest)
        assert auth(source, size, good) == 1, size
        for bit in (0, 127, 255):
            wrong = bytearray(digest)
            wrong[bit // 8] ^= 1 << (bit % 8)
            assert auth(source, size, ctypes.create_string_buffer(bytes(wrong))) == 0, (size, bit)
        assert source.raw[:size] == data
    assert auth(None, 0, good) == 0
    assert auth(source, 0, None) == 0
    print(f"PASS: {len(lengths)} SHA-256 vectors and {3*len(lengths)} rejected digest mutations against hashlib")
