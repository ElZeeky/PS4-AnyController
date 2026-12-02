#!/usr/bin/env python3
"""
app/tools/make_sfo.py - write sce_sys/param.sfo for the companion.

SFO is a small, fully specified format: a 20-byte header, one 16-byte entry per
key, a key table, then the value table. Writing it directly keeps the build free
of a metadata tool and makes every field explicit, which matters for a homebrew
app: CATEGORY, ATTRIBUTE and APP_TYPE are what decide where the system puts the
icon and how it launches it.
"""
from __future__ import annotations

import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT / "app" / "sce_sys"

TITLE = "AnyController"
TITLE_ID = "XCPP00001"
CONTENT_ID = "UP9000-XCPP00001_00-ANYCONTROLLER000"
APP_VER = "01.00"

# key -> (format, max length). 0x0404 = uint32, 0x0204 = utf8 string.
SCHEMA = {
    "APP_TYPE": (0x0404, 4),
    "APP_VER": (0x0204, 8),
    "ATTRIBUTE": (0x0404, 4),
    "CATEGORY": (0x0204, 4),
    "CONTENT_ID": (0x0204, 48),
    "DOWNLOAD_DATA_SIZE": (0x0404, 4),
    "SYSTEM_VER": (0x0404, 4),
    "TITLE": (0x0204, 128),
    "TITLE_ID": (0x0204, 12),
    "VERSION": (0x0204, 8),
}

PARAMS = {
    "APP_TYPE": 1,
    "APP_VER": APP_VER,
    "ATTRIBUTE": 0,
    "CATEGORY": "gd",
    "CONTENT_ID": CONTENT_ID,
    "DOWNLOAD_DATA_SIZE": 0,
    "SYSTEM_VER": 0,
    "TITLE": TITLE,
    "TITLE_ID": TITLE_ID,
    "VERSION": APP_VER,
}


def build(params: dict[str, object]) -> bytes:
    keys = sorted(params)
    header_size, entry_size = 20, 16

    key_table = bytearray()
    key_offsets: dict[str, int] = {}
    for k in keys:
        key_offsets[k] = len(key_table)
        key_table += k.encode() + b"\x00"
    while len(key_table) % 4:
        key_table.append(0)

    key_table_off = header_size + entry_size * len(keys)
    data_off = key_table_off + len(key_table)

    data_table = bytearray()
    entries = []
    for k in keys:
        fmt, max_len = SCHEMA[k]
        value = params[k]
        offset = len(data_table)
        if fmt == 0x0404:
            blob = struct.pack("<I", int(value))
            length = 4
        else:
            encoded = str(value).encode() + b"\x00"
            if len(encoded) > max_len:
                sys.exit(f"{k} is too long for param.sfo ({len(encoded)} > {max_len})")
            blob = encoded.ljust(max_len, b"\x00")
            length = len(encoded)
        data_table += blob
        entries.append((key_offsets[k], fmt, length, max_len, offset))

    out = bytearray()
    out += struct.pack("<4s4sIII", b"\x00PSF", b"\x01\x01\x00\x00",
                       key_table_off, data_off, len(keys))
    for e in entries:
        out += struct.pack("<HHIII", *e)
    out += key_table
    out += data_table
    return bytes(out)


def main() -> None:
    OUT.mkdir(parents=True, exist_ok=True)
    blob = build(PARAMS)
    (OUT / "param.sfo").write_bytes(blob)
    print(f"  param.sfo: {len(blob)} bytes, title {TITLE_ID}, {TITLE}")


if __name__ == "__main__":
    main()
