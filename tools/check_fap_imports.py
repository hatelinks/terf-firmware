#!/usr/bin/env python3
"""Check that every .fap in an sdcard zip can be linked by the firmware loader.

The loader resolves each undefined symbol of a .fap by the hash of its name in
the firmware API table, and fails the whole app with "MissingImports" when a
symbol is not exported, a relocation type is unsupported, or a relocation
points into a section it does not load. Catch these at build time instead.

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


# Relocation types elf_file.c handles.
SUPPORTED_RELOCS = {0, 1, 11, 17, 18, 19, 20}  # NONE, 32, ASM_EXPAND, DIFF8/16/32, SLOT0_OP
SHF_ALLOC = 0x2
SHT_SYMTAB, SHT_RELA = 2, 4


def parse(data):
    if data[:4] != b"\x7fELF" or data[4] != 1 or data[5] != 1:
        raise ValueError("not an ELF32 little-endian file")
    e_shoff, = struct.unpack_from("<I", data, 0x20)
    e_shentsize, e_shnum, e_shstrndx = struct.unpack_from("<HHH", data, 0x2E)
    sections = [
        struct.unpack_from("<IIIIIIIIII", data, e_shoff + i * e_shentsize) for i in range(e_shnum)
    ]

    def cstr(offset):
        return data[offset : data.index(b"\0", offset)].decode()

    names = [cstr(sections[e_shstrndx][4] + sh[0]) for sh in sections]
    return sections, names, cstr


def problems(data, exported):
    sections, names, cstr = parse(data)
    out = []
    symtab = next((i for i, sh in enumerate(sections) if sh[1] == SHT_SYMTAB), None)
    if symtab is None:
        return ["no symbol table"]
    sh = sections[symtab]
    strtab = sections[sh[6]][4]
    syms = []
    for pos in range(sh[4], sh[4] + sh[5], sh[9]):
        st_name, st_value, _s, st_info, _o, st_shndx = struct.unpack_from("<IIIBBH", data, pos)
        syms.append((cstr(strtab + st_name) if st_name else "", st_info, st_shndx, st_value))

    missing = sorted(
        {n for n, info, shndx, _v in syms if shndx == 0 and n and (info >> 4) != 0 and symbol_hash(n) not in exported}
    )
    if missing:
        out.append("missing " + ", ".join(missing))

    bad_types, bad_targets = set(), set()
    l32r_far = l32r_cross = 0
    for i, rel in enumerate(sections):
        if rel[1] != SHT_RELA or not names[i].startswith(".rela"):
            continue
        target = rel[7]
        if target >= len(sections) or not sections[target][2] & SHF_ALLOC:
            continue  # the loader skips relocations of sections it does not load
        for pos in range(rel[4], rel[4] + rel[5], 12):
            r_offset, info, addend = struct.unpack_from("<IIi", data, pos)
            sym, rtype = info >> 8, info & 0xFF
            if rtype not in SUPPORTED_RELOCS:
                bad_types.add(rtype)
            name, _info, shndx, value = syms[sym]
            if shndx == 0:
                continue
            if shndx >= len(sections) or not sections[shndx][2] & SHF_ALLOC:
                bad_targets.add(name or f"section {shndx}")
                continue
            if rtype != 20:  # R_XTENSA_SLOT0_OP
                continue
            insn = data[sections[target][4] + r_offset]
            if insn & 0x08 or insn & 0x0F != 0x01:  # not a wide L32R
                continue
            if shndx != target:
                # The loader places sections independently, so an L32R into
                # another section may or may not reach it on the device.
                l32r_cross += 1
                continue
            # L32R reaches only 256 KB backwards; within one section the
            # distance is fixed at build time.
            dist = value + addend - ((r_offset + 3) & ~3)
            if dist & 3 or not -262144 <= dist <= -4:
                l32r_far += 1
    if bad_types:
        out.append("unsupported relocation types " + ", ".join(map(str, sorted(bad_types))))
    if l32r_cross:
        out.append(f"{l32r_cross} L32R literal(s) in another section")
    if l32r_far:
        out.append(f"{l32r_far} L32R literal(s) out of range")
    if bad_targets:
        out.append("relocations into unloaded sections: " + ", ".join(sorted(bad_targets)))
    return out


def main():
    exported = exported_hashes()
    bad = 0
    with zipfile.ZipFile(sys.argv[1]) as zin:
        for info in zin.infolist():
            if not info.filename.endswith(".fap"):
                continue
            found = problems(zin.read(info.filename), exported)
            if found:
                bad += 1
                print(f"{info.filename}: " + "; ".join(found))
    print(f"{bad} app(s) the loader would reject")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
