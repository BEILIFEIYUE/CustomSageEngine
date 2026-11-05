#!/usr/bin/env python3
"""Restore the ATL/MFC x64 snapshot vendored in Dependencies/x64-toolchain/atlmfc.

Visual Studio Build Tools does not ship ATL/MFC unless the optional component
is selected, and even the full VS 2022 workload no longer includes the
**MBCS (ANSI)** MFC import libraries that `afx.h` links against when
`_AFXDLL && !_UNICODE`.  Without them the MFC-based tools (WorldBuilder,
W3DView, wdump, ParticleEditor, DebugWindow) fail to link with
`cannot open file 'mfc140.lib'`.

This script pulls the needed packages straight from the official Visual Studio
channel manifest and merges them into the repository, so the snapshot can be
rebuilt from scratch on any machine with internet access:

    python scripts/win64/fetch-atlmfc-x64.py

Afterwards the whole 64-bit build works offline.

Packages fetched (highest matching version wins):
    Microsoft.VC.*.ATL.Headers.base           (headers, arch-neutral)
    Microsoft.VC.*.MFC.Headers.base           (headers, arch-neutral)
    Microsoft.VC.*.ATL.X64.base               (atls.lib, ...)
    Microsoft.VC.*.MFC.X64.base               (mfc140u.lib, Unicode MFC)
    Microsoft.VC.*.MFC.MBCS.X64.base          (mfc140.lib, ANSI MFC - the key one)
"""
from __future__ import annotations

import argparse
import json
import os
import shutil
import sys
import tempfile
import urllib.request
import zipfile

CHANNEL_URL = "https://aka.ms/vs/17/release/channel"
BUILDTOOLS_ID = "Microsoft.VisualStudio.Product.BuildTools"

# Suffixes (after dropping the version segment) we care about.
WANTED_SUFFIXES = [
    "ATL.Headers.base",
    "MFC.Headers.base",
    "ATL.X64.base",
    "MFC.X64.base",
    "MFC.MBCS.X64.base",
]

_here = os.path.dirname(os.path.abspath(__file__))
_repo = os.path.normpath(os.path.join(_here, os.pardir, os.pardir))
DEFAULT_OUT = os.path.join(_repo, "Dependencies", "x64-toolchain", "atlmfc")


def fetch(url: str, dest: str) -> str:
    if os.path.exists(dest) and os.path.getsize(dest) > 0:
        return dest
    print("  downloading %s" % os.path.basename(dest), flush=True)
    req = urllib.request.Request(url, headers={"User-Agent": "Mozilla/5.0"})
    with urllib.request.urlopen(req, timeout=300) as resp, open(dest, "wb") as out:
        shutil.copyfileobj(resp, out)
    return dest


def load_json(path: str) -> dict:
    with open(path, "rb") as fh:
        return json.loads(fh.read().decode("utf-8", "replace"))


