#!/usr/bin/env python3
"""Reconstruct a native asset range using only a verified USA 1.0 ROM."""
from array import array
import argparse
from bisect import bisect_right
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
from xml.etree import ElementTree

from prepare_rom import OUTPUT_SIZE, normalize
from native_local_output import new_output
from native_rom_audio import AUDIO_TRANSFORMS, transform_audio


WORD_FORMATS = {2: "H", 4: "I", 8: "Q"}
VERTEX = 16
SCENE_COMMAND = 17
SCENE_POINTERS = 18
ROOM_IMAGE_SINGLE = 19
ROOM_SHAPE = 20
ROOM_CULLABLE_ENTRIES = 21
ENV_LIGHT = 22
BG_CAM = 23
COLLISION_HEADER = 24
ROM_FILES = 25
STANDARD_LIMB = 26
LOD_LIMB = 27
SKELETON = 28
FLEX_SKELETON = 29
ANIMATION = 30
TRANSITION_ACTOR = 31
WATER_BOXES = 32
PATH_LIST = 33
ROOM_IMAGE_MULTI = 34
ROOM_IMAGE_MULTI_BG = 35
LEGACY_ANIMATION = 36
CURVE_ANIMATION = 37
CURVE_LIMB = 38
CURVE_KNOTS = 39
PLAYER_ANIMATION = 40
SKIN_LIMB = 41
SKIN_ANIMATED_DATA = 42
SKIN_MODIFICATIONS = 43
SKIN_VERTICES = 44
SKIN_TRANSFORMS = 45
LEGACY_LIMB = 46
F3DEX_DISPLAY_LIST = 47
# N64 and LP64 record sizes; source offset, destination offset, field width.
# These follow the pinned donor's animation.h, including nested Flex padding.
MODEL_RECORDS = {
    STANDARD_LIMB: (12, 16, ((0, 0, 2), (2, 2, 2), (4, 4, 2), (6, 6, 1), (7, 7, 1), (8, 8, 4)), (8,)),
    LOD_LIMB: (16, 24, ((0, 0, 2), (2, 2, 2), (4, 4, 2), (6, 6, 1), (7, 7, 1), (8, 8, 4), (12, 16, 4)), (8, 16)),
    SKELETON: (8, 16, ((0, 0, 4), (4, 8, 1)), (0,)),
    FLEX_SKELETON: (12, 24, ((0, 0, 4), (4, 8, 1), (8, 16, 1)), (0,)),
    ANIMATION: (16, 32, ((0, 0, 2), (4, 8, 4), (8, 16, 4), (12, 24, 2)), (8, 16)),
    LEGACY_ANIMATION: (12, 24, ((0, 0, 2), (2, 2, 2), (4, 8, 4), (8, 16, 4)), (8, 16)),
    CURVE_ANIMATION: (16, 32, ((0, 0, 4), (4, 8, 4), (8, 16, 4), (12, 24, 2), (14, 26, 2)), (0, 8, 16)),
    CURVE_LIMB: (12, 24, ((0, 0, 1), (1, 1, 1), (4, 8, 4), (8, 16, 4)), (8, 16)),
    PLAYER_ANIMATION: (8, 16, ((0, 0, 2), (4, 8, 4)), (8,)),
    SKIN_LIMB: (16, 24, ((0, 0, 2), (2, 2, 2), (4, 4, 2), (6, 6, 1), (7, 7, 1),
                         (8, 8, 4), (12, 16, 4)), (16,)),
    SKIN_ANIMATED_DATA: (12, 24, ((0, 0, 2), (2, 2, 2), (4, 8, 4), (8, 16, 4)), (8, 16)),
    SKIN_MODIFICATIONS: (16, 24, ((0, 0, 2), (2, 2, 2), (4, 4, 2), (8, 8, 4), (12, 16, 4)), (8, 16)),
    LEGACY_LIMB: (32, 48, ((0, 0, 4), (4, 8, 4), (8, 12, 4), (12, 16, 4),
                           (16, 20, 2), (18, 22, 2), (20, 24, 2), (24, 32, 4), (28, 40, 4)), (0, 32, 40)),
}
TRANSFORMS = {1, 2, 4, 8, VERTEX, SCENE_COMMAND, SCENE_POINTERS, ROOM_IMAGE_SINGLE,
              ROOM_SHAPE, ROOM_CULLABLE_ENTRIES, ENV_LIGHT, BG_CAM, COLLISION_HEADER, ROM_FILES,
              TRANSITION_ACTOR, WATER_BOXES, PATH_LIST, ROOM_IMAGE_MULTI, ROOM_IMAGE_MULTI_BG,
              CURVE_KNOTS, SKIN_VERTICES, SKIN_TRANSFORMS, F3DEX_DISPLAY_LIST, *MODEL_RECORDS,
              *AUDIO_TRANSFORMS}
SCENE_POINTER_CODES = {0x00, 0x01, 0x02, 0x03, 0x04, 0x06, 0x0a, 0x0b, 0x0c,
                       0x0d, 0x0e, 0x0f, 0x13, 0x17, 0x18}


