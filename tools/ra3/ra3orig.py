#!/usr/bin/env python3
"""Turns one player's commands in an original Red Alert 3 replay (.RA3Replay 1.12) into an orders file our engine plays
(V1 of claude/红警3原版对照方案.md: the original's replay in our engine; the scenario line "original: <file>",
GeneralsMD/Code/GameEngine/Source/Common/RA3OriginalReplay.cpp).

  python ra3orig.py <file.RA3Replay> --ids <ids.txt> [--mapids <mapids.md>] [--player <name>] [-o <orders.txt>]

--ids: what the original's object ids are (found from the videos: tools/ra3/ref/test2_ids.txt): lines
  "<id> start|made <GameObject> [<n>]" -- the player's starting object of that kind, or the n-th of that kind made for
  him (in the order they came to be: produced, put down, given by a refinery, out of a sold building).
--mapids: the map's objects (tools/ra3/ref/feasel1_mapids.md: lines "<id> <GameObject> <x> <y>"): the nearest of that
  kind to that place.
Ids not in either (the computer's units) are written as they are; the engine leaves them out.

The orders file: "id" lines (as above, the map's as "<id> map <GameObject> <x> <y>"), then one line an order:
  <frame> select [<id> ...]          (a new selection; none: nothing selected)
  <frame> addselect <id> ...         (added to the selection)
  <frame> selectall                  (all his units)
  <frame> unselect <id> ...                (taken out of the selection)
  <frame> ordermode <n>              (the order mode, command 2F, the original's message 559: 0 normal, 1 queue, 2 planning;
                                      the logic keeps the orders, GameLogic/RA3OrderChain.h)
  with --stand-in (before S3-1, the replay keeps them instead):
  <frame> waypoint <x> <y> <z>       (a move queued after the others: order mode 1, "queue")
  <frame> plan <order ...>           (an order given in order mode 2, "planning": kept, with the selection of then)
  <frame> release                    (planning mode left: the planned orders start, in their order)
  <frame> repair <id>                (a building's repair switched on or off)
  <frame> stance <n>                 (test9: the selection's stance, command 2E: GUARD 0, AGGRESSIVE 1, HOLD_POSITION 2,
                                      HOLD_FIRE 3)
  <frame> protocol <PlayerTech>      (a protocol bought)
  <frame> move <x> <y> <z> [facing <radians> [template <k>] [reverse]]
  <frame> attack|forceattack|enter|dock|sell <id>
  <frame> forceground <x> <y> <z>
  <frame> evacuate <id>              <frame> stop
  <frame> rally <id> <x> <y> <z>
  <frame> produce|cancelproduce|construct|cancelconstruct|research|cancelresearch <id> <name> [<count>]
  <frame> rightclick <id> <name>     (T23-14: a right click on the factory's button, command 06: the unit being made on hold;
                                      one on hold taken off the queue; a "produce" of one on hold resumes it, none more queued.
                                      --cancel-old: a cancelproduce, as before)
  <frame> place <id> <building> <x> <y> <z> <angle>
  <frame> power <id> <SpecialPower> [at <x> <y> <z>] [target <id>] [angle <radians>]
                                     (E121 11-30, BTN-5 / R43A-16: A99E50, E1) <id>: every unit of the command, "979,981,980"
                                     (its count after the options 0; one: as before); (BTN-2 / T24-9) command 32 (message
                                     562, the Surveillance Sweep): "at" once for each of its points
  <frame> attackmove <id>            (E121 11-30, R43C-18: command 39, message 569) an attack move at an object
  <frame> forceattackmove <x> <y> <z> | <id>   (R43C-18: 38 / 3A, messages 568 / 570) a forced attack move, at a place or an
                                     object (our engine: a plain attack move till the engine's half, CSE_RA3_FORCE_ATTACKMOVE_OLD)
  <frame> reversemove <x> <y> <z>    (R43C-18: 36, message 566) a reverse move
  <frame> end
  <frame> camera <x> <y> <z> <qx> <qy> <qz> <qw>   (the player's camera: where it is, its turn)
The frames are the original's logic frames (15 a second) from the start of the game.
(E113 11-30, SD-1 of claude_docs/seed_1130.md) "seed <SD>" after the "map" line: the header's seed (SD=, as it is); the
original plays its replays seeded with it (61C4C0 -> InitRandom(SD)), our scenario's game too under rules 4
(RA3Game::startSkirmish; CSE_RA3_ORIG_SEED_OLD=1: 1234 as before). No SD= in the header: no line.
(E131 12-01, SD-2 of claude_docs/seed_1130.md 4.2) "slot <i> human|computer|commentator color <c> template <t> start <s>
team <k>" lines after it: the header's slots as they are (-1 random / none; the original's template 3, the observers', a
commentator); the scenario's game under rules 4 is set up by them (RA3Game::startSkirmish; CSE_RA3_START_DRAWS_OLD=1: not
read), so that its start draws are the original's.
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import ra3replay  # noqa: E402


def arg(c, i, kind=None):
    """the i-th argument group's values"""
    a = c['args']
    if i >= len(a):
        return None
    if kind and a[i][0] != kind:
        return None
    return a[i][1]


