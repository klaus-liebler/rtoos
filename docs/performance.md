# Performance and what it costs

What rto5s costs in cycles, flash and RAM against the projects it is modeled after (FreeRTOS,
open62541, lwIP, TinyUSB), why, and the pitfalls the measurements uncovered. The programs and
how to run them are in [performance_comparisons](../performance_comparisons/README.md); this page
keeps the explanations.

**Only measurements on real hardware count.** The emulators count instructions (CPI 1); a
Cortex-M7 pays for branches, barriers, peripheral accesses and uncached memory in a way that
instruction counts do not show. rto5s was 1.2 times slower than FreeRTOS on a wake-up path in the
emulator and 1.7 times slower on the NUCLEO-H743ZI. The emulator tests stay what they are: the
regression suite (`ctest`), not a measuring instrument.

## Kernel latency: where the cycles go

A wake-up path (a thread notifies a more urgent thread, or an interrupt does) measured from the
call until the woken thread runs. FreeRTOS in the comparison runs without asserts, trace and
run-time statistics; rto5s with its defaults. The difference, from instruction traces
(`kbench`) and cycle measurements:

| Cause | Cost | Kind |
|---|---|---|
| **Lock-free notification from interrupts.** `notify_from_isr()` only sets atomics and a wake bit; PendSV readies the thread (`drain_wake_requests`). FreeRTOS inserts the task into the ready list inside the ISR under BASEPRI. | ~45 instructions on ISR -> thread | By design for zero-latency interrupts (above the kernel mask; FreeRTOS forbids API calls there). Kernel-aware interrupts take the direct path `notify_from_isr<Level>` (below). |
| **Run statistics** (`run_count`, `run_cycles` per switch: a DWT read, a 64-bit add) | ~15 instructions, ~25 cycles per switch | Optional: `Config::run_statistics = false`. |
| **Preemption threshold** (ThreadX feature: the selection and the switch keep track of preempted threads) | ~10-15 instructions | By design. |
| **Contracts on the target** (`quick_enforce`: stack limit in the switch, priority bounds, may_lock) | ~10-15 instructions, ~90 cycles on the Cortex-M7 | Project rule. Switched off only in the "lean" comparison build. |
| **Two-phase waits** (`notify_wait_begin/end`: after resuming, the waiter takes the lock and clears the flags atomically, because an interrupt may notify at any time) | ~15 instructions | By design. |
| **DMB barriers of atomics** (acq_rel/seq_cst emit DMB; tens of cycles each on the Cortex-M7 with stores in the write buffer) | ~40-55 cycles per wake-up | Fixed: on one core (`CpuPort::single_core`) the kernel's atomics are relaxed with compiler fences. Threads and interrupts of one core see memory in program order; DMB is only for other bus masters. |

What was fixed on the way: notify() from a thread takes the kernel lock and readies the waiter at
once (a less urgent waiter costs no PendSV at all); the switch and tick handlers use an unchecked
lock (their priority is fixed); `reschedule()` decides without a full selection; `yield()` with a
peer rotates and pends directly; the selection is inlined into the switch.

With FreeRTOS' feature set (no contracts, no run statistics: preset `perfcmp-h743-lean`) rto5s
beats FreeRTOS on semaphores, queues and pools and is behind on notify, the interrupt path and
yield. The current numbers and each gap: [RESULTS.md](../performance_comparisons/RESULTS.md).

### Interrupts with the priority level known at compile time

The run-time checks of the interrupt services cost: `may_lock()` reads the NVIC priority of the
active interrupt, and the lock-free path defers the wake-up to PendSV. When the interrupt's NVIC
level is a compile-time constant, both can go:

```cpp
constexpr unsigned level_timer = 6;                      // >= the kernel priority (5)
cortex_m::nvic::ipr(tim2_irq) = Port::priority(level_timer);
...
void TIM2_IRQHandler() {
    kernel.notify_from_isr<level_timer>(worker, 0, 1);  // under the lock, waiter readied at once
    semaphore.give_from_isr<level_timer>();             // no NVIC read
}
```

`notify_from_isr<Level>` chooses its path at compile time: a kernel-aware level takes
`Kernel::IsrLock<Level>` and readies the waiter directly (no wake request, no drain in PendSV,
no PendSV at all for a less urgent waiter); a zero-latency level takes the lock-free path. On the
board, Thread-Metric's interrupt processing went from 45.0 M to 58.1 M (FreeRTOS 69.4 M), mostly
from the dropped NVIC read in `give_from_isr`. The ISR -> thread time of kbench did not move
(660 vs 648 cycles lock-free): the time to the thread is the context switch, and the drain the
direct path saves is about what the lock in the ISR costs.

### Yield through PendSV

`yield()` used to take the kernel lock, rotate the ready list and pend PendSV, whose switch then
took the lock again. Now `yield()` only sets a flag and pends PendSV; the switch rotates the
yielding thread under the lock it holds anyway. Thread-Metric cooperative scheduling: 33.6 M ->
39.5 M (FreeRTOS 65.7 M). The flag check costs every switch about 1 % (preemptive scheduling with
and without it).

