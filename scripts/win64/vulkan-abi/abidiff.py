#!/usr/bin/env python3
"""Compare the hand-written Vulkan declarations in vulkan_min.h against the
authoritative Khronos header.  Reports missing / extra / reordered members and
type mismatches that would change the ABI layout.

Only ordering and per-field width matter for ABI compatibility, so enum-ish
types (real: VkFormat etc / mine: int32_t) are folded into a single bucket."""
import re
import sys
import os

MINE = sys.argv[1]
REAL = sys.argv[2]


def strip_comments(s):
    s = re.sub(r"/\*.*?\*/", " ", s, flags=re.S)
    s = re.sub(r"//[^\n]*", " ", s)
    # expand the few size macros so array extents compare numerically
    for name, val in (("VK_MAX_EXTENSION_NAME_SIZE", "256"),
                      ("VK_MAX_DESCRIPTION_SIZE", "256"),
                      ("VK_MAX_PHYSICAL_DEVICE_NAME_SIZE", "256"),
                      ("VK_MAX_MEMORY_TYPES", "32"),
                      ("VK_MAX_MEMORY_HEAPS", "16"),
                      ("VK_UUID_SIZE", "16")):
        s = re.sub(r"\b" + name + r"\b", val, s)
    return s


def scan_structs(src, kw):
    """Yield (name, body) for `kw NAME { ... };` using brace matching."""
    pat = re.compile(r"\b" + kw + r"\s+(Vk[A-Za-z0-9_]+)\s*\{")
    out = []
    for m in pat.finditer(src):
        name = m.group(1)
        i = m.end()
        depth = 1
        start = i
        while i < len(src) and depth:
            if src[i] == "{":
                depth += 1
            elif src[i] == "}":
                depth -= 1
            i += 1
        out.append((name, src[start:i - 1]))
    return out


def split_members(body):
    out, depth, cur = [], 0, ""
    for ch in body:
        if ch in "([":
            depth += 1
        elif ch in ")]":
            depth -= 1
        if ch == ";" and depth == 0:
            out.append(cur)
            cur = ""
        else:
            cur += ch
    return out


def canon(ty, enum_names):
    t = re.sub(r"\s+", " ", ty).strip()
    t = t.replace("struct ", "").replace("const ", "").replace("enum ", "")
    t = t.strip()
    if "*" in t:
        return "PTR"
    if t in ("uint32_t", "VkFlags", "VkBool32", "int32_t", "uint32_t "):
        return "U32"
    if t == "float":
        return "F32"
    if t in ("int32_t",) or t in enum_names:
        return "U32"          # all enums here are 32-bit ints
    if t in ("VkDeviceSize", "size_t", "uint64_t", "int64_t"):
        return "U64"
    if t in ("uint8_t", "char", "int8_t"):
        return "U8"
    if t.endswith("Flags") or t.endswith("FlagsKHR") or t.endswith("Bits") or t.endswith("BitsKHR"):
        return "U32"
    return "STRUCT:" + t


def members(body, enum_names):
    out = []
    for decl in split_members(body):
        decl = re.sub(r"\s+", " ", decl.strip())
        if not decl:
            continue
        dims = "".join(re.findall(r"\[[^\]]*\]", decl))
        decl = re.sub(r"\[[^\]]*\]", "", decl).strip()
        parts = [p.strip() for p in decl.split(",")]
        if len(parts) > 1:
            typarts = parts[0].split(" ")
            ty = " ".join(typarts[:-1])
            for p in parts:
                out.append((p.split(" ")[-1], canon(ty, enum_names), dims))
        else:
            mm = re.match(r"^(.*?)\s*([A-Za-z_][A-Za-z0-9_]*)$", decl)
            if not mm:
                continue
            out.append((mm.group(2), canon(mm.group(1), enum_names), dims))
    return out


real_src = strip_comments(open(REAL, "r", encoding="utf-8", errors="replace").read())
real_enums = set(re.findall(r"\}\s*(Vk[A-Za-z0-9_]+);", "") )  # placeholder
real_enums = set()
for m in re.finditer(r"typedef enum Vk[A-Za-z0-9_]+ \{(.*?)\}\s*(Vk[A-Za-z0-9_]+);", real_src, re.S):
    real_enums.add(m.group(2))

real_structs = {}
for kw in ("typedef struct", "typedef union"):
    real_structs.update({n: members(b, real_enums) for n, b in scan_structs(real_src, kw)})

mine_src = strip_comments(open(MINE, "r", encoding="utf-8", errors="replace").read())
mine = {}
for kw in ("struct", "union"):
    mine.update({n: members(b, real_enums) for n, b in scan_structs(mine_src, kw)})

# also record which composite kind each one is, so struct/union mixups are caught
real_kind = {}
for kw in ("typedef struct", "typedef union"):
    for n, _ in scan_structs(real_src, kw):
        real_kind[n] = "union" if "union" in kw else "struct"
mine_kind = {}
for kw in ("struct", "union"):
    for n, _ in scan_structs(mine_src, kw):
        mine_kind.setdefault(n, kw)

mismatch = 0
for name in sorted(mine):
    if name not in real_structs:
        print(f"[?] {name}: not found in authoritative header")
        continue
    a, b = mine[name], real_structs[name]
    an = [x[0] for x in a]
    bn = [x[0] for x in b]
    if mine_kind.get(name) != real_kind.get(name):
        mismatch += 1
        print(f"\n### {name}: COMPOSITE KIND DIFFERS  mine={mine_kind.get(name)} real={real_kind.get(name)}")
    if an != bn:
        mismatch += 1
        print(f"\n### {name}: MEMBER LIST DIFFERS  (mine {len(an)}, real {len(bn)})")
        for i in range(max(len(an), len(bn))):
            av = an[i] if i < len(an) else "<missing>"
            bv = bn[i] if i < len(bn) else "<missing>"
            mark = "  " if av == bv else "!!"
            print(f"  {mark} [{i:3}] mine={av:<50} real={bv}")
    else:
        bad = [(i, a[i], b[i]) for i in range(len(a)) if a[i][1] != b[i][1] or a[i][2] != b[i][2]]
        if bad:
            mismatch += 1
            print(f"\n### {name}: types differ")
            for i, av, bv in bad:
                print(f"  !! [{i:3}] {av[0]:<50} mine={av[1]}{av[2]:<8} real={bv[1]}{bv[2]}")

print(f"\n==== {len(mine)} mine / {len(real_structs)} real structs; {mismatch} with problems ====")
