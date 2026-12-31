#!/usr/bin/env python3
"""CustomSageEngine (M1, the four-line plan): make CORE-MATH's sources compile as C++ with MSVC.

    port_core_math.py <core-math checkout> <output dir>

Copies the functions DetMath uses (FILES) from a CORE-MATH checkout and changes them mechanically, so they build with
Dependencies/core-math/port/cm_port.h forced in front (MSVC has no unsigned __int128, no GCC builtins, and its C++
does not take C's designated initializers in any order or a goto past an initialization):

  1. the u128 typedef: one more branch, "#elif defined(OCN_CM_PORT)", that takes cm_port.h's class;
  2. the designated initializers of the multi-word number types (dint64_t, qint64_t, tint_t) become positional ones,
     in declaration order, of the union's first member (two 64-bit words become one OCN_CM_U128(low, high));
  3. a constant division by zero (MSVC refuses it) divides at run time: ocn_cm::div_rt(0.0f, 0.0f);
  4. "%"PRIx64 gets a space ("%" PRIx64: C++ would read a user-defined literal);
  5. PATCHES: a few lines C allows and C++ does not (a conditional with u128 and 0, a goto past an initialization),
     each checked to match exactly once.

The results are the same bits as the original (the functions are correctly rounded); tools/detmath/check_linux.sh compares
a GCC build of the original with a g++ build of this output over every float and many doubles.
"""

import os
import re
import sys

FILES = [
    "binary32/sin/sinf.c", "binary32/cos/cosf.c", "binary32/tan/tanf.c", "binary32/asin/asinf.c",
    "binary32/acos/acosf.c", "binary32/atan/atanf.c", "binary32/atan2/atan2f.c", "binary32/exp/expf.c",
    "binary32/log/logf.c", "binary32/log10/log10f.c", "binary32/pow/powf.c",
    "binary64/sin/sin.c", "binary64/cos/cos.c", "binary64/tan/tan.c", "binary64/asin/asin.c", "binary64/acos/acos.c",
    "binary64/atan/atan.c", "binary64/atan2/atan2.c", "binary64/atan2/tint.h", "binary64/exp/exp.c",
    "binary64/log/log.c", "binary64/log/dint.h", "binary64/pow/pow.c", "binary64/pow/pow.h", "binary64/pow/dint.h",
    "binary64/pow/qint.h",
]

# how each file's multi-word types are laid out (the union's first member, little-endian), and so how a designated
# initializer of them is written positionally
DINT_UNION = ("dint", ["lo", "hi", "ex", "sgn"], lambda f: "{ { OCN_CM_U128(%s, %s), %s, %s } }" % (
    f["lo"], f["hi"], f["ex"], f["sgn"]))
DINT_STRUCT = ("dint", ["hi", "lo", "ex", "sgn"], lambda f: "{ %s, %s, %s, %s }" % (
    f["hi"], f["lo"], f["ex"], f["sgn"]))
QINT_UNION = ("qint", ["hh", "hl", "lh", "ll", "ex", "sgn"], lambda f: "{ { OCN_CM_U128(%s, %s), OCN_CM_U128(%s, %s), %s, %s } }" % (
    f["ll"], f["lh"], f["hl"], f["hh"], f["ex"], f["sgn"]))
U128_UNION = ("u128", ["l", "h"], lambda f: "{ OCN_CM_U128(%s, %s) }" % (f["l"], f["h"]))
TINT_UNION = ("tint", ["h", "m", "l", "ex", "sgn"], lambda f: "{ { %s, %s, %s, %s, %s } }" % (
    f["m"], f["h"], f["l"], f["ex"], f["sgn"]))

LAYOUTS = {
    "binary64/tan/tan.c": [DINT_UNION],
    "binary64/pow/dint.h": [DINT_UNION],
    "binary64/pow/pow.h": [DINT_UNION, QINT_UNION],
    "binary64/pow/pow.c": [DINT_UNION, QINT_UNION],
    "binary64/pow/qint.h": [DINT_UNION, QINT_UNION],
    "binary64/log/dint.h": [DINT_STRUCT, U128_UNION],
    "binary64/log/log.c": [DINT_STRUCT, U128_UNION],
    "binary64/atan2/tint.h": [TINT_UNION],
    "binary64/atan2/atan2.c": [TINT_UNION],
}

