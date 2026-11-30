# Your own project and board

This guide shows how a product uses rto5s as its base: as a CMake subproject, with its own board package, its own selection of services and its own certificates. The [`fcu_net` example](examples.md#fcu_net-a-complete-network-product) is the template for the firmware itself.

## 1. Project layout

```
my_product/
  CMakeLists.txt
  CMakePresets.json
  rto5s/                  git submodule (or FetchContent)
  board/                  your board package (only if it is not the FCU)
    CMakeLists.txt
    include/board/my_board.hpp
    src/my_board.cpp
  src/
    main.cpp              kernel, threads, network thread, services
    app/...               your application
  web/                    optional: web app for the HTTPS server
```

## 2. CMake

rto5s detects that it is a subproject and then builds only its libraries: no example firmware, no tests (`RTOS_BUILD_EXAMPLES` defaults to `OFF`). Without the SSH log terminal, `set(RTOS_SSH OFF)` before `add_subdirectory(rto5s)` saves about 70 KB of flash ([networking](networking.md#ssh-log-terminal)).

```cmake
cmake_minimum_required(VERSION 3.28)
project(my_product LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_subdirectory(rto5s)        # rtos_kernel, rtos_tls, rtos_opcua, chip and FCU board packages
add_subdirectory(board)        # rtos_board_my_board (skip this on the FCU: use rtos_board_fcu)

rtos_add_firmware(my_product
    SOURCES src/main.cpp src/app/control.cpp
    LIBRARIES rtos_board_my_board rtos_tls rtos_opcua my_certs)
```

The targets you link:

| Target | Brings in |
|---|---|
| `rtos_kernel` | the headers (kernel, net, modbus, opcua, usb) and the contract flags `-fcontracts -fcontract-evaluation-semantic=…`. Every other rto5s target depends on it. |
| `rtos_stm32h563` | chip drivers and the linker script; pulls in the CPU port `rtos_port_cm33` and the shared drivers `rtos_stm32` |
| `rtos_stm32h743` | the same for the STM32H743 (CPU port `rtos_port_cm7`) |
| `rtos_stm32g431` | the same for the STM32G431 (CPU port `rtos_port_cm4`); `RTOS_STM32G431_PACKAGE` names the package of the board's chip (e.g. `UFQFPN48` for an STM32G431CBU6) |
| `rtos_board_fcu` | the FCU board package (only when you build for the FCU): revisions 1/2 in an STM32H563 tree (`boards/fcu`), revision 3 in an STM32H743 tree (`boards/fcu_rev3`) - the same target, `board/fcu.hpp` and `board/chip.hpp` (CPU port, `RTOS_BOARD_BIND_KERNEL`, Ethernet, RNG, `hclk_hz`) |
| `rtos_tls` | TLS, HTTPS, WebSocket (wolfSSL glue, static pool tracking) |
| `rtos_opcua` | the OPC UA server |
| `rtos_wolfssl` | wolfSSL/wolfCrypt (fetched by CMake, configured by `third_party/wolfssl/user_settings.h`) |

`rtos_add_firmware(<name> SOURCES … LIBRARIES … [FLASH_DATA_START <address>])` creates `<name>.elf` with the chip's startup code and linker script, plus `.bin` and `.map`. `FLASH_DATA_START` keeps the flash from that address to the end free for data such as a littlefs volume; the link fails if the image grows into it.

### Toolchain and presets

Use the rto5s toolchain files and copy the structure of [CMakePresets.json](../CMakePresets.json):

```json
{
  "version": 6,
  "configurePresets": [
    { "name": "gcc16", "hidden": true, "generator": "Ninja",
      "cacheVariables": { "RTOS_GCC_ROOT": "C:/opt/msys64/ucrt64" },
      "environment": { "PATH": "C:/opt/msys64/ucrt64/bin;$penv{PATH}" } },
    { "name": "board", "inherits": "gcc16", "binaryDir": "${sourceDir}/build/board",
      "toolchainFile": "${sourceDir}/rto5s/cmake/arm-none-eabi.cmake",
      "cacheVariables": { "CMAKE_BUILD_TYPE": "MinSizeRel", "RTOS_CONTRACT_SEMANTIC": "quick_enforce" } }
  ],
  "buildPresets": [ { "name": "board", "configurePreset": "board" } ]
}
```

One build tree builds for one chip: the cache variable `RTOS_CHIP` (`stm32h563`, the default, `stm32g431` or `stm32h743`) selects the CPU flags (Cortex-M33, Cortex-M4 or Cortex-M7) for everything in the tree, wolfSSL and littlefs included. The toolchain sets those flags, `-fno-exceptions -fno-rtti` and `nano.specs`. rto5s stops the configure step for any compiler other than GCC 16 or newer. Always build through a preset (`cmake --build --preset board`): the preset puts the GCC DLLs on the PATH.

Set `RTOS_CONTRACT_SEMANTIC` to `quick_enforce` on the target. A violated precondition then traps at once, and no library code for reporting is linked.

## 3. Board package

A board package is a small static library that knows the pins, the clock tree and the external chips. Copy [boards/fcu](../boards/fcu) and adapt it:

```cmake
# board/CMakeLists.txt
add_library(rtos_board_my_board STATIC src/my_board.cpp)
target_include_directories(rtos_board_my_board PUBLIC include)
target_link_libraries(rtos_board_my_board PUBLIC rtos_stm32h563)
```

The interface that the examples and the self-test use ([boards/fcu/include/board/fcu.hpp](../boards/fcu/include/board/fcu.hpp)):

| Function | Does |
|---|---|
| `board::init()` | clock tree in the order RM0481 requires (voltage scale → flash wait states → PLL), MPU (flash, RAM, non-cacheable DMA region), ICACHE, LED, console UART. First call in `main()`. |
| `board_early_init()` | weak hook, called by `Reset_Handler` before .data/.bss/constructors (register writes only); on FCU revision 2 (CH224K, no UCPD) it switches the UCPD dead-battery pull-downs (PB13/PB14) off |
| `board::init_ethernet()` | RMII pins and the PHY reset pulse, before `Ethernet::init()` |
| `board::mac_address()` | a unique, locally administered MAC from the 96-bit device UID |
| `board::clocks` | the clock tree (`rcc::ClockTree`): PLL1, prescalers; every frequency (`pclk1_hz()`, `timer1_hz()`, `pll1_q_hz()` …) as a compile-time constant |
| `board::phy_address`, `board::sysclk_hz` | constants for the drivers |
| `board::print…()`, `board::flush()` | polled console output, safe in fault handlers |

Take every hardware fact (addresses, bits, alternate functions, IRQ numbers) from the STM32H563 SVD, RM0481 and the datasheet, never from memory. `python tools/svd.py STM32H563.svd <PERIPHERAL> [REGISTER] [FIELD]` prints them.

Pins are named by their peripheral signal, not by an AF number: `gpio::alternate({GpioPort::D, 8}, Signal::USART3_TX)`, `gpio::analog({GpioPort::A, 4}, Signal::ADC1_INP18)`. The AF number comes from ST's pin database ([pin_functions.hpp](../port/stm32h563/include/rtos/port/stm32h5/pin_functions.hpp), generated by `tools/gen_pin_functions.py` from the STM32CubeMX database). A pin without that function, or a pin the LQFP100 package lacks, does not compile.

Peripheral configurations are compile-time values. The compiler computes the register values and rejects impossible ones:

```cpp
constexpr h5::UartConfig tmc_bus{.kernel_hz = board::clocks.pclk1_hz(), .baud = 115'200, .half_duplex = true};
h5::BufferedUart<h5::UsartId::Uart5, tmc_bus> tmc_uart;          // BRR computed and range-checked
using Sensors = h5::I2cMaster<h5::I2cId::I2c4, {.kernel_hz = board::clocks.pclk3_hz(),
                                               .cpu_hz = board::sysclk_hz, .bus_hz = 400'000}>;   // TIMINGR
```

A baud rate the kernel clock cannot produce within 2 %, or an I2C timing outside the bus specification, stops the build with a `static_assert` message.

Bring the board up in this order:

1. `fcu_demo` compiled against your board package: the console prints and the LED blinks.
2. `fcu_selftest`: `SELFTEST RESULT: PASS` proves the CPU port, SysTick and interrupt priorities.
3. The network firmware.

A different STM32H5 part with the same peripherals needs only its own linker script. A different MCU needs its own chip package under `port/` and a CPU port that satisfies `rtos::CpuPort`. Peripheral IP it shares with the H5 or G4 comes from `port/stm32` (`rtos::port::stm32`): the chip only binds the instances (address, clock gate, IRQ, kernel clock), as [port/stm32g431](../port/stm32g431) does. A Cortex-M core shares everything but the context switch with the existing ports (`port/cortex_m`).

### STM32H743 boards

[port/stm32h743](../port/stm32h743) is the chip package of the FCU revision 3 (STM32H743VIT6, LQFP100) and of the NUCLEO-H743ZI (STM32H743ZIT6, LQFP144: `RTOS_STM32H743_PACKAGE`, the pin database is filtered for it as on the G431). It runs the FCU firmware (Ethernet, USB OTG_FS, SDMMC, timers, I2C, SPI, FDCAN) on the Cortex-M7 port ([port/cortex_m7](../port/cortex_m7): the ARMv7-M context switch of the M4 port plus the L1 caches). Build with `RTOS_CHIP=stm32h743` (preset `arm-h743` for the emulators). The clock tree supplies the core from the LDO (the H743 has no SMPS), selects VOS1 and runs PLL1 from the HSI or an HSE up to 400 MHz CPU, 200 MHz HCLK and 100 MHz on the APBs; 480 MHz (VOS0, silicon revision V) is not supported yet. The RAM is split: `.data`/`.bss` go to the AXI SRAM (512 KB, every bus master), the main stack to the DTCM (CPU only), DMA buffers (`RTOS_DMA_BUFFER`) to the D2 SRAM, whose clocks the start-up turns on first (`rtos_chip_early_init()`) and which the MPU makes non-cacheable and non-shareable (shareable, the Cortex-M7's LDREX/STREX there end in a bus fault): [Performance](performance.md#stm32h743-pitfalls-the-emulators-do-not-show). The data cache is off until the firmware enables it (`cm7::cache::enable_dcache()`); a DMA buffer in cacheable memory then needs `cache::clean()`/`cache::invalidate()` (32-byte lines) or a non-cacheable MPU region. The Cortex-M7 has no stack limit register: size the thread stacks from the deepest call path. [apps/selftest/stm32h743](../apps/selftest/stm32h743) shows the minimal bring-up (caches, clock tree, console pins, USART3); [boards/fcu_rev3](../boards/fcu_rev3) the full one of the FCU revision 3 (MPU, caches, HSE 25 MHz, Ethernet, SD card), on which [apps/net](../apps/net) runs unchanged (`board/chip.hpp`).

### STM32F103 boards

[port/stm32f103](../port/stm32f103) is the chip package of the STM32F103x8/xB (medium density,
LQFP48: C8T6/CBT6) on the Cortex-M3 ([port/cortex_m3](../port/cortex_m3): the ARMv7-M context
switch of the M4 port without FP frame). Build with `RTOS_CHIP=stm32f103` (preset `arm-f103` for
the emulators); the linker script is the xB's (128 KB flash, 20 KB RAM), an x8 board sets
`RTOS_STM32F103_LINKER_SCRIPT`. The F1 peripherals are the first generation and have their own
drivers with the interface of the shared ones: GPIO/AFIO ([gpio.hpp](../port/stm32f103/include/rtos/port/stm32f1/gpio.hpp):
pins by signal name from ST's pin database; instead of AF numbers the AFIO_MAPR remap fields, whose
values are intersected over the pin list at compile time - two signals that need different
TIM3_REMAP values do not compile; PA15/PB3/PB4 switch JTAG off and keep SWD, PA13/PA14 the whole
debug port), USART, I2C master (with the silicon errata recovery, see [errata](errata.md)), bxCAN
(the frame and status types of the FDCAN driver), DMA1 (the request names its fixed channel, the
interface of the G4's DMA driver; WS2812 on TIM1_CH1 with `Tim1Up` as in `apps/stm32f103/drivers_check.cpp`)
and IWDG; the timers TIM1-4 are the shared driver
(PWM, time base, encoder interface). The clock tree runs the PLL from the HSI (up to 64 MHz) or an
HSE crystal/oscillator up to 72 MHz, APB1 up to 36 MHz; `configure_clocks()` returns false when the
HSE does not start. The Cortex-M3 has no FPU and no stack limit register: size the thread stacks
from the deepest call path - with 20 KB RAM every byte counts. [apps/selftest/stm32f103](../apps/selftest/stm32f103)
shows the minimal bring-up (clock tree, console pins, USART1).

### STM32G431 boards

[port/stm32g431](../port/stm32g431) is a chip package without a board: the board package (clock tree with the board's HSE, pins, console) comes with the product. Build with `RTOS_CHIP=stm32g431` (preset `arm-g431` for the emulators) and set `RTOS_STM32G431_PACKAGE`; the pin database then rejects pins and functions the package lacks (the LQFP48 has no PC4, PC6, PC10, PC11; the UFQFPN48 has them). The clock tree runs the PLL from HSI16 or HSE up to 170 MHz (range 1 boost mode above 150 MHz, wait states from ST's table). The G431 has no data cache, so DMA buffers need no special section; its DMA is DMA1/DMA2 behind the DMAMUX (`stm32g4::DmaChannel`, the same interface as the H5's GPDMA driver). The Cortex-M4 has no stack limit register: size the thread stacks from the deepest call path. [apps/selftest/stm32g431](../apps/selftest/stm32g431) shows the minimal bring-up (clock tree, console pins, USART).

## 4. The firmware: putting the services together

Start from [apps/net/main.cpp](../apps/net/main.cpp) and delete what you don't need. The fixed pattern:

```cpp
// kernel
struct KernelConfig : rtos::DefaultConfig { static constexpr std::size_t max_threads = 6; };
using Kernel = rtos::Kernel<rtos::port::cm33::Cm33Port, KernelConfig>;
Kernel kernel;
RTOS_CM33_BIND_KERNEL(kernel)

// network: pool, driver, stack, services (all static)
RTOS_DMA_BUFFER Pool packet_pool;
RTOS_DMA_BUFFER Ethernet ethernet{packet_pool, board::mac_address(), board::phy_address};
Stack stack{packet_pool};
net::NetRuntime<Stack> runtime{stack};
// ... DhcpClient, MdnsResponder, HttpsServer, ModbusTcpServer, OpcUaServer ...

// the one network thread: attach, init, start, runtime.add(), loop
void net_main(void*);

// driver interrupts wake the network thread
extern "C" void ETH_IRQHandler() noexcept {
    if (ethernet.irq()) kernel.notify_from_isr(net_tcb, slot_wake, 1, rtos::NotifyAction::SetBits);
}

int main() {
    board::init();
    Port::configure(board::sysclk_hz, 1000);
    kernel.create_thread(net_tcb, {.name = "net", .entry = &net_main, .stack = net_stack, .priority = 8});
    kernel.create_thread(control_tcb, {.name = "control", .entry = &control_main, .stack = control_stack, .priority = 4});
    kernel.start();
}
```

Choosing the pieces:

| You want | Add | Details |
|---|---|---|
| an address | `DhcpClient` (+ optional static fallback via `stack.claim_address`) | [networking](networking.md) |
| a name in the LAN | `MdnsResponder{stack, "my-device"}` | |
| wall-clock time | `SntpClient`, `DnsResolver` | |
| a web UI | `HttpsServer` with `HttpResource`s from `#embed`, WebSocket handler | [networking](networking.md#https-and-websocket) |
| Modbus TCP | `RegisterBank` + `ModbusTcpServer` | [modbus](modbus.md) |
| OPC UA | `constexpr` address space + `OpcUaServer` | [opcua](opcua.md) |
| a USB serial port, Modbus RTU over USB, Ethernet over USB | `usb::Device` with `CdcAcm`, `RtuService`, `CdcNcm` + `DhcpServer` | [usb](usb.md) |
| your own TCP protocol | a session class for `TcpServer` | [networking](networking.md#your-own-server) |
| periodic work next to the services | a struct with `service()` / `next_deadline()` | `AppTasks` in `fcu_net` |

### Where application code runs

- **Control loops, drivers, anything that blocks or computes for long:** own threads with a higher priority than the network thread (a lower number). They must not call network objects directly.
- **Data shared with the protocols:** the `RegisterBank` with `Kernel::Lock` (one short lock per request), a `MessageQueue`, or `Kernel::notify` to wake the network thread.
- **Short work that touches network objects** (broadcast a WebSocket status, react to a link change): a service in the network thread.

### Nothing used twice: compile-time resource checks

Each driver checks its own configuration; whether two drivers claim the same resource is the product's to check, once, where it lists its hardware. The drivers name what they occupy, `rtos::distinct()` ([distinct.hpp](../include/rtos/distinct.hpp)) compares at compile time:

| Resource | Identity |
|---|---|
| Timer, U(S)ART, I2C, SPI, UCPD | `::base` (the instance's base address, whichever driver uses it: `Timer`, `MicrosecondTimer`, `Usart`, `BufferedUart`, ...) |
| DMA | `DmaChannel::id`: the GPDMA1 channel (STM32H5), the stream (STM32H7: DMA1 0-7, DMA2 8-15); `Ucpd::rx_dma`/`tx_dma` |
| EXTI | `ExtiLine::line` (= the pin number) |
| I2C device | `(::bus::base, ::address)` |
| Pins | `gpio::pins_distinct(lists...)`; the board package's lists are `board::pins::*` |

```cpp
static_assert(rtos::distinct(std::array{ScaleReady::line, SupplyAlert::line, Diag1::line}), "two EXTI interrupts on one line");
static_assert(rtos::distinct(std::array{MotorPwm::base, StepTimer::base}), "a timer used twice");
static_assert(rtos::distinct(std::array{StepDma::id, LedDma::id, Ucpd::rx_dma::id, Ucpd::tx_dma::id}), "a DMA channel twice");
static_assert(rtos::distinct(std::array{board::Console::base, MotorUart::base}), "a U(S)ART twice");
using BusAddress = std::pair<std::uintptr_t, std::uint8_t>;
static_assert(rtos::distinct(std::array{BusAddress{Tof::bus::base, Tof::address},
                                        BusAddress{Color::bus::base, Color::address}}), "two devices, one address");
static_assert(gpio::pins_distinct(board::pins::base, board::pins::ethernet, app_pins), "a pin in two lists");
```

- Every resource has exactly one owner; sharing (one timer for two drivers, several devices behind one chip select) is not modelled. An I2C bus is not a resource of its devices, its addresses are.
- **EXTI:** one pin per line number. The line's EXTICR field selects a single port, so PB5 and PC5 cannot both raise an interrupt, and the second `init()` takes the line from the first without a word.
- **Pins:** `configure<Pins>()` rejects contradictions within one list; `pins_distinct()` checks the lists of the board package and the product against each other.
- Two interrupt handlers for one IRQ are already a link error (two definitions of the same symbol).
- Resources that exist only in one revision go into the check only there, like the FCU's revision-dependent lists in its `src/hardware.hpp`.

## 5. Certificates

HTTPS needs a server certificate and key. OPC UA needs an RSA-2048 application certificate whose SubjectAltName carries the ApplicationUri, plus the CA certificate that client certificates must chain to. The firmware embeds DER files: `server.der`, `server.key.der`, `opcua.der`, `opcua.key.der`, `ca.der`.

There are two ways:

- **Your product's own mechanism** (recommended for products): generate or provision the files with your build tool, put them in a directory and give the firmware target `--embed-dir=<that directory>`. rto5s needs nothing else.
- **The rto5s default:** `rtos_certificates()` runs [tools/make_certs.py](../tools/make_certs.py) at configure time. It checks the certificates strictly against the CA and issues them again only when they are missing, about to expire, or name another host, IP or ApplicationUri:

  ```cmake
  rtos_certificates(my_certs DIR ${CMAKE_SOURCE_DIR}/certs
                    HOST my-device.local IP 192.168.1.50 OPCUA_URI urn:my-company:my-device)
  ```

  The CA comes from `RTOS_CA_CERT` / `RTOS_CA_KEY` (cache or environment). Without them, a local test CA is created in the directory. The rto5s examples use this way.

Keep certificate directories out of version control: the development keys are not encrypted. See [Security](security.md).

## 6. Sizing memory

All limits are compile-time constants. Size them from the numbers the firmware prints rather than by guesswork:

| What | Where | Measured by |
|---|---|---|
| packet buffers | `PacketPool<N>` | `static_assert` budget: RX ring + receive reserve + one segment per TCP connection |
| TCP connections, listeners, UDP sockets | `NetConfig` | count your servers and clients |
| wolfSSL pool | bucket sizes and counts in `TlsServerContext::init` | `tls: pool peak …` every 10 s (`tls_memory.hpp`), the failure counter must stay 0 under full load |
| HTTPS sessions, OPC UA sessions, Modbus clients | template arguments | |
| thread stacks | stack arrays | frames along the deepest path (`arm-none-eabi-objdump -d`, `sub sp`); RSA-2048 needs ~13.5 KB |
| subscriptions | `rtos/opcua/subscriptions.hpp` limits | |

## 7. Testing your product

- **Host tests:** link your application logic against `rtos_kernel` and build it with the host toolchain ([cmake/gcc-host.cmake](../cmake/gcc-host.cmake)). The rto5s fixtures in `tests/` (`net_fixture.hpp`, `usb_fixture.hpp`, `opcua_service_harness.hpp`) show how to drive the stack without hardware.
- **Emulation:** if your board is close to the FCU, add your peripherals to the Renode platform ([emulation/renode](../emulation/renode)) and reuse `emulation/run.py` and `emulation/net_test.py`.
- **Board:** run the self-test first, then your firmware.
