#!/usr/bin/env python3
"""Normalize a player-owned OoT USA 1.0 ROM locally; no SDK or downloads."""
import argparse
import hashlib
from pathlib import Path
import struct

from check_rom import DECOMPRESSED, RETAIL
from native_local_output import new_output

# Pinned ntsc-1.0 donor configuration and reference image size.
ROM_SIZE = 32 * 1024 * 1024
OUTPUT_SIZE = 55_046_144
DMA_OFFSET = 0x7430
DMA_ENTRY = struct.Struct(">4I")
ABSENT = 0xFFFFFFFF


def yaz0(source, size):
    """Decode one ROM segment with the DMA entry's independently known size."""
    if len(source) < 16 or source[:4] != b"Yaz0" or int.from_bytes(source[4:8], "big") != size:
        raise ValueError("invalid Yaz0 header or size")
    output = bytearray(size)
    i, j = 16, 0
    while j < size:
        if i >= len(source):
            raise ValueError("truncated Yaz0 control byte")
        flags = source[i]
        i += 1
        for bit in range(7, -1, -1):
            if j == size:
                break
            if i >= len(source):
                raise ValueError("truncated Yaz0 command")
            if flags & (1 << bit):
                output[j] = source[i]
                i += 1
                j += 1
                continue
            if i + 2 > len(source):
                raise ValueError("truncated Yaz0 back-reference")
            distance = ((source[i] & 15) << 8 | source[i + 1]) + 1
            length = source[i] >> 4
            i += 2
            if length:
                length += 2
            else:
                if i >= len(source):
                    raise ValueError("truncated Yaz0 length")
                length = source[i] + 18
                i += 1
            if distance > j or j + length > size:
                raise ValueError("Yaz0 back-reference outside segment")
            if distance >= length:
                output[j:j + length] = output[j - distance:j - distance + length]
            else:
                for k in range(j, j + length):
                    output[k] = output[k - distance]
            j += length
    return output


def update_crc(image):
    """Calculate the N64 header checksum for the USA 1.0 CIC (6105)."""
    mask = 0xFFFFFFFF
    t1 = t2 = t3 = t4 = t5 = t6 = 0xDF26F436
    for n, (word,) in enumerate(struct.iter_unpack(">I", memoryview(image)[0x1000:0x101000])):
        total = t6 + word
        if total > mask:
            t4 += 1
        t6 = total & mask
        t3 ^= word
        shift = word & 31
        rotated = ((word << shift) | (word >> (32 - shift))) & mask
        t5 = (t5 + rotated) & mask
        t2 ^= rotated if t2 > word else t6 ^ word
        boot_word, = struct.unpack_from(">I", image, 0x750 + (n * 4 & 0xFF))
        t1 = (t1 + (boot_word ^ word)) & mask
    struct.pack_into(">II", image, 0x10, (t6 ^ t4 ^ t3) & mask, (t5 ^ t2 ^ t1) & mask)


def verify_decompressed_rom(path):
    """Verify an existing decompressed USA 1.0 ROM cache file."""
    path = Path(path)
    if not path.is_file():
        return False, "missing"
    try:
        size = path.stat().st_size
        if size != OUTPUT_SIZE:
            return False, f"truncated or wrong size ({size} bytes)"
        with path.open("rb") as f:
            header = f.read(64)
            if len(header) != 64 or header[:4] != bytes.fromhex("80371240"):
                return False, "invalid N64 header"
            if header[0x3E] != ord("E") or header[0x3F] != 0:
                return False, "wrong region or revision"
            f.seek(0)
            digest = hashlib.file_digest(f, "md5").hexdigest()
        if digest != DECOMPRESSED:
            return False, "checksum mismatch"
        return True, "ok"
    except OSError as exc:
        return False, f"io error: {exc}"


def normalize(source, progress_cb=None):
    digest = hashlib.md5(source).hexdigest()
    if len(source) == OUTPUT_SIZE and digest == DECOMPRESSED:
        if progress_cb is not None:
            progress_cb(1, 1)
        return source
    if len(source) != ROM_SIZE or digest != RETAIL:
        raise ValueError("expected the pinned big-endian OoT USA 1.0 ROM")
    output = bytearray(OUTPUT_SIZE)
    entries = []
    previous_end = 0
    for offset in range(DMA_OFFSET, len(source) - DMA_ENTRY.size + 1, DMA_ENTRY.size):
        start, end, physical, physical_end = entry = DMA_ENTRY.unpack_from(source, offset)
        if not any(entry):
            break
        if not previous_end <= start < end <= len(output):
            raise ValueError("unexpected DMA virtual range")
        previous_end = end
        entries.append((start, end, physical, physical_end))
    else:
        raise ValueError("unterminated DMA table")
    total = max(1, len(entries))
    for idx, (start, end, physical, physical_end) in enumerate(entries, 1):
        if not (physical == physical_end == ABSENT):
            stop = physical_end or physical + end - start
            if not 0 <= physical < stop <= len(source):
                raise ValueError("unexpected DMA physical range")
            data = source[physical:stop]
            output[start:end] = yaz0(data, end - start) if physical_end else data
        if progress_cb is not None:
            progress_cb(idx, total)
    # Rebuild DMA entries after copying all segments, including dmadata itself.
    for position in range(DMA_OFFSET, offset, DMA_ENTRY.size):
        start, end, physical, physical_end = DMA_ENTRY.unpack_from(source, position)
        if physical == physical_end == ABSENT:
            DMA_ENTRY.pack_into(output, position, start, end, physical, physical_end)
        else:
            DMA_ENTRY.pack_into(output, position, start, end, start, 0)
    DMA_ENTRY.pack_into(output, offset, 0, 0, 0, 0)
    update_crc(output)
    if hashlib.md5(output).hexdigest() != DECOMPRESSED:
        raise ValueError("normalized ROM does not match the pinned output checksum")
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("rom", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--force", action="store_true", help="Replace existing output atomically")
    args = parser.parse_args()
    try:
        with args.rom.open("rb") as file:
            data = normalize(file.read(OUTPUT_SIZE + 1))
        with new_output(args.output, replace=args.force) as output:
            output.write(data)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"ROM preparation failed: {exc}\n")
    print("Prepared verified USA 1.0 ROM locally.")


if __name__ == "__main__":
    main()