PATCHES = {
    "binary64/tan/tan.c": [("B = (k < 128) ? B >> k : 0;", "B = (k < 128) ? B >> k : (u128) 0;")],
    "binary64/pow/dint.h": [("B = (k < 128) ? B >> k : 0;", "B = (k < 128) ? B >> k : (u128) 0;")],
    "binary64/pow/qint.h": [("bl = (k < 256) ? bh >> (k - 128) : 0;", "bl = (k < 256) ? bh >> (k - 128) : (u128) 0;"),
                            ("bh = (k >= 128) ? 0 : bh >> k;", "bh = (k >= 128) ? (u128) 0 : bh >> k;")],
    "binary64/pow/pow.h": [("  f64_u v = {.u = hi};\n  v.u |= a->sgn << 63;\n  ret = v.f;\n",
                            "  { // CustomSageEngine: a block (C++: the goto above may not jump past the initialization)\n"
                            "  f64_u v = {.u = hi};\n  v.u |= a->sgn << 63;\n  ret = v.f;\n  }\n")],
    "binary64/pow/pow.c": [("  uint64_t t = n << F;\n", "  { // CustomSageEngine: a block (C++: a goto may not jump past these initializations)\n  uint64_t t = n << F;\n"),
                           ("  int64_t G = E * (n << F);\n  pow2(r, G);\n", "  int64_t G = E * (n << F);\n  pow2(r, G);\n  }\n")],
    "binary64/atan2/atan2.c": [("  double corr = __builtin_fma (t, x, -y);\n",
                                "  { // CustomSageEngine: a block (C++: the gotos to end may not jump past these initializations)\n"
                                "  double corr = __builtin_fma (t, x, -y);\n"),
                               ("  res = tint_tod (z, err, y, x);\n end:\n", "  res = tint_tod (z, err, y, x);\n  }\n end:\n")],
}

# a constant division by zero (0.0f/0.0f to return NaN and raise FE_INVALID, 1.0f/0.0f for an infinity): MSVC refuses
# it at compile time (C2124), cm_port.h's ocn_cm::div_rt divides at run time
ZERO_DIV = re.compile(r"(?<![\w.])(-?\d+\.\d*f?)\s*/\s*(-?0\.0*f?)(?![\w.])")

TYPEDEF = re.compile(r"#else\n(typedef unsigned __int128 u128;)")


def split_top(s):
    parts, depth, cur = [], 0, []
    for c in s:
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        if c == "," and depth == 0:
            parts.append("".join(cur))
            cur = []
        else:
            cur.append(c)
    if "".join(cur).strip():
        parts.append("".join(cur))
    return parts


def rewrite_initializers(text, layouts, path):
    out, i, n = [], 0, 0
    desig = re.compile(r"\{\s*\.([A-Za-z_]\w*)\s*=")
    while True:
        m = desig.search(text, i)
        if not m:
            out.append(text[i:])
            break
        start = m.start()
        line = text[text.rfind("\n", 0, start) + 1:start]
        if len(re.findall(r'(?<!\\)"', line)) % 2:
            out.append(text[i:start + 1])       # inside a string (a debug printf of an initializer)
            i = start + 1
            continue
        depth, j = 0, start
        while j < len(text):
            if text[j] == "{":
                depth += 1
            elif text[j] == "}":
                depth -= 1
                if depth == 0:
                    break
            j += 1
        body = text[start + 1:j]
        fields = {}
        ok = True
        for part in split_top(body):
            pm = re.match(r"\s*\.([A-Za-z_]\w*)\s*=\s*(.*\S)\s*$", part, re.S)
            if not pm:
                ok = False
                break
            fields[pm.group(1)] = pm.group(2)
        layout = None
        if ok:
            for lay in layouts:
                if set(fields) <= set(lay[1]) and len(set(fields) & set(lay[1]) - {"ex", "sgn"}) > 0:
                    layout = lay
                    break
        if layout is None:
            out.append(text[i:start + 1])
            i = start + 1
            continue
        full = {k: fields.get(k, "0") for k in layout[1]}
        out.append(text[i:start])
        out.append(layout[2](full))
        i = j + 1
        n += 1
    return "".join(out), n


def main():
    src, dst = sys.argv[1], sys.argv[2]
    total = 0
    for rel in FILES:
        with open(os.path.join(src, "src", rel), encoding="utf-8") as fp:
            text = fp.read()
        text, k = TYPEDEF.subn("#elif defined(OCN_CM_PORT) // CustomSageEngine: MSVC has no __int128 (see cm_port.h)\n"
                               "typedef ocn_cm::u128 u128;\n#else\n\\1", text)
        text, z = ZERO_DIV.subn(r"ocn_cm::div_rt(\1, \2)", text)
        # "%"PRIx64: C++ reads a suffix right after a string literal as a user-defined literal
        text = re.sub(r'"(PRI[diouxX]\d+)', r'" \1', text)
        n = 0
        if rel in LAYOUTS:
            text, n = rewrite_initializers(text, LAYOUTS[rel], rel)
        for old, new in PATCHES.get(rel, []):
            if text.count(old) != 1:
                sys.exit("%s: patch does not match exactly once: %r" % (rel, old[:60]))
            text = text.replace(old, new)
        out = os.path.join(dst, rel)
        os.makedirs(os.path.dirname(out), exist_ok=True)
        with open(out, "w", encoding="utf-8", newline="\n") as fp:
            fp.write(text)
        print("%-28s typedef %d, initializers %4d, divisions by zero %d, patches %d" % (rel, k, n, z, len(PATCHES.get(rel, []))))
        total += n
    print("initializers rewritten: %d" % total)


if __name__ == "__main__":
    main()
