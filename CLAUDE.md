# Project rules – rto5s

## No legacy baggage (binding)
- **Exactly one compiler: GCC 16 or newer**, for the host (x86_64-w64-mingw32) and the target (arm-none-eabi). CMake aborts on any other compiler.
- **Exactly one language standard: C++26** (`-std=c++26 -fcontracts`).
- **No compat layers.** No fallbacks or shims for older standards, older compiler versions, or other compilers (MSVC, Clang, GCC < 16). No `#if __cpp_…`/`__has_include` branches that simulate a missing feature, no polyfills, no compiler-specific CMake branches (`if(MSVC)` etc.).
- Use standard features directly: `pre()`/`post()`/`contract_assert` (C++26 contracts), `std::inplace_vector`, Concepts, `std::span`, and so on.
- If a feature is missing or broken, update the compiler. Never re-implement the feature in the project.

## Regression tests (binding)
- A fix that is not obvious, because the bug came from a combination of individual causes, always gets an automated regression test. The test must fail without the fix (check this once) and pass with it.
- The test sits where the bug can occur: host test, on-target self-test in the emulators (with an emulator model that behaves like the hardware as measured), or a web UI test. The comment names the combination of causes.

## Workarounds for compiler bugs
A workaround is allowed only when it
1. is as narrow as possible (preferably a single build flag, no code change),
2. is commented where it applies, with the symptom and the removal condition,
3. is listed here.

| Workaround | Location | Symptom | Remove when |
|---|---|---|---|
| In `noexcept` functions, preconditions are written as `contract_assert(...)` as the first statements of the body instead of `pre(...)` | all headers (comment in `CMakeLists.txt`) | GCC 16.2: `noexcept` + `pre()`/`post()` + `-fno-exceptions` ICEs or **silently miscompiles** as soon as anything with a destructor is involved (RAII locals, by-value parameters: a moved-in `PacketRef` arrived empty in the callee). The flag workarounds don't help: `-fcontracts-definition-check=off -fcontracts-client-check=all` breaks by-value parameters, and `-fexceptions` pulls the unwinder and `malloc` into the image | This compiles with `-std=c++26 -fcontracts -fno-exceptions -Os` and returns 0: `struct R{int*p; R(int*q):p(q){} R(R&&o)noexcept:p(o.p){o.p=nullptr;} ~R(){}}; [[gnu::noinline]] bool f(R r) noexcept pre(r.p){return r.p;} int main(){int x; return f(R(&x))?0:1;}` — then convert back to `pre()` |