def pos(p):
    return '%.2f %.2f %.2f' % p


def units(c, grp, cnt, at=1):
    """(E121 11-30, BTN-5 / R43A-16; A99E50, E1: a power command ends with its options (0), the count and every unit that uses
    it) the ids of the object group grp, as many as the int group cnt says at index `at`: "<id>,<id>,..." (one: as before)"""
    ids = arg(c, grp, 'obj') or []
    n = arg(c, cnt, 'int') or []
    k = n[at] if len(n) > at and n[at] > 0 else 1
    got = [i for i in ids[:k] if i] or ids[:1]
    return ','.join(str(i) for i in got)


def first(c, kind):
    """(E121 11-30) the first value of the first argument group of that kind, or None"""
    for ga in c['args']:
        if ga[0] == kind:
            v = ga[1] if isinstance(ga[1], list) else [ga[1]]
            return v[0] if v else None
    return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('replay')
    ap.add_argument('--ids', required=True)
    ap.add_argument('--mapids')
    ap.add_argument('--player', help='the player whose commands are taken (default: the first human)')
    ap.add_argument('-o', '--out')
    ap.add_argument('--stand-in', action='store_true',
                    help='(before S3-1) queue and planning kept by the replay: waypoint / plan / release lines')
    ap.add_argument('--cancel-old', action='store_true',
                    help='(before T23-14) every 06 a cancelproduce (the original: on hold first, then off the queue)')
    a = ap.parse_args()
    names = ra3replay.load_names()
    h, cmds, cams, _ = ra3replay.read(a.replay, names)

    def name(v):
        return names.get(v, '0x%08x' % v)

    humans = [s for s in h['settings']['slots'] if s.get('kind') == 'human']
    who = a.player or (humans[0]['name'] if humans else None)
    # the player's index in the commands: his slot (player byte / 8 - 2 is the slot)
    slot = next((s['slot'] for s in h['settings']['slots'] if s.get('name') == who), 0)

    out = ['# the orders of "%s" (slot %d) in %s (%s, %s), %d frames' %
           (who, slot, os.path.basename(a.replay), h['map_name'], h['settings'].get('map', ''), h.get('last_frame') or 0),
           '# made by tools/ra3/ra3orig.py; the frames: the original\'s logic frames (15 a second)']
    out.append('map %s' % h['settings'].get('map', '').split('/')[-1])
    # (E113 11-30, SD-1 of claude_docs/seed_1130.md) the header's seed (SD=: written by the original with "%d", read back
    # with atoi): the original plays the replay seeded with it; the scenario under rules 4 too (RA3OriginalReplay.cpp)
    sd = re.match(r'\s*([-+]?\d+)', h['settings'].get('SD', ''))
    if sd:
        out.append('seed %d' % int(sd.group(1)))
    # (E131 12-01, SD-2 of claude_docs/seed_1130.md 4.2) the header's slots (S=) as they are: "slot <i> human|computer|commentator
    # color <c> template <t> start <s> team <k>" (-1: random / none). The original's template 3 is the observers' (t22d-2 / t23's
    # "post Commentator", which took the observer's start in 613160, t44s E3): a commentator. The scenario sets its slots up by
    # them under rules 4 (RA3Game::startSkirmish, CSE_RA3_START_DRAWS_OLD), so that its start draws are the original's
    for s in h['settings']['slots']:
        f = s.get('fields', [])
        if s.get('kind') == 'human' and len(f) >= 7:
            color, tmpl, start, team = f[3], f[4], f[5], f[6]
        elif s.get('kind') == 'computer' and len(f) >= 4:
            color, tmpl, start, team = f[0], f[1], f[2], f[3]
        else:
            continue
        try:
            color, tmpl, start, team = int(color), int(tmpl), int(start), int(team)
        except ValueError:
            continue
        kind = 'commentator' if s['kind'] == 'human' and tmpl == 3 else s['kind']
        out.append('slot %d %s color %d template %d start %d team %d' % (s['slot'], kind, color, tmpl, start, team))
    # (2026-10-30, test5) "refused <frame> <why>": an order the original did not carry out (seen in its video), which
    # ours would: written as a comment, so that the run follows the original
    refused = {}
    for line in open(a.ids, encoding='utf-8'):
        line = line.split('#')[0].strip()
        if line.startswith('refused '):
            parts = line.split(None, 2)
            refused[int(parts[1])] = parts[2] if len(parts) > 2 else ''
        elif line:
            out.append('id ' + line)
    if a.mapids:
        for line in open(a.mapids, encoding='utf-8'):
            m = re.match(r'^(\d+) ([A-Za-z_0-9]+) (-?[\d.]+) (-?[\d.]+)\s*$', line)
            if m:
                out.append('id %s map %s %s %s' % m.groups())

    skipped = {}
    # (test8, IDA round 11 11.4) command 2F is the order mode (the engine's message 559), [new mode, old mode]: 0 normal
    # (an order replaces the queue), 1 queue (orders go after the others: our waypoints), 2 planning (orders are kept;
    # leaving the mode starts them all in one go)
    mode = 0
    standIn = a.stand_in
    for c in cmds:
        if c['player'] != slot or not c['ok']:
            continue
        f, k, low = c['frame'], c['cmd'], c['pbyte'] & 7
        o = None
        if k == 0x21 or k == 0x47:
            continue
        if k == 0xF5:
            ids = arg(c, 1, 'obj') or []
            o = 'select ' + ' '.join(str(i) for i in ids if i)
        elif k == 0xF8:
            o = 'select'
        elif k == 0xF6:
            # (test8) added to the selection: every object list of the command
            ids = []
            for ga in c['args']:
                if ga[0] == 'obj':
                    ids += [i for i in (ga[1] if isinstance(ga[1], list) else [ga[1]]) if i]
            o = 'addselect ' + ' '.join(str(i) for i in ids)
        elif k == 0x2A:
            o = 'selectall'
        elif k == 0x28:
            o = 'repair %d' % arg(c, 0)[0]
        elif k == 0x2F:
            v = arg(c, 0) or [0, 0]
            if not standIn:
                out.append('%d ordermode %d' % (f, v[0]))
            elif mode == 2 and v[0] != 2:
                out.append('%d release' % f)
            mode = v[0]
            continue
        elif k == 0x4E:
            o = 'protocol %s' % name(arg(c, 0)[0])
        elif k == 0x2E:
            # (test9) the stance for the selection: [stance, -1]; GUARD 0, AGGRESSIVE 1, HOLD_POSITION 2, HOLD_FIRE 3
            # (Stance.xsd's order)
            o = 'stance %d' % (arg(c, 0) or [0])[0]
        elif k == 0xF9:
            # (2026-10-31, test8) every object list of the command: f8488 took the Apocalypses and the 20 Conscripts
            # out of the select-all of f8474 (the first id only kept them, and the Conscripts went with the Hammers)
            ids = []
            for ga in c['args']:
                if ga[0] == 'obj':
                    ids += [i for i in (ga[1] if isinstance(ga[1], list) else [ga[1]]) if i]
            o = 'unselect ' + ' '.join(str(i) for i in ids)
        elif k == 0x14:
            o = ('waypoint ' if mode == 1 and standIn else 'move ') + pos(arg(c, 0)[0])
        elif k == 0x15:
            # (test10) attack move: A, then the ground
            o = 'attackmove ' + pos(arg(c, 0)[0])
        elif k == 0x2C:
            # (IDA round 13, 13.3) position, angle, formation template, [flagA, flagB]: flagB drives backwards all the
            # way (flagA, the attack-move branch, not known yet)
            o = 'move %s facing %.4f' % (pos(arg(c, 0)[0]), arg(c, 1)[0])
            tpl = arg(c, 2, 'int')
            if tpl:
                o += ' template %d' % tpl[0]
            flags = arg(c, 3, 'bool') or []
            if len(flags) > 1 and flags[1]:
                o += ' reverse'
        elif k == 0x0D:
            o = 'attack %d' % arg(c, 0)[0]
        elif k == 0x0E:
            o = 'forceattack %d' % arg(c, 0)[0]
        elif k == 0x0F:
            o = 'forceground ' + pos(arg(c, 0)[0])
        elif k == 0x10:
            v = arg(c, 0, 'obj') or []
            t = v[-1] if v else 0
            if not t:
                t5 = arg(c, 1, 'int5')
                t = t5[0] if t5 else 0
            o = 'enter %d' % t
        elif k == 0x48:
            o = 'dock %d' % arg(c, 0)[0]
        elif k == 0x0C:
            o = 'evacuate %d' % arg(c, 1)[0]
        elif k == 0x1A:
            o = 'stop'
        elif k == 0x0A:
            o = 'sell %d' % arg(c, 0)[0]
        elif k == 0x02:
            o = 'rally %d %s' % (arg(c, 0)[0], pos(arg(c, 1)[0]))
        elif k == 0x03 or k == 0x04:
            o = '%s %d %s' % ('research' if k == 0x03 else 'cancelresearch', arg(c, 1)[0], name(arg(c, 0)[0]))
        elif k == 0x05:
            # (test8) True: a batch of five (shift + click)
            batch = arg(c, 2, 'bool')
            o = 'produce %d %s' % (arg(c, 0)[0], name(arg(c, 1)[0])) + (' 5' if batch and batch[0] else '')
        elif k == 0x06:
            # (2026-10-30, test5) a unit taken off a factory's queue: factory, unit, (False), (6)
            # (T23-14; t23c f8180-8379, E3) the original's right click: on hold first (the money stops), a left click (05) then
            # resumes it, a second right click takes it off the queue (all it was paid back). The engine decides by the queue it has
            # (RA3OriginalReplay.cpp: rightclick)
            o = '%s %d %s' % ('cancelproduce' if a.cancel_old else 'rightclick', arg(c, 0)[0], name(arg(c, 1)[0]))
        elif k == 0x07:
            o = 'construct %d %s' % (arg(c, 0)[0], name(arg(c, 1)[0]))
        elif k == 0x08:
            o = 'cancelconstruct %d %s' % (arg(c, 0)[0], name(arg(c, 1)[1]))
        elif k == 0x09:
            o = 'place %d %s %s %.4f' % (arg(c, 0)[0], name(arg(c, 1)[0]), pos(arg(c, 2)[0]), arg(c, 3)[0])
        elif k == 0x01 and low == 0:  # (test9: a LAN game's end carries an int)
            o = 'end'
        elif k == 0x01:
            # power, target, (0, 1), unit, target's position
            o = 'power %s %s target %d' % (units(c, 3, 2), name(arg(c, 0)[0]), arg(c, 1)[0])
        elif k == 0x00:
            # power, position, angle, target 0, (0, 1), unit
            o = 'power %s %s at %s angle %.4f' % (units(c, 5, 4), name(arg(c, 0)[0]), pos(arg(c, 1)[0]), arg(c, 2)[0])
        elif k == 0xFF:
            # power, position, target 0, (0, 1), unit or building
            o = 'power %s %s at %s' % (units(c, 4, 3), name(arg(c, 0)[0]), pos(arg(c, 1)[0]))
        elif k == 0xFE:
            # (power, 0, 1), (unit, 0)
            o = 'power %s %s' % (units(c, 1, 0, 2), name(arg(c, 0)[0]))
        elif k == 0x32:
            # (E121 11-30, BTN-2 / T24-9; t24 f6696, E3) the Surveillance Sweep, message 562: power, source 0, the count, every point,
            # [1], [1] (the unit list: the player's power, object 1)
            pts = arg(c, 3, 'pos') or []
            o = 'power %s %s' % (units(c, 5, 4, 0), name(arg(c, 0)[0])) + ''.join(' at ' + pos(p) for p in pts)
        elif k == 0x36 or k == 0x38:
            # (E121 11-30, R43C-18; msg37 4F23E0 E1, the message = 0x200 + the byte, t38s E3; none in our original replays) 36 a
            # reverse move (566), 38 a forced attack move at a place (568)
            p = first(c, 'pos')
            o = ('reversemove ' if k == 0x36 else 'forceattackmove ') + pos(p) if p else None
        elif k == 0x39 or k == 0x3A:
            # (R43C-18) 39 an attack move at an object (569), 3A a forced one (570): the object's place
            t = first(c, 'obj')
            o = ('attackmove %d' if k == 0x39 else 'forceattackmove %d') % t if t else None
        if o is None:
            skipped[k] = skipped.get(k, 0) + 1
            continue
        if f in refused and o.startswith('power'):
            out.append('# %d %s  (refused in the original: %s)' % (f, o, refused[f]))
            continue
        # (planning mode: the orders to units are kept; selections, production and the rest are not orders to plan)
        if standIn and mode == 2 and o.split()[0] in ('move', 'waypoint', 'attack', 'forceattack', 'forceground', 'enter', 'stop'):
            o = 'plan ' + o
        out.append('%d %s' % (f, o))
    # the player's camera (every 15 frames and when it jumps): its place and its turn (a quaternion: the pitch about x)
    view = None
    for c in cams:
        # (test9) his own camera only (a LAN replay has every human's)
        if c.get('player', slot) != slot:
            continue
        if 'view' in c:
            view = c['view']
        if 'pos' in c and view:
            out.append('%d camera %s %.4f %.4f %.4f %.4f' % ((c['time'], pos(c['pos'])) + tuple(view)))
    if skipped:
        out.append('# left out: ' + ', '.join('%02X x%d' % kv for kv in sorted(skipped.items())))
    text = '\n'.join(out) + '\n'
    if a.out:
        open(a.out, 'w', encoding='utf-8').write(text)
        print('%s: %d lines' % (a.out, len(out)))
    else:
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
