#!/usr/bin/env python3
"""Downloads the runtime DLLs of the upscalers into Dependencies/x64-deps/upscalers/bin.

  * AMD FidelityFX SDK v1.1.4 (MIT): amd_fidelityfx_vk.dll, the signed prebuilt DLL of the
    FidelityFX API for Vulkan (FSR 3.1 upscaling and frame generation).  Later SDKs (2.x,
    "AMD FSR SDK") no longer support Vulkan.
  * NVIDIA Streamline SDK v2.14.16 (MIT; the DLSS / Reflex binaries under the NVIDIA RTX SDK
    licences next to them): the Streamline interposer and plugins, the DLSS and DLSS frame
    generation runtimes, the Vulkan Reflex library.  The release zip is ~276 MB; only the
    production DLLs and their licences are kept (~75 MB).

The headers of both SDKs are in the repository (Dependencies/x64-deps/fidelityfx/include,
Dependencies/x64-deps/streamline/include).  The DLL folder is ignored by git; the xmake
build copies its DLLs next to the executables (target "upscalers" in xmake.lua).  Without
them the game runs as before and FSR / DLSS are not offered.

    python scripts/win64/fetch-upscalers.py                         # download
    python scripts/win64/fetch-upscalers.py <dll> <streamline zip>  # use downloaded files
"""
import hashlib
import io
import os
import shutil
import sys
import urllib.request
import zipfile

FFX_URL = ("https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK/raw/v1.1.4/"
           "PrebuiltSignedDLL/amd_fidelityfx_vk.dll")
FFX_SHA256 = "a1624cc4238fef046f30c4d80ce3f47be63fc5f5373f49e3ee9edb9960f54c78"
SL_URL = ("https://github.com/NVIDIA-RTX/Streamline/releases/download/v2.14.16/"
          "streamline-sdk-v2.14.16.zip")
SL_SHA256 = "32041e51db0cab709a271b72a352281b690c2abbd669a827809401a5dd23956b"
SL_KEEP = [
    "sl.interposer.dll", "sl.common.dll", "sl.dlss.dll", "sl.dlss_g.dll", "sl.reflex.dll",
    "sl.pcl.dll", "nvngx_dlss.dll", "nvngx_dlssg.dll", "NvLowLatencyVk.dll",
    "nvngx_dlss.license.txt", "reflex.license.txt",
]

repo = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
dest = os.path.join(repo, "Dependencies", "x64-deps", "upscalers", "bin")


def fetch(arg, url, sha256):
    if arg:
        data = open(arg, "rb").read()
    else:
        print(f"downloading {url}")
        with urllib.request.urlopen(url) as r:
            data = r.read()
    got = hashlib.sha256(data).hexdigest()
    if got != sha256:
        sys.exit(f"checksum mismatch for {url}: {got}")
    return data


def main():
    args = sys.argv[1:] + [None, None]
    ffx = fetch(args[0], FFX_URL, FFX_SHA256)
    sl = fetch(args[1], SL_URL, SL_SHA256)
    if os.path.isdir(dest):
        shutil.rmtree(dest)
    os.makedirs(dest)
    with open(os.path.join(dest, "amd_fidelityfx_vk.dll"), "wb") as f:
        f.write(ffx)
    z = zipfile.ZipFile(io.BytesIO(sl))
    count = 1
    for name in SL_KEEP:
        with open(os.path.join(dest, name), "wb") as f:
            f.write(z.read("bin/x64/" + name))
        count += 1
    print(f"wrote {count} files to {dest}")


if __name__ == "__main__":
    main()
