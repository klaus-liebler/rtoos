#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Flash an image with the sampling profiler (net/sampling_profiler.hpp), drive TCP traffic to it,
collect its "PROF <pc>" lines and list the functions the samples fall into.

    python performance_comparisons/profile.py <elf> [--serial COM10] [--mode receive|transmit]

The image starts sampling 12 s after boot (link up); the PC starts the traffic 10 s after the flash; the PC sends to TCP port 9 (receive) or reads from
port 19 (transmit) meanwhile. Samples are mapped to functions with the ELF's symbol table.
"""
import argparse
import bisect
import collections
import re
import subprocess
import threading
import time

from net_bench import PROGRAMMER, SERIAL_READER, tcp_receive, tcp_send, udp_rtt

NM = "C:/opt/msys64/ucrt64/bin/arm-none-eabi-nm.exe"


def symbols(elf: str):
    out = subprocess.run([NM, "-C", "-S", "-n", elf], capture_output=True, text=True, check=True).stdout
    syms = []
    for line in out.splitlines():
        parts = line.split(None, 3)
        if len(parts) == 4 and parts[2] in "tTW":
            syms.append((int(parts[0], 16), int(parts[1], 16), parts[3]))
    syms.sort()
    return syms


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("elf")
    ap.add_argument("--serial", default="COM10")
    ap.add_argument("--host", default="192.168.250.2")
    ap.add_argument("--mode", default="receive", choices=["receive", "transmit"])
    ap.add_argument("--top", type=int, default=30)
    args = ap.parse_args()
    lines: list[str] = []
    reader = subprocess.Popen(["powershell", "-NoProfile", "-Command", SERIAL_READER.format(port=args.serial)],
                              stdout=subprocess.PIPE, text=True, errors="replace")
    threading.Thread(target=lambda: [lines.append(l.strip()) for l in reader.stdout], daemon=True).start()
    time.sleep(1.5)
    subprocess.run([PROGRAMMER, "-c", "port=SWD", "mode=UR", "-w", args.elf, "-v", "-rst"], capture_output=True,
                   check=True)
    try:
        time.sleep(8)  # link (autonegotiation)
        udp_rtt(args.host, 200, 64)  # ARP both ways, as net_bench.py does before its TCP tests
        rate = (tcp_send if args.mode == "receive" else tcp_receive)(args.host, 5)  # about 10 s .. 15 s after the flash; sampling 11 s .. 14 s
        print(f"tcp {args.mode}: {rate:.1f} Mbit/s")
        deadline = time.time() + 120
        while "PROF END" not in lines and time.time() < deadline:
            time.sleep(1)
    finally:
        reader.kill()
    pcs = [int(m.group(1), 16) for l in lines if (m := re.match(r"PROF (?:0x)?([0-9A-Fa-f]+)$", l))]
    syms = symbols(args.elf)
    starts = [s[0] for s in syms]
    counts = collections.Counter()
    for pc in pcs:
        i = bisect.bisect_right(starts, pc & ~1) - 1
        name = syms[i][2] if i >= 0 and pc < syms[i][0] + max(syms[i][1], 1) else f"{pc:#x}"
        counts[name] += 1
    total = sum(counts.values())
    print(f"{total} samples")
    for name, n in counts.most_common(args.top):
        print(f"{100 * n / total:6.1f} %  {name[:150]}")


if __name__ == "__main__":
    main()
