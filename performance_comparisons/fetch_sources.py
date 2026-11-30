#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Fetch the comparison projects at the commits the measurements used, into build/perfcmp_src
(not versioned), and generate the open62541 amalgamations.

    python performance_comparisons/fetch_sources.py [--dest build/perfcmp_src]

Needs git, CMake, Ninja and the host GCC of the toolchain (open62541 generates its datatypes and
namespace 0 with Python while CMake configures; only the amalgamated sources are used, compiled
for the target by performance_comparisons/CMakeLists.txt).
"""
import argparse
import os
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

# name, URL, commit, sparse paths (None = everything)
REPOS = [
    ("FreeRTOS-Kernel", "https://github.com/FreeRTOS/FreeRTOS-Kernel.git",
     "54c60e7cbab79a50c293a26e74f7c4f1bb3bbc51", None),
    # the commit tests/open62541/catalog.md was generated from
    ("open62541", "https://github.com/open62541/open62541.git", "9e923917732b3380caa9428b3eb9b9e066bb6f75", None),
    # open62541's submodule deps/ua-nodeset: Opc.Ua.NodeSet2.xml for UA_NAMESPACE_ZERO=FULL and
    # tools/gen_ns0_compact.py (rtos/opcua/ns0_full.hpp was generated from this commit)
    ("open62541/deps/ua-nodeset", "https://github.com/OPCFoundation/UA-Nodeset.git",
     "eeb15c51735012383d926a23ff4f62955eb11c64", ["Schema"]),
    ("lwip", "https://github.com/lwip-tcpip/lwip.git", "a33328d0ee94ad4d4656dcf80cc60b83cba941e2", None),
    ("tinyusb", "https://github.com/hathach/tinyusb.git", "befe85e0e07afc0c87ca78598821c461d4229bc5", None),
    # TinyUSB's dependencies for the STM32H5 (tools/get_deps.py pins the same commits)
    ("tinyusb/hw/mcu/st/cmsis_device_h5", "https://github.com/STMicroelectronics/cmsis_device_h5.git",
     "884b8dc78e41cbfca008363342b17f4a9e8641f7", None),
    ("tinyusb/lib/CMSIS_5", "https://github.com/ARM-software/CMSIS_5.git",
     "2b7495b8535bdcb306dac29b9ded4cfb679d7e5c", ["CMSIS/Core/Include"]),
    ("threadx", "https://github.com/eclipse-threadx/threadx.git", "b2868c3d2849aab95d04cedcf8885d3f81798c86",
     ["utility/benchmarks/thread_metric"]),
]

# open62541 build options of the comparison: the FCU server's feature set (binary protocol,
# sessions, view, attributes, data-change subscriptions), no client, PubSub, JSON/XML, history,
# methods, events, discovery, diagnostics or encryption, no logging, single-threaded.
OPEN62541_OPTIONS = [
    "-DUA_ARCHITECTURE=none", "-DUA_ENABLE_AMALGAMATION=ON", "-DUA_MULTITHREADING=0",
    "-DUA_ENABLE_DIAGNOSTICS=OFF", "-DUA_ENABLE_HISTORIZING=OFF", "-DUA_ENABLE_JSON_ENCODING=OFF",
    "-DUA_ENABLE_XML_ENCODING=OFF", "-DUA_ENABLE_DATATYPES_ALL=OFF", "-DUA_ENABLE_PUBSUB=OFF",
    "-DUA_ENABLE_DRIVER_FILE_TRANSFER=OFF", "-DUA_ENABLE_DRIVER_MDNS_MDNSD=OFF", "-DUA_ENABLE_NODEMANAGEMENT=OFF",
    "-DUA_ENABLE_AUDITING=OFF", "-DUA_ENABLE_SUBSCRIPTIONS=ON", "-DUA_ENABLE_SUBSCRIPTIONS_EVENTS=OFF",
    "-DUA_ENABLE_STATUSCODE_DESCRIPTIONS=OFF", "-DUA_ENABLE_TYPEDESCRIPTION=OFF",
    "-DUA_ENABLE_NODESET_COMPILER_DESCRIPTIONS=OFF", "-DUA_ENABLE_DISCOVERY=OFF", "-DUA_ENABLE_METHODCALLS=OFF",
    "-DUA_ENABLE_DEBUG_SANITIZER=OFF", "-DUA_ENABLE_ENCRYPTION=OFF", "-DUA_LOGLEVEL=600",
]


def run(cmd: list[str], cwd: Path | None = None, env: dict | None = None) -> None:
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, env=env, check=True)


def fetch(dest: Path) -> None:
    for name, url, commit, sparse in REPOS:
        path = dest / name
        if not path.exists():
            args = ["git", "clone", "--filter=blob:none"] + (["--sparse"] if sparse else []) + [url, str(path)]
            run(args)
            if sparse:
                run(["git", "sparse-checkout", "set", *sparse], cwd=path)
        run(["git", "fetch", "--quiet", "origin", commit], cwd=path)
        run(["git", "checkout", "--quiet", commit], cwd=path)


def amalgamate(dest: Path) -> None:
    env = dict(os.environ)
    env["PATH"] = "C:/opt/msys64/ucrt64/bin" + os.pathsep + env["PATH"]
    for ns in ("MINIMAL", "REDUCED", "FULL"):
        out = dest / f"o6gen_{ns}"
        run(["cmake", "-S", str(dest / "open62541"), "-B", str(out), "-G", "Ninja", "-DCMAKE_C_COMPILER=gcc",
             f"-DUA_NAMESPACE_ZERO={ns}", f"-DPython3_EXECUTABLE={sys.executable}", *OPEN62541_OPTIONS], env=env)
        run(["cmake", "--build", str(out), "--target", "open62541-amalgamation"], env=env)


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--dest", type=Path, default=ROOT / "build" / "perfcmp_src")
    args = ap.parse_args()
    args.dest.mkdir(parents=True, exist_ok=True)
    fetch(args.dest)
    amalgamate(args.dest)
    return 0


if __name__ == "__main__":
    sys.exit(main())