def transform(source, width):
    if width == 1:
        return source
    if width in AUDIO_TRANSFORMS:
        return transform_audio(source, width, transform)[0]
    if width == F3DEX_DISPLAY_LIST:
        return translate_f3dex(source)
    if width in MODEL_RECORDS:
        old_size, new_size, fields, _ = MODEL_RECORDS[width]
        if width == SKIN_MODIFICATIONS:
            if len(source) % old_size:
                raise ValueError("incomplete skin modifications")
            return bytearray().join(transform_model(source[i:i + old_size], old_size, new_size, fields)
                                    for i in range(0, len(source), old_size))
        return transform_model(source, old_size, new_size, fields)
    if width in (SKIN_VERTICES, SKIN_TRANSFORMS):
        if len(source) % 10:
            raise ValueError("incomplete skin vertex record")
        converted = bytearray(source)
        start = 0 if width == SKIN_VERTICES else 2
        for offset in range(0, len(source), 10):
            field = offset + start
            converted[field:field + 6] = transform(source[field:field + 6], 2)
        return converted
    if width == VERTEX:
        if len(source) % VERTEX:
            raise ValueError("incomplete N64 vertex")
        vertices = bytearray(source)
        for field in range(0, 12, 2):
            vertices[field::VERTEX], vertices[field + 1::VERTEX] = (
                source[field + 1::VERTEX], source[field::VERTEX])
        return vertices
    if width == CURVE_KNOTS:
        if len(source) % 12:
            raise ValueError("incomplete curve interpolation knot")
        converted = bytearray(source)
        for offset in range(0, len(source), 12):
            converted[offset:offset + 8] = transform(source[offset:offset + 8], 2)
            converted[offset + 8:offset + 12] = source[offset + 8:offset + 12][::-1]
        return converted
    if width == ROOM_IMAGE_SINGLE:
        if len(source) != 32 or source[:4] != b"\x01\x01\0\0" or any(source[30:]):
            raise ValueError("invalid single-image room shape")
        converted = bytearray(56)
        converted[:2] = source[:2]
        for src, dst in ((4, 8), (8, 16), (12, 24), (16, 32)):
            converted[dst:dst + 4] = source[src:src + 4][::-1]
        for src in (20, 22, 26, 28):
            converted[src + 20:src + 22] = source[src:src + 2][::-1]
        converted[44:46] = source[24:26]
        return converted
    if width == ROOM_IMAGE_MULTI:
        # room.h: ImageBase, background count, and background array pointer.
        if len(source) != 16 or source[:4] != b"\x01\x02\0\0" or any(source[9:12]):
            raise ValueError("invalid multi-image room shape")
        converted = bytearray(32)
        converted[:2] = source[:2]
        converted[8:12] = source[4:8][::-1]
        converted[16] = source[8]
        converted[24:28] = source[12:16][::-1]
        return converted
    if width == ROOM_IMAGE_MULTI_BG:
        # room.h: RoomShapeImageMultiBgEntry grows from 28 to 48 bytes.
        if len(source) % 28:
            raise ValueError("incomplete room background entry")
        converted = bytearray(len(source) // 28 * 48)
        for src in range(0, len(source), 28):
            dst = src // 28 * 48
            if source[src + 3] or any(source[src + 26:src + 28]):
                raise ValueError("unexpected bytes in room background padding")
            converted[dst:dst + 2] = source[src:src + 2][::-1]
            converted[dst + 2] = source[src + 2]
            for old, new in ((4, 8), (8, 16), (12, 24)):
                converted[dst + new:dst + new + 4] = source[src + old:src + old + 4][::-1]
            converted[dst + 32:dst + 36] = transform(source[src + 16:src + 20], 2)
            converted[dst + 36:dst + 38] = source[src + 20:src + 22]
            converted[dst + 38:dst + 42] = transform(source[src + 22:src + 26], 2)
        return converted
    if width == ROOM_SHAPE:
        if len(source) != 12 or source[0] not in (0, 2) or any(source[2:4]):
            raise ValueError("invalid normal or cullable room shape")
        converted = bytearray(24)
        converted[:2] = source[:2]
        converted[8:12], converted[16:20] = source[4:8][::-1], source[8:12][::-1]
        return converted
    if width == ROOM_CULLABLE_ENTRIES:
        if len(source) % 16:
            raise ValueError("incomplete cullable room entry")
        converted = bytearray(len(source) // 16 * 24)
        for src in range(0, len(source), 16):
            dst = src // 16 * 24
            converted[dst:dst + 8] = transform(source[src:src + 8], 2)
            converted[dst + 8:dst + 12] = source[src + 8:src + 12][::-1]
            converted[dst + 16:dst + 20] = source[src + 12:src + 16][::-1]
        return converted
    if width == ENV_LIGHT:
        if len(source) % 22:
            raise ValueError("incomplete environment light record")
        converted = bytearray(source)
        for field in (18, 20):
            converted[field::22], converted[field + 1::22] = source[field + 1::22], source[field::22]
        return converted
    if width == TRANSITION_ACTOR:
        # scene.h: four s8 side fields followed by six s16 fields.
        if len(source) % 16:
            raise ValueError("incomplete transition actor entry")
        converted = bytearray(source)
        for offset in range(0, len(source), 16):
            converted[offset + 4:offset + 16] = transform(source[offset + 4:offset + 16], 2)
        return converted
    if width == WATER_BOXES:
        # bgcheck.h: five s16 fields, two pad bytes, then u32 properties.
        if len(source) % 16:
            raise ValueError("incomplete water box")
        converted = bytearray(source)
        for offset in range(0, len(source), 16):
            if any(source[offset + 10:offset + 12]):
                raise ValueError("unexpected bytes in water box padding")
            converted[offset:offset + 10] = transform(source[offset:offset + 10], 2)
            converted[offset + 12:offset + 16] = source[offset + 12:offset + 16][::-1]
        return converted
    if width == PATH_LIST:
        # path.h: u8 count and a Vec3s pointer. LP64 aligns the pointer to 8.
        if len(source) % 8:
            raise ValueError("incomplete path record")
        converted = bytearray(len(source) * 2)
        for src in range(0, len(source), 8):
            dst = src * 2
            if any(source[src + 1:src + 4]):
                raise ValueError("unexpected bytes in path padding")
            converted[dst] = source[src]
            converted[dst + 8:dst + 12] = source[src + 4:src + 8][::-1]
        return converted
    if width == COLLISION_HEADER:
        if len(source) != 44 or any(source[i] for i in (14, 15, 22, 23, 38, 39)):
            raise ValueError("invalid N64 collision header")
        converted = bytearray(72)
        converted[:14] = transform(source[:14], 2)
        for src, dst in ((16, 16), (24, 32), (28, 40), (32, 48), (40, 64)):
            converted[dst:dst + 4] = source[src:src + 4][::-1]
        converted[24:26], converted[56:58] = source[20:22][::-1], source[36:38][::-1]
        return converted
    if width in (SCENE_COMMAND, SCENE_POINTERS, BG_CAM, ROM_FILES):
        stride = 8 if width in (SCENE_COMMAND, BG_CAM) else 4
        if len(source) % stride:
            raise ValueError("incomplete scene record")
        converted = bytearray(len(source) * 2)
        for offset in range(0, len(source), stride):
            if width == SCENE_COMMAND:
                if source[offset] > 0x19 or any(source[offset + 2:offset + 4]):
                    raise ValueError("unknown scene command or nonzero padding")
                converted[offset * 2:offset * 2 + 2] = source[offset:offset + 2]
            if width == BG_CAM:
                converted[offset * 2:offset * 2 + 4] = transform(source[offset:offset + 4], 2)
            word = source[offset + stride - 4:offset + stride]
            word_offset = offset * 2 + (8 if stride == 8 else 0)
            converted[word_offset:word_offset + 4] = word[::-1]
        return converted
    if len(source) % width:
        raise ValueError("unaligned endian conversion")
    words = array(WORD_FORMATS[width], source)
    if words.itemsize != width:
        raise ValueError("unsupported host integer width")
    words.byteswap()
    return words.tobytes()


def translate_f3dex(source):
    """Translate the pinned map-select command subset using gbi.h encodings."""
    if len(source) % 8:
        raise ValueError("incomplete F3DEX command")
    output = bytearray(len(source))
    clear_flags = {0x00020000: 0x00020000, 0x00000200: 0x00200000}
    for index, (first, second) in enumerate(struct.iter_unpack(">II", source)):
        opcode = first >> 24
        if opcode == 0x04:  # gsSPVertex
            count = (first >> 10) & 63
            start = (first >> 16) & 255
            if not count or start % 2 or (first & 1023) != 16 * count - 1 or start // 2 + count > 64:
                raise ValueError("invalid F3DEX vertex command")
            first = 0x01000000 | (count << 12) | (start + 2 * count)
        elif first == 0x06000000:  # gsSPDisplayList
            first = 0xDE000000
        elif opcode == 0xB1:  # gsSP2Triangles
            first = 0x07000000 | (first & 0xFFFFFF)
        elif first == 0xB6000000 and second in clear_flags:
            first, second = 0xD9000000 | (0xFFFFFF ^ clear_flags[second]), 0
        elif (first, second) == (0xB7000000, 0x2000):  # set G_CULL_BACK
            first, second = 0xD9FFFFFF, 0x400
        elif (first, second) == (0xB8000000, 0):  # gsSPEndDisplayList
            first = 0xDF000000
        elif first == 0xB900031D:  # render mode, shift 3 and length 29
            first = 0xE200001C
        elif (first, second) == (0xBB000000, 0):  # gsSPTexture disabled
            first = 0xD7000000
        elif opcode not in (0xE7, 0xFA, 0xFC):  # unchanged RDP commands
            raise ValueError("unsupported F3DEX command")
        struct.pack_into("<II", output, index * 8, first, second)
    return output


def transform_model(source, old_size, new_size, fields):
    if len(source) != old_size:
        raise ValueError("wrong N64 model record size")
    converted = bytearray(new_size)
    remaining = bytearray(source)
    for old, new, size in fields:
        converted[new:new + size] = source[old:old + size][::-1]
        remaining[old:old + size] = bytes(size)
    if any(remaining):
        raise ValueError("unexpected bytes in model record padding")
    return converted


def reconstruct(rom, size, operations, expected_sha256, address=0, gfx_relocations=(),
                scene_relocations=(), vrom_relocations=()):
    """Read only ROM bytes; unspecified bytes must be verified zero padding.

    Each operation is [destination offset, ROM offset, source byte count, transform].
    The digest describes the whole linked range, including any zero padding.
    """
    if type(size) is not int or not 0 < size <= 0x1000000:
        raise ValueError("invalid native asset range size")
    result = bytearray(size)
    end = 0
    for op in operations:
        if len(op) != 4 or any(type(value) is not int for value in op):
            raise ValueError("invalid ROM reconstruction operation")
        dst, src, length, width = op
        if (width not in TRANSFORMS or not 0 < length or
                not end <= dst <= size or not 0 <= src <= len(rom) - length):
            raise ValueError("overlapping or out-of-bounds ROM reconstruction operation")
        transformed = transform(rom[src:src + length], width)
        end = dst + len(transformed)
        if end > size:
            raise ValueError("transformed ROM record outside destination range")
        result[dst:end] = transformed
    relocations = []
    for records, width in ((gfx_relocations, 4), (scene_relocations, 8)):
        for record in records:
            if len(record) not in (2, 3) or any(type(value) is not int for value in record):
                raise ValueError("invalid asset relocation record")
            dst, offset, *external = record
            if external:
                base, = external
                if not 0 <= offset < 0x1000000 or not 0x20000000 <= base <= base + offset < 0x40000000:
                    raise ValueError("invalid cross-region asset relocation")
            else:
                base = address
                if not 0 <= offset < size:
                    raise ValueError("invalid intra-group relocation")
            relocations.append((dst, base + offset, width))
    end = 0
    for dst, target, word_size in sorted(relocations):
        if (dst % 8 != 8 - word_size or not end <= dst <= size - word_size or
                not 0x20000000 <= address < address + size <= 0x40000000):
            raise ValueError("invalid asset relocation")
        struct.pack_into("<I" if word_size == 4 else "<Q", result, dst, target)
        end = dst + word_size
    end = 0
    for dst, start, stop in vrom_relocations:
        if (not end <= dst <= size - 16 or dst % 8 or not 0 <= start < stop < 0x10000000):
            raise ValueError("invalid room VROM span")
        struct.pack_into("<QQ", result, dst, start, stop)
        end = dst + 16
    if hashlib.sha256(result).hexdigest() != expected_sha256:
        raise ValueError("reconstructed bytes disagree with the pinned native asset digest")
    return result


def source_width(source, target):
    for width in (1, 2, 4, 8):
        if len(source) % width == 0 and transform(source, width) == target:
            return width
    return None


def structure_transform(group, name, source, target, old_links, old_symbols, native_symbols,
                        native_address, model_kind, resolve_external=None):
    is_scene = group.endswith("_scene") or "_room_" in group
    if model_kind in MODEL_RECORDS:
        kind = model_kind
        sites = MODEL_RECORDS[kind][3]
        if kind == SKIN_MODIFICATIONS:
            sites = [i + field for i in range(0, len(target), 24) for field in sites]
    elif model_kind == SCENE_POINTERS:
        kind = model_kind
        sites = range(0, len(target), 8)
    elif model_kind == BG_CAM or (is_scene and name.endswith("_BgCamList")):
        kind = BG_CAM
        sites = range(8, len(target), 16)
    elif model_kind == COLLISION_HEADER or (is_scene and name.endswith("_Col")):
        kind = COLLISION_HEADER
        sites = (16, 32, 40, 48, 64)
    elif not is_scene:
        return None
    elif (name == group or name.endswith("_Cmds") or
          re.fullmatch(re.escape(group) + r"_unused[0-9]*", name)):
        kind = SCENE_COMMAND
        if not source or len(source) % 8 or source[-8] != 0x14:
            return None
        sites = [i * 2 + 8 for i in range(0, len(source), 8) if source[i] in SCENE_POINTER_CODES]
    elif "_RoomShapeCullable_" in name and name.endswith(("_CullableEntries", "_DListsEntries")):
        kind = ROOM_CULLABLE_ENTRIES
        sites = [i + field for i in range(0, len(target), 24) for field in (8, 16)]
    elif name.endswith(("_AltHeaders", "_RoomShapeDListsEntry", "_DListsEntries")):
        kind = SCENE_POINTERS
        if len(source) % 4:
            return None
        sites = range(0, len(target), 8)
    elif name.endswith("_PathList") or re.fullmatch(re.escape(group) + r"PathList_[0-9a-fA-F]{6}", name):
        kind = PATH_LIST
        sites = range(8, len(target), 16)
    elif name.endswith("_RoomShapeImageSingle"):
        kind = ROOM_IMAGE_SINGLE
        sites = (8, 16, 32)
    elif name.endswith("_RoomShapeImageMulti"):
        kind = ROOM_IMAGE_MULTI
        sites = (8, 24)
    elif name.endswith("_RoomShapeImageMultiBgEntries"):
        kind = ROOM_IMAGE_MULTI_BG
        sites = [i + field for i in range(0, len(target), 48) for field in (8, 24)]
    elif name.endswith(("_RoomShapeNormal", "_RoomShapeCullable")):
        kind = ROOM_SHAPE
        sites = (8, 16)
    else:
        return None
    try:
        converted = transform(source, kind)
    except ValueError:
        return None
    if len(converted) != len(target):
        return None
    relocations = []
    for site in sites:
        old_pointer, = struct.unpack_from("<Q", converted, site)
        if not old_pointer:
            continue
        if kind == ROOM_SHAPE and site == 16:
            first, = struct.unpack_from(">I", source, 4)
            original_stride, native_stride = (8, 16) if source[0] == 0 else (16, 24)
            if old_pointer != first + source[1] * original_stride:
                return None
            native = native_symbols.get(old_links.get(first))
            if native is None or native[1] != source[1] * native_stride:
                return None
            end = native[0] + native[1]
            struct.pack_into("<Q", converted, site, native_address + end)
            relocations.append((site, end))
            continue
        symbol = old_links.get(old_pointer)
        addend = 0
        if kind == PLAYER_ANIMATION and symbol is None and resolve_external is not None:
            linked, = struct.unpack_from("<Q", target, site)
            external = resolve_external(old_pointer, linked)
            if external is None:
                return None
            struct.pack_into("<Q", converted, site, linked)
            relocations.append((site, *external))
            continue
        if symbol is None and kind == BG_CAM:
            # The camera's Vec3s data pointer can select an interior point.
            owners = [(name, old_pointer - start) for start, name in old_links.items()
                      if 0 < old_pointer - start < old_symbols[name][1]]
            if len(owners) != 1:
                return None
            symbol, addend = owners[0]
        native = native_symbols.get(symbol)
        if native is None or (addend and (addend % 6 or native[1] != old_symbols[symbol][1])):
            return None
        if kind == PATH_LIST and (not symbol.endswith("_Points") or
                                  old_symbols[symbol][1] != native[1] or
                                  native[1] != converted[site - 8] * 6):
            return None
        addr = native[0] + addend
        struct.pack_into("<Q", converted, site, native_address + addr)
        relocations.append((site, addr))
    return (kind, relocations) if converted == target else None


def describe_skin(whole, original_symbols, old_links, descriptors):
    def add(pointer, size, kind):
        name = old_links.get(pointer)
        if name is None or not size:
            return None
        start, actual_size = original_symbols[name]
        if actual_size != size or not 0 <= start <= len(whole) - size:
            return None
        if descriptors.setdefault(name, (start, kind)) != (start, kind):
            return None
        return start

    for name, (offset, kind, *_) in tuple(descriptors.items()):
        if (kind != SKIN_LIMB or original_symbols.get(name) != (offset, 16) or
                not 0 <= offset <= len(whole) - 16):
            continue
        segment_type, data = struct.unpack_from(">II", whole, offset + 8)
        if segment_type != 4:  # SKIN_LIMB_TYPE_ANIMATED
            continue
        animated = add(data, 12, SKIN_ANIMATED_DATA)
        if animated is None:
            continue
        count, mods = struct.unpack_from(">HI", whole, animated + 2)
        start = add(mods, count * 16, SKIN_MODIFICATIONS)
        if start is None:
            continue
        for i in range(start, start + count * 16, 16):
            vertices, transforms, vertex_ptr, transform_ptr = struct.unpack_from(">HH4xII", whole, i)
            add(vertex_ptr, vertices * 10, SKIN_VERTICES)
            add(transform_ptr, transforms * 10, SKIN_TRANSFORMS)


def indirect_model_descriptors(whole, original_symbols, old_links, models):
    descriptors = {}
    for name, (offset, kind, *extra) in (models or {}).items():
        # An implicit XML offset uses the extractor's resource cursor.
        # Anchor the typed name to the exact MIPS symbol and still require
        # ROM/MIPS agreement on the complete source record before conversion.
        if offset is None:
            if name not in original_symbols:
                continue
            offset = original_symbols[name][0]
        descriptors[name] = (offset, kind, *extra)
    for name, (offset, kind, *extra) in tuple(descriptors.items()):
        member = original_symbols.get(name)
        if member is None or member[0] != offset or not 0 <= offset <= len(whole) - member[1]:
            continue
        if kind == COLLISION_HEADER and member[1] == 44:
            camera, = struct.unpack_from(">I", whole, offset + 32)
            camera_name = old_links.get(camera)
            if camera and camera_name in (name.removesuffix("Col") + "BgCamList",
                                          f"{name}_{camera:08X}_BgCamList"):
                descriptors[camera_name] = (original_symbols[camera_name][0], BG_CAM)
        if kind == CURVE_ANIMATION and member[1] == MODEL_RECORDS[kind][0]:
            knots, = struct.unpack_from(">I", whole, offset + 4)
            knots_name = old_links.get(knots)
            if knots and knots_name == f"{name}_{knots:08X}_InterpolationData":
                descriptors[knots_name] = (original_symbols[knots_name][0], CURVE_KNOTS)
        if kind not in (SKELETON, FLEX_SKELETON) or member[1] != MODEL_RECORDS[kind][0]:
            continue
        table, = struct.unpack_from(">I", whole, offset)
        table_name = old_links.get(table)
        count = whole[offset + 4]
        if not count or table_name is None:
            continue
        start, size = original_symbols[table_name]
        if size != count * 4 or not 0 <= start <= len(whole) - size:
            continue
        descriptors.setdefault(table_name, (start, SCENE_POINTERS))
        limb_kind = extra[0] if extra else None
        if limb_kind is None:
            continue
        for pointer, in struct.iter_unpack(">I", whole[start:start + size]):
            limb_name = old_links.get(pointer)
            if limb_name is not None:
                descriptors.setdefault(limb_name, (original_symbols[limb_name][0], limb_kind))
    describe_skin(whole, original_symbols, old_links, descriptors)
    return descriptors


def vrom_operations(rom, rom_start, reference, original_symbols, target, native_symbols,
                    original_address=0, native_address=0, fixups=None, vertices=None, group="",
                    vrom_plan=None, resolve_external_gfx=None, models=None, resolve_external_data=None):
    whole = rom[rom_start:rom_start + len(reference)]
    if whole == reference and len(whole) <= len(target) and not any(target[len(whole):]):
        width = source_width(whole, target[:len(whole)])
        if width is not None:
            return [[0, rom_start, len(whole), width]], [], [], []
    operations = []
    relocations = []
    scene_relocations = []
    vrom_relocations = []
    end = 0
    fixups = fixups or {}
    targets = sorted((offset, size, name) for name, (offset, size) in native_symbols.items())
    starts = [offset for offset, _, _ in targets]
    old_links = {original_address + offset: name for name, (offset, _) in original_symbols.items()}
    models = indirect_model_descriptors(whole, original_symbols, old_links, models)
    for name, (dst, length) in sorted(native_symbols.items(), key=lambda row: row[1]):
        if dst < end or dst + length > len(target) or any(target[end:dst]):
            return None
        original = original_symbols.get(name)
        if original is None:
            # The extractor sometimes gives a name to an originally
            # anonymous padding span. Require the encoded original offset
            # and zero bytes in both inputs, rather than synthesizing data.
            padding = re.fullmatch(re.escape(group) + r"_zeros_([0-9a-fA-F]+)", name)
            if padding:
                start = int(padding[1], 16)
                if (start <= len(whole) - length and
                        whole[start:start + length] == reference[start:start + length] ==
                        target[dst:dst + length] == bytes(length)):
                    operations.append([dst, rom_start + start, length, 1])
                    end = dst + length
                    continue
            return None
        src, source_size = original
        if not 0 <= src <= len(reference) - source_size:
            return None
        supplied = whole[src:src + source_size]
        linked = target[dst:dst + length]
        original_data = reference[src:src + source_size]
        if supplied != original_data:
            # The donor's MIPS link can place runtime variables at
            # different addresses from retail. Permit only differences
            # explained by an audited Gfx pointer to the same variable.
            if (not resolve_external_gfx or source_size != length or length % 8 or dst % 8):
                return None
            for pos in range(0, length, 8):
                if supplied[pos:pos + 8] == original_data[pos:pos + 8]:
                    continue
                if supplied[pos:pos + 4] != original_data[pos:pos + 4]:
                    return None
                retail_word, = struct.unpack_from(">I", supplied, pos + 4)
                mips_word, = struct.unpack_from(">I", original_data, pos + 4)
                native_word = fixups.get(native_address + dst + pos + 4)
                if resolve_external_gfx(retail_word, native_word, mips_word) is None:
                    return None
        if group.endswith("_scene") and name.endswith("_RoomList") and vrom_plan and source_size % 8 == 0:
            rooms = [vrom_plan.get(span) for span in struct.iter_unpack(">II", supplied)]
            if any(span is None for span in rooms) or b"".join(struct.pack("<QQ", *span) for span in rooms) != linked:
                return None
            operations.append([dst, rom_start + src, source_size, ROM_FILES])
            vrom_relocations.extend([dst + i * 16, *span] for i, span in enumerate(rooms))
            end = dst + length
            continue
        descriptor = models.get(name)
        model_kind = descriptor[1] if descriptor and descriptor[0] == src else None
        if source_size != length:
            scene = structure_transform(group, name, supplied, linked, old_links, original_symbols,
                                         native_symbols, native_address, model_kind, resolve_external_data)
            if scene is None:
                return None
            width, pointers = scene
            operations.append([dst, rom_start + src, source_size, width])
            scene_relocations.extend([dst + site, *pointer] for site, *pointer in pointers)
            end = dst + length
            continue
        width = source_width(supplied, linked)
        if (width is None and model_kind == CURVE_KNOTS and length % 12 == 0 and
                transform(supplied, CURVE_KNOTS) == linked):
            width = CURVE_KNOTS
        if (width is None and model_kind in (SKIN_VERTICES, SKIN_TRANSFORMS) and length % 10 == 0 and
                transform(supplied, model_kind) == linked):
            width = model_kind
        if (width is None and group.endswith("_scene") and name.endswith("_EnvLightSettingsList") and
                length % 22 == 0 and transform(supplied, ENV_LIGHT) == linked):
            width = ENV_LIGHT
        if (width is None and group.endswith("_scene") and name.endswith("TransitionActorEntryList") and
                length % 16 == 0 and transform(supplied, TRANSITION_ACTOR) == linked):
            width = TRANSITION_ACTOR
        if width is None and group.endswith("_scene") and name.endswith("WaterBoxes"):
            try:
                if transform(supplied, WATER_BOXES) == linked:
                    width = WATER_BOXES
            except ValueError:
                pass
        vertex = vertices.get(name) if vertices else None
        described_vertex = vertex in ((src, length), (None, length))
        # A generated Vtx array carries its original segmented address.
        address = original_address + src
        generated_vertex = name.endswith((f"_{address:08X}_Vtx", f"_{address:08X}_Vtx_fused_"))
        if (width is None and length % VERTEX == 0 and (described_vertex or generated_vertex) and
                transform(supplied, VERTEX) == linked):
            width = VERTEX
        if width is None and length % 8 == 0 and dst % 8 == 0:
            gfx_kind = F3DEX_DISPLAY_LIST if model_kind == F3DEX_DISPLAY_LIST else 4
            try:
                adjusted = bytearray(transform(supplied, gfx_kind))
            except ValueError:
                return None
            symbol_relocations = []
            for pos in range(4, length, 8):
                pointer = fixups.get(native_address + dst + pos)
                if pointer is None:
                    continue
                native_target = pointer - native_address
                old_value, = struct.unpack_from(">I", supplied, pos)
                if not 0 <= native_target < len(target) and resolve_external_gfx is not None:
                    external = resolve_external_gfx(old_value, pointer)
                    if external is not None:
                        struct.pack_into("<I", adjusted, pos, pointer)
                        symbol_relocations.append([dst + pos, *external])
                    continue
                index = bisect_right(starts, native_target) - 1
                if index < 0:
                    continue
                offset, target_size, target_name = targets[index]
                addend = native_target - offset
                if addend >= target_size:
                    continue
                original_target = original_symbols.get(target_name)
                if original_target is None:
                    continue
                if addend and original_target[1] != target_size:
                    continue
                if old_value != original_address + original_target[0] + addend:
                    continue
                struct.pack_into("<I", adjusted, pos, native_address + native_target)
                symbol_relocations.append([dst + pos, native_target])
            if (symbol_relocations or gfx_kind == F3DEX_DISPLAY_LIST) and adjusted == linked:
                relocations.extend(symbol_relocations)
                width = gfx_kind
        if width is None:
            return None
        operations.append([dst, rom_start + src, length, width])
        end = dst + length
    if not operations or any(target[end:]):
        return None
    return operations, relocations, scene_relocations, vrom_relocations


def donor_config(donor, pin):
    import yaml

    return yaml.safe_load(subprocess.check_output(
        ["git", "-C", str(donor), "show", f"{pin}:baseroms/ntsc-1.0/config.yml"]))


def retail_xml_items(element):
    for item in element:
        if item.tag != "Version":
            yield item
        elif re.fullmatch(item.attrib["Pattern"], "ntsc-1.0"):
            yield from retail_xml_items(item)


def descriptor_offset(item):
    value = item.get("Offset", ".")
    return None if value.startswith(".") else int(value, 0)


def object_descriptors(donor, pin, version=None):
    # Read only pinned XML from Git, never generated sources or cached assets.
    def git(*args):
        return subprocess.check_output(["git", "-C", str(donor), *args])

    if version is None:
        version = donor_config(donor, pin)
    paths = sorted({entry["xml_path"] for entry in version["assets"]
                    if entry["name"].startswith(("objects/", "textures/")) or
                    entry["name"] == "misc/z_select_static"})
    vertices = {}
    models = {}
    limb_types = {"Standard": STANDARD_LIMB, "LOD": LOD_LIMB, "Curve": CURVE_LIMB,
                  "Skin": SKIN_LIMB, "Legacy": LEGACY_LIMB}
    skeleton_types = {"Normal": SKELETON, "Flex": FLEX_SKELETON, "Curve": SKELETON}
    for path in paths:
        xml = ElementTree.fromstring(git("show", f"{pin}:{path}"))
        for file in xml.findall("File"):
            group = file.get("Name")
            if not group:
                continue
            for item in retail_xml_items(file):
                kind = {
                    "Limb": limb_types.get(item.get("LimbType") or item.get("Type")),
                    "Skeleton": skeleton_types.get(item.get("Type")),
                    "Animation": ANIMATION,
                    "LegacyAnimation": LEGACY_ANIMATION,
                    "CurveAnimation": CURVE_ANIMATION,
                    "PlayerAnimation": PLAYER_ANIMATION,
                    "LimbTable": SCENE_POINTERS,
                    "Collision": COLLISION_HEADER,
                    "DList": F3DEX_DISPLAY_LIST if item.get("Ucode") == "f3dex" else None,
                }.get(item.tag)
                if not kind or not item.get("Name"):
                    continue
                descriptor = (descriptor_offset(item), kind)
                if item.tag == "Skeleton":
                    descriptor += (limb_types.get(item.get("LimbType")),)
                models.setdefault(group, {})[item.attrib["Name"]] = descriptor
            for item in retail_xml_items(file):
                if (item.tag != "Array" or len(item) != 1 or item[0].tag != "Vtx" or
                        not {"Name", "Count"} <= item.attrib.keys()):
                    continue
                try:
                    offset = descriptor_offset(item)
                    count = int(item.attrib["Count"], 0)
                except ValueError:
                    continue
                if (offset is None or offset >= 0) and count > 0:
                    vertices.setdefault(group, {})[item.attrib["Name"]] = (offset, count * VERTEX)
    return vertices, models


def external_gfx_resolver(native_sections, reference_sections, symbols, plan):
    """Require both links to address the same MIPS/native symbol and byte addend."""
    targets = []
    for group, layout in plan["layout"].items():
        native = native_sections[".rgds_asset_" + group]
        original = reference_sections[".." + group]
        old_symbols = symbols.get(original.idx, {})
        members = sorted((offset, size, old_symbols[name]) for name, (offset, size) in layout["symbols"].items()
                         if name in old_symbols)
        targets.append((native.addr, native.addr + native.size, original.addr, members,
                        [offset for offset, _, _ in members]))
    targets.sort(key=lambda row: row[0])
    starts = [row[0] for row in targets]

    def resolve(original_value, native_value):
        index = bisect_right(starts, native_value) - 1
        if index < 0:
            return None
        start, end, original_start, members, offsets = targets[index]
        if native_value >= end:
            return None
        offset = native_value - start
        member_index = bisect_right(offsets, offset) - 1
        if member_index < 0:
            return None
        native_offset, size, (old_offset, old_size) = members[member_index]
        addend = offset - native_offset
        if addend >= size or (addend and size != old_size):
            return None
        if original_start + old_offset + addend != original_value:
            return None
        return offset, start

    return resolve


def runtime_gfx_symbols(reference, native, variables):
    """Exact external data symbols with independently pinned retail addresses."""
    from elfmini import SHF_ALLOC, SHF_EXEC, SHT_PROGBITS

    original = {name: address for name, address, size, kind, bind, section in reference.symbols()
                if size and kind == bind == 1 and 0 < section < len(reference.sections)}
    candidates = {}
    for name, address, size, kind, bind, index in native.symbols():
        if name not in variables or name not in original or not size or kind != 1 or bind != 1:
            continue
        if not 0 < index < len(native.sections):
            continue
        section = native.sections[index]
        if (section.name.startswith((".rgds_asset_", ".rgds_payload_")) or
                section.type != SHT_PROGBITS or section.flags & (SHF_ALLOC | SHF_EXEC) != SHF_ALLOC or
                not section.addr <= address <= section.addr + section.size - size):
            continue
        key = (variables[name], address)
        if key in candidates:
            raise ValueError("ambiguous retail/runtime Gfx symbol pair")
        candidates[key] = original[name]
    return candidates


def inventory(rom, plan, reference_path, private_path, raw_path, donor, coverage=None,
              grouped_objects=None):
    # These ELF readers belong to the developer's recipe generation only.
    from elfmini import Elf, SHT_NOBITS, SHT_PROGBITS
    from native_asset_pack import PIN, read_constants
    from native_external_layout import image
    from native_gfx_fixups import checked_link, patched_bytes
    from native_link_audit import verify
    from native_rom_audio import coverage as audio_coverage
    from native_rom_inline import coverage as inline_coverage
    from native_rom_non_vrom import aggregate_recipe, object_ranges

    def pinned(path):
        return subprocess.check_output(["git", "-C", str(donor), "show", f"{PIN}:{path}"]).decode()

    reference = Elf(reference_path)
    if (reference.bits != 32 or reference.e != ">" or reference.data[18:20] != b"\0\x08" or
            plan["donor"] != PIN or hashlib.sha256(reference.data).hexdigest() != plan["reference_sha256"]):
        raise ValueError("MIPS reference does not match the pinned VROM plan")
    verify(private_path, plan)
    version = donor_config(donor, PIN)
    vertices, models = object_descriptors(donor, PIN, version)
    reference_sections = {section.name: section for section in reference.sections}
    symbols = {}
    for name, value, size, kind, bind, index in reference.symbols():
        if kind == bind == 1 and size and 0 < index < len(reference.sections):
            section = reference.sections[index]
            if section.name.startswith(".."):
                symbols.setdefault(index, {})[name] = (value - section.addr, size)

    private, native_sections, _ = image(private_path)
    raw, checked = checked_link(raw_path)
    if patched_bytes(raw, checked) != private.data:
        raise ValueError("private ELF does not match the audited Gfx link")
    fixups = {site: value for site, (value, _) in checked.items()}
    resolve_asset = external_gfx_resolver(native_sections, reference_sections, symbols, plan)
    runtime_targets = runtime_gfx_symbols(reference, private, version["variables"])
    rom_symbols = pinned("port/rom_symbols.ld")
    symbols_by_segment = read_constants(rom_symbols)
    shadow = version["variables"]["sShadowTex"]
    # The retail operand addresses a generated texture in the overlay's
    # zero-initialized segment. The decompressed ROM has no texture bytes here.
    shadow_targets = [address for name, address, size, kind, bind, index in private.symbols()
                      if name == "sShadowTex" and kind == 1 and bind == 0 and size == 0x800 and
                      0 < index < len(private.sections) and
                      private.sections[index].name == "ovlb_ovl_En_Jsjutan" and
                      private.sections[index].type == SHT_NOBITS and private.sections[index].addr == address]
    generated_targets = {}
    if (len(shadow_targets) == 1 and shadow == symbols_by_segment["_ovl_En_JsjutanSegmentBssStart"] and
            shadow + 0x800 <= symbols_by_segment["_ovl_En_JsjutanSegmentBssEnd"]):
        generated_targets[(shadow, shadow_targets[0])] = (0, shadow_targets[0])

    def resolve_external_gfx(old, new, mips=None):
        if new is None:
            return None
        if mips is None:
            asset = resolve_asset(old, new) or generated_targets.get((old, new))
            if asset is not None:
                return asset
        linked = runtime_targets.get((old, new))
        if linked is not None and (mips is None or mips == linked):
            return 0, new
        return None
    if coverage is not None:
        from native_rom_inventory import Inventory
        report = Inventory(native_sections.values(), fixups, grouped_objects)
    special = {section.idx: {} for name, section in native_sections.items()
               if name.startswith(".rgds_payload_")}
    for name, address, size, kind, _, index in private.symbols():
        if index in special and kind == 1 and size:
            special[index][name] = (address - private.sections[index].addr, size)
    vrom_plan = {tuple(span): plan["native_vrom"][name] for name, span in plan["original_vrom"].items()
                 if "_room_" in name}
    inline_name = ".rgds_payload_inline"
    mixed_name = ".rgds_payload_non_vrom_assets"
    inline_patch = Path(__file__).resolve().parents[1] / "patches/0053-donor-mark-inline-rom-payload.patch"
    inline = inline_coverage(rom, reference, private, native_sections[inline_name], rom_symbols,
                             inline_patch.read_text(), transform, source_width, pinned, fixups, resolve_external_gfx)
    ranges, unresolved = [], []
    for section in sorted(native_sections.values(), key=lambda s: s.addr):
        name = section.name.removeprefix(".rgds_asset_")
        if name in (inline_name, mixed_name):
            continue
        if name not in plan["layout"]:
            if coverage is not None:
                report.add(section, plan["other"] if name == ".rgds_payload_non_vrom_assets" else (),
                           native_symbols=special.get(section.idx))
            unresolved.append(section.name)
            continue
        old = reference_sections[".." + name]
        start, stop = plan["original_vrom"][name]
        if old.type != SHT_PROGBITS or not 0 <= start < stop <= len(rom) or stop - start != old.size:
            raise ValueError("MIPS reference does not match the ROM range: " + name)
        target = private.section_bytes(section)
        recipe = vrom_operations(rom, start, reference.section_bytes(old), symbols.get(old.idx, {}),
                                 target, plan["layout"][name]["symbols"], old.addr, section.addr,
                                 fixups, vertices.get(name), name, vrom_plan, resolve_external_gfx,
                                 models.get(name), resolve_asset)
        if coverage is not None:
            report.add(section, plan["groups"][name], recipe, reference.section_bytes(old), old.alignment,
                       symbols.get(old.idx, {}), plan["layout"][name]["symbols"],
                       rom[start:stop], target, source_width)
        if recipe is None:
            unresolved.append(section.name)
            continue
        ops, relocations, scene_relocations, vrom_relocations = recipe
        digest = hashlib.sha256(target).hexdigest()
        reconstruct(rom, section.size, ops, digest, section.addr, relocations, scene_relocations, vrom_relocations)
        ranges.append({"name": section.name, "size": section.size, "address": section.addr,
                       "rom_ops": ops, "gfx": relocations, "scene": scene_relocations,
                       "vrom": vrom_relocations, "sha256": digest})
    section = native_sections[inline_name]
    inline_recipe = None
    if inline["unresolved"] or inline["unattributed_nonzero_bytes"]:
        unresolved.append(inline_name)
    else:
        ops = [piece["rom_op"] for piece in inline["pieces"]]
        gfx = [[piece["rom_op"][0] + site, *pointer]
               for piece in inline["pieces"] for site, *pointer in piece["gfx"]]
        pointers = [[piece["rom_op"][0] + site, *pointer]
                    for piece in inline["pieces"] for site, *pointer in piece["scene"]]
        digest = hashlib.sha256(private.section_bytes(section)).hexdigest()
        reconstruct(rom, section.size, ops, digest, section.addr, gfx, pointers)
        inline_recipe = ops, gfx, pointers, []
        ranges.append({"name": inline_name, "size": section.size, "address": section.addr,
                       "rom_ops": ops, "gfx": gfx, "scene": pointers, "vrom": [], "sha256": digest})
    mixed = native_sections[mixed_name]
    target = private.section_bytes(mixed)
    audio = audio_coverage(rom, reference, private, mixed, rom_symbols, pinned("port/audio_syms_stub.ld"), transform)
    object_pieces, object_pending = object_ranges(
        rom, target, mixed, plan["other"], symbols, reference, reference_sections,
        symbols_by_segment, special[mixed.idx], vertices, models, fixups, resolve_external_gfx, vrom_operations)
    mixed_recipe, missing = aggregate_recipe(target, object_pieces, audio)
    if mixed_recipe is None or object_pending:
        mixed_recipe = None
        unresolved.append(mixed_name)
    else:
        ops, gfx, pointers, vrom = mixed_recipe
        digest = hashlib.sha256(target).hexdigest()
        reconstruct(rom, mixed.size, ops, digest, mixed.addr, gfx, pointers, vrom)
        ranges.append({"name": mixed_name, "size": mixed.size, "address": mixed.addr,
                       "rom_ops": ops, "gfx": gfx, "scene": pointers, "vrom": vrom, "sha256": digest})

    ranges.sort(key=lambda row: row["address"])
    if coverage is not None:
        report.add(section, (), inline_recipe, native_symbols=special.get(section.idx))
        report.add(mixed, plan["other"], mixed_recipe, native_symbols=special[mixed.idx])
        results = report.report()
        results["audio"] = audio
        results["non_vrom_objects"] = {"pieces": object_pieces, "unresolved": object_pending,
                                      "unattributed_nonzero_bytes": missing}
        results["inline"] = inline
        results["coverage"] = {
            "verified_regions": len(ranges),
            "total_regions": len(native_sections),
            "verified_full_region_bytes": sum(row["size"] for row in ranges),
            "total_payload_bytes": sum(section.size for section in native_sections.values()),
            "verified_partial_soundfont_bytes": audio["soundfont_verified_bytes"] if mixed_recipe is None else 0,
            "verified_partial_inline_bytes": inline["verified_bytes"] if inline_recipe is None else 0,
        }
        with coverage.open("x") as file:
            json.dump(results, file, indent=2)
    return {"format": 1, "ranges": ranges, "unresolved": unresolved}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    scan = commands.add_parser("inventory", help="derive verified operations using private build inputs")
    scan.add_argument("--rom", required=True, type=Path)
    scan.add_argument("--plan", required=True, type=Path)
    scan.add_argument("--reference-mips", required=True, type=Path)
    scan.add_argument("--private-fixed", required=True, type=Path)
    scan.add_argument("--private-raw", required=True, type=Path)
    scan.add_argument("--donor", required=True, type=Path, help="checkout containing pinned asset descriptors")
    scan.add_argument("--coverage", type=Path, help="write a separate private region and symbol inventory")
    scan.add_argument("--grouped-objects", type=Path, help="also classify AArch64 object relocation types")
    extract = commands.add_parser("extract-range", help="materialize one verified range without build inputs")
    extract.add_argument("--rom", required=True, type=Path)
    extract.add_argument("--recipe", required=True, type=Path)
    extract.add_argument("--range", required=True)
    extract.add_argument("--output", required=True, type=Path)
    args = parser.parse_args()
    try:
        with args.rom.open("rb") as file:
            rom = normalize(file.read(OUTPUT_SIZE + 1))
        if args.command == "inventory":
            report = inventory(rom, json.loads(args.plan.read_text()), args.reference_mips,
                               args.private_fixed, args.private_raw, args.donor, args.coverage,
                               args.grouped_objects)
            print(json.dumps(report, separators=(",", ":"), sort_keys=True))
            return
        recipe = json.loads(args.recipe.read_text())
        if recipe["format"] != 1:
            raise ValueError("unsupported ROM recipe version")
        matches = [entry for entry in recipe["ranges"] if entry["name"] == args.range]
        if len(matches) != 1:
            raise ValueError("range has no unique ROM reconstruction")
        selected, = matches
        data = reconstruct(rom, selected["size"], selected["rom_ops"], selected["sha256"],
                           selected["address"], selected["gfx"], selected.get("scene", ()),
                           selected.get("vrom", ()))
        with new_output(args.output) as file:
            file.write(data)
    except (OSError, ValueError, KeyError, TypeError, ElementTree.ParseError,
            subprocess.CalledProcessError) as exc:
        parser.exit(1, f"ROM recipe failed: {exc}\n")


if __name__ == "__main__":
    main()
