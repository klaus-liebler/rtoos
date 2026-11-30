# rto5s against its models

Programs that compare rto5s with the projects it is modeled after - FreeRTOS (kernel), open62541
(OPC UA), lwIP (IP stack), TinyUSB (USB device) - on the same chip, compiler and flags (GCC 16,
`-Os`, the board start-up of rto5s), and the lines-of-code and test figures of all of them. The
explanations - where cycles go, why TCP copies at the boundary, the STM32H743 pitfalls found on
the way - are in [docs/performance.md](../docs/performance.md).

**Only hardware measurements count**: a NUCLEO-H743ZI (STM32H743, Cortex-M7, 400 MHz from the
HSI, I- and D-cache on unless stated), `DWT_CYCCNT` in core cycles. The emulators count
instructions and are the regression suite, not a measuring instrument.

Results: [RESULTS.md](RESULTS.md) (the numbers of the last run, with date and commits).

## Metrics and where they come from

| Metric | Program | Reference | Literature |
|---|---|---|---|
| Kernel service latencies (notify, semaphore, queue, ISR -> thread, pool) | `apps/kbench`, `kernel/freertos_kbench.cpp` | FreeRTOS V11.1 (ARM_CM4F port) | Rhealstone (Kar/Porter 1989: task switch, preemption, interrupt latency, semaphore shuffle, message latency) |
| Kernel throughput (8 tests) | Thread-Metric (`thread_metric/`) | FreeRTOS | Thread-Metric (Eclipse ThreadX), used e.g. by the 2026 RTOS benchmark study of Beningo |
| Kernel footprint | `kernel/size_*.cpp` (same application, minus the board) | FreeRTOS | |
| OPC UA server footprint, heap per session | `opcua/open62541_footprint.cpp`, rto5s: `fcu_net` | open62541 (namespace 0 MINIMAL and REDUCED) | Footprint as in Imtiaz/Jasperneite 2013 (OPC UA down to the chip level) |
| Full namespace 0: flash, RAM, lookup and browse cycles | `opcua/ns0_full_footprint.cpp` (rto5s compact tables), `perfcmp_open62541_FULL` with `run_o6_full_heap.py` (Renode, heap and stack only: the image does not fit the chip) | open62541 (namespace 0 FULL) | the same footprint metrics for the whole namespace 0 of the specification |
| IP stack footprint | `net/net_footprint_*.cpp/.c` | lwIP 2.2 (NO_SYS, raw API) | |
| IP stack on the wire: UDP round trip, TCP throughput, CPU load | `net/net_bench_*.cpp`, `net_bench.py` | lwIP on the same rto5s Ethernet driver | |
| USB device footprint | `apps/stm32h743/usb_echo.cpp`, `usb/usb_footprint_tinyusb.c` | TinyUSB 0.21 (DWC2) | |
| Lines of code | `tools/count_loc.py` | all four | |

## Fairness

- Same chip, compiler, flags, start-up and console; the reference projects at pinned commits
  (`fetch_sources.py`), configured like a careful user would: FreeRTOS without asserts, trace and
  run-time statistics, port-optimised task selection, static allocation; lwIP without statistics
  and debug output; open62541 without client, PubSub, JSON/XML, history, methods, events,
  discovery, encryption and logging.
- rto5s keeps its contracts (`quick_enforce`) and run statistics. The **lean** builds
  (`perfcmp-h743-lean`) show rto5s with FreeRTOS' feature set: contracts off, run statistics off.
- Thread-Metric follows the published rules (1 kHz tick, no time slicing, 30 s period). The test
  interrupt is a software-pended NVIC interrupt (the original's SVC is the start-up SVC of both
  kernels). FreeRTOS has no fixed-block pool: its memory test uses heap_4, as the published
  comparisons do for such kernels.
- Network: both stacks on the same rto5s Ethernet driver and packet pool; lwIP receives without
  copying (custom pbufs on the driver buffers) and copies a frame once into a driver buffer to
  send; the rto5s images use the zero-copy receive (`consume()`) where lwIP drops data without
  touching it. Same windows on both sides.

## Running

```
python performance_comparisons/fetch_sources.py                      # once: sources at pinned commits
cmake --preset perfcmp-h743 && cmake --build --preset perfcmp-h743   # caches on
cmake --preset perfcmp-h743-nocache && cmake --build --preset perfcmp-h743-nocache
cmake --preset perfcmp-h743-lean && cmake --build --preset perfcmp-h743-lean
python performance_comparisons/run_hw.py --build build/perfcmp-h743 --port COM10
python performance_comparisons/net_bench.py --elf build/perfcmp-h743/performance_comparisons/perfcmp_netbench_rto5s16.elf --serial COM10
python performance_comparisons/tools/footprints.py --build build/perfcmp-h743 --product build/arm-h743
python performance_comparisons/run_o6_full_heap.py                   # open62541 FULL in Renode
python performance_comparisons/tools/count_loc.py
```

- `run_hw.py` flashes every image with STM32CubeProgrammer, reads the ST-LINK console (only what
  follows the image's own banner) and writes `perfcmp_results_hw.txt` in the build tree.
- `net_bench.py` needs the board's Ethernet directly at a PC adapter with 192.168.250.1/24
  (board: 192.168.250.2). The NUCLEO's Ethernet needs the LQFP144 pin database
  (`RTOS_STM32H743_PACKAGE`, set by the presets) and `RTOS_FCU_REV3_ON_NUCLEO` (HSI clock, its
  TX pins).
- The ST-LINK console can replay the previous image's output when the same image runs twice in a
  row (same banner): run another image in between or check that the numbers changed.
- `profile.py` is a sampling profiler for the network images (`*_prof`).
- The STM32H563 builds (`perfcmp`, `perfcmp-lean`) are kept for the earlier FCU revisions.

## Layout

| Path | What |
|---|---|
| `kernel/` | FreeRTOS kbench, footprint applications, FreeRTOSConfig.h, the cache-off hook |
| `thread_metric/` | Thread-Metric porting layers for rto5s and FreeRTOS |
| `opcua/` | open62541 on the board: EventLoop and connection manager in memory, a scripted client; `ns0_full_footprint.cpp` (the full namespace 0 in the rto5s address space); `o6_full_heap.resc` (Renode platform with memory added for open62541 FULL) |
| `net/` | IP stack footprint and on-the-wire images, lwIP configurations, load meter, profiler |
| `usb/` | TinyUSB CDC-ACM image |
| `tools/` | map and symbol attribution, footprints, lines of code |
