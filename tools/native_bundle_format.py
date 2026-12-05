"""Shared on-disk format for RG DS native asset bundles."""
import struct


MAGIC = b"RGDSXP1\0"
HEADER = struct.Struct("<8sII32s")
ENTRY = struct.Struct("<QQ32s")
BOOT_TRUST = struct.Struct("<I32s32s")
PAGE_SIZES = (4096, 16384, 65536)
