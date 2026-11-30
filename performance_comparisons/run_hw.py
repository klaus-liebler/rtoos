#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run comparison images on real hardware: flash over the ST-LINK, collect the console.

    python performance_comparisons/run_hw.py --build build/perfcmp-h743 --port COM10 [--only REGEX]

For a NUCLEO-H743ZI(2) (presets perfcmp-h743, perfcmp-h743-nocache): STM32CubeProgrammer's CLI
writes and verifies the ELF and resets the board; the console (USART3 on the ST-LINK VCP,
115200 baud) is read with .NET's SerialPort through PowerShell (no pyserial needed) until the
image prints its "<TAG> RESULT" line. DWT_CYCCNT values are real core cycles here.
"""
import argparse
import re
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PROGRAMMER = Path("C:/Program Files/STMicroelectronics/STM32Cube/STM32CubeProgrammer/bin/STM32_Programmer_CLI.exe")

# (elf relative to the build tree, start-up banner of the image, result tag, timeout s). The ST-LINK
# VCP still delivers output of the image before (also after the port is opened anew), so only
# what follows the image's own banner counts; consecutive images have different banners.
IMAGES = [
    ("performance_comparisons/perfcmp_rto5s_kbench.elf", "rto5s kbench", "KBENCH RESULT", 60),
    ("performance_comparisons/perfcmp_freertos_kbench.elf", "FreeRTOS kbench", "KBENCH RESULT", 60),
    ("performance_comparisons/perfcmp_rto5s_kbench_lean.elf", "rto5s kbench", "KBENCH RESULT", 60),
    # open62541's heap after start-up and per client session (the image prints it)
    ("performance_comparisons/perfcmp_open62541_MINIMAL.elf", "open62541 footprint", "O6 RESULT", 60),
    ("performance_comparisons/perfcmp_open62541_REDUCED.elf", "open62541 footprint", "O6 RESULT", 60),
    # the full namespace 0 as constexpr tables in flash: lookup and browse cycles
    ("performance_comparisons/perfcmp_ns0_full.elf", "rto5s full namespace 0", "NS0 RESULT", 60),
]
for test in ["basic_processing", "cooperative_scheduling", "preemptive_scheduling", "interrupt_processing",
             "interrupt_preemption_processing", "message_processing", "synchronization_processing", "memory_allocation"]:
    for os_name, banner in (("rto5s", "Thread-Metric on rto5s"), ("freertos", "Thread-Metric on FreeRTOS")):
        IMAGES.append((f"performance_comparisons/perfcmp_tm_{os_name}_{test}.elf", banner, "TM RESULT", 90))

READER = r"""
$p = New-Object System.IO.Ports.SerialPort '{port}', 115200, 'None', 8, 'One'
$p.ReadTimeout = 500
$p.Open()
$deadline = (Get-Date).AddSeconds({timeout})
$text = ''
while ((Get-Date) -lt $deadline) {{
    # everything before the flash starts (the go file) is output of the image before
    $chunk = ''
    try {{ $chunk = $p.ReadExisting() }} catch {{ }}
    if (Test-Path '{go}') {{ $text += $chunk }}
    # the ST-LINK VCP may still hold output of the image before: only what follows the last
    # start-up banner counts
    $i = $text.LastIndexOf('{banner}')
    if ($i -ge 0 -and $text.Substring($i) -match '{tag}: (PASS|FAIL)') {{ break }}
    Start-Sleep -Milliseconds 100
}}
$p.Close()
[Console]::Out.Write($text)
"""

KEEP = re.compile(r"NS0 |KBENCH|SIZE RESULT|O6 |Thread-Metric|Time Period Total|TM RESULT|ERROR")


def run_image(elf: Path, port: str, banner: str, tag: str, timeout: int) -> str:
    go = Path(tempfile.gettempdir()) / "perfcmp_run_hw.go"
    go.unlink(missing_ok=True)
    reader = subprocess.Popen(["powershell", "-NoProfile", "-Command",
                               READER.format(port=port, timeout=timeout, tag=tag, banner=banner, go=go)],
                              stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace")
    time.sleep(2.0)  # the port is open and drained before the flash resets the board
    go.touch()
    flash = subprocess.run([str(PROGRAMMER), "-c", "port=SWD", "mode=UR", "-w", str(elf), "-v", "-rst"],
                           capture_output=True, text=True, errors="replace")
    if flash.returncode != 0:
        reader.kill()
        return "flash failed:\n" + flash.stdout[-2000:]
    out, _ = reader.communicate(timeout=timeout + 30)
    start = out.rfind(banner)
    return out[out.rfind("\n", 0, start) + 1:] if start >= 0 else out


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", type=Path, required=True)
    ap.add_argument("--port", default="COM10")
    ap.add_argument("--only", default="")
    ap.add_argument("--out", type=Path, default=None)
    args = ap.parse_args()
    out_path = args.out or args.build / "perfcmp_results_hw.txt"
    failed = 0
    with out_path.open("w", encoding="utf-8") as out:
        for rel, banner, tag, timeout in IMAGES:
            if args.only and not re.search(args.only, rel):
                continue
            elf = args.build / rel
            if not elf.exists():
                continue
            text = run_image(elf, args.port, banner, tag, timeout)
            ok = f"{tag}: PASS" in text
            failed += not ok
            out.write(f"=== {rel} (hardware): {'PASS' if ok else 'FAIL'}\n")
            for line in text.splitlines():
                if KEEP.search(line) or not ok:
                    out.write(line.rstrip() + "\n")
            out.flush()
            print(f"{'PASS' if ok else 'FAIL'}  {rel}", flush=True)
    print(f"results: {out_path}")
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
