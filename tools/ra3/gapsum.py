#!/usr/bin/env python3
r"""gapsum.py -- CustomSageEngine R11.1 (3): what many games' [ra3gap] summaries add up to.

    python gapsum.py <log or folder>... [--out <file>]

With CSE_RA3_GAP=1 the engine writes, at the end of each game (a scenario's quit, a replay's end, the game's
reset), a summary of what Red Alert 3's data asked for in it and the engine did not do (Common/RA3Game.h):

  [ra3gap] import <item> <times> <first object>      a part of an object's definition the importer did not take,
                                                     counted for each object made in the game that has it
  [ra3gap] status <name> <times> <first object>      an object status checked (a weapon's, a module's condition)
                                                     with no engine bit, that nothing set in this game
  [ra3gap] condition <name> <times> <first draw>     a model condition a reachable model state needs, that no
                                                     drawable had in this game
  [ra3gap] condition-unknown <name> <times>          a model condition of the data the engine has no bit for
  [ra3gap] <kind> <what> <times> <first object>      a note: a rule the engine takes its own way (kind "rule")
  [ra3gap] set-statuses <names>                      what was set in this game
  [ra3gap] seen-conditions <names>                   what the drawables had in this game

One game does not do everything: a status missing in one game may be set in another. Over all the logs given,
this lists: the import items (in how many games, how often, which objects); the statuses checked in some game and
set in none; the conditions needed in some game and seen in none; the unknown conditions; the notes. The report has
Electronic Arts' names in it: write it in build/ (not committed).
"""
import argparse
import collections
import os
import sys

PREFIX = '[ra3gap] '


def log_files(paths):
    for p in paths:
        if os.path.isdir(p):
            for root, _, files in os.walk(p):
                for f in sorted(files):
                    if f.endswith(('.txt', '.log')):
                        yield os.path.join(root, f)
        else:
            yield p


class Item:
    def __init__(self):
        self.games = 0
        self.times = 0
        self.firsts = collections.Counter()

    def add(self, times, first):
        self.games += 1
        self.times += times
        if first:
            self.firsts[first] += 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('paths', nargs='+')
    ap.add_argument('--out')
    args = ap.parse_args()
    kinds = collections.defaultdict(lambda: collections.defaultdict(Item))
    set_statuses, seen_conditions = set(), set()
    games, files = 0, 0
    for path in log_files(args.paths):
        files += 1
        with open(path, encoding='utf-8', errors='replace') as h:
            for line in h:
                i = line.find(PREFIX)
                if i < 0:
                    continue
                rest = line[i + len(PREFIX):].rstrip('\r\n')
                if rest.startswith('summary'):
                    games += 1
                    continue
                if rest.startswith(('first ', 'end')):
                    continue
                parts = rest.split('\t')
                if parts[0] == 'set-statuses':
                    set_statuses |= set(parts[1].split()) if len(parts) > 1 else set()
                elif parts[0] == 'seen-conditions':
                    seen_conditions |= set(parts[1].split()) if len(parts) > 1 else set()
                elif len(parts) >= 3:
                    try:
                        times = int(parts[2])
                    except ValueError:
                        continue
                    kinds[parts[0]][parts[1]].add(times, parts[3] if len(parts) > 3 else '')
    out = []
    w = out.append
    w('[ra3gap] over %d games in %d logs' % (games, files))

    def section(title, items, keep=lambda name: True):
        rows = [(n, it) for n, it in items.items() if keep(n)]
        rows.sort(key=lambda r: (-r[1].games, -r[1].times, r[0]))
        w('')
        w('%s: %d' % (title, len(rows)))
        for n, it in rows:
            firsts = ', '.join(f for f, _ in it.firsts.most_common(4))
            more = len(it.firsts) - 4
            w('  %-60s games %3d  times %6d  %s%s' % (n, it.games, it.times, firsts, ' (+%d)' % more if more > 0 else ''))

    section('import (parts of definitions the importer did not take, by the objects made)', kinds.get('import', {}))
    section('status (checked, no engine bit, set in no game)', kinds.get('status', {}), lambda n: n not in set_statuses)
    section('condition (a reachable model state needs it, no drawable had it in any game)', kinds.get('condition', {}),
            lambda n: n not in seen_conditions)
    section('condition-unknown (no engine bit for it)', kinds.get('condition-unknown', {}))
    for k in sorted(kinds):
        if k not in ('import', 'status', 'condition', 'condition-unknown'):
            section('note: %s' % k, kinds[k])
    text = '\n'.join(out) + '\n'
    if args.out:
        with open(args.out, 'w', encoding='utf-8') as h:
            h.write(text)
        print('wrote %s (%d games)' % (args.out, games))
    else:
        sys.stdout.write(text)


if __name__ == '__main__':
    main()
