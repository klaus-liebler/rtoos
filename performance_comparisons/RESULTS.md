# Results

NUCLEO-H743ZI (STM32H743ZIT6, Cortex-M7, 400 MHz from the HSI, flash wait states as
`rcc::configure_clocks` sets them for VOS1), GCC 16.2 `-Os`, 2026-11-30. rto5s at commit 8a8fd87 (plus this
directory); FreeRTOS-Kernel 54c60e7 (V11.1.0+, ARM_CM4F), open62541 9e92391 (v1.5.9-853),
lwIP a33328d (2.2.2-dev), TinyUSB befe85e (0.21.0), Thread-Metric from Eclipse ThreadX b2868c3.
Times in core cycles (DWT_CYCCNT; 400 cycles = 1 us), averages of 1000 runs. "rto5s lean": the
FreeRTOS feature set (no contract checks, no run statistics). Why the numbers are what they are:
[docs/performance.md](../docs/performance.md).

## Kernel service latencies (kbench), caches on

| Path | rto5s | rto5s lean | FreeRTOS |
|---|---:|---:|---:|
| notify -> waiting thread runs | 602 | 442 | **360** |
| notify ping-pong, 2 switches | 1555 | **1099** | 1153 |
| semaphore give -> waiting thread runs | 576 | **371** | 429 |
| semaphore give + take, no waiter | 154 | **107** | 152 |
| queue round trip via a thread, 2 switches | 1369 | **946** | 1580 |
| queue send + receive, same thread | 179 | **136** | 191 |
| interrupt -> notified thread runs | 648 | 546 | **383** |
| interrupt -> handler entry | 18 | 18 | 19 |
| fixed-block pool allocate + free (FreeRTOS: heap_4 64 B) | 205 | **174** | 269 |

Caches off (rto5s / FreeRTOS): notify 1922 / 1194, ping-pong 4851 / 4271, semaphore -> waiter
1974 / 1437, semaphore no waiter 458 / 532, queue round trip 4396 / 5733, queue send + receive
502 / 779, interrupt -> thread 2110 / 1210, pool 559 / heap_4 1252.

## Thread-Metric, 30 s periods (higher is better), caches on

| Test | rto5s | rto5s lean | FreeRTOS |
|---|---:|---:|---:|
| Basic processing (calibration, no kernel) | 2 921 686 | 2 921 679 | 2 921 974 |
| Cooperative scheduling | 33 555 893 | 42 563 001 | **65 706 239** |
| Preemptive scheduling | 19 009 550 | **23 391 959** | 22 389 286 |
| Interrupt processing | 44 975 144 | 66 269 986 | **69 351 811** |
| Interrupt preemption processing | 10 997 826 | 16 604 970 | **17 096 067** |
| Message processing | 41 901 448 | 50 788 240 | **53 318 671** |
| Synchronization processing | 73 597 478 | **99 139 145** | 77 404 729 |
| Memory allocation (FreeRTOS: heap_4) | 55 538 233 | **64 149 712** | 43 946 244 |

Caches off (rto5s / FreeRTOS): basic 404 703 / 404 999, cooperative 10 289 984 / 23 835 475,
preemptive 5 475 821 / 6 429 996, interrupt 14 488 117 / 21 041 467, interrupt preemption
3 360 611 / 4 991 254, message 13 363 360 / 12 525 167, synchronization 20 180 800 / 19 856 662,
memory 19 088 894 / 9 338 569.

## Flash and RAM

The same application on both implementations, the component's share of the image
(`tools/footprints.py`, link maps):

| Component | rto5s flash / RAM | Reference flash / RAM |
|---|---|---|
| Kernel + port (4 threads with 1 KiB stacks, notify, semaphore, 2 queues) | **3 990 B** / 5 904 B | FreeRTOS 5 342 B / 5 988 B |
| OPC UA server (rto5s: Basic256Sha256 glue included, wolfCrypt not) | **63.8 KB**, of it 24.4 KB constexpr address space / **0 B heap**, 69 KB static for 2 clients | open62541 MINIMAL 135.5 KB, REDUCED 197.7 KB (no encryption) / heap after start 23.7 KB resp. 67.5 KB, +3.1 KB per session, peak with one session 36.0 KB resp. 79.7 KB, allocator arena 51.8 KB resp. 117.2 KB |
| IP stack (ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS, mDNS, SNTP) | **18.5 KB** / 3.6 KB + 25.1 KB for 16 packet buffers | lwIP 39.4 KB (36.0 KB without assertions) / 35.1 KB with 16 pbufs and a 6 KB heap |
| USB device, CDC-ACM, controller driver | **5.2 KB** / 2.4 KB | TinyUSB 9.2 KB / **1.8 KB** |