### What can go wrong, and what the compiler checks

| Risk | Consequence | Check |
|---|---|---|
| `notify_from_isr<Level>`/`give_from_isr<Level>`/`resume_from_isr<Level>` with a level that is not the interrupt's NVIC level: a zero-latency interrupt claims a kernel-aware level | the kernel lock (BASEPRI) does not mask that interrupt: it can preempt a thread inside the lock and corrupt the ready list - rare, timing-dependent, hard to find | partly: a zero-latency or out-of-range `Level` does not compile (`static_assert` in `IsrLock`), `give`/`resume` have no zero-latency form. That the constant is the real NVIC level the compiler cannot see: one `constexpr` per interrupt, used for its NVIC priority register and the template argument. The run-time variants (`notify_from_isr()` without a level) stay for code that cannot know its level |
| A thread yields, and before PendSV runs a time slice or a wake-up changes the ready list | the wrong thread could be rotated | the switch rotates only a thread that is still ready, at the front of its level and has peers; host tests cover the rotation (`YieldRotatesOnlyWithinPriority`) |
| `yield()` inside a critical section | PendSV runs after the lock is released; meanwhile the thread may block | then it is no longer ready and is not rotated; the stale flag is cleared at the next switch |

### Is cooperative scheduling relevant?

Little, for an RTOS. Threads of the same priority share the CPU by time slice or by `yield()`;
the urgent work runs at its own priority and preempts. Thread-Metric's cooperative test measures
`yield()` between five threads of the same priority - the cost of a context switch without a
wake-up. That is useful for comparing the bare switch, not a pattern a control application relies
on. The tests that matter for the FCU are preemptive scheduling, interrupt processing and
synchronization: there rto5s with FreeRTOS' feature set is ahead (preemptive, synchronization)
or within 4 % (interrupt processing).

## OPC UA: the full namespace 0 without RAM

open62541 creates the nodes of namespace 0 at start-up in its heap: with the full namespace
(`UA_NAMESPACE_ZERO=FULL`) that is 2.4 MB of generated code, 1.66 MB of heap in 93 719
allocations and 258 KB of stack - more than the STM32H743 has. Its smaller variants (MINIMAL,
REDUCED) leave most of the specification's nodes out.

