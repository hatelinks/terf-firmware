#!/usr/bin/env python3
"""Draw the TERF mark into the firmware pictures that showed the old mascot.

Every picture keeps its size and its own props (cards, waves, text, the
floppy disk), so the screens that use it need no change. Only the area of the
old character is cleared and the mark is drawn there, with a small badge for
the mood of the scene (check, wait, warning, error, tear).

The mark is a 1-bit PNG, black = ink, as all Flipper icons. Run again after
the mark changes:

    python3 tools/terf_art.py --mark components/assets/terf_mark/64.png

It rewrites the matching arrays in components/assets/assets_icons.c and the
PNG files listed in PNG_FILES.
"""

import argparse
import pathlib
import re
import sys

from PIL import Image, ImageDraw

ROOT = pathlib.Path(__file__).resolve().parent.parent
ICONS_C = ROOT / "components" / "assets" / "assets_icons.c"
DESKTOP_C = [
    ROOT / "components" / "desktop" / "animations" / "assets_dolphin_internal.c",
    ROOT / "components" / "desktop" / "animations" / "assets_dolphin_blocking.c",
]

# Built-in desktop animations: one still picture for every frame, with a
# badge for the state they report.
DESKTOP_BADGES = {
    "L1_BadBattery": "excl",
    "L1_NoSd": "excl",
    "L0_NoDb": "excl",
    "L0_SdBad": "excl",
    "L0_SdOk": "check",
}

INK = 0
PAPER = 1

# name: keep = rectangles (x, y, w, h) copied from the current picture,
#       base = start from the whole current picture instead of a blank one,
#       clear = rectangles (x, y, w, h, "ink" or "paper") painted over it,
#       text = (x, y, string) in a 5x5 capital font,
#       mark = (x, y, size), mark_ink = "paper" for a light mark,
#       badge = (kind, x, y, size), dark = white on black
SCENES = {
    "DolphinDone_80x58": {"mark": (6, 5, 48), "badge": ("check", 60, 12, 16)},
    "DolphinMafia_119x62": {"mark": (34, 4, 54), "badge": ("check", 94, 8, 16)},
    "DolphinReadingSuccess_59x63": {"mark": (2, 12, 46), "badge": ("spark", 44, 2, 14)},
    "DolphinSaved_92x58": {"keep": [(0, 22, 19, 22)], "mark": (30, 5, 48)},
    "DolphinSuccess_91x55": {"keep": [(62, 6, 29, 30)], "mark": (6, 4, 48)},
    "DolphinWait_59x54": {"mark": (2, 5, 44), "badge": ("wait", 47, 34, 12)},
    "WarningDolphin_45x42": {"mark": (2, 8, 32), "badge": ("excl", 37, 2, 8)},
    "WarningDolphinFlip_45x42": {"mark": (11, 8, 32), "badge": ("excl", 0, 2, 8)},
    "Erase_pin_128x64": {"keep": [(56, 0, 72, 64)], "mark": (4, 10, 46)},
    "NFC_dolphin_emulation_51x64": {"keep": [(36, 0, 15, 12)], "mark": (0, 14, 44)},
    "RFIDDolphinReceive_97x61": {"keep": [(50, 0, 47, 61)], "mark": (2, 10, 44)},
    "RFIDDolphinSend_97x61": {"keep": [(50, 0, 47, 61)], "mark": (2, 10, 44)},
    "dolph_cry_49x54": {"mark": (3, 6, 42), "badge": ("tear", 38, 36, 8)},
    "passport_happy_46x49": {"dark": True, "mark": (5, 4, 36), "badge": ("happy", 33, 36, 11)},
    "passport_okay_46x49": {"dark": True, "mark": (5, 4, 36), "badge": ("okay", 33, 36, 11)},
    "passport_bad_46x49": {"dark": True, "mark": (5, 4, 36), "badge": ("bad", 33, 36, 11)},
    "Fishing_123x52": {"keep": [(46, 0, 77, 52)], "mark": (0, 6, 42)},
    "Scanning_123x52": {"keep": [(46, 0, 77, 52)], "mark": (0, 6, 42)},
    "PP_scanning_123x52": {"keep": [(46, 0, 77, 52)], "mark": (0, 6, 42)},
    "Auth_62x31": {"keep": [(44, 0, 18, 31)], "mark": (6, 2, 28)},
    "Connect_me_62x31": {"keep": [(44, 0, 18, 31)], "mark": (6, 2, 28)},
    "Connected_62x31": {"keep": [(44, 0, 18, 31)], "mark": (6, 2, 28)},
    "Error_62x31": {"keep": [(44, 0, 18, 31)], "mark": (6, 2, 28)},
    "iButtonDolphinVerySuccess_92x55": {"keep": [(64, 0, 28, 34)], "mark": (6, 4, 48)},
    "DFU_128x50": {"keep": [(0, 0, 58, 50)], "mark": (74, 4, 42)},
    "BLE_Pairing_128x64": {"keep": [(0, 0, 70, 64)], "mark": (82, 10, 40)},
    "Lockscreen": {
        "keep": [(0, 0, 60, 64), (60, 0, 68, 20)],
        "tile": (0, 20, 60, 20),
        "mark": (90, 40, 24),
    },
    "DolphinCommon_56x48": {"mark": (6, 2, 44)},
    "DolphinNice_96x59": {"mark": (24, 4, 50), "badge": ("check", 78, 10, 16)},
    "dolphin_71x25": {"mark": (2, 1, 23), "badge": ("check", 30, 6, 12)},
    # Logos of Momentum and qFlipper.
    "Momentum_14": {"mark": (0, 0, 14)},
    "CC_Momentum_16x16": {"mark": (1, 1, 14)},
    "CC_Qflipper_16x16": {"mark": (1, 1, 14)},
    # Device screens that showed the old character.
    "InfraredLearnShort_128x31": {
        "base": True,
        "clear": [(79, 6, 26, 14, "paper")],
        "mark": (85, 6, 14),
    },
    "ActiveConnection_50x64": {
        "base": True,
        "clear": [(14, 50, 15, 8, "paper")],
        "mark": (17, 50, 8),
    },
    "Unplug_bg_top_128x14": {
        "base": True,
        "clear": [(100, 4, 22, 10, "ink")],
        "mark": (106, 4, 10),
        "mark_ink": "paper",
    },
    # The name on the passport frame.
    "passport_128x64": {
        "base": True,
        "clear": [(13, 53, 26, 7, "paper")],
        "text": (14, 54, "TERF"),
    },
}

