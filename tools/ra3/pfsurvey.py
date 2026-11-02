#!/usr/bin/env python3
"""pfsurvey.py <dir> [names...]: one line per run of the new pathfinding survey (2026-11-01; DEVLOG).

A run: an AI game on a Red Alert 3 map (tools/ra3/scenarios/pf_survey<n>.txt, -ra3skirmish <map>), with -perfReport 900,
GGC_NAVMESH_STATS=1, GGC_PATH_SLOWLOG=6000 and GGC_PATH_STUCKLOG=10; <dir>/<name>.err is its stderr. Columns: logic frames
(average, p99, worst, worst pathfinding, ms); the navmesh's answers for land / water / amphibious units (served, start and
goal in one polygon, to the nearest point, failed, partial, already at the end); [stuck] episodes (a unit with a path end
more than 20 away that did not move 15 in 10 s), those more than 100 from the path's end, their seconds, those still open at the end; grid searches of 6000 cells
or more; the attack paths (stopped at a point to attack from, as near as it goes, left to the grid).
"""
import sys, os, re, glob
d = sys.argv[1]
names = sys.argv[2:] or sorted(set(os.path.basename(f)[:-4] for f in glob.glob(d + '/*.err')))
print('%-16s %6s %6s %6s %6s %6s | %-34s | %-30s | %5s %4s %7s %5s %5s' % ('run', 'frames', 'avg', 'p99', 'max', 'pfmax',
      'land srv/same/near/fail/part/end', 'amph srv/same/near/fail/part/end', 'stuck', 'far', 'stuck_s', 'open', 'slow') + '  attack s/n/g')
for n in names:
    try:
        e = open(os.path.join(d, n + '.err'), encoding='utf-8', errors='replace').read().replace('\r', '')
    except OSError:
        continue
    m = re.search(r'summary logic_avg=([\d.]+) logic_p50=[\d.]+ logic_p99=([\d.]+) logic_p999=[\d.]+ logic_max=([\d.]+).*pathfind_max=([\d.]+)', e)
    fr = re.search(r'summary map=\S+ players=\d+ frames=(\d+)', e)
    def kind(k):
        ls = re.findall(r'\[navmesh\]   %s: served=(\d+) no_start=\d+ no_end=\d+ same_poly=(\d+) partial=(\d+) failed=(\d+) to_nearest=(\d+)(?: at_end=(\d+))?' % k, e)
        if not ls:
            return '-'
        s, sp, pa, fa, tn, ae = ls[-1]
        return '%s/%s/%s/%s/%s/%s' % (s, sp, tn, fa, pa, ae or '-')
    stuck = re.findall(r'^\[stuck\] f(\d+) (\d+)', e, re.M)
    far = len([1 for x in re.findall(r'^\[stuck\] .* dist (\d+) asked', e, re.M) if int(x) > 100])
    uns = re.findall(r'^\[unstuck\] f\d+ (\d+) \S+ after ([\d.]+) s', e, re.M)
    sec = sum(float(x[1]) for x in uns)
    openn = len(stuck) - len(uns)
    at = re.findall(r'attack: stop=(\d+) nearest=(\d+) grid=(\d+)', e)
    att = '/'.join(at[-1]) if at else '-'
    slow = len(re.findall(r'^\[pathslow\]|^\[slowpath\]|^\[path slow\]', e, re.M))
    print('%-16s %6s %6s %6s %6s %6s | %-34s | %-30s | %5d %4d %7.0f %5d %5d' % (n, fr.group(1) if fr else '?',
          *(m.groups() if m else ('?',) * 4), kind('land') + ' w ' + kind('water'), kind('amphibious'), len(stuck), far, sec, openn, slow) + '  ' + att)