## Ethernet on the wire

Both stacks on the same rto5s Ethernet driver, the PC (USB Gigabit adapter, Windows) directly at
the board's 100 Mbit/s port; 8 s per TCP test, 4000 UDP echoes; board CPU = network work beyond
the idle loop (`net/net_load.hpp`). Windows and the USB adapter dominate the round trip.

| | rto5s | lwIP |
|---|---|---|
| UDP echo 64 B: median / p99, CPU | 1.24 / 1.42 ms, **1.5 %** | 1.24 / 1.58 ms, 3.0 % |
| UDP echo 1024 B: median / p99, CPU | 1.46 / 1.63 ms, **5.5 %** | 1.45 / 1.68 ms, 5.8 % |
| TCP PC -> board, window 4 x 1460 B | 34.2 Mbit/s, 12.7 % | 34.1 Mbit/s, 12.9 % |
| TCP board -> PC, window 4 x 1460 B | 34.4 Mbit/s, 13.8 % | 35.0 Mbit/s, **9.5 %** |
| TCP PC -> board, window 16 x 1460 B | **77.2 Mbit/s**, 28.1 % | 62.0 Mbit/s, 20.3 % |
| TCP board -> PC, window 16 x 1460 B | 94.5 Mbit/s (1 of 3 runs stalled), 35.2 % | **94.8 Mbit/s**, 21.2 % |