def package_version(pkg_id: str) -> str:
    """'Microsoft.VC.14.44.17.14.MFC.MBCS.X64.base' -> '14.44.17.14'"""
    parts = pkg_id.split(".")
    if len(parts) > 2 and parts[1] == "VC":
        return parts[2]
    return ""


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("-o", "--out", default=DEFAULT_OUT,
                    help="merge destination (default: %(default)s)")
    ap.add_argument("--all", action="store_true",
                    help="merge every file, including the ~180 MB static Unicode MFC libs")
    args = ap.parse_args()

    cache = tempfile.mkdtemp(prefix="ggc-atlmfc-")
    print("Scratch dir: %s" % cache)

    # 1. channel manifest -> BuildTools product manifest
    channel = load_json(fetch(CHANNEL_URL, os.path.join(cache, "channel.json")))
    bt = next((i for i in channel.get("channelItems", []) if i.get("id") == BUILDTOOLS_ID), None)
    if bt is None:
        print("ERROR: '%s' not found in the channel manifest." % BUILDTOOLS_ID, file=sys.stderr)
        return 1
    # TheSuperHackers @build New VS channels put the shared package manifest in
    # a Manifest item; ChannelProduct no longer carries its own payload.
    manifest = bt if bt.get("payloads") else next(
        (i for i in channel.get("channelItems", [])
         if i.get("id") == "Microsoft.VisualStudio.Manifests.VisualStudio" and i.get("payloads")), None)
    if manifest is None:
        print("ERROR: Visual Studio package manifest is missing.", file=sys.stderr)
        return 1
    product_url = manifest["payloads"][0]["url"]
    print("BuildTools manifest: %s" % product_url)

    product = load_json(fetch(product_url, os.path.join(cache, "buildtools.vsman")))
    packages = product.get("packages", [])
    print("Packages in manifest: %d" % len(packages))

    # 2. pick the newest package for each wanted suffix
    selected: dict[str, dict] = {}
    for suffix in WANTED_SUFFIXES:
        candidates = [p for p in packages
                      if p.get("id", "").endswith(suffix) and p.get("payloads")]
        if not candidates:
            print("  ! no package ends with '%s'" % suffix)
            continue
        best = max(candidates, key=lambda p: package_version(p["id"]))
        selected[suffix] = best
        print("  + %s" % best["id"])

    if not selected:
        print("ERROR: nothing to download.", file=sys.stderr)
        return 1

    # 3. download, unpack, merge
    include_dst = os.path.join(args.out, "include")
    lib_dst = os.path.join(args.out, "lib", "x64")
    os.makedirs(include_dst, exist_ok=True)
    os.makedirs(lib_dst, exist_ok=True)

    # Files skipped unless --all: static MFC/Unicode variants, huge and unused
    # for the _AFXDLL (dynamic, ANSI) configuration this project builds.
    SKIP_UNLESS_ALL = {
        "nafxcw.lib", "nafxcw.pdb", "nafxcwd.lib",
        "uafxcw.lib", "uafxcw.pdb", "uafxcwd.lib",
        "mfc140u.lib", "mfc140ud.lib", "mfcs140u.lib", "mfcs140ud.lib",
        "uafxcw.amd64.pdb", "nafxcw.amd64.pdb",
    }

    merged_libs, merged_headers = 0, 0
    for suffix, pkg in selected.items():
        url = pkg["payloads"][0]["url"]
        vsix = fetch(url, os.path.join(cache, pkg["id"] + ".vsix"))
        unpack = os.path.join(cache, pkg["id"] + ".dir")
        if not os.path.isdir(unpack):
            with zipfile.ZipFile(vsix) as zf:
                zf.extractall(unpack)

        # every package nests its payload under Contents/.../atlmfc/{include,lib}
        for root, _dirs, files in os.walk(unpack):
            norm = root.replace("\\", "/")
            if "/atlmfc/include" in norm:
                rel = norm.split("/atlmfc/include", 1)[1].lstrip("/")
                target = os.path.join(include_dst, *rel.split("/")) if rel else include_dst
            elif "/atlmfc/lib" in norm:
                rel = norm.split("/atlmfc/lib", 1)[1].lstrip("/")
                # lib_dst already includes x64; VSIX payloads include it too.
                if rel == "x64":
                    rel = ""
                elif rel.startswith("x64/"):
                    rel = rel[4:]
                target = os.path.join(lib_dst, *rel.split("/")) if rel else lib_dst
            else:
                continue

            os.makedirs(target, exist_ok=True)
            for name in files:
                if not args.all and name in SKIP_UNLESS_ALL:
                    continue
                shutil.copy2(os.path.join(root, name), os.path.join(target, name))
                if target is lib_dst or target.endswith("x64"):
                    merged_libs += 1
                else:
                    merged_headers += 1

    print("\nMerged into %s" % args.out)
    print("  headers: %d" % merged_headers)
    print("  libraries: %d" % merged_libs)

    required = ["include/afx.h", "include/atlbase.h", "lib/x64/mfc140.lib", "lib/x64/mfcs140.lib"]
    missing = [r for r in required if not os.path.exists(os.path.join(args.out, *r.split("/")))]
    if missing:
        print("\nWARNING: still missing: %s" % ", ".join(missing), file=sys.stderr)
        print("MFC MBCS support will not link.", file=sys.stderr)
        return 1

    print("\nOK - ATL/MFC x64 snapshot ready (MBCS/ANSI MFC included).")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
