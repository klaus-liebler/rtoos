# rto5s

**rto5s** is an efficient real-time operating system for STM32 microcontrollers - the STM32H743 (Cortex-M7), STM32H563 (Cortex-M33), STM32G431 and STM32F407 (Cortex-M4) and STM32F103 (Cortex-M3) - with its own IP stack and its own USB device stack. It is written in C++26. It uses no heap, no exceptions and no RTTI. The five o's stand for **o**pen, **o**bject **o**riented, **o**ptimized and **O**snabrück (Hochschule Osnabrück, where it drives the Factory-in-a-Box learning factory).

Every layer is covered by a test pyramid:

1. **host-based unit tests** for all of the logic,
2. **QEMU** for the kernel on the emulated CPU,
3. **Renode** for everything that also involves the CPU's peripherals, such as networking over the emulated Ethernet controller,
4. **real hardware** (NUCLEO-H743ZI) for performance: every figure in [Performance](docs/performance.md) and [performance_comparisons](performance_comparisons/README.md) is measured on the board, against FreeRTOS, open62541, lwIP and TinyUSB.

Built in:

- **Kernel:** preemptive scheduler with preemption threshold, task notifications, semaphores, message queues, object and block pools, a non-blocking log journal. Interrupts above the kernel mask have zero latency.
- **IP stack:** IPv4, ARP, ICMP, UDP, TCP, DHCP client and server, DNS, mDNS, SNTP. Supports several interfaces and uses zero-copy packet buffers.
- **HTTPS** with TLS 1.3 (wolfSSL), including **WebSocket**
- **SSH log terminal** (wolfSSH): `ssh log@device` shows the log journal live, public-key login
- **Modbus TCP**
- **OPC UA** (binary, opc.tcp): Basic256Sha256 (Sign, SignAndEncrypt), sessions, browse, subscriptions
- **USB device stack** with CDC-ACM (virtual serial port), CDC-NCM (Ethernet over USB) and a **Modbus RTU server** over the CDC serial port
- **USB Power Delivery sink** on the UCPD: asks a USB-C supply for the voltage the board needs

All network services share one thread. Expensive work (TLS handshakes, large downloads, RSA) runs in bounded background steps, so short requests are not kept waiting.

## Test pyramid

| Level | Where | Covers |
|---|---|---|
| 1: host unit tests | GoogleTest on the PC; the kernel runs on a mock CPU port, the IP stack over simulated links, the USB stack against a simulated host | all of the logic: kernel, IP stack, TLS, HTTPS, WebSocket, Modbus, OPC UA, USB classes. Also deterministic mutation fuzzers and test cases ported from lwIP, FreeRTOS-Plus-TCP, TinyUSB, USBX and open62541. Fast, runs in seconds. |
| 2: QEMU | own QEMU machine `fcu` | the kernel on the real CPU mechanisms: PendSV context switches, lazy FPU stacking, interrupt priorities and BASEPRI masking, SysTick, PSPLIM stack limit (on-target self-test) |
| 3: Renode | Renode platform of the FCU, connected to the PC through a TAP adapter | everything that involves the CPU's peripherals: the same self-test, plus an end-to-end network test of the real firmware over the emulated Ethernet controller (DHCP, DNS, mDNS, SNTP, HTTPS, WebSocket, Modbus TCP, OPC UA with asyncua, the SSH log terminal with OpenSSH, behaviour under load) |

The target board is the **Factory Control Unit (FCU)**: revision 3 with the STM32H743VIT6 (Cortex-M7, 400 MHz, `boards/fcu_rev3`), revisions 1 and 2 with the STM32H563VIT6 (`boards/fcu`), each with a LAN8742A PHY. The **STM32G431**, **STM32F407** and **STM32F103** are supported as chips (CPU port, drivers, emulators); their boards come with the products. The chips share the drivers for their common peripheral IP (`port/stm32`, namespace `rtos::port::stm32`).

## Quick start

Requirements: GCC 16 (host and arm-none-eabi), CMake ≥ 3.28, Ninja, Python 3. Levels 2 and 3 also need QEMU with the `fcu` machine and Renode (see [Testing](docs/testing.md)).

```
cmake --preset host  && cmake --build --preset host  && ctest --preset host
cmake --preset arm   && cmake --build --preset arm   && ctest --preset arm
cmake --preset board && cmake --build --preset board
cmake --preset arm-g431 && cmake --build --preset arm-g431 && ctest --preset arm-g431
cmake --preset arm-h743 && cmake --build --preset arm-h743 && ctest --preset arm-h743
cmake --preset arm-f103 && cmake --build --preset arm-f103 && ctest --preset arm-f103
```

`arm` builds the firmware for the emulators, `board` builds it for the real board, `arm-g431` builds the STM32G431 firmware and runs its self-test in both emulators, `arm-h743` the same for the STM32H743, `arm-f103` for the STM32F103 (Cortex-M3).

## Documentation

| Document | Contents |
|---|---|
| [Architecture](docs/architecture.md) | layers, threads and interrupts, memory model, source tree |
| [Examples](docs/examples.md) | the apps in `apps/`, explained step by step |
| [Your own project and board](docs/integration.md) | rto5s as the base of a product: CMake, board package, putting the services together |
| [Kernel](docs/kernel.md) | threads, synchronisation, execution contexts, rules |
| [Logging](docs/logging.md) | non-blocking log journal with independent readers (console, network) |
| [Motion](docs/motion.md) | stepper moves with a sigmoid speed ramp computed by the compiler |
| [Storage](docs/storage.md) | SD cards (protocol, STM32H5 SDMMC driver), FAT (FileX), littlefs in the internal flash |
| [External chips](docs/devices.md) | INA226, VL53L0X, TCS34725, HX711, TMC2209, Feetech servos, WS2812 |
| [Networking](docs/networking.md) | IP stack, interfaces, services, HTTPS and WebSocket, SSH log terminal, fairness |
| [Modbus](docs/modbus.md) | Modbus TCP and RTU, register bank |
| [EtherCAT](docs/ethercat.md) | slave stack: ESC access, SII, AL state machine, mailbox, CoE (SDO, SDO information, PDO assignment), process data with watchdog; LAN9253 driver |
| [Command terminal](docs/terminal.md) | text commands from a generated catalog: handlers, compile-time completeness check, helpers |
| [OPC UA](docs/opcua.md) | server, security, address space, subscriptions, tests ported from open62541 |
| [PLC](docs/plc.md) | bytecode VM for IEC 61131-3 programs: instruction set, image format, verifier |
| [USB](docs/usb.md) | device stack, CDC-ACM, CDC-NCM, Modbus RTU over USB, USB Power Delivery sink |
| [Security](docs/security.md) | certificates and CA, TLS, OPC UA trust, ARP hardening |
| [Testing](docs/testing.md) | host tests, fuzzing, QEMU, Renode, network test |
| [Design decisions](docs/decisions.md) | decisions backed by measurements (zero-copy TLS, memory pool) |
| [Performance](docs/performance.md) | rto5s against FreeRTOS, open62541, lwIP, TinyUSB on real hardware: where the cycles go, TCP interfaces, Ethernet throughput, STM32H743 pitfalls |

Rules for contributors (compiler, language standard, workarounds) are in [CLAUDE.md](CLAUDE.md).

## License

The rto5s sources are marked `SPDX-License-Identifier: MIT`. wolfSSL (TLS and crypto) is licensed under GPLv3 or under a commercial license from wolfSSL Inc.
