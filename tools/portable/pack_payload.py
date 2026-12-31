#!/usr/bin/env python3
"""Appends the CustomSageEngine portable payload to the launcher stub exe.

Called by scripts/win64/pack-portable.bat. The output is one exe: the stub, then the files it unpacks
(customsageengine.exe, its DLLs and RA3Base\\Data), then a 56 byte footer the stub reads.

Payload layout (little endian):
    "CSEPAK01"                                 8 bytes
    uint32 entryCount, uint32 reserved         8 bytes
    per entry:
        uint16 pathLen, uint8 flags, uint8 pad, uint64 rawSize, uint64 storedSize
        path (UTF-8, relative to the unpack folder, backslash separated)
        stored bytes (zlib stream when flags == 1, else raw)
Footer:
    "CSEPORT1", uint64 offset, uint64 size, char id[32]
"""

import argparse
import os
import struct
import sys
import zlib

FOOTER_MAGIC = b"CSEPORT1"
PAYLOAD_MAGIC = b"CSEPAK01"


def collect_files(engine, ffmpeg_bin, crt_dir, ra3base):
    """(relative path, source path) pairs in the order they are packed."""
    files = []
    files.append(("customsageengine.exe", engine))

    ffmpeg_dlls = ["avcodec-62.dll", "avformat-62.dll", "avutil-60.dll", "swresample-6.dll", "swscale-9.dll"]
    for name in ffmpeg_dlls:
        path = os.path.join(ffmpeg_bin, name)
        if not os.path.isfile(path):
            raise SystemExit("missing FFmpeg DLL: %s" % path)
        files.append((name, path))

    if crt_dir:
        crt_dlls = ["msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll", "msvcp140_atomic_wait.dll",
                    "msvcp140_codecvt_ids.dll", "vcruntime140.dll", "vcruntime140_1.dll", "concrt140.dll"]
        for name in crt_dlls:
            path = os.path.join(crt_dir, name)
            if os.path.isfile(path):
                files.append((name, path))

    data_dir = os.path.join(ra3base, "Data")
    if not os.path.isdir(data_dir):
        raise SystemExit("missing base data folder: %s" % data_dir)
    for dirpath, dirnames, filenames in os.walk(data_dir):
        dirnames.sort()
        for name in sorted(filenames):
            src = os.path.join(dirpath, name)
            rel = os.path.relpath(src, ra3base).replace("/", "\\")
            files.append(("RA3Base\\" + rel, src))

    # (GameData.ini must be there or the game has no base data)
    if not any(rel.lower() == "ra3base\\data\\ini\\gamedata.ini" for rel, _ in files):
        raise SystemExit("RA3Base\\Data\\INI\\GameData.ini is not in the payload")
    return files


def pack(stub, out, files, build_id):
    payload = bytearray()
    payload += PAYLOAD_MAGIC
    payload += struct.pack("<II", len(files), 0)
    total_raw = 0
    total_stored = 0
    for rel, src in files:
        with open(src, "rb") as f:
            data = f.read()
        comp = zlib.compress(data, 6)
        if len(comp) < len(data):
            flags, stored = 1, comp
        else:
            flags, stored = 0, data
        path = rel.encode("utf-8")
        if len(path) > 65535:
            raise SystemExit("path too long: %s" % rel)
        payload += struct.pack("<HBBQQ", len(path), flags, 0, len(data), len(stored))
        payload += path
        payload += stored
        total_raw += len(data)
        total_stored += len(stored)
        print("[payload] %-60s %10d -> %10d%s" % (rel, len(data), len(stored), " (zlib)" if flags else ""))

    with open(stub, "rb") as f:
        stub_data = f.read()
    offset = len(stub_data)
    id_bytes = build_id.encode("ascii")[:31]
    footer = FOOTER_MAGIC + struct.pack("<QQ", offset, len(payload)) + id_bytes.ljust(32, b"\0")
    assert len(footer) == 56
    os.makedirs(os.path.dirname(os.path.abspath(out)), exist_ok=True)
    with open(out, "wb") as f:
        f.write(stub_data)
        f.write(payload)
        f.write(footer)
    print("[payload] %d files, %d -> %d bytes compressed; stub %d bytes; total %d bytes" %
          (len(files), total_raw, total_stored, offset, os.path.getsize(out)))
    print("[payload] %s (id %s)" % (out, build_id))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--stub", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--engine", required=True)
    ap.add_argument("--ffmpeg-bin", required=True)
    ap.add_argument("--crt-dir", default="")
    ap.add_argument("--ra3base", required=True)
    ap.add_argument("--id", required=True)
    args = ap.parse_args()
    files = collect_files(args.engine, args.ffmpeg_bin, args.crt_dir, args.ra3base)
    pack(args.stub, args.out, files, args.id)


if __name__ == "__main__":
    sys.exit(main())
