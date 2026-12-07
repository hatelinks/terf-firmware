#!/usr/bin/env python3
"""Unique icons for entries that shared a picture or had none.

    python3 tools/terf_icons.py            # write C sources and PNGs
    python3 tools/terf_icons.py --sdcard   # also patch the faps in sdcard.zip

Pixels: '#' is ink, anything else is paper.
"""

import argparse
import io
import pathlib
import struct
import sys
import zipfile

from PIL import Image

ROOT = pathlib.Path(__file__).resolve().parent.parent

# Firmware icons: name -> (C file, art)
FIRMWARE = {
    "I_CC_PcLink_16x16": (
        "components/assets/terf_cc_icons.c",
        """
................
.##############.
.#............#.
.#....#..#....#.
.#....#..#....#.
.#...######...#.
.#...######...#.
.#....####....#.
.#.....##.....#.
.#.....##.....#.
.##############.
.......##.......
.......##.......
....########....
................
................
""",
    ),
    "I_CC_Files_16x16": (
        "components/assets/terf_cc_icons.c",
        """
................
.#####..........
.#...#..........
.#...#########..
.#...........#..
.#....####...#..
.#...#....#..#..
.#..#.####.#.#..
.#...#....#..#..
.#.....##....#..
.#.....##....#..
.#...........#..
.#############..
................
................
................
""",
    ),
    "A_Marauder_14": (
        "applications/main/marauder/marauder_icon.c",
        """
..............
....######....
...########...
..##########..
..##..##..##..
..##..##..##..
..##########..
...###..###...
....######....
....#.##.#....
..............
.##........##.
...##....##...
.....####.....
""",
    ),
}

# SD card apps: fap path in sdcard.zip -> (PNG in the source tree or None, art)
FAPS = {
    "apps/Games/blackjack_split.fap": (
        "applications_user/blackjack_split/blackjack_10px.png",
        """
####......
#..#.####.
#.##.#..#.
#..#.#.##.
#..#.#..#.
#..#.#..#.
####.#..#.
.....####.
..........
..........
""",
    ),
    "apps/Games/tamagotchi_p1.fap": (
        "applications_user/tamagotchi_p1/tamagotchi_10px.png",
        """
...####...
..#....#..
.#......#.
.#.####.#.
#..#..#..#
#..####..#
#........#
#..#..#..#
.#......#.
..######..
""",
    ),
    "apps/Games/wolf3d.fap": (
        "applications/main/wolf3d/wolf3d_10px.png",
        """
##########
#...#....#
##########
#.#....#.#
##########
#...#....#
##########
#.#....#.#
##########
..........
""",
    ),
    "apps/NFC/passy.fap": (
        None,
        """
########..
#......#..
#..##..#..
#.#..#.#..
#.#..#.#..
#..##..#..
#......#..
#.####.#..
########..
..........
""",
    ),
    "apps/SubGhz/pocsag_pager.fap": (
        None,
        """
.......#..
.......#..
#########.
#.......#.
#.#####.#.
#.#####.#.
#.......#.
#.#.#.#.#.
#########.
..........
""",
    ),
    "apps/SubGhz/proto_pirate.fap": (
        "applications_user/protopirate/protopirate_10px.png",
        """
......#...
....#..#..
..#..#.#..
.###..#...
#####.....
##.##.....
#####.....
#####.....
#.#.#.....
#####.....
""",
    ),
    "apps/Tools/mic_level.fap": (
        "applications_user/mic_level/mic_level_10px.png",
        """
.##.......
####.....#
####.....#
####...#.#
####...#.#
.##..#.#.#
.##..#.#.#
.##.##.#.#
..........
..........
""",
    ),
    "apps/Tools/mic_logger.fap": (
        "applications_user/mic_logger/mic_logger_10px.png",
        """
.##.......
####.####.
####......
####.###..
####......
.##..####.
.##.......
.##..##...
..........
..........
""",
    ),
    "apps/Tools/mic_sonar.fap": (
        "applications_user/mic_sonar/mic_sonar_10px.png",
        """
......#...
...#...#..
....#...#.
.#...#..#.
..#..#...#
..#..#...#
.#...#..#.
....#...#.
...#...#..
......#...
""",
    ),
    "apps/Tools/mic_waterfall.fap": (
        "applications_user/mic_waterfall/mic_waterfall_10px.png",
        """
##########
..........
###.####.#
..........
#.###.##..
..........
.##..#.##.
..........
..#....#..
..........
""",
    ),
    "apps/Tools/tone_gen.fap": (
        "applications_user/tone_gen/tone_gen_10px.png",
        """
..........
.##.......
#..#......
#..#......
....#..#..
....#..#..
.....##...
..........
##########
..........
""",
    ),
    "apps/Tools/ultrasonic.fap": (
        "applications_user/ultrasonic/ultrasonic_10px.png",
        """
...#......
..##......
###.#.#.#.
###.#.#.#.
###.#.#.#.
###.#.#.#.
..##......
...#......
..........
#.#.#.#.#.
""",
    ),
    "apps/Tools/voice_notes.fap": (
        "applications_user/voice_notes/voice_notes_10px.png",
        """
..........
##########
#........#
#.##..##.#
#.##..##.#
#........#
#.######.#
#.#....#.#
##########
..........
""",
    ),
}

