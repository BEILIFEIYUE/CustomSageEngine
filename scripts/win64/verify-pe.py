#!/usr/bin/env python3
"""Verify that one or more PE files are 64-bit x64 images.

Usage: verify-pe.py <file> [<file> ...]

Exits non-zero if any file is missing, is not a PE image, or is not AMD64.
Prints one line per file: `OK   <machine> <magic>  <path>`.
"""
import struct
import sys

MACHINES = {
    0x014C: "I386",
    0x8664: "AMD64",
    0xAA64: "ARM64",
    0x01C4: "ARMNT",
}

MAGICS = {
    0x010B: "PE32",
    0x020B: "PE32+",
}

failures = 0

for path in sys.argv[1:]:
    try:
        with open(path, "rb") as fh:
            data = fh.read(0x400)
            if len(data) < 0x40:
                raise ValueError("file too small")
            if data[:2] != b"MZ":
                raise ValueError("missing MZ signature")

            e_lfanew = struct.unpack_from("<I", data, 0x3C)[0]
            fh.seek(e_lfanew)
            header = fh.read(32)
            if len(header) < 26:
                raise ValueError("truncated NT header")
            if header[:4] != b"PE\0\0":
                raise ValueError("missing PE signature")

            machine = struct.unpack_from("<H", header, 4)[0]
            magic = struct.unpack_from("<H", header, 24)[0]
    except Exception as exc:  # noqa: BLE001 - report and continue
        print("FAIL %-6s %-6s %s  (%s)" % ("?", "?", path, exc))
        failures += 1
        continue

    machine_name = MACHINES.get(machine, "0x%04X" % machine)
    magic_name = MAGICS.get(magic, "0x%04X" % magic)
    ok = machine == 0x8664 and magic == 0x020B

    print("%-4s %-6s %-6s %s" % ("OK" if ok else "FAIL", machine_name, magic_name, path))
    if not ok:
        failures += 1

if failures:
    print("\n%d file(s) failed the x64 PE check." % failures)
    sys.exit(1)

print("\nAll %d file(s) are valid 64-bit (PE32+ / AMD64) images." % len(sys.argv[1:]))