FONT_5X5 = {
    "T": ["#####", "..#..", "..#..", "..#..", "..#.."],
    "E": ["#####", "#....", "####.", "#....", "#####"],
    "R": ["####.", "#...#", "####.", "#..#.", "#...#"],
    "F": ["#####", "#....", "####.", "#....", "#...."],
}

# PNG files with the old character, relative to the repository root.
PNG_FILES = [
    "applications_user/protopirate/images/WarningDolphin_45x42.png",
    "applications_user/protopirate/images/PP_scanning_123x52.png",
    "applications_user/protopirate/images/DolphinWait_59x54.png",
    "applications_user/protopirate/images/DolphinDone_80x58.png",
    "applications_user/weather_station/images/WarningDolphin_45x42.png",
    "applications_user/weather_station/images/Scanning_123x52.png",
    "applications_user/weather_station/images/Fishing_123x52.png",
    "applications/debug/subghz_test/images/DolphinCommon_56x48.png",
    "applications/examples/example_images/images/dolphin_71x25.png",
    "applications/main/subghz_remote/icons/DolphinNice_96x59.png",
    "applications/system/find_my_flipper/icons/DolphinDone_80x58.png",
    "applications/system/find_my_flipper/icons/WarningDolphinFlip_45x42.png",
    "applications/system/hid_app/assets/DolphinDone_80x58.png",
    "applications_user/flipper-zero_authenticator/totp/images/DolphinCommon_56x48.png",
    "applications_user/FindMyFlipper/FindMyFlipper/icons/DolphinDone_80x58.png",
    "applications_user/FindMyFlipper/FindMyFlipper/icons/WarningDolphinFlip_45x42.png",
]

LEVELUP = "Levelup_128x64"


def load_mark(path):
    mark = Image.open(path).convert("L")
    # Black is ink: 255 where the mark is.
    return mark.point(lambda v: 255 if v < 128 else 0)


def scaled_mark(mark, size):
    if mark.size == (size, size):
        return mark.point(lambda v: 255 if v >= 128 else 0)
    big = mark.resize((size * 4, size * 4), Image.NEAREST)
    return big.resize((size, size), Image.BOX).point(lambda v: 255 if v >= 128 else 0)


