#!/usr/bin/env python3
"""perf_summary.py -- OpenCNC: table of the [perf] lines of a game run with -perfReport <n>.

    python tools/perf/perf_summary.py <log> [<log> ...]

The game writes the lines on stderr (see Core/GameEngine/Include/Common/PerfStats.h): one per
n logic frames, and a summary when the game ends.  This prints the per-period lines as a table
(times in ms per logic frame) and the summary, and checks the targets of the 6v6 plan
(logic frame average < 16 ms, worst < 33 ms).
"""
import re
import sys

COLUMNS = [
    ("frame", "frame", "{:>6}"),
    ("logic_avg", "avg", "{:>6}"),
    ("logic_p99", "p99", "{:>6}"),
    ("logic_max", "max", "{:>6}"),
    ("scripts", "scr", "{:>5}"),
    ("objects", "obj", "{:>5}"),
    ("pathfind", "path", "{:>5}"),
    ("players", "plyr", "{:>5}"),
    ("partition", "part", "{:>5}"),
    ("other", "oth", "{:>5}"),
    ("queue_avg", "q_avg", "{:>6}"),
    ("queue_max", "q_max", "{:>5}"),
    ("queue_full", "q_full", "{:>6}"),
    ("zones", "zones", "{:>5}"),
    ("logic_fps", "lfps", "{:>6}"),
    ("client_fps", "fps", "{:>6}"),
    ("client_gap_max", "gap", "{:>6}"),
    ("objs", "objs", "{:>6}"),
    ("private_mb", "mem", "{:>5}"),
    ("pool_used_mb", "pool", "{:>5}"),
]


def parse(line):
    return dict(re.findall(r"(\w+)=(\S+)", line))


def main(paths):
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            lines = [l.rstrip("\n") for l in f if "[perf]" in l]
        print("==", path)
        periods = [l for l in lines if re.search(r"\[perf\] frame=", l)]
        if periods:
            print(" ".join(fmt.format(title) for _, title, fmt in COLUMNS))
            for l in periods:
                values = parse(l)
                print(" ".join(fmt.format(values.get(key, "-")) for key, _, fmt in COLUMNS))
        worst = [l for l in lines if re.search(r"\[perf\] worst ", l)]
        if worst:
            print("slowest logic frame of each period:")
            for l in worst:
                print("  " + l[l.index("[perf] worst ") + len("[perf] worst "):])
        for l in lines:
            if any(k in l for k in ("[perf] summary", "[perf] pool", "[perf] module", "[perf] start")):
                print(l[l.index("[perf]"):])
        summary = {}
        for l in lines:
            if "[perf] summary" in l:
                summary.update(parse(l))
        if "logic_avg" in summary:
            avg = float(summary["logic_avg"])
            worst = float(summary["logic_max"])
            print("target: logic average %.2f ms (< 16: %s), worst %.2f ms (< 33: %s)"
                  % (avg, "yes" if avg < 16 else "NO", worst, "yes" if worst < 33 else "NO"))


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    main(sys.argv[1:])
