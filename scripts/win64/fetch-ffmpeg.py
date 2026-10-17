#!/usr/bin/env python3
"""Downloads the prebuilt x64 FFmpeg used for cutscenes into Dependencies/x64-deps/ffmpeg.

Source: BtbN/FFmpeg-Builds on GitHub, LGPL shared build. Only the parts the game
needs are kept: headers and import libraries of avcodec, avformat, avutil,
swscale and swresample, their DLLs, and the license. The folder is ignored by
git (the DLLs are ~130 MB); the xmake build uses it (target "ffmpeg" in
xmake.lua) and copies the DLLs next to the executables.

    python scripts/win64/fetch-ffmpeg.py            # download
    python scripts/win64/fetch-ffmpeg.py some.zip   # use an already downloaded zip
"""
import io
import os
import shutil
import sys
import urllib.request
import zipfile

VERSION = "8.1"
ZIP_NAME = f"ffmpeg-n{VERSION}-latest-win64-lgpl-shared-{VERSION}.zip"
URL = f"https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/{ZIP_NAME}"
LIBS = ["avcodec", "avformat", "avutil", "swscale", "swresample"]

repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
dest = os.path.join(repo, "Dependencies", "x64-deps", "ffmpeg")


def keep(rel):
    parts = rel.split("/")
    if parts[0] == "include" and len(parts) > 2:
        return parts[1] in ["lib" + l for l in LIBS]
    if parts[0] == "lib" and len(parts) == 2:
        return parts[1] in [l + ".lib" for l in LIBS]
    if parts[0] == "bin" and len(parts) == 2 and parts[1].endswith(".dll"):
        return any(parts[1].startswith(l + "-") for l in LIBS)
    return rel in ("LICENSE.txt", "LICENSE")


def main():
    if len(sys.argv) > 1:
        data = open(sys.argv[1], "rb").read()
    else:
        print(f"downloading {URL}")
        with urllib.request.urlopen(URL) as r:
            data = r.read()
    z = zipfile.ZipFile(io.BytesIO(data))
    root = z.namelist()[0].split("/")[0] + "/"
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    count = 0
    for info in z.infolist():
        rel = info.filename[len(root):]
        if not rel or rel.endswith("/") or not keep(rel):
            continue
        out = os.path.join(dest, *rel.split("/"))
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "wb") as f:
            f.write(z.read(info))
        count += 1
    print(f"extracted {count} files to {dest}")


if __name__ == "__main__":
    main()
