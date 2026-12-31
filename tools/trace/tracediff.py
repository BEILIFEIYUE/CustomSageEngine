#!/usr/bin/env python3
"""tracediff.py <trace A> <trace B> [--context N] [--obj ID] [--layer ai|path|loco|phys]

CustomSageEngine (T1, claude/单位底层四线施工计划.md): lines two unit traces up (CSE_TRACE_OBJ / CSE_TRACE_FILE, see
GeneralsMD/Code/GameEngine/Include/Common/UnitTrace.h) and reports the first place they differ: the frame, the object,
the layer (ai -> path -> loco -> phys: the first layer that differs given the same input is where it comes from) and the
fields that differ, the reals decoded. The traces are compared in the order the game wrote them; a line only in one run
(an object that exists, moves or asks for a path in one run only) is a difference too.

  --obj ID       only this object's lines
  --layer NAME   only this layer
  --context N    lines of each run before the difference (default 6)
  --all          list the first difference of every object (not only the first overall)
"""
import argparse
import struct
import sys

AI_STATES = ("IDLE MOVE_TO FOLLOW_WAYPOINT_PATH_AS_TEAM FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS "
             "FOLLOW_WAYPOINT_PATH_AS_TEAM_EXACT FOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS_EXACT FOLLOW_PATH "
             "FOLLOW_EXITPRODUCTION_PATH WAIT ATTACK_POSITION ATTACK_OBJECT FORCE_ATTACK_OBJECT ATTACK_AND_FOLLOW_OBJECT DEAD "
             "DOCK ENTER GUARD HUNT WANDER PANIC ATTACK_SQUAD GUARD_TUNNEL_NETWORK GET_REPAIRED MOVE_OUT_OF_THE_WAY "
             "MOVE_AND_TIGHTEN MOVE_AND_EVACUATE MOVE_AND_EVACUATE_AND_EXIT MOVE_AND_DELETE ATTACK_AREA HACK_INTERNET "
             "ATTACK_MOVE_TO ATTACKFOLLOW_WAYPOINT_PATH_AS_INDIVIDUALS ATTACKFOLLOW_WAYPOINT_PATH_AS_TEAM FACE_OBJECT "
             "FACE_POSITION RAPPEL_INTO COMBATDROP EXIT PICK_UP_CRATE MOVE_AWAY_FROM_REPULSORS WANDER_IN_PLACE BUSY "
             "EXIT_INSTANTLY GUARD_RETALIATE").split()


def real(h):
    try:
        return struct.unpack("<f", struct.pack("<I", int(h, 16)))[0]
    except ValueError:
        return h


def decode(field, value):
    """a field's value for people: reals from their bits, the AI state's name"""
    if field == "st":
        n = int(value)
        return "%s(%s)" % (value, AI_STATES[n] if n < len(AI_STATES) else "?")
    parts = value.split(",")
    if all(len(p) == 8 and all(c in "0123456789ABCDEF" for c in p) for p in parts):
        return ",".join("%.6g" % real(p) for p in parts)
    return value


def parse(path, obj=None, layer=None):
    out = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for ln in f:
            if not ln.startswith("T "):
                continue
            p = ln.split()
            if len(p) < 4:
                continue
            frame, oid, lay = int(p[1]), int(p[2]), p[3]
            if obj is not None and oid != obj:
                continue
            if layer is not None and lay != layer:
                continue
            fields = dict(kv.split("=", 1) for kv in p[4:] if "=" in kv)
            out.append((frame, oid, lay, fields, ln.rstrip("\n")))
    return out


def show(rec):
    frame, oid, lay, fields, _ = rec
    return "frame %d obj %d %s: %s" % (frame, oid, lay, " ".join("%s=%s" % (k, decode(k, v)) for k, v in fields.items()))


def first_difference(a, b):
    n = min(len(a), len(b))
    for i in range(n):
        if a[i][4] != b[i][4]:
            return i
    return None if len(a) == len(b) else n


def report(a, b, i, ctx):
    print("first difference at line %d of the compared lines" % (i + 1))
    for name, t in (("A", a), ("B", b)):
        print("-- %s, before:" % name)
        for r in t[max(0, i - ctx):i]:
            print("   " + show(r))
    ra = a[i] if i < len(a) else None
    rb = b[i] if i < len(b) else None
    print("-- A: " + (show(ra) if ra else "(ends)"))
    print("-- B: " + (show(rb) if rb else "(ends)"))
    if ra and rb and ra[:3] == rb[:3]:
        diff = [k for k in sorted(set(ra[3]) | set(rb[3])) if ra[3].get(k) != rb[3].get(k)]
        print("-- fields that differ: " + ", ".join("%s: %s -> %s" % (k, decode(k, ra[3].get(k, "-")), decode(k, rb[3].get(k, "-")))
                                                    for k in diff))
    elif ra and rb:
        print("-- not the same object / layer / frame here: one run did something the other did not")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("a")
    ap.add_argument("b")
    ap.add_argument("--context", type=int, default=6)
    ap.add_argument("--obj", type=int)
    ap.add_argument("--layer")
    ap.add_argument("--all", action="store_true")
    args = ap.parse_args()
    a = parse(args.a, args.obj, args.layer)
    b = parse(args.b, args.obj, args.layer)
    print("A: %d lines, B: %d lines" % (len(a), len(b)))
    if args.all:
        objs = sorted({r[1] for r in a} | {r[1] for r in b})
        firsts = []
        for o in objs:
            ao = [r for r in a if r[1] == o]
            bo = [r for r in b if r[1] == o]
            i = first_difference(ao, bo)
            if i is not None:
                r = ao[i] if i < len(ao) else bo[i]
                firsts.append((r[0], o, r[2]))
        for frame, o, lay in sorted(firsts):
            print("obj %d: first differs at frame %d (%s)" % (o, frame, lay))
        if not firsts:
            print("SAME")
        return 0 if not firsts else 1
    i = first_difference(a, b)
    if i is None:
        print("SAME")
        return 0
    report(a, b, i, args.context)
    return 1


if __name__ == "__main__":
    sys.exit(main())
