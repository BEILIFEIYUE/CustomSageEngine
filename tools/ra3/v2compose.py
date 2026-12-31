#!/usr/bin/env python3
"""V2 of the comparison with the original (claude/红警3原版对照方案.md): the original's video and ours side by side.

  python v2compose.py --frames <dir of o%05u.jpg> --video <original's live video> --timeline <test2_timeline.md>
                      --out <dir> [--a 0.0661985] [--b 2.79] [--pad 2] [--budget 150] [--only <name>]

Our pictures: one a logic frame (CSE_RA3_ORIG_SHOTS=1: o<frame>.jpg), from playing the original's replay in our engine
with its camera (tools/ra3/scenarios/orig_test2.txt). The original's live video (recorded while playing; its camera
is the replay's): its time of a replay frame f is a * f + b (tools/ra3/ref/test2_timeline.md, section 2).
Out: side_by_side.mp4 (the whole game: the original left, ours right, 640x360 each, 15 frames a second; made in
pieces of 1500 frames, then joined) and one file a unit's stretch (section 6's "frames X-Y" lines, a little before and
after), named <nn>_<unit>_<frame>.mp4; index.txt lists them. --budget: stop after that many seconds (the device's
shell gives a call 3 minutes); run it again to go on. Needs ffmpeg. The pictures and videos come from EA's game: they
stay in build/ and are not committed.
"""
import argparse
import os
import re
import subprocess
import sys
import time

CHUNK = 1500


def run(cmd):
    r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    if r.returncode != 0:
        sys.stderr.write(r.stderr[-2000:])
        raise SystemExit('ffmpeg failed: ' + ' '.join(cmd[:8]))


def segments(timeline):
    """(unit, first frame, last frame) from section 6: '### <unit> (...)' then '- **P a-b** (L ..., frames x-y)'"""
    out = []
    unit = None
    for line in open(timeline, encoding='utf-8'):
        m = re.match(r'^### (.+?) \(', line)
        if m:
            unit = re.sub(r'[^A-Za-z0-9]+', '_', m.group(1).split('(')[0]).strip('_')
            continue
        m = re.search(r'frames (\d+)[–-](\d+)\)', line)
        if unit and line.startswith('- **P') and m:
            out.append((unit, int(m.group(1)), int(m.group(2))))
    return out


def piece(args, first, count, out):
    """frames first .. first + count - 1 of both, side by side"""
    speed = args.a * 15.0
    start = args.a * first + args.b
    run(['ffmpeg', '-loglevel', 'error', '-y',
         '-framerate', '15', '-start_number', str(first), '-i', os.path.join(args.frames, 'o%05d.jpg'),
         '-ss', '%.3f' % start, '-i', args.video,
         '-filter_complex',
         '[1:v]setpts=(PTS-STARTPTS)/%.6f,fps=15,scale=640:360,setsar=1[l];'
         '[0:v]setpts=PTS-STARTPTS,scale=640:360,setsar=1[r];'
         '[l][r]hstack=inputs=2[v]' % speed,
         '-map', '[v]', '-frames:v', str(count), '-c:v', 'libx264', '-preset', 'veryfast',
         '-crf', '22', '-pix_fmt', 'yuv420p', out])


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--frames', required=True)
    ap.add_argument('--video', required=True)
    ap.add_argument('--timeline', required=True)
    ap.add_argument('--out', required=True)
    ap.add_argument('--a', type=float, default=0.0661985)
    ap.add_argument('--b', type=float, default=2.79)
    ap.add_argument('--pad', type=float, default=2.0, help='seconds before and after each stretch')
    ap.add_argument('--budget', type=float, default=150.0)
    ap.add_argument('--only', help='only the stretches of units whose name has this')
    args = ap.parse_args()
    t0 = time.time()
    os.makedirs(args.out, exist_ok=True)
    have = set(int(f[1:6]) for f in os.listdir(args.frames) if re.match(r'^o\d{5}\.jpg$', f))
    if not have:
        raise SystemExit('no pictures in ' + args.frames)
    last = max(have)
    # the stretches first (each by itself: short)
    index = []
    for n, (unit, f0, f1) in enumerate(segments(args.timeline), 1):
        if args.only and args.only.lower() not in unit.lower():
            continue
        a = max(0, int(f0 - args.pad * 15))
        b = min(last, int(f1 + args.pad * 15))
        if b <= a or any(f not in have for f in range(a, b + 1)):
            continue
        name = '%02d_%s_%d.mp4' % (n, unit, f0)
        path = os.path.join(args.out, name)
        if not os.path.exists(path):
            if time.time() - t0 > args.budget:
                print('(out of time: run again)')
                return
            piece(args, a, b - a + 1, path)
        index.append('%s  frames %d-%d  (game %.1f-%.1f s, original video %.1f-%.1f s)' %
                     (name, f0, f1, f0 / 15.0, f1 / 15.0, args.a * f0 + args.b, args.a * f1 + args.b))
    open(os.path.join(args.out, 'index.txt'), 'w', encoding='utf-8').write('\n'.join(index) + '\n')
    # then the whole game, in pieces
    pieces = []
    first = min(have)
    while first <= last:
        count = min(CHUNK, last - first + 1)
        if any(f not in have for f in range(first, first + count)):
            break
        path = os.path.join(args.out, 'piece_%05d.mp4' % first)
        if not os.path.exists(path):
            if time.time() - t0 > args.budget:
                print('%d stretches; (out of time: run again)' % len(index))
                return
            piece(args, first, count, path)
        pieces.append(path)
        first += count
    side = os.path.join(args.out, 'side_by_side.mp4')
    lst = os.path.join(args.out, 'pieces.txt')
    open(lst, 'w').write(''.join("file '%s'\n" % os.path.basename(p) for p in pieces))
    run(['ffmpeg', '-loglevel', 'error', '-y', '-f', 'concat', '-safe', '0', '-i', lst, '-c', 'copy', side])
    print('%s (%d pieces); %d stretches (index.txt)' % (side, len(pieces), len(index)))


if __name__ == '__main__':
    main()
