#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Flash and RAM of a linked image per input file, from the GNU ld map file.

    map_sizes.py <map> [--group NAME=REGEX ...] [--files]

Every input section that the linker kept (after --gc-sections) is counted for the object
file or archive member it came from: .text/.rodata/.ARM.* as flash, .data as flash and RAM,
.bss/COMMON/.noinit/.dma as RAM. A group collects the files whose path matches its regex
(re.search, first match wins); the rest is "other". A group "NAME=FILE_REGEX::SECTION_REGEX"
takes only the sections of those files whose (mangled) section name matches as well, e.g. the
OPC UA templates instantiated in an application file: "opcua=main.cpp::5opcua|OpcUa". Unlike symbol sizes this attributes
inlined code and static functions to the file they were compiled in.
"""
import argparse
import re
import sys
from collections import defaultdict

ENTRY = re.compile(r"^ (\.[^\s]+|COMMON)\s*$")
FULL = re.compile(r"^ (\.[^\s]+|COMMON)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")
CONT = re.compile(r"^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$")


def kind(section: str) -> str | None:
    if section.startswith((".text", ".rodata", ".ARM.extab", ".ARM.exidx", ".init_array", ".fini_array",
                           ".preinit_array", ".isr_vector", ".vectors")):
        return "flash"
    if section.startswith(".data"):
        return "data"
    if section.startswith((".bss", ".noinit", "COMMON", ".dma", ".sdmmc", ".ram_dma")):
        return "ram"
    return None


def parse(path: str):
    sizes = defaultdict(lambda: [0, 0])  # (file, section) -> [flash, ram]
    in_map = False
    pending = None
    for line in open(path, encoding="utf-8", errors="replace"):
        if line.startswith("Linker script and memory map"):
            in_map = True
            continue
        if not in_map:
            continue
        line = line.rstrip("\n")
        m = FULL.match(line)
        if m:
            section, addr, size, file = m.group(1), int(m.group(2), 16), int(m.group(3), 16), m.group(4)
        else:
            m = ENTRY.match(line)
            if m:
                pending = m.group(1)
                continue
            m = CONT.match(line)
            if not (m and pending):
                pending = None
                continue
            section, addr, size, file = pending, int(m.group(1), 16), int(m.group(2), 16), m.group(3)
            pending = None
        if size == 0 or addr == 0:
            continue  # discarded or debug section
        k = kind(section)
        if k is None:
            continue
        entry = sizes[(file.strip(), section)]
        if k in ("flash", "data"):
            entry[0] += size
        if k in ("ram", "data"):
            entry[1] += size
    return sizes


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("map")
    ap.add_argument("--group", action="append", default=[], metavar="NAME=REGEX")
    ap.add_argument("--files", action="store_true", help="also list every input file")
    args = ap.parse_args()
    groups = []
    for g in args.group:
        name, _, rx = g.partition("=")
        file_rx, _, section_rx = rx.partition("::")
        groups.append((name, re.compile(file_rx), re.compile(section_rx) if section_rx else None))
    sizes = parse(args.map)
    total = {name: [0, 0] for name, _, _ in groups}
    total["other"] = [0, 0]
    per_file = defaultdict(lambda: [0, 0])
    for (file, section), (flash, ram) in sizes.items():
        name = next((n for n, frx, srx in groups if frx.search(file) and (srx is None or srx.search(section))),
                    "other")
        total[name][0] += flash
        total[name][1] += ram
        per_file[file][0] += flash
        per_file[file][1] += ram
    print(f"{'group':<24}{'flash B':>10}{'RAM B':>10}")
    for name, (flash, ram) in total.items():
        print(f"{name:<24}{flash:>10}{ram:>10}")
    print(f"{'total':<24}{sum(v[0] for v in total.values()):>10}{sum(v[1] for v in total.values()):>10}")
    if args.files:
        for file, (flash, ram) in sorted(per_file.items(), key=lambda kv: -kv[1][0]):
            print(f"  {flash:>8} {ram:>8}  {file}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
