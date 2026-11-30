#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Flash and RAM of an ELF image grouped by C++ namespace / C symbol prefix.

    symbol_sizes.py <nm> <elf> [--group NAME=REGEX ...]

Reads `nm -C -S` (demangled, with sizes). Code and constants (t/T/r/R) count as flash,
initialized data (d/D) as flash and RAM, zero-initialized data (b/B) as RAM. A symbol is
counted in the first group whose regex matches its name (re.search); the rest is "other".
Templates instantiated in an application file are attributed by their own name, so the
rto5s headers count for rto5s wherever they were instantiated. Inlined code counts for the
function it was inlined into.
"""
import argparse
import re
import subprocess
import sys


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("nm")
    ap.add_argument("elf")
    ap.add_argument("--group", action="append", default=[], metavar="NAME=REGEX")
    ap.add_argument("--top", type=int, default=0, help="list the N largest symbols of each group")
    args = ap.parse_args()
    groups = []
    for g in args.group:
        name, _, rx = g.partition("=")
        groups.append((name, re.compile(rx)))
    out = subprocess.run([args.nm, "-C", "-S", "--size-sort", args.elf], capture_output=True, text=True, check=True).stdout
    sums = {name: [0, 0] for name, _ in groups}
    sums["other"] = [0, 0]
    members = {name: [] for name in sums}
    for line in out.splitlines():
        parts = line.split(None, 3)
        if len(parts) != 4:
            continue
        size, kind, sym = int(parts[1], 16), parts[2], parts[3]
        k = kind.lower()
        flash = size if k in "trd" else 0
        ram = size if k in "db" else 0
        if not flash and not ram:
            continue
        name = next((n for n, rx in groups if rx.search(sym)), "other")
        sums[name][0] += flash
        sums[name][1] += ram
        members[name].append((size, kind, sym))
    print(f"{'group':<24}{'flash B':>10}{'RAM B':>10}")
    for name, (flash, ram) in sums.items():
        print(f"{name:<24}{flash:>10}{ram:>10}")
        if args.top:
            for size, kind, sym in sorted(members[name], reverse=True)[: args.top]:
                print(f"      {size:>8} {kind} {sym[:110]}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
