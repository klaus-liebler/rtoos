#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Flash and RAM of rto5s and of the reference projects, from the link maps of a perfcmp build.

    python performance_comparisons/tools/footprints.py [--build build/perfcmp-h743] [--product build/arm-h743]

Each comparison links the same application against both implementations on the same chip,
compiler and flags; this attributes the linked sections to the component (map_sizes.py):
  kernel    perfcmp_size_{rto5s,freertos} minus perfcmp_size_baseline (board start-up and console)
  OPC UA    rto5s: librtos_opcua + the OpcUaServer and address space in fcu_net (the product
            image of the FCU revision 3); open62541: its library in perfcmp_open62541_{MINIMAL,REDUCED}
            (RAM: the heap figures the image prints on the board, see README)
  IP stack  the stack's own sections in perfcmp_net_rto5s / perfcmp_net_lwip(_noassert)
  USB       the device stack, CDC-ACM and the controller driver in perfcmp_usb_{rto5s,tinyusb}
"""
import argparse
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import map_sizes  # noqa: E402


def total(map_path: Path, file_rx: str = ".", section_rx: str = "") -> tuple[int, int]:
    sizes = map_sizes.parse(str(map_path))
    frx, srx = re.compile(file_rx), re.compile(section_rx) if section_rx else None
    flash = ram = 0
    for (f, sec), (fl, r) in sizes.items():
        if frx.search(f) and (srx is None or srx.search(sec)):
            flash += fl
            ram += r
    return flash, ram


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", type=Path, default=Path("build/perfcmp-h743"))
    ap.add_argument("--product", type=Path, default=Path("build/arm-h743"))
    args = ap.parse_args()
    pc = args.build / "performance_comparisons"
    rows = []

    base = total(pc / "perfcmp_size_baseline.map")
    for name in ("rto5s", "freertos"):
        f, r = total(pc / f"perfcmp_size_{name}.map")
        rows.append(("kernel (4 threads, notify, semaphore, 2 queues)", name, f - base[0], r - base[1]))

    fcu_net = next(args.product.rglob("fcu_net.map"))
    lib = total(fcu_net, r"librtos_opcua")
    app = total(fcu_net, r"fcu_net.dir/main.cpp", r"5opcua|OpcUa|ua_app|ua_ref|ua_space|ua_nodes")
    rows.append(("OPC UA server (static RAM: 2 clients)", "rto5s", lib[0] + app[0], lib[1] + app[1]))
    tables = total(fcu_net, r"fcu_net.dir/main.cpp", r"ns0_full_detail")
    rows.append(("  of it the full namespace 0 (compact tables)", "rto5s", tables[0], tables[1]))
    for ns in ("MINIMAL", "REDUCED", "FULL"):
        # FULL: the image overflows the flash (linked with --noinhibit-exec), its size still counts
        f, _ = total(pc / f"perfcmp_open62541_{ns}.map", r"libperfcmp_o6lib")
        rows.append((f"OPC UA server (namespace 0 {ns}, no encryption)", "open62541", f, None))

    f, r = total(pc / "perfcmp_net_rto5s.map", r"net_footprint_rto5s", r"^(?!\.dma)")
    pool = total(pc / "perfcmp_net_rto5s.map", r"net_footprint_rto5s", r"^\.dma")
    rows.append(("IP stack (without its packet buffers)", "rto5s", f, r))
    rows.append(("  its 16 packet buffers (DMA region)", "rto5s", 0, pool[1]))
    for variant in ("lwip", "lwip_noassert"):
        f, r = total(pc / f"perfcmp_net_{variant}.map", r"libperfcmp_lwip")
        rows.append(("IP stack (incl. 16 pbufs, 6 KB heap)", variant.replace("_", " "), f, r))

    usb = total(pc / "perfcmp_usb_rto5s.map", r"usb_echo",
                r"3usb|UsbOtg|UsbDevice|UsbHardware|OTG_FS|L3acm|L6device|L10controller|L9functions|configuration|device_descriptor|L7strings|acm_info")
    rows.append(("USB CDC-ACM + driver", "rto5s", *usb))
    t = total(pc / "perfcmp_usb_tinyusb.map", r"libperfcmp_tinyusb|usb_footprint_tinyusb")
    rows.append(("USB CDC-ACM + driver", "TinyUSB", *t))

    print("| Component | Project | Flash B | RAM B |")
    print("|---|---|---:|---:|")
    for component, project, flash, ram in rows:
        print(f"| {component} | {project} | {flash} | {'-' if ram is None else ram} |")
    return 0


if __name__ == "__main__":
    sys.exit(main())
