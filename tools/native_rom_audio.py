"""Soundfont format and ROM provenance for native audio records."""
from collections import defaultdict
import hashlib
import re
import struct


AUDIO_SYMBOL = re.compile(r"SF(\d+)_(.+)")

# N64 source size, ARM64 size, (source, destination, scalar width), pointer sites.
# The offsets follow the donor's Sample/TunedSample/Instrument/Drum declarations.
SAMPLE = (16, 32, ((4, 8, 4), (8, 16, 4), (12, 24, 4)), (16, 24))
INSTRUMENT = (32, 64, ((4, 8, 4), (8, 16, 4), (12, 24, 4), (16, 32, 4),
                       (20, 40, 4), (24, 48, 4), (28, 56, 4)), (8, 16, 32, 48))
DRUM = (16, 32, ((4, 8, 4), (8, 16, 4), (12, 24, 4)), (8, 24))
TUNED_SAMPLE = (8, 16, ((0, 0, 4), (4, 8, 4)), (0,))
POINTER = (4, 8, ((0, 0, 4),), (0,))
AUDIO_LOOP = 48
AUDIO_SAMPLE = 49
AUDIO_INSTRUMENT = 50
AUDIO_DRUM = 51
AUDIO_TUNED_SAMPLE = 52
AUDIO_POINTER = 53
AUDIO_SHAPES = {AUDIO_SAMPLE: SAMPLE, AUDIO_INSTRUMENT: INSTRUMENT, AUDIO_DRUM: DRUM,
                AUDIO_TUNED_SAMPLE: TUNED_SAMPLE, AUDIO_POINTER: POINTER}
AUDIO_TRANSFORMS = {AUDIO_LOOP, *AUDIO_SHAPES}