The 4-segment window (rto5s' default) limits both to window / round trip; with 16 segments both
send at line rate (94.9 Mbit/s of TCP payload is the RMII maximum). rto5s sends with `write()`
(one copy into the segment, like lwIP's copy into the driver buffer) and receives with
`consume()` (no copy, like lwIP).

## Where rto5s is slower, and why

Each gap below was traced to its causes with instruction traces (`kbench` in an emulator, used
only to attribute instructions), cycle measurements and the sampling profiler on the board. The
"lean" column shows how much of a gap is the price of features FreeRTOS in this configuration
does not have; [docs/performance.md](../docs/performance.md) has the details.

| Gap (caches on) | Causes | With the FreeRTOS feature set (lean) | By design or open |
|---|---|---|---|
| **Notify -> waiting thread**: 602 vs 360 cycles | Contract checks on the target (stack limit in the switch, priority bounds, `may_lock`: about 90 cycles on the Cortex-M7), per-thread run statistics in every switch (DWT read, 64-bit add: about 25 cycles), preemption-threshold bookkeeping in the selection, the two-phase wait (after resuming, the waiter takes the lock and clears its flags atomically because an interrupt may notify at any time), several small out-of-line functions at `-Os` | 442 cycles, still 23 % behind | Contracts and run statistics are project choices (the latter switchable: `Config::run_statistics`); threshold and two-phase wait by design. Already removed on the way: PendSV for a less urgent waiter, DMB barriers of the kernel atomics (single core), the unchecked lock in switch/tick |
| **Interrupt -> notified thread**: 648 vs 383 cycles | All of the above, plus the **lock-free notification from interrupts**: `notify_from_isr()` only sets atomics and a wake bit, and PendSV readies the thread (`drain_wake_requests`) instead of the ISR inserting it into the ready list under BASEPRI as FreeRTOS does | 546 cycles, 43 % behind | By design: rto5s lets interrupts of *any* priority notify, also the zero-latency ones above the kernel mask, which FreeRTOS forbids. A direct path for kernel-aware interrupts would close most of the gap (open) |
| **Thread-Metric cooperative scheduling**: 33.6 M vs 65.7 M | `yield()` takes the kernel lock, rotates the ready list (unlink + insert) and pends PendSV; the switch then runs the full selection with threshold rules, contracts and statistics. FreeRTOS' yield is one PendSV whose `vTaskSwitchContext` advances a list index (`listGET_OWNER_OF_NEXT_ENTRY`) - about 69 instructions per yield against rto5s' 196 | 42.6 M, still 35 % behind | Partly by design (threshold, contracts); a cheaper round-robin rotation is open |
| **Thread-Metric interrupt (preemption) processing**: 45.0 M vs 69.4 M (11.0 M vs 17.1 M) | The interrupt path above; the semaphore given in the ISR (`give_from_isr`) also checks `may_lock()`, which reads the NVIC priority of the active interrupt | 66.3 M (16.6 M): within 4 % | Contracts on the target |
| **Thread-Metric preemptive scheduling, message processing**: 19.0 M vs 22.4 M, 41.9 M vs 53.3 M | Switch costs as above (resume/suspend of threads, queue wake-ups) | 23.4 M (ahead), 50.8 M (5 % behind) | Contracts and run statistics |
| **TCP CPU load at the same throughput**: board -> PC 13.8 % vs 9.5 % (4 segments), 35 % vs 21 % (16 segments) | The comfort interface `write()` copies the payload into the segment buffer in the non-cacheable DMA region (lwIP's chargen hands a static buffer to `tcp_write` without copying and copies once into the driver buffer, in cached memory until then); per pass of the network loop rto5s also runs its services and TCP timers (`Tcp::service`), lwIP only its due timeouts | - | Receive is on par since the zero-copy `consume()` (12.7 % vs 12.9 %). For sending, `allocate()` + `send()` builds a segment in place without the extra copy; the benchmark keeps `write()` as the common case |
| **TCP send stalled once in three runs** (window 16 segments) | When the driver's transmit ring is full, `Stack::send_frame()` drops the frame and TCP recovers only by retransmission timeouts, which chain with exponential backoff when several segments are missing | - | Open: back-pressure from the driver into TCP instead of the drop. Until then: at least as many TX descriptors as the window has segments |
| **USB RAM**: 2.4 KB vs 1.8 KB | rto5s' `CdcAcm<>` keeps two 512-byte FIFOs plus the controller's per-endpoint state as static objects; TinyUSB configured with the same FIFO sizes shares its endpoint buffers | - | Template parameters (`CdcAcm<Rx, Tx>`) |
| **OPC UA static RAM**: 69 KB for 2 clients vs 24 KB heap + 3 KB per session (open62541 MINIMAL) | Everything is reserved at build time: per client an 8 KB receive and an 8 KB send buffer, subscriptions with their queues and a 1 KB notification message plus its copy for Republish, the RSA key buffers. open62541 allocates on demand (and fragments: 52 KB allocator arena for one session) | - | By design: no heap, the worst case is known at link time. The send buffer could be shared between the connections of the single network thread (open) |

## Lines of code

Physical lines that are neither blank nor comment-only, the parts of each project that do what
the rto5s component does (`tools/count_loc.py`):

| Component | rto5s | Reference |
|---|---:|---:|
| Kernel + Cortex-M7 port | 1 715 | FreeRTOS 11 874 |
| OPC UA server (binary, sessions, view, attributes, subscriptions) | 4 903 | open62541 48 367 |
| IP stack (ARP, IPv4, ICMP, UDP, TCP, DHCP, DNS, mDNS, SNTP) | 3 554 | lwIP 24 835 |
| USB device (core, CDC-ACM, CDC-NCM, STM32 OTG_FS driver) | 1 577 | TinyUSB 11 501 |

The references carry more features than the rto5s parts in some places (FreeRTOS: SMP and MPU
code paths in tasks.c; open62541: methods, events, node management; lwIP: more options; TinyUSB:
more controllers in the DWC2 driver) - the numbers compare what one has to read to understand the
part, not the effort per feature.

## Tests

| | rto5s | FreeRTOS kernel | open62541 | lwIP | TinyUSB |
|---|---|---|---|---|---|
| Unit tests | 927 host tests (GoogleTest), 309 of them ported from open62541 | CMock unit tests (in the FreeRTOS repository) | 4 503 test cases (check) | about 123 (check) | 743 (Unity/Ceedling) |
| Emulated target | self-test of every chip in QEMU and Renode (19 ctest cases), network, SD, USB and stepper tests in Renode, black-box penetration test | demo builds | Zephyr build | - | - |
| Real hardware | this benchmark suite (`run_hw.py`, `net_bench.py`) | - (public CI) | interoperability tests | - | hardware-in-the-loop tests in CI (`test/hil`) |
| Fuzzing | deterministic mutation fuzzers in every test run, 9 AFL++ harnesses (one hour: 437 M executions) | CBMC proofs | OSS-Fuzz | AFL harnesses | OSS-Fuzz (cifuzz) |
| Coverage of the host tests | 87.1 % lines, 92.9 % functions, 67.3 % branches (gcov, the 145 files the host tests compile) | codecov | codecov | - | - |

Host test functions per area (783 TEST macros; 927 ctest cases with the parameterised ones): OPC UA 185, IP stack and services 157, USB 91, ports and drivers 76, kernel
and synchronisation 68, PLC 46, EtherCAT 36, Modbus 30, authentication 23, storage 17, other 54.
