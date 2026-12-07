#!/usr/bin/env python3
"""Rebuild the SD card apps from source and write a refreshed sdcard zip.

sdcard.zip holds prebuilt .fap files. Without this step a fix in an app's
source never reaches the card. Every .fap whose appid has a source folder in
the tree is rebuilt with buildFap.sh and replaced in a copy of the zip; apps
without source are kept as they are.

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


def main():
    src_zip, out_zip = sys.argv[1], sys.argv[2]
    sources = app_dirs()
    rebuilt, kept, failed = [], [], []

    with zipfile.ZipFile(src_zip) as zin, zipfile.ZipFile(out_zip, "w", zipfile.ZIP_DEFLATED) as zout:
        for info in zin.infolist():
            data = zin.read(info.filename)
            name = os.path.basename(info.filename)
            if name.endswith(".fap"):
                appid = name[:-4]
                app_dir = sources.get(appid)
                if not app_dir or appid in KEEP_PREBUILT:
                    kept.append(info.filename)
                else:
                    built = os.path.join(FAP_OUT, name)
                    if os.path.exists(built):
                        os.remove(built)
                    res = subprocess.run(
                        ["bash", os.path.join(ROOT, "buildFap.sh"), app_dir],
                        cwd=ROOT,
                        stdout=subprocess.PIPE,
                        stderr=subprocess.STDOUT,
                        text=True,
                    )
                    if res.returncode == 0 and os.path.exists(built):
                        data = open(built, "rb").read()
                        rebuilt.append(info.filename)
                    else:
                        print(res.stdout[-3000:])
                        failed.append(info.filename)
            zout.writestr(info, data)

    print(f"rebuilt {len(rebuilt)}, kept prebuilt {len(kept)}, failed {len(failed)}")
    for f in failed:
        print(f"FAILED: {f}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