def draw_badge(draw, kind, x, y, s, ink):
    paper = PAPER if ink == INK else INK
    if kind == "check":
        w = max(2, s // 6)
        draw.line([(x, y + s * 5 // 9), (x + s // 3, y + s - 2), (x + s - 1, y + 1)], fill=ink, width=w)
    elif kind == "spark":
        c = (x + s // 2, y + s // 2)
        r = s // 2
        for dx, dy in ((1, 0), (0, 1), (1, 1), (1, -1)):
            draw.line([(c[0] - dx * r, c[1] - dy * r), (c[0] + dx * r, c[1] + dy * r)], fill=ink)
        draw.rectangle([c[0] - 1, c[1] - 1, c[0] + 1, c[1] + 1], fill=ink)
    elif kind == "wait":
        for i in range(3):
            draw.rectangle([x + i * (s // 3 + 1), y + s - 3, x + i * (s // 3 + 1) + 2, y + s - 1], fill=ink)
    elif kind == "excl":
        draw.rectangle([x + s // 2 - 1, y, x + s // 2 + 1, y + s], fill=ink)
        draw.rectangle([x + s // 2 - 1, y + s + 3, x + s // 2 + 1, y + s + 5], fill=ink)
    elif kind == "tear":
        draw.polygon([(x + s // 2, y), (x + s - 1, y + s * 2 // 3), (x, y + s * 2 // 3)], fill=ink)
        draw.ellipse([x, y + s // 3, x + s - 1, y + s + s // 3], fill=ink)
    elif kind in ("happy", "okay", "bad"):
        draw.ellipse([x, y, x + s - 1, y + s - 1], fill=ink)
        draw.point([(x + s // 3, y + s // 3), (x + s * 2 // 3, y + s // 3)], fill=paper)
        mx0, mx1, my = x + s // 4, x + s * 3 // 4, y + s * 2 // 3
        if kind == "happy":
            draw.line([(mx0, my - 1), (x + s // 2, my + 1), (mx1, my - 1)], fill=paper)
        elif kind == "okay":
            draw.line([(mx0, my), (mx1, my)], fill=paper)
        else:
            draw.line([(mx0, my + 1), (x + s // 2, my - 1), (mx1, my + 1)], fill=paper)


def compose(original, spec, mark):
    """original: '1' image, 0 = ink. Returns the new picture."""
    w, h = original.size
    dark = spec.get("dark", False)
    ink = PAPER if dark else INK
    if spec.get("base"):
        out = original.copy()
    else:
        out = Image.new("1", (w, h), INK if dark else PAPER)
    draw = ImageDraw.Draw(out)
    if dark:
        draw.rounded_rectangle([0, 0, w - 1, h - 1], radius=4, fill=INK)
    for x, y, rw, rh in spec.get("keep", []):
        out.paste(original.crop((x, y, x + rw, y + rh)), (x, y))
    if "tile" in spec:
        # Continue a band of the background across the cleared area.
        tx, ty, tw, th = spec["tile"]
        band = original.crop((tx, ty, tx + tw, ty + th))
        for x in range(tx + tw, w, tw):
            out.paste(band, (x, ty))
    for x, y, rw, rh, fill in spec.get("clear", []):
        draw.rectangle([x, y, x + rw - 1, y + rh - 1], fill=INK if fill == "ink" else PAPER)
    if "text" in spec:
        tx, ty, text = spec["text"]
        for i, ch in enumerate(text):
            for row, line in enumerate(FONT_5X5[ch]):
                for col, cell in enumerate(line):
                    if cell == "#":
                        draw.point((tx + i * 6 + col, ty + row), fill=ink)
    if "mark" in spec:
        mx, my, ms = spec["mark"]
        mark_ink = PAPER if spec.get("mark_ink") == "paper" else ink
        out.paste(mark_ink, (mx, my, mx + ms, my + ms), scaled_mark(mark, ms))
    if "badge" in spec:
        kind, bx, by, bs = spec["badge"]
        draw_badge(draw, kind, bx, by, bs, ink)
    return out


def levelup_frames(count, mark):
    """Mark on black with a ring that opens and sparks that blink."""
    frames = []
    for i in range(count):
        im = Image.new("1", (128, 64), INK)
        draw = ImageDraw.Draw(im)
        r = 18 + (i * 3) % 14
        draw.ellipse([64 - r - 6, 32 - r, 64 + r + 6, 32 + r], outline=PAPER)
        im.paste(PAPER, (46, 14, 82, 50), scaled_mark(mark, 36))
        for k, (sx, sy) in enumerate(((14, 10), (108, 12), (20, 50), (104, 48))):
            if (i + k) % 2 == 0:
                draw_badge(draw, "spark", sx, sy, 9, PAPER)
        frames.append(im)
    return frames


# --- Flipper icon bytes ------------------------------------------------------


def icon_bytes(im):
    w, h = im.size
    stride = (w + 7) // 8
    data = bytearray([0x00])
    px = im.load()
    for y in range(h):
        row = bytearray(stride)
        for x in range(w):
            if px[x, y] == INK:
                row[x // 8] |= 1 << (x % 8)
        data += row
    return bytes(data)


def heatshrink_decode(data, out_len, window=8, lookahead=4):
    bits = []
    for b in data:
        bits.extend((b >> i) & 1 for i in range(7, -1, -1))
    pos = 0

    def read(n):
        nonlocal pos
        if pos + n > len(bits):
            raise EOFError
        v = 0
        for _ in range(n):
            v = (v << 1) | bits[pos]
            pos += 1
        return v

    out = bytearray()
    try:
        while len(out) < out_len:
            if read(1):
                out.append(read(8))
            else:
                index = read(window) + 1
                count = read(lookahead) + 1
                for _ in range(count):
                    # The window starts out zero-filled.
                    out.append(out[-index] if index <= len(out) else 0)
    except EOFError:
        pass
    return bytes(out) + bytes(max(0, out_len - len(out)))


def icon_image(data, w, h):
    stride = (w + 7) // 8
    if data[0] == 0:
        rows = data[1:]
    else:
        rows = heatshrink_decode(data[4:], stride * h)
    im = Image.new("1", (w, h), PAPER)
    px = im.load()
    for y in range(h):
        for x in range(w):
            if rows[y * stride + x // 8] >> (x % 8) & 1:
                px[x, y] = INK
    return im


ARRAY_RE = r"(const uint8_t {name}\[\] ?= ?\{{)([^}}]*)(\}};)"


def c_bytes(data):
    return ",".join("0x%02x" % b for b in data) + ","


def update_icons_c(mark):
    src = ICONS_C.read_text()
    icon_re = re.compile(
        r"const Icon ([IA])_(\w+) = \{\.width=(\d+),\.height=(\d+),\.frame_count=(\d+),"
    )
    done = []
    for kind, name, w, h, count in icon_re.findall(src):
        w, h, count = int(w), int(h), int(count)
        if name == LEVELUP:
            new_frames = levelup_frames(count, mark)
        elif name in SCENES:
            new_frames = None
        else:
            continue
        for i in range(count):
            array = "_%s_%s_%d" % (kind, name, i)
            m = re.search(ARRAY_RE.format(name=array), src)
            if not m:
                sys.exit("frame %s not found" % array)
            if new_frames:
                im = new_frames[i]
            else:
                data = bytes(int(v, 16) for v in m.group(2).split(",") if v.strip())
                im = compose(icon_image(data, w, h), SCENES[name], mark)
            src = src[: m.start(2)] + c_bytes(icon_bytes(im)) + src[m.end(2) :]
        done.append(name)
    ICONS_C.write_text(src)
    return done


def desktop_frame(name, w, h, mark):
    im = Image.new("1", (w, h), PAPER)
    size = h - 10
    im.paste(INK, (8, 5, 8 + size, 5 + size), scaled_mark(mark, size))
    badge = DESKTOP_BADGES.get(name.rsplit("_", 1)[0])
    if badge:
        draw_badge(ImageDraw.Draw(im), badge, 8 + size + 6, 6, 12, INK)
    return im


def update_desktop_c(mark):
    anim_re = re.compile(
        r"BubbleAnimation BA_(\w+) = \{\s*\.icon_animation = \{\s*\.width = (\d+),"
        r"\s*\.height = (\d+),\s*\.frame_count = (\d+),"
    )
    done = []
    for path in DESKTOP_C:
        src = path.read_text()
        for name, w, h, count in anim_re.findall(src):
            data = c_bytes(icon_bytes(desktop_frame(name, int(w), int(h), mark)))
            for i in range(int(count)):
                m = re.search(ARRAY_RE.format(name="_A_%s_%d" % (name, i)), src)
                if not m:
                    sys.exit("frame _A_%s_%d not found" % (name, i))
                src = src[: m.start(2)] + data + src[m.end(2) :]
            done.append(name)
        path.write_text(src)
    return done


def update_pngs(mark):
    for rel in PNG_FILES:
        path = ROOT / rel
        name = path.stem
        im = Image.open(path).convert("RGBA")
        flat = Image.new("RGBA", im.size, "white")
        flat.alpha_composite(im)
        im = flat.convert("L").point(lambda v: 255 if v >= 128 else 0).convert("1")
        compose(im, SCENES[name], mark).save(path, optimize=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--mark", required=True, help="1-bit PNG of the mark, black = ink")
    parser.add_argument("--preview", help="write a contact sheet of the results to this PNG")
    args = parser.parse_args()
    mark = load_mark(args.mark)
    done = update_icons_c(mark)
    desktop = update_desktop_c(mark)
    update_pngs(mark)
    print(
        "icons: %d, desktop animations: %d, png files: %d"
        % (len(done), len(desktop), len(PNG_FILES))
    )
    missing = sorted(set(SCENES) - set(done) - {pathlib.Path(p).stem for p in PNG_FILES})
    if missing:
        print("not found in assets_icons.c: " + ", ".join(missing))


if __name__ == "__main__":
    main()
