#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Measure an IP stack on the wire from the PC (net/net_bench_rto5s.cpp, net/net_bench_lwip.cpp).

    python performance_comparisons/net_bench.py [--host 192.168.250.2] [--seconds 5]
        [--elf build/perfcmp-h743/performance_comparisons/perfcmp_netbench_rto5s.elf --serial COM10]

The PC's adapter is directly connected to the board (100 Mbit/s) and has 192.168.250.1/24.
Measures, with the standard library only:
  UDP echo (port 7)     round-trip time of 64-byte datagrams: median, 99th percentile
  TCP discard (port 9)  receive throughput of the board (the PC sends for --seconds)
  TCP chargen (port 19) transmit throughput of the board (the PC receives for --seconds)
With --elf the image is flashed first (STM32CubeProgrammer) and with --serial the board's
"NET LOAD" lines (net/net_load.hpp: share of the CPU in network work, every 2 s) are collected
and reported per measurement: the stacks' cost at the same traffic.
The PC side adds its own latency (USB Ethernet adapter, Windows): compare stacks with each other,
not with absolute numbers.
"""
import argparse
import re
import socket
import statistics
import subprocess
import threading
import time

PROGRAMMER = "C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe"
SERIAL_READER = r"""
$p = New-Object System.IO.Ports.SerialPort '{port}', 115200, 'None', 8, 'One'
$p.ReadTimeout = 500
$p.Open()
while ($true) {{
    try {{ $line = $p.ReadLine(); [Console]::Out.WriteLine($line); [Console]::Out.Flush() }} catch {{ }}
}}
"""


class Console:
    """The board's console lines with their arrival time (perf_counter)."""

    def __init__(self, port: str):
        self.lines: list[tuple[float, str]] = []
        self.proc = subprocess.Popen(["powershell", "-NoProfile", "-Command", SERIAL_READER.format(port=port)],
                                     stdout=subprocess.PIPE, text=True, errors="replace")
        threading.Thread(target=self._read, daemon=True).start()

    def _read(self) -> None:
        for line in self.proc.stdout:
            self.lines.append((time.perf_counter(), line.strip()))

    def loads(self, t0: float, t1: float) -> list[float]:
        out = []
        for t, line in self.lines:
            m = re.match(r"NET LOAD ([0-9.]+) %", line)
            if m and t0 + 2.5 <= t <= t1 + 0.5:  # windows that lie inside the measurement
                out.append(float(m.group(1)))
        return out

    def close(self) -> None:
        self.proc.kill()


def udp_rtt(host: str, count: int, size: int) -> tuple[float, float, int]:
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.settimeout(0.5)
    payload = bytes(range(size % 256)) + bytes(max(0, size - 256))
    payload = payload[:size].ljust(size, b"x")
    rtts = []
    lost = 0
    for _ in range(50):  # warm up ARP and caches
        try:
            s.sendto(payload, (host, 7))
            s.recvfrom(2048)
        except OSError:
            pass
    for _ in range(count):
        t0 = time.perf_counter()
        s.sendto(payload, (host, 7))
        try:
            data, _ = s.recvfrom(2048)
            if data == payload:
                rtts.append((time.perf_counter() - t0) * 1e6)
            else:
                lost += 1
        except OSError:
            lost += 1
    s.close()
    rtts.sort()
    return statistics.median(rtts), rtts[int(len(rtts) * 0.99) - 1], lost


def tcp_send(host: str, seconds: float) -> float:
    s = socket.create_connection((host, 9), timeout=5)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 256 * 1024)
    chunk = b"x" * 65536
    sent = 0
    t0 = time.perf_counter()
    while time.perf_counter() - t0 < seconds:
        sent += s.send(chunk)
    s.shutdown(socket.SHUT_WR)
    s.close()
    return sent * 8 / (time.perf_counter() - t0) / 1e6


def tcp_receive(host: str, seconds: float) -> float:
    s = socket.create_connection((host, 19), timeout=5)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 256 * 1024)
    received = 0
    t0 = time.perf_counter()
    while time.perf_counter() - t0 < seconds:
        data = s.recv(65536)
        if not data:
            break
        received += len(data)
    elapsed = time.perf_counter() - t0
    s.close()
    return received * 8 / elapsed / 1e6


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--host", default="192.168.250.2")
    ap.add_argument("--seconds", type=float, default=5.0)
    ap.add_argument("--count", type=int, default=2000)
    ap.add_argument("--elf", default=None, help="flash this image first")
    ap.add_argument("--serial", default=None, help="the board's console (COMx) for NET LOAD")
    args = ap.parse_args()
    console = Console(args.serial) if args.serial else None
    try:
        if args.elf:
            subprocess.run([PROGRAMMER, "-c", "port=SWD", "mode=UR", "-w", args.elf, "-v", "-rst"],
                           capture_output=True, check=True)
            time.sleep(6)  # link up, ARP
        run_all(args, console)
    finally:
        if console:
            console.close()


def run_all(args, console) -> None:
    def load(t0: float) -> str:
        if console is None:
            return ""
        values = console.loads(t0, time.perf_counter())
        return f", board CPU {statistics.mean(values):.1f} %" if values else ""

    t0 = time.perf_counter()
    median, p99, lost = udp_rtt(args.host, args.count, 64)
    print(f"NETBENCH udp echo 64 B: median {median:.0f} us, p99 {p99:.0f} us, lost {lost}/{args.count}{load(t0)}")
    t0 = time.perf_counter()
    median, p99, lost = udp_rtt(args.host, args.count, 1024)
    print(f"NETBENCH udp echo 1024 B: median {median:.0f} us, p99 {p99:.0f} us, lost {lost}/{args.count}{load(t0)}")
    for name, test in (("tcp receive (PC -> board)", tcp_send), ("tcp transmit (board -> PC)", tcp_receive)):
        t0 = time.perf_counter()
        try:
            rate = test(args.host, args.seconds)
            print(f"NETBENCH {name}: {rate:.1f} Mbit/s{load(t0)}")
        except OSError as e:
            print(f"NETBENCH {name}: FAILED ({e})")


if __name__ == "__main__":
    main()