## Toolchain
- GCC 16 (x64 and arm-none-eabi): `C:\opt\msys64\ucrt64\bin`
- QEMU with the `fcu` machine: `C:\opt\qemu-stm32h5` (built by `emulation/qemu/build-qemu.sh`)
- Renode: `C:\opt\renode`
- Build only through `CMakePresets.json` (`cmake --preset host|arm|board`, `cmake --build --preset ...`, `ctest --preset host|arm`); the presets put the toolchain on the PATH (`cmake --build build/host` fails silently: missing GCC DLLs).
- `arm` = firmware for the emulators (emulation network settings, emulator tests), `board` = firmware for the real FCU, `arm-g431` = STM32G431 firmware and its emulator tests, `arm-h743` = STM32H743 firmware and its emulator tests (the FCU revision 3 board package `boards/fcu_rev3` included; its emulation network settings mirror `arm`'s), `arm-f103` = STM32F103 firmware (Cortex-M3) and its emulator tests, `arm-f407` = STM32F407 firmware (Cortex-M4F) and its Renode test. One chip per build tree (`RTOS_CHIP` selects the CPU flags). Emulation-only values belong in the `arm` preset's cache variables (e.g. `RTOS_NET_*`), never as constants in firmware code.
- Linux (AddressSanitizer, AFL++; MinGW has neither): Docker image `rto5s-fuzz` from `tools/fuzz/Dockerfile` (GCC 16 + AFL++), presets `linux-asan` (all host tests + `fuzz_replay_*`) and `linux-afl` (harnesses in `tests/fuzz`), campaigns with `tools/fuzz/run.sh` - see `docs/fuzzing.md`. They keep their own test CA in the build tree: never point them at `certs/`.
- Version control: git, branch `main`. Commit finished, tested steps; end messages with the Co-Authored-By line.
- Text files use LF (`.gitattributes`); keep the user's `task.md` as is.

## Emulation (QEMU machine `fcu`, Renode `emulation/renode/fcu.repl`)
- Every change to kernel, port, chip, or board must pass `ctest --preset arm` (self-test in both emulators, network test `net_renode` in Renode over TAP) in addition to `ctest --preset host`; changes to the kernel, `port/cortex_m`, `port/stm32`, the Cortex-M4 port or the STM32G431 also `ctest --preset arm-g431` (G431 self-test in both emulators); changes to the kernel, `port/cortex_m`, `port/stm32`, the Cortex-M4/M7 ports, the STM32H743 or the FCU revision 3 board also `ctest --preset arm-h743` (H743 self-test in both emulators, `net_renode` of `fcu_net` on the FCU revision 3 in Renode over TAP, `usb_renode`: the USB2_OTG_FS driver against a scripted host in Renode); changes to the kernel, `port/cortex_m`, `port/stm32`, the Cortex-M4/M3 ports or the STM32F103 also `ctest --preset arm-f103` (F103 self-test in both emulators); changes to the kernel, `port/cortex_m`, `port/stm32`, the Cortex-M4 port or the STM32F407 also `ctest --preset arm-f407` (F407 self-test in Renode only: there is no QEMU machine for the F407 yet - the one exception to "both emulators"; add one before the F407 gets drivers that Renode cannot model). `net_renode` reports *skipped* without the TAP adapter (`emulation/renode/setup-tap.ps1`); a skip doesn't count as a pass for network changes.
- Test certificates (`certs/`, from `tools/make_certs.py`) are for development only and never go into version control.
- The server certificate is signed by the project CA `rtoosCA` (`RTOS_CA_CERT`/`RTOS_CA_KEY` in CMakePresets.json, in the user's OneDrive certificates folder; profile in `tools/make_ca.py`: ECDSA P-256, RFC 5280 strict, name-constrained to `.local` and private IPv4 nets). The CA key is only read by openssl in place: never copy or print it. The TLS chain is ECDSA P-256, no strictness exceptions in tests.
- OPC UA tests ported from open62541 carry `// open62541: <file> <test>`; every other open62541 test needs a reason in `tests/open62541/rules.tsv`. After OPC UA changes run `tools/open62541_catalog.py <open62541>/tests` and commit the regenerated `catalog.md`.
- RSA exists only for OPC UA (SecurityPolicy Basic256Sha256 requires RSA-2048): the OPC UA application certificate (`certs/opcua.*`) is RSA-2048, signed by rtoosCA. wolfSSL is built with RSA (`user_settings.h`), TLS never offers it. OPC UA client certificates must chain to rtoosCA (name constraints: DNS names under `.local`); SecurityPolicy None is read-only.
- Hardware facts (addresses, bits, reset values, IRQ numbers) come from the SVD / reference manual (STM32F103: RM0008 rev 21 and ST's stm32f103xb.h, limits from the datasheet DS5319; STM32H563: RM0481; STM32G431: RM0440 - its SVD describes the whole G4 family, which instances and IRQs the G431 has comes from ST's stm32g431xx.h; STM32H743: RM0433, ST's SVD v2.4 from STM32CubeProgrammer, IRQs and memory map from ST's stm32h743xx.h, clock and flash limits from ST's HAL/LL and the STM32CubeMX database - where they disagree, the stricter value; STM32F407: RM0090 Rev 22, ST's SVD from STM32CubeProgrammer (it lacks the FLASH interrupt at position 4 and PWR_CR.VOS - both from RM0090), limits from the datasheet DS8626 Rev 12 and the STM32CubeMX RCC model, errata ES0182 Rev 19), never from memory. Pin functions come from ST's pin database (`pin_functions.hpp`, `tools/gen_pin_functions.py`): pins are configured by signal name, never by AF number. Chip code, Renode platform, and QEMU model must agree.
- An emulator gap is fixed in the emulator model where possible. If it can't be fixed there, the self-test reports the feature as `UNSUPPORTED` and the runner allows exactly that feature for that emulator (`--allow-unsupported`). Never weaken a test.
- Known gaps: Renode does not enforce PSPLIM. A thread stack overflow there corrupts memory silently, and stack painting misses frames that are not written densely (wolfCrypt's `sp_2048_mod_exp_32`: 8.6 KB). Size thread stacks from the frames (`arm-none-eabi-objdump -d`, `sub sp`) along the deepest path, and keep large buffers of single-threaded code static.
- Timing: both emulators run 250 MIPS (CPI 1) at the firmware's 250 MHz SYSCLK. Renode uses `PerformanceInMips`; QEMU uses `-icount shift=2,sleep=off` (set by `emulation/run.py`; without it Windows host timers make SysTick lose periods). `DWT_CYCCNT` values from emulators are instruction counts, not hardware cycles; never quote them as hardware performance.
- QEMU model changes: edit `emulation/qemu/{hw,include}` and the build patch `patches/0001-*.patch`, then rebuild (`build-qemu.sh`, or incrementally in `build/qemu/src/build` with `make && make install`).

## Port structure
- Peripheral IP that several chips share (same registers in both SVDs) has one driver in `port/stm32` (`rtos::port::stm32`), parameterized by a hardware description (address, clock gate, IRQ, kernel clock); the chip namespaces (`stm32h5`, `stm32g4`, `stm32h7`, `stm32f1`) bind their instances and keep their public names. Only IP that differs gets a chip driver (H5 SPI vs. G4 SPI, GPDMA vs. DMA/DMAMUX; the F1's first-generation GPIO/AFIO), with the shared driver's interface where the IP allows it (the F1 timers use the shared driver). The first-generation USART and I2C that the F1 and F4 share live in `port/stm32` too, in namespace `stm32::v1` (`usart_v1.hpp`, `i2c_v1.hpp`: the names clash with the newer drivers'), bxCAN and IWDG as `stm32/bxcan.hpp`, `stm32/iwdg.hpp`; what differs per chip is in the hardware description (FREQ limit, LSI bounds, spurious BERR on the F4) or a policy (the I2C bus recovery's GPIO).
- What ARMv7-M and ARMv8-M share lives in `port/cortex_m`; the CPU ports (`cortex_m33`, `cortex_m4`) contain only the context switch and what their architecture adds.

## Network architecture
- Everything network runs in one thread: `NetRuntime` (stack poll, services, flush). New servers are services added to the runtime; TCP servers implement a `TcpSession` for `TcpServer` instead of their own connection handling.
- Several interfaces: drivers satisfy `NetDriver` and are `attach`ed to the stack; services take an `InterfaceId` where it matters (DHCP, sending broadcasts) and react to `NetEventHandler` events instead of polling.
- Which interfaces a server, listener or socket serves is an `InterfaceSet` parameter, default all; never hard-code one interface for a service that could run on several.
- Fairness in the single network thread (service.hpp): foreground work (`service()`, TCP/UDP callbacks) must be short and bounded. Expensive work (TLS handshakes, large responses) is background work in bounded steps (`BackgroundSession`), and large downloads use `set_bulk()` connections. Every fairness rule is backed by a host test that checks the transmit order (`https_fairness_test.cpp`).

## Embedded rules
- No heap at run time, no exceptions, no RTTI on the target. Contract semantic on the target: `quick_enforce`.
- Large local buffers that are filled before they are read get `[[indeterminate]]`: C++26 (GCC 16) initializes uninitialized locals, a memset per call (docs/performance.md).
- Performance figures come from real hardware (`performance_comparisons/run_hw.py`, NUCLEO-H743ZI), never from the emulators: they count instructions, not cycles.
- Hardware access only through ports that satisfy a concept (`rtos::CpuPort`); the kernel stays testable on the host.
- **Compile-time configuration (binding):** a peripheral's configuration is a template argument (a structural config struct, e.g. `UartConfig`, `I2cConfig`, `rcc::ClockTree`). Register values, dividers and prescalers are computed at compile time and checked against the RM0481/specification limits with `static_assert`; at run time the driver only writes constants. Kernel clock frequencies come from the board's `ClockTree` (`board::clocks.pclk1_hz()` ...), never from run-time variables. The computations are `constexpr` functions with host tests (`tests/port_config_test.cpp`); every driver template is instantiated in `apps/drivers_check.cpp`.
