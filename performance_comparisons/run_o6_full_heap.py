#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Count the heap of open62541 with the full namespace 0 (UA_NAMESPACE_ZERO=FULL) in Renode.

    python performance_comparisons/run_o6_full_heap.py [--build build/perfcmp-h743]

perfcmp_open62541_FULL fits neither the STM32H743's 2 MB flash (2.4 MB of code) nor its RAM, so it
cannot run on the NUCLEO-H743ZI. Renode runs it on the FCU revision 3 platform with flash and
memory added behind the chip's (opcua/o6_full_heap.resc). Only the heap and stack counts are
taken from there - allocation sizes do not depend on the emulator - never times.
"""
import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "emulation"))
import run  # noqa: E402  (emulation/run.py)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--build", type=Path, default=ROOT / "build" / "perfcmp-h743")
    args = ap.parse_args()
    elf = (args.build / "performance_comparisons" / "perfcmp_open62541_FULL.elf").resolve()
    # the resc path is relative to emulation/renode (run.start_renode)
    run.PLATFORMS["o6_full"] = ("stm32h743", "../../performance_comparisons/opcua/o6_full_heap.resc", "usart3")
    sys.argv = ["run.py", "renode", str(elf), "--platform", "o6_full", "--result", "O6 RESULT", "--timeout", "3000"]
    return run.main()


if __name__ == "__main__":
    sys.exit(main())