def decode_record(source, shape):
    old_size, new_size, fields, pointers = shape
    if not source or len(source) % old_size:
        raise ValueError("incorrect soundfont record size")
    output = bytearray(len(source) // old_size * new_size)
    sites = []
    for number, src in enumerate(range(0, len(source), old_size)):
        dest = number * new_size
        if shape is SAMPLE:
            flags, = struct.unpack_from(">I", source, src)
            native = ((flags >> 28) | ((flags >> 26) & 3) << 4 | ((flags >> 25) & 1) << 6 |
                      ((flags >> 24) & 1) << 7 | (flags & 0xffffff) << 8)
            struct.pack_into("<I", output, dest, native)
        elif shape in (INSTRUMENT, DRUM):
            output[dest:dest + 4] = source[src:src + 4]
        for old, new, width in fields:
            output[dest + new:dest + new + width] = source[src + old:src + old + width][::-1]
        sites.extend(dest + pointer for pointer in pointers)
    return output, sites


def audio_operation(name, length, native_size):
    """Return the common recipe transform and consumed retail byte count."""
    if name.endswith(("_BOOK_HEADER", "_LOOP_HEADER")):
        return 4, length
    if name.endswith("_BOOK_DATA") or name.startswith("ENV_") or re.fullmatch(r"Env\d+", name):
        return 2, length
    if name.endswith("_LOOP") and length in (16, 48):
        return (4, 16) if native_size == 16 else (AUDIO_LOOP, length)
    if name.endswith("_BOOK") and native_size == 8 and length in (8, 12):
        return 4, 8
    if name in ("MATCH_PADDING", "MATCH_PADDING_TO_SIZE"):
        return 1, length
    if name.startswith("SAMPLE_") and name.endswith("_HEADER"):
        return AUDIO_SAMPLE, length
    if re.fullmatch(r"INST_\d+", name):
        return AUDIO_INSTRUMENT, length
    if re.fullmatch(r"DRUM_\d+", name):
        return AUDIO_DRUM, length
    if name == "SFX_LIST":
        return AUDIO_TUNED_SAMPLE, length
    if name.endswith("_PTR_LIST") or name.endswith("_PTR"):
        return AUDIO_POINTER, length
    return None


def transform_audio(source, kind, transform):
    if kind == AUDIO_LOOP:
        if len(source) not in (16, 48):
            raise ValueError("incorrect soundfont loop size")
        return transform(source[:16], 4) + transform(source[16:], 2), []
    return decode_record(source, AUDIO_SHAPES[kind])


def native_audio_symbol(name, source, transform, native_size):
    operation = audio_operation(name, len(source), native_size)
    if operation is None:
        return None
    kind, size = operation
    if name.endswith("_LOOP") and size < len(source) and any(source[8:12]):
        raise ValueError("cannot omit the state of a repeating soundfont loop")
    if kind in AUDIO_TRANSFORMS:
        return transform_audio(source[:size], kind, transform)
    return transform(source[:size], kind), []


def recipe_operations(pieces):
    operations, pointers = set(), set()
    for piece in pieces:
        offset = piece["destination_offset"]
        start, stop = piece["rom_span"]
        kind, size = audio_operation(piece["label"], stop - start, piece["size"])
        operations.add((offset, start, size, kind))
        pointers.update((offset + site, target) for site, target in piece["pointers"])
    return list(map(list, sorted(operations))), list(map(list, sorted(pointers)))


def reconstruct_record(rom, record, transform):
    start, stop = record["rom_span"]
    if not 0 <= start < stop <= len(rom):
        raise ValueError("soundfont source outside ROM")
    converted = native_audio_symbol(record["label"], rom[start:stop], transform, record["size"])
    if converted is None:
        raise ValueError("unsupported soundfont record")
    raw, sites = converted
    data = bytearray(raw)
    base, end = record["range"]
    if not 0x20000000 <= base < end <= 0x40000000:
        raise ValueError("invalid native soundfont mapping")
    prev = -1
    for site, relative in record["pointers"]:
        if site <= prev or site not in sites or not 0 <= relative < end - base:
            raise ValueError("invalid soundfont pointer")
        struct.pack_into("<Q", data, site, base + relative)
        prev = site
    if len(data) != record["size"] or hashlib.sha256(data).hexdigest() != record["sha256"]:
        raise ValueError("soundfont record differs from reference")
    return data


def coverage(rom, reference, native, section, rom_symbols, audio_constants, transform):
    from elfmini import SHN_ABS
    from native_asset_pack import read_constants
    from native_audio_constants import harvest, retail_inventory_text

    symbols = read_constants(rom_symbols)
    offsets = harvest(reference, retail_inventory_text(audio_constants))
    segments = {}
    for group in ("Audiobank", "Audioseq", "Audiotable"):
        original = next(s for s in reference.sections if s.name == ".." + group)
        start, stop = (symbols["_" + group + "SegmentRom" + suffix] for suffix in ("Start", "End"))
        if not 0 <= start < stop <= len(rom) or rom[start:stop] != reference.section_bytes(original):
            raise ValueError("audio reference segment differs from USA 1.0 ROM: " + group)
        segments[group] = [start, stop]

    bank = segments["Audiobank"][0]
    old = defaultdict(dict)
    targets = defaultdict(lambda: defaultdict(set))
    for name, value, size, kind, _, index in reference.symbols():
        match = AUDIO_SYMBOL.fullmatch(name)
        if match and index == SHN_ABS and kind == 1 and size:
            font, label = match.groups()
            old[font][label] = (value, size)
    linked = []
    for name, value, size, kind, _, index in native.symbols():
        match = AUDIO_SYMBOL.fullmatch(name)
        if not match or index != section.idx or kind != 1 or not size:
            continue
        font, label = match.groups()
        linked.append((font, label, value, size))
        prior = old[font].get(label)
        if prior:
            targets[font][value].add(prior[0])
            # The compiler emits some drums as arrays. The pointer table
            # indexes the same drum in the N64 and LP64 record strides.
            if (re.fullmatch(r"DRUM_\d+", label) and prior[1] % DRUM[0] == 0 and
                    prior[1] // DRUM[0] * DRUM[1] == size):
                for index in range(1, size // DRUM[1]):
                    targets[font][value + index * DRUM[1]].add(prior[0] + index * DRUM[0])

    target = native.section_bytes(section)
    verified = bytearray(section.size)
    audio_bytes = bytearray(section.size)
    rows = defaultdict(lambda: defaultdict(int))
    pieces = []
    unresolved = []
    for font, label, address, size in linked:
        pos = address - section.addr
        if not 0 <= pos <= section.size - size:
            raise ValueError("soundfont symbol outside native non-VROM section")
        audio_bytes[pos:pos + size] = b"\1" * size
        prior = old[font].get(label)
        if prior is None:
            rows[font]["missing original symbol"] += 1
            continue
        original, length = prior
        if not 0 <= original <= offsets[f"Soundfont_{font}_Size"] - length:
            raise ValueError("soundfont symbol outside original file")
        start = bank + offsets[f"Soundfont_{font}_Start"] + original
        source = rom[start:start + length]
        expected = target[pos:pos + size]
        try:
            converted = native_audio_symbol(label, source, transform, size)
        except ValueError:
            converted = None
        if converted is None:
            rows[font]["unsupported format"] += 1
            continue
        data, sites = converted
        if len(data) != size:
            rows[font]["different native extent"] += 1
            continue
        data = bytearray(data)
        pointers = []
        for site in sites:
            original_pointer, = struct.unpack_from("<Q", data, site)
            native_pointer, = struct.unpack_from("<Q", expected, site)
            if original_pointer and original_pointer in targets[font].get(native_pointer, ()):
                struct.pack_into("<Q", data, site, native_pointer)
                pointers.append([site, native_pointer - section.addr])
        if data == expected:
            record = {"label": label, "font": int(font), "size": size, "destination_offset": pos,
                      "rom_span": [start, start + length], "range": [section.addr, section.addr + section.size],
                      "pointers": pointers, "sha256": hashlib.sha256(expected).hexdigest()}
            reconstruct_record(rom, record, transform)
            pieces.append(record)
            verified[pos:pos + size] = b"\1" * size
            rows[font]["verified symbols"] += 1
        else:
            rows[font]["pointer or data mismatch"] += 1
            unresolved.append({"font": int(font), "label": label, "size": size, "destination_offset": pos,
                               "reason": "pointer or data mismatch"})
    return {
        "rom_segments": segments,
        "soundfont_symbol_bytes": sum(audio_bytes),
        "soundfont_verified_bytes": sum(verified),
        "fonts": rows,
        "pieces": pieces,
        "unresolved": unresolved,
    }
