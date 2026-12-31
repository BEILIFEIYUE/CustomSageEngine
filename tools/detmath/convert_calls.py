#!/usr/bin/env python3
"""CustomSageEngine (M1, the four-line plan): route the game logic's transcendental calls through DetMath.

    convert_calls.py [--dry] <file or directory> ...

Each call sin(...), atan2f(...), std::pow(...) ... (the functions in DetMath.h; not in comments or strings, not a member
call x.log(...), not a qualified name other than std::) becomes DETMATH_sin(...), DETMATH_atan2f(...),
DETMATH_std_pow(...); a file that changed gets #include "WWMath/DetMath.h" after its last #include. The macros keep
the precision the plain call had (WWMath/DetMath.h), so with the C runtime mode the results are unchanged.
Prints each file and how many calls changed.
"""

import os
import re
import sys

FUNCS = ["sinf", "cosf", "tanf", "asinf", "acosf", "atanf", "atan2f", "expf", "logf", "log10f", "powf",
         "sin", "cos", "tan", "asin", "acos", "atan", "atan2", "exp", "log", "pow"]
STD_OK = {"sin", "cos", "tan", "asin", "acos", "atan", "atan2", "exp", "log", "pow"}
EXTS = (".cpp", ".h", ".inl")
INCLUDE = '#include "WWMath/DetMath.h"'


def code_spans(text):
    """(start, end) of the parts that are code: not comments, strings or character literals"""
    spans, i, start, n = [], 0, 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] in "/*":
            spans.append((start, i))
            if text[i + 1] == "/":
                j = text.find("\n", i)
                i = n if j < 0 else j
            else:
                j = text.find("*/", i + 2)
                i = n if j < 0 else j + 2
            start = i
            continue
        if c in "\"'":
            # a raw string R"(...)" is not expected in this code
            spans.append((start, i))
            q = c
            i += 1
            while i < n and text[i] != q:
                i += 2 if text[i] == "\\" else 1
            i += 1
            start = i
            continue
        i += 1
    spans.append((start, n))
    return spans


CALL = re.compile(r"(?<![A-Za-z0-9_.>:#])(std::)?(%s)\s*\(" % "|".join(FUNCS))


def convert(text):
    out, last, n = [], 0, 0
    for a, b in code_spans(text):
        seg = text[a:b]
        pos = 0
        pieces = []
        for m in CALL.finditer(seg):
            std, name = m.group(1), m.group(2)
            # a preprocessor line defining the name (#define sin ...) or a declaration is left alone
            line_start = seg.rfind("\n", 0, m.start()) + 1
            line = seg[line_start:m.start()]
            if line.lstrip().startswith("#"):
                continue
            if re.search(r"\b(float|double|Real|int|void|static|inline|extern)\s*$", line):
                continue            # a declaration: float sin(float) ...
            if std and name not in STD_OK:
                continue
            pieces.append(seg[pos:m.start()])
            pieces.append("DETMATH_%s%s(" % ("std_" if std else "", name))
            pos = m.end()
            n += 1
        pieces.append(seg[pos:])
        out.append(text[last:a])
        out.append("".join(pieces))
        last = b
    out.append(text[last:])
    return "".join(out), n


def add_include(text, path):
    if INCLUDE in text or path.replace("\\", "/").endswith("WWMath/DetMath.h"):
        return text
    nl = "\r\n" if "\r\n" in text else "\n"
    lines = text.split(nl)
    last = -1
    depth = 0
    # a header guarded by #ifndef has its includes one level down; with #pragma once (or a .cpp) at the top level
    guard = 1 if path.endswith((".h", ".inl")) and "#pragma once" not in text else 0
    for k, l in enumerate(lines):
        t = l.lstrip()
        if t.startswith(("#if", "#ifdef", "#ifndef")):
            depth += 1
        elif t.startswith("#endif"):
            depth -= 1
        elif t.startswith("#include") and depth <= guard:
            last = k            # the last include outside a conditional block (a header: inside its guard)
    if last < 0:
        # no include: after the first #pragma once / include guard, else at the top
        for k, l in enumerate(lines):
            if l.strip() == "#pragma once" or l.lstrip().startswith("#define"):
                last = k
                break
    lines.insert(last + 1, INCLUDE + "\t// CustomSageEngine (M1): the logic's transcendental functions")
    return nl.join(lines)


def files(args):
    for a in args:
        if os.path.isdir(a):
            for root, _, names in os.walk(a):
                for nm in sorted(names):
                    if nm.endswith(EXTS):
                        yield os.path.join(root, nm)
        else:
            yield a


def main():
    dry = "--dry" in sys.argv
    total = 0
    for p in files([a for a in sys.argv[1:] if a != "--dry"]):
        if p.replace("\\", "/").endswith(("WWMath/DetMath.h", "WWMath/DetMath.cpp", "WWMath/WWMathTest.cpp")):
            continue
        raw = open(p, "rb").read()
        text = raw.decode("latin-1")
        new, n = convert(text)
        if n == 0:
            continue
        new = add_include(new, p)
        total += n
        print("%4d  %s" % (n, p))
        if not dry:
            open(p, "wb").write(new.encode("latin-1"))
    print("calls converted: %d" % total)


if __name__ == "__main__":
    main()