MANIFEST_MAGIC = 0x52474448
NAME_OFFSET = 20
HAS_ICON_OFFSET = 52
ICON_OFFSET = 53
ICON_SIZE = 32


def parse(art):
    rows = [r for r in art.strip("\n").split("\n")]
    width = len(rows[0])
    for r in rows:
        if len(r) != width:
            sys.exit(f"ragged art row: {r!r}")
    return width, len(rows), rows


def xbm(rows, width):
    out = bytearray()
    for r in rows:
        for byte in range((width + 7) // 8):
            v = 0
            for bit in range(8):
                x = byte * 8 + bit
                if x < width and r[x] == "#":
                    v |= 1 << bit
            out.append(v)
    return bytes(out)


def png(rows, width, height):
    im = Image.new("1", (width, height), 1)
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            if c == "#":
                im.putpixel((x, y), 0)
    return im


def c_array(data):
    return ",".join(f"0x{b:02x}" for b in data)


def write_firmware():
    files = {}
    for name, (path, art) in FIRMWARE.items():
        w, h, rows = parse(art)
        files.setdefault(path, []).append((name, w, h, xbm(rows, w)))
    for path, icons in files.items():
        lines = [
            "/* Written by tools/terf_icons.py, edit the art there. */",
            "#include <assets_icons.h>",
            "#include <icon_i.h>",
            "",
        ]
        for name, w, h, data in icons:
            sym = name.lower()
            lines.append(f"static const uint8_t {sym}_0[] = {{0x00,{c_array(data)}}};")
            lines.append(f"static const uint8_t* const {sym}_frames[] = {{{sym}_0}};")
            lines.append(
                f"const Icon {name} = {{.width = {w}, .height = {h}, .frame_count = 1, "
                f".frame_rate = 0, .frames = {sym}_frames}};"
            )
            lines.append("")
        (ROOT / path).write_text("\n".join(lines))


def write_pngs():
    for _, (path, art) in FAPS.items():
        if path:
            w, h, rows = parse(art)
            png(rows, w, h).save(ROOT / path)


def manifest_offset(blob):
    magic = struct.pack("<I", MANIFEST_MAGIC)
    i = blob.find(magic)
    while i >= 0 and struct.unpack_from("<I", blob, i + 4)[0] != 1:
        i = blob.find(magic, i + 1)
    if i < 0:
        raise ValueError("no manifest")
    return i


def patch_fap(blob, art):
    w, h, rows = parse(art)
    if (w, h) != (10, 10):
        raise ValueError("fap icons are 10x10")
    icon = (b"\x00" + xbm(rows, w)).ljust(ICON_SIZE, b"\x00")
    i = manifest_offset(blob)
    out = bytearray(blob)
    out[i + HAS_ICON_OFFSET] = 1
    out[i + ICON_OFFSET : i + ICON_OFFSET + ICON_SIZE] = icon
    return bytes(out)


def patch_sdcard(zip_path):
    src = zipfile.ZipFile(zip_path)
    buf = io.BytesIO()
    with zipfile.ZipFile(buf, "w", zipfile.ZIP_DEFLATED) as dst:
        for info in src.infolist():
            data = src.read(info)
            if info.filename in FAPS:
                data = patch_fap(data, FAPS[info.filename][1])
            dst.writestr(info, data)
    missing = set(FAPS) - set(src.namelist())
    src.close()
    if missing:
        sys.exit(f"not in {zip_path}: {sorted(missing)}")
    zip_path.write_bytes(buf.getvalue())


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--sdcard", action="store_true", help="patch faps in sdcard.zip")
    args = ap.parse_args()
    write_firmware()
    write_pngs()
    if args.sdcard:
        patch_sdcard(ROOT / "sdcard.zip")


if __name__ == "__main__":
    main()
