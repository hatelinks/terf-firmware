#!/usr/bin/env python3
"""Rebuild the SD card apps from source and write a refreshed sdcard zip.

sdcard.zip holds prebuilt .fap files. Without this step a fix in an app's
source never reaches the card. Every .fap whose appid has a source folder in
the tree is rebuilt with buildFap.sh and replaced in a copy of the zip; apps
without source are kept as they are. When an application.fam holds several
App() blocks (one source tree, several builds, e.g. Wolf3D per data set),
the siblings of a shipped app are built too and added next to it.

Usage: tools/refresh_sdcard_faps.py <in.zip> <out.zip>
Needs the firmware build (build_t_embed) and the ESP-IDF environment.
"""

import glob
import os
import re
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FAP_OUT = os.path.join(ROOT, "build_t_embed", "fap")
FAP_TYPES = ("EXTERNAL", "MENUEXTERNAL")

# Built by hand with extra steps buildFap.sh does not do (generated icon
# headers, relaxed warnings); their prebuilt .fap is kept as is.
KEEP_PREBUILT = {"totp", "wmbuster", "flipper_xremote"}


def app_dirs():
    """appid -> source folder, for apps that build as a .fap."""
    found = {}
    for fam in sorted(glob.glob(os.path.join(ROOT, "applications*", "**", "application.fam"), recursive=True)):
        text = open(fam, encoding="utf-8").read()
        for block in re.split(r"\n(?=App\()", text):
            appid = re.search(r'appid="([^"]+)"', block)
            apptype = re.search(r"apptype=FlipperAppType\.(\w+)", block)
            if appid and apptype and apptype.group(1) in FAP_TYPES:
                found.setdefault(appid.group(1), os.path.dirname(fam))
    return found


def build(appid, app_dir):
    """Build one .fap; returns its bytes, or None on failure."""
    built = os.path.join(FAP_OUT, appid + ".fap")
    if os.path.exists(built):
        os.remove(built)
    res = subprocess.run(
        ["bash", os.path.join(ROOT, "buildFap.sh"), app_dir],
        cwd=ROOT,
        env=dict(os.environ, FAP_APPID=appid),
        stdout=subprocess.PIPE,
        stderr=subprocess.STDOUT,
        text=True,
    )
    if res.returncode == 0 and os.path.exists(built):
        return open(built, "rb").read()
    print(res.stdout[-3000:])
    return None


def main():
    src_zip, out_zip = sys.argv[1], sys.argv[2]
    sources = app_dirs()
    rebuilt, kept, added, failed = [], [], [], []
    shipped = {}  # appid -> folder inside the zip

    with zipfile.ZipFile(src_zip) as zin, zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as zout:
        for info in zin.infolist():
            data = zin.read(info.filename)
            name = os.path.basename(info.filename)
            if name.endswith(".fap"):
                appid = name[:-4]
                shipped[appid] = (os.path.dirname(info.filename), info)
                app_dir = sources.get(appid)
                if not app_dir or appid in KEEP_PREBUILT:
                    kept.append(info.filename)
                else:
                    new = build(appid, app_dir)
                    if new is not None:
                        data = new
                        rebuilt.append(info.filename)
                    else:
                        failed.append(info.filename)
            zout.writestr(info, data)

        # Siblings: other App() blocks in the folder of a shipped app.
        for appid, app_dir in sorted(sources.items()):
            if appid in shipped or appid in KEEP_PREBUILT:
                continue
            parent = next((a for a, d in sources.items() if d == app_dir and a in shipped), None)
            if parent is None:
                continue
            folder, parent_info = shipped[parent]
            path = folder + "/" + appid + ".fap"
            new = build(appid, app_dir)
            if new is None:
                failed.append(path)
                continue
            info = zipfile.ZipInfo(path, date_time=parent_info.date_time)
            info.external_attr = parent_info.external_attr
            info.compress_type = zipfile.ZIP_DEFLATED
            zout.writestr(info, new)
            added.append(path)

    print(f"rebuilt {len(rebuilt)}, added {len(added)}, kept prebuilt {len(kept)}, failed {len(failed)}")
    for f in added:
        print(f"ADDED: {f}")
    for f in failed:
        print(f"FAILED: {f}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
