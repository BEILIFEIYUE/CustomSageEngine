"""mover_hammer.py <game stderr> <hammer_three_segments_30_steps.tsv>: the engine's steps of the round-15 hammer sample
(tools/ra3/mover_hammer.txt with GGC_RA3_MOVER_LOG=1: "[mover] f<frame> <id> <name> step pos x y ... head h speed v
flags f seg s frac t ...") against the sample's 30 rows: positions relative to the first step's start (the test path's
first point), the facing, the speed, the braking bit, the segment and its fraction. Prints each step and the largest
differences; exit code 1 when a position is off by more than 1e-3 or a segment differs."""
import math, re, sys

def main():
    log, tsv = sys.argv[1], sys.argv[2]
    start = None
    steps = []
    for line in open(log, encoding='utf-8', errors='replace'):
        m = re.search(r'\[mover\] f\d+ \d+ \S+: the test path \(\d+ points from ([-0-9.]+) ([-0-9.]+)', line)
        if m:
            start = (float(m.group(1)), float(m.group(2)))
            continue
        m = re.search(r'\[mover\] f(\d+) \d+ \S+ step pos (\S+) (\S+) z \S+ head (\S+) speed (\S+) flags (\w+) seg (-?\d+) frac (\S+)', line)
        if m and start is not None:
            steps.append(dict(frame=int(m.group(1)), x=float(m.group(2)) - start[0], y=float(m.group(3)) - start[1],
                              head=math.degrees(float(m.group(4))), speed=float(m.group(5)), flags=int(m.group(6), 16),
                              seg=int(m.group(7)), frac=float(m.group(8))))
    rows = []
    for i, line in enumerate(open(tsv, encoding='utf-8')):
        if i == 0:
            continue
        c = line.rstrip('\n').split('\t')
        p = [float(v) for v in c[1].strip('[]').split(',')]
        rows.append(dict(x=p[0], y=p[1], head=float(c[2]), speed=float(c[3]), brake=c[4] == 'True', seg=int(c[6]), frac=float(c[7])))
    if start is None or not steps:
        print('no test path / no steps in the log'); return 1
    worst = dict(pos=0.0, head=0.0, frac=0.0)
    bad = 0
    for k, (s, r) in enumerate(zip(steps, rows)):
        dp = max(abs(s['x'] - r['x']), abs(s['y'] - r['y']))
        dh = abs(((s['head'] - r['head']) + 180) % 360 - 180)
        df = abs(s['frac'] - r['frac'])
        worst['pos'] = max(worst['pos'], dp); worst['head'] = max(worst['head'], dh); worst['frac'] = max(worst['frac'], df)
        brake = bool(s['flags'] & 1)
        off = dp > 1e-3 or s['seg'] != r['seg']
        bad += off
        print('step %2d f%d %s pos %+.6f %+.6f (want %+.6f %+.6f, d %.2g) head %.4f (want %.4f) speed %g (want %g) brake %d (want %d) seg %d/%d frac %.7f (want %.7f)'
              % (k + 1, s['frame'], 'OFF' if off else 'ok ', s['x'], s['y'], r['x'], r['y'], dp, s['head'], r['head'], s['speed'], r['speed'],
                 brake, r['brake'], s['seg'], r['seg'], s['frac'], r['frac']))
    print('steps %d (sample %d); largest differences: position %.3g, facing %.3g degrees, fraction %.3g; %d off'
          % (len(steps), len(rows), worst['pos'], worst['head'], worst['frac'], bad))
    return 1 if bad else 0

sys.exit(main())