rto5s keeps the whole namespace 0 as compact constexpr tables in flash (`ns0_full.hpp`, generated
from `Opc.Ua.NodeSet2.xml`): 247 KB, no RAM, nothing done at start-up. The generic `Node` would
not do (184 bytes; 1 MB for the nodes, 2.6 MB for the references), so namespace 0 has its own
20-byte node and 6-byte reference, and the services see both through `NodeRef`. On the board a
lookup takes 374 cycles, a Read of an attribute 1219, a Browse of the Server object 3032. Details:
[opcua.md](opcua.md#namespace-0).

## TCP: comfort and performance interfaces

The stack itself never copies payload: a received segment stays in its packet buffer, queued on
the connection; a sent segment is built in place and stays in the retransmission ring until it is
acknowledged. The application chooses at the boundary:

| Interface | Copies | For |
|---|---|---|
| `read(span)` / `write(span)` | once, at the boundary | Parsers and protocols (HTTP, WebSocket, Modbus, OPC UA, TLS records) |
| `peek()` + `consume(n)` | none | Data that is only passed on (discard, a download to storage) |
| `allocate()` + `send(PacketRef)` | none (the payload is written into the segment) | Generated data |

Why `read()` copies:

1. **Buffer budget.** All interfaces share one fixed pool (no heap). A buffer that an application
   holds - say a parser waiting for the rest of a request - is one the receive ring and the
   receive reserve are missing; enough of them and ARP and every other connection starve. After
   `read()` the buffer is back at once, so the budget ("RX ring + reserve + one segment per
   connection") stays a `static_assert`.
2. **A byte stream, not segments.** Segment boundaries are arbitrary. Parsers that see one
   contiguous span are simpler and safer than parsers that cross buffer boundaries.
3. **Lifetime.** The application keeps no references into stack buffers.
4. **Uncached DMA memory.** The packet buffers live in the non-cacheable DMA region (H7: D2 SRAM).
   A parser that reads the data more than once (TLS decryption) is faster on a copy in cached RAM.

`peek()` is valid until the next call into the stack; never keep it across `service()`.

Which interface fits:

**Upload to the SD card** (the bytes only pass through): write each received segment straight
from its packet buffer and release it. The SD write is the only copy (the SDMMC DMA reads the
data; on the H7 through a bounce sector, as the card driver does anyway).

```cpp
void pump(Stack::TcpConnection& c, std::uint32_t, bool) noexcept {
    for (auto data = c.peek(); !data.empty(); data = c.peek()) {
        const std::size_t n = file.write(data);   // may take less when the card is busy
        c.consume(n);                             // frees emptied buffers, reopens the window
        if (n < data.size()) {
            break;                                // the rest stays queued: TCP back-pressure
        }
    }
}
```

Unwritten data stays in the receive queue; the window closes by itself and the client waits. Keep
in mind what that costs: every queued segment is a pool buffer. A slow sink should therefore get a
connection with a small window, or copy into its own buffer with `read()`.

**Parsers** (HTTP request line and headers, WebSocket frames, Modbus ADUs, OPC UA chunks, TLS
records): `read()` into the parser's own buffer. The protocol sees a contiguous byte stream, the
pool buffers are free at once, and a message that ends in the middle of a segment needs no
special case.

```cpp
std::array<std::byte, max_adu> rx [[indeterminate]];   // see "C++26" below
const std::size_t n = c.read(std::span(rx).subspan(filled));
filled += n;
if (const auto adu = modbus::frame(std::span(rx).first(filled))) { ... }
```

**Generated data** (a download from flash, a stream of measurements): `allocate()` a segment,
write the payload into it, `send()` it. The bytes are produced where they will be sent; `write()`
is the same with a copy from a span the application already has (constant web resources, a
serialized message).

```cpp
while (c.writable() >= c.mss()) {
    PacketRef seg = c.allocate();
    if (!seg) break;
    const std::size_t n = std::min<std::size_t>(source.remaining(), c.mss());
    if (n == 0) break;
    source.read(seg->append(n), n);      // produced right into the segment
    if (!c.send(std::move(seg))) break;
}
```

**Discard / echo / benchmarks**: `consume(readable())` drops received data without touching it;
echo is a parser case (`read()` + `write()`).

## Ethernet throughput

RMII runs at 100 Mbit/s. With 1460-byte segments the TCP payload rate is at most about
94.9 Mbit/s (preamble, Ethernet/IP/TCP headers and the inter-frame gap take the rest). The
measured rate is bounded by the window: at most `window / round-trip time`. With rto5s' default of
4 segments (5840 bytes) and the ~1.3 ms round trip of a USB Ethernet adapter on Windows, that is
about 36 Mbit/s - the 34 Mbit/s both rto5s and lwIP reach. With 16 segments rto5s sends at
94.9 Mbit/s, line rate (NUCLEO-H743ZI, `performance_comparisons/net_bench.py`).

A window larger than the driver's transmit ring needs care: when the ring is full,
`Stack::send_frame()` drops the frame (`stats().tx_dropped`) and TCP recovers by retransmission
timeouts - which chain with exponential backoff when several segments are missing, and stall the
connection for seconds. Give the driver at least as many TX descriptors as the largest window has
segments (`board::Ethernet<Pool, Rx, Tx>`). Open: back-pressure from the driver into TCP (keep the
segment unsent and retry at the next flush) instead of the drop.

## STM32H743 pitfalls the emulators do not show

Found on the NUCLEO-H743ZI; both affect the FCU revision 3 as well, both are fixed and tested:

- **D2 SRAM clocks.** SRAM1/2/3 (0x3000'0000, `.dma_buffer`) are not clocked after reset
  (RCC_AHB2ENR.SRAM1EN/SRAM2EN/SRAM3EN = 0). The CPU's writes there were lost: the start-up's
  zeroing and the constructors had no effect, the packet pool held power-on garbage, the first
  received frame ended in a bus fault. The start-up's chip hook `rtos_chip_early_init()`
  (`port/stm32h743/src/early_init.cpp`) turns them on before anything is written; the H743
  self-test checks the bits.
- **Shareable memory and LDREX/STREX.** In an MPU region marked shareable, the Cortex-M7 sends
  exclusive accesses to the bus as exclusive transactions; the D2 SRAM behind the AXI-AHB bridge
  answers them with a bus fault. The lock-free block pool faulted at its first allocation. The
  DMA regions are non-cacheable and therefore need no shareability for coherency: they are not
  shareable now (`stm32h7/mpu.hpp`, host test `Cm7Mpu.DmaRegionsAreNotShareableForExclusiveAccesses`).
- **A pended interrupt is a buffered store.** After `NVIC_ISPR` the Cortex-M7 took the interrupt
  only instructions later; code that pends an interrupt and expects it at once needs `dsb; isb`
  (kbench measured ~1100 cycles of drift without them; the Cortex-M33 takes it at once).

## C++26: uninitialized locals are initialized

C++26 gives an automatic variable without initializer an "erroneous" value instead of an
indeterminate one; GCC 16 implements that by initializing it. A local
`std::array<std::byte, 1460> buf;` costs a 1460-byte memset on every call - 29 % of the CPU in the
TCP receive profile of the network benchmark. Large local buffers that are filled before they are
read get the attribute: `std::array<std::byte, 1460> buf [[indeterminate]];`.

## Measuring on the board

- **Cycle counter.** `DWT_CYCCNT` around the measured code; the kbench values include the two
  reads (1 cycle).
- **Network load.** `net/net_load.hpp` times every pass of the polling loop; the cheapest pass is
  the idle cost, the rest of each pass counts as network work.
- **Sampling profiler.** `net/sampling_profiler.hpp`: SysTick samples the interrupted PC at 2 kHz;
  `performance_comparisons/profile.py` maps the samples to functions. It found the memset above.
- **The ST-LINK console** still delivers output of the image before a reflash, also when the port
  is opened anew: `run_hw.py` discards what arrives before the flash and only takes what follows
  the image's own start-up banner.
