#!/usr/bin/env python3
"""Check that every .fap in an sdcard zip only imports symbols the firmware exports.

The loader resolves each undefined symbol of a .fap by the hash of its name in
the firmware API table. A symbol missing from that table makes the app fail
on the device with "MissingImports", so catch it at build time instead.

Usage: tools/check_fap_imports.py <sdcard.zip>
"""

import os
import re
import struct
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
API_TABLE = os.path.join(
    ROOT, "components", "flipper_application", "flipper_application", "firmware_api.c"
)


def symbol_hash(name):
    h = 0x1505
    for c in name.encode():
        h = (h * 33 + c) & 0xFFFFFFFF
    return h


def exported_hashes():
    text = open(API_TABLE, encoding="utf-8").read()
    return {int(h, 16) for h in re.findall(r"\.hash\s*=\s*0x([0-9a-fA-F]+)", text)}


def undefined_symbols(data):
    """Names of undefined, non-local symbols in an ELF32 little-endian file."""
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("not an ELF32 little-endian file")
    e_shoff, = struct.unpack_from("<I", data, 0x20)
    e_shentsize, e_shnum = struct.unpack_from("<HH", data, 0x2E)
    sections = [
        struct.unpack_from("<IIIIIIIIII", data, e_shoff + i * e_shentsize) for i in range(e_shnum)
    ]
    names = set()
    for sh in sections:
        if sh[1] != 2:  # SHT_SYMTAB
            continue
        offset, size, link, entsize = sh[4], sh[5], sh[6], sh[9]
        strtab = sections[link][4]
        for pos in range(offset, offset + size, entsize):
            st_name, _value, _size, st_info, _other, st_shndx = struct.unpack_from(
                "<IIIBBH", data, pos
            )
            if st_shndx != 0 or st_name == 0 or (st_info >> 4) == 0:
                continue
            end = data.index(b"\0", strtab + st_name)
            names.add(data[strtab + st_name : end].decode())
    return names


def main():
    exported = exported_hashes()
    bad = 0
    with zipfile.ZipFile(sys.argv[1]) as zin:
        for info in zin.infolist():
            if not info.filename.endswith(".fap"):
                continue
            missing = sorted(
                s for s in undefined_symbols(zin.read(info.filename)) if symbol_hash(s) not in exported
            )
            if missing:
                bad += 1
                print(f"{info.filename}: missing {', '.join(missing)}")
    print(f"{bad} app(s) with missing imports")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
