#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Lines of code of rto5s components and of the projects they are modeled after.

    python performance_comparisons/tools/count_loc.py [--src build/perfcmp_src]

Counts physical source lines that are neither blank nor comment-only (// and /* */, the same
rule for every project), per component and project. The file sets are listed below; they take
the parts of each reference that do what the rto5s component does (e.g. the FreeRTOS kernel
without software timers, event groups and stream buffers; open62541's server without client,
PubSub, JSON/XML and the generated namespace 0; lwIP without IPv6, sockets and PPP).
"""
import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def code_lines(path: Path) -> int:
    text = path.read_text(encoding="utf-8", errors="replace")
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    n = 0
    for line in text.splitlines():
        s = line.strip()
        if s and not s.startswith("//"):
            n += 1
    return n


def files(base: Path, patterns: list[str], exclude: str | None = None) -> list[Path]:
    out = []
    for p in patterns:
        out += [f for f in base.glob(p) if f.is_file()]
    if exclude:
        rx = re.compile(exclude)
        out = [f for f in out if not rx.search(f.as_posix())]
    return sorted(set(out))


def main() -> None:
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", type=Path, default=ROOT / "build" / "perfcmp_src")
    args = ap.parse_args()
    s = args.src
    net = ["address", "bytes", "checksum", "dhcp", "dns", "dns_resolver", "driver", "interface", "mdns", "packet",
           "service", "sntp", "stack", "tcp", "tcp_server"]
    sets = [
        ("Kernel + Cortex-M7 port", "rto5s", ROOT,
         ["include/rtos/kernel/*.hpp", "include/rtos/sync/*.hpp", "include/rtos/config.hpp", "include/rtos/rtos.hpp",
          "port/cortex_m/include/rtos/port/cortex_m/core.hpp", "port/cortex_m/src/*.cpp",
          "port/cortex_m4/include/**/*.hpp", "port/cortex_m4/src/*.cpp", "port/cortex_m7/include/rtos/port/cm7/port.hpp"],
         None),
        ("Kernel + Cortex-M7 port", "FreeRTOS", s / "FreeRTOS-Kernel",
         ["tasks.c", "queue.c", "list.c", "include/FreeRTOS.h", "include/task.h", "include/queue.h", "include/semphr.h",
          "include/list.h", "include/portable.h", "include/projdefs.h", "include/stack_macros.h",
          "portable/GCC/ARM_CM4F/port.c", "portable/GCC/ARM_CM4F/portmacro.h"], None),
        ("OPC UA server (binary, sessions, view, attributes, subscriptions)", "rto5s", ROOT,
         ["include/rtos/opcua/*.hpp", "src/opcua/*.cpp", "src/opcua/*.hpp", "include/rtos/net/opcua_server.hpp"], None),
        ("OPC UA server (binary, sessions, view, attributes, subscriptions)", "open62541", s / "open62541",
         ["src/server/*.c", "src/server/*.h", "src/ua_securechannel.c", "src/ua_securechannel.h",
          "src/ua_securechannel_crypto.c", "src/ua_types.c", "src/ua_types_encoding_binary.c",
          "src/ua_types_encoding.h", "src/util/*.c", "src/util/*.h", "include/open62541/*.h",
          "include/open62541/server*.h", "include/open62541/plugin/*.h", "plugins/ua_nodestore_ziptree.c",
          "plugins/ua_config_default.c", "plugins/ua_accesscontrol_default.c",
          "plugins/crypto/ua_securitypolicy_none.c", "arch/common/*.c", "arch/common/*.h"],
         r"pubsub|_json|_xml|rbac|_http|_ws\.c|reverse|discovery|auditing|ns0_diagnostics"),
        ("IP stack (ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS, mDNS, SNTP)", "rto5s", ROOT,
         [f"include/rtos/net/{n}.hpp" for n in net], None),
        ("IP stack (ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS, mDNS, SNTP)", "lwIP", s / "lwip/src",
         ["core/*.c", "core/ipv4/*.c", "netif/ethernet.c", "apps/mdns/*.c", "apps/sntp/*.c", "include/lwip/*.h",
          "include/lwip/prot/*.h", "include/lwip/priv/*.h", "include/lwip/apps/mdns*.h", "include/lwip/apps/sntp*.h",
          "include/netif/ethernet.h"],
         r"altcp|ip6|nd6|mld6|dhcp6|sockets|netdb|/api\.h|netbuf|tcpip|sio\.h|slipif|ppp|raw\.c|raw\.h|ip4_frag|autoip|netifapi|if_api|errno"),
        ("USB device (core, CDC-ACM, CDC-NCM, STM32 OTG_FS driver)", "rto5s", ROOT,
         ["include/rtos/usb/*.hpp", "port/stm32/include/rtos/port/stm32/usb_otg_device.hpp"], None),
        ("USB device (core, CDC-ACM, CDC-NCM, STM32 OTG_FS driver)", "TinyUSB", s / "tinyusb/src",
         ["tusb.c", "tusb.h", "tusb_option.h", "common/*.c", "common/*.h", "device/*.c", "device/*.h",
          "class/cdc/cdc.h", "class/cdc/cdc_device.*", "class/net/ncm.h", "class/net/ncm_device.c",
          "class/net/net_device.h", "portable/synopsys/dwc2/dcd_dwc2.c", "portable/synopsys/dwc2/dwc2_common.*",
          "portable/synopsys/dwc2/dwc2_type.h", "portable/synopsys/dwc2/dwc2_stm32.h"], None),
    ]
    print(f"| Component | Project | Files | Code lines |")
    print(f"|---|---|---:|---:|")
    for component, project, base, patterns, exclude in sets:
        fs = files(base, patterns, exclude)
        print(f"| {component} | {project} | {len(fs)} | {sum(code_lines(f) for f in fs)} |")


if __name__ == "__main__":
    main()
