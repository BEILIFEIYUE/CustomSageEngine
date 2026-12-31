#!/usr/bin/env python3
"""pushan.py -- CustomSageEngine: what the pushing samples did (IDA round 17, 17.1.5; scenarios push_s1 / push_s2 / push_s3).

Reads a scenario's stderr ("[ra3scenario] t=<frame> <name> (...) at x y z facing f ..." lines from "report") and prints,
per unit: where it started and ended, its path length, the frame it last moved, the farthest it strayed sideways; per
pair: the closest the two came (centre to centre); for a set of units at the end: how far they spread round their
centre. Frames are the scenario's (its timebase).

    python pushan.py <scenario.err> [--units a b ...] [--spread a b ...] [--track name] [--every N]

--units: only these (default: all reported); --spread: the spread at the end of these (S3: "a#1 ... a#9", "b1 ... b9");
--track: every --every-th report of one unit (x, y, facing, speed).
"""
import argparse, math, re, sys

RX = re.compile(r'\[ra3scenario\] t=(\d+) (\S+) \(\S+ "[^"]*"\) at ([-\d.]+) ([-\d.]+) ([-\d.]+) facing (-?\d+)')

def load(path):
    tracks = {}
    for line in open(path, errors='replace'):
        m = RX.search(line)
        if m:
            t, name = int(m.group(1)), m.group(2)
            tracks.setdefault(name, []).append((t, float(m.group(3)), float(m.group(4)), int(m.group(6))))
    return tracks

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('err')
    ap.add_argument('--units', nargs='*')
    ap.add_argument('--spread', nargs='*')
    ap.add_argument('--track')
    ap.add_argument('--every', type=int, default=1)
    a = ap.parse_args()
    tr = load(a.err)
    names = a.units or sorted(tr)
    print('%-8s %16s %16s %8s %8s %8s' % ('unit', 'start', 'end', 'path', 'stopped', 'side'))
    for n in names:
        p = tr.get(n)
        if not p:
            print('%-8s (no reports)' % n)
            continue
        path = sum(math.hypot(p[i][1] - p[i - 1][1], p[i][2] - p[i - 1][2]) for i in range(1, len(p)))
        last = p[0][0]
        for i in range(1, len(p)):
            if math.hypot(p[i][1] - p[i - 1][1], p[i][2] - p[i - 1][2]) > 0.5:
                last = p[i][0]
        # sideways: the farthest from the line start -> end
        (x0, y0), (x1, y1) = (p[0][1], p[0][2]), (p[-1][1], p[-1][2])
        L = math.hypot(x1 - x0, y1 - y0) or 1.0
        side = max(abs((x1 - x0) * (q[2] - y0) - (y1 - y0) * (q[1] - x0)) / L for q in p)
        print('%-8s %7.0f,%-8.0f %7.0f,%-8.0f %8.0f %8d %8.0f' % (n, x0, y0, x1, y1, path, last, side))
    # pairs: the closest approach (same frames only)
    print('\nclosest approach (centre to centre):')
    for i, n in enumerate(names):
        for m in names[i + 1:]:
            pa, pb = dict((q[0], q) for q in tr.get(n, [])), dict((q[0], q) for q in tr.get(m, []))
            common = sorted(set(pa) & set(pb))
            if not common:
                continue
            d, t = min((math.hypot(pa[t][1] - pb[t][1], pa[t][2] - pb[t][2]), t) for t in common)
            print('  %-8s %-8s %6.1f at t=%d' % (n, m, d, t))
    if a.spread:
        ends = [tr[n][-1] for n in a.spread if n in tr]
        if ends:
            cx = sum(q[1] for q in ends) / len(ends)
            cy = sum(q[2] for q in ends) / len(ends)
            ds = [math.hypot(q[1] - cx, q[2] - cy) for q in ends]
            print('\nspread at the end of %d: centre %.0f,%.0f; mean %.1f, max %.1f from it' % (len(ends), cx, cy,
                  sum(ds) / len(ds), max(ds)))
    if a.track and a.track in tr:
        p = tr[a.track]
        print('\n%s:' % a.track)
        for i in range(0, len(p), a.every):
            sp = 0.0
            if i:
                sp = math.hypot(p[i][1] - p[i - 1][1], p[i][2] - p[i - 1][2]) / max(1, p[i][0] - p[i - 1][0])
            print('  t=%5d %8.1f %8.1f facing %4d  %.2f/frame' % (p[i][0], p[i][1], p[i][2], p[i][3], sp))

if __name__ == '__main__':
    main()
