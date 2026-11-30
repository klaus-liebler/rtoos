# Comparison programs: rto5s against the projects it is modeled after (README.md).
# Configure with -DRTOS_PERFCMP=ON; the sources of the other projects come from
# performance_comparisons/fetch_sources.py (pinned commits, build/perfcmp_src, not versioned).
# STM32H563 (presets perfcmp, perfcmp-lean): everything. STM32H743 (preset perfcmp-h743, also on
# a NUCLEO-H743ZI): the kernel benchmarks (kbench, footprint, Thread-Metric).
set(RTOS_PERFCMP_SRC "${PROJECT_SOURCE_DIR}/build/perfcmp_src" CACHE PATH
    "Sources of the comparison projects (performance_comparisons/fetch_sources.py)")
set(RTOS_FREERTOS_DIR "${RTOS_PERFCMP_SRC}/FreeRTOS-Kernel")
if(NOT EXISTS "${RTOS_FREERTOS_DIR}/tasks.c")
    message(FATAL_ERROR "RTOS_PERFCMP: run performance_comparisons/fetch_sources.py first (${RTOS_FREERTOS_DIR})")
endif()

if(RTOS_CHIP STREQUAL "stm32h563")
    set(PERFCMP_CPU_HZ 250000000)
    set(PERFCMP_FREERTOS_PORT ARM_CM33_NTZ)
    set(FREERTOS_PORT ${RTOS_FREERTOS_DIR}/portable/GCC/ARM_CM33_NTZ/non_secure)
    set(FREERTOS_PORT_SOURCES ${FREERTOS_PORT}/port.c ${FREERTOS_PORT}/portasm.c)
elseif(RTOS_CHIP STREQUAL "stm32h743")
    set(PERFCMP_CPU_HZ 400000000)
    # the Cortex-M7 r1p1 of the STM32H7 runs FreeRTOS' ARM_CM4F port (ARM_CM7/r0p1 is for r0p1)
    set(PERFCMP_FREERTOS_PORT ARM_CM4F)
    set(FREERTOS_PORT ${RTOS_FREERTOS_DIR}/portable/GCC/ARM_CM4F)
    set(FREERTOS_PORT_SOURCES ${FREERTOS_PORT}/port.c)
else()
    message(FATAL_ERROR "RTOS_PERFCMP: STM32H563 or STM32H743 only (RTOS_CHIP ${RTOS_CHIP})")
endif()

# Caches off (Cortex-M7): kernel images get caches_off.cpp, which switches I- and D-cache off
# right after board::init().
option(RTOS_PERFCMP_CACHES_OFF "Cortex-M7: measure with I- and D-cache off" OFF)
set(PERFCMP_EXTRA_SOURCES "")
if(RTOS_PERFCMP_CACHES_OFF)
    set(PERFCMP_EXTRA_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/kernel/caches_off.cpp)
endif()

# Lean variant (preset perfcmp-lean): rto5s with the feature set of the FreeRTOS configuration,
# i.e. without contract checks (RTOS_CONTRACT_SEMANTIC=ignore) and per-thread run statistics.
option(RTOS_PERFCMP_LEAN "rto5s comparison images without run statistics" OFF)
if(RTOS_PERFCMP_LEAN)
    rtos_add_firmware(perfcmp_rto5s_kbench_lean SOURCES ${PROJECT_SOURCE_DIR}/apps/kbench/main.cpp
                      ${PERFCMP_EXTRA_SOURCES} LIBRARIES rtos_board_fcu)
    target_compile_definitions(perfcmp_rto5s_kbench_lean PRIVATE RTOS_KBENCH_RUN_STATISTICS=0)
endif()

# ---- kernel: rto5s kbench (apps/kbench) and its FreeRTOS counterpart -------------------------
rtos_add_firmware(perfcmp_rto5s_kbench SOURCES ${PROJECT_SOURCE_DIR}/apps/kbench/main.cpp ${PERFCMP_EXTRA_SOURCES}
                  LIBRARIES rtos_board_fcu)
add_library(perfcmp_freertos STATIC
    ${RTOS_FREERTOS_DIR}/tasks.c ${RTOS_FREERTOS_DIR}/queue.c ${RTOS_FREERTOS_DIR}/list.c
    ${FREERTOS_PORT_SOURCES} ${RTOS_FREERTOS_DIR}/portable/MemMang/heap_4.c)
target_include_directories(perfcmp_freertos PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/kernel ${RTOS_FREERTOS_DIR}/include ${FREERTOS_PORT})
target_compile_definitions(perfcmp_freertos PUBLIC PERFCMP_CPU_HZ=${PERFCMP_CPU_HZ}UL
                           PERFCMP_FREERTOS_PORT="${PERFCMP_FREERTOS_PORT}")
target_compile_options(perfcmp_freertos PRIVATE -w)  # third-party code, not ours to fix
rtos_add_firmware(perfcmp_freertos_kbench SOURCES kernel/freertos_kbench.cpp ${PERFCMP_EXTRA_SOURCES}
                  LIBRARIES perfcmp_freertos rtos_board_fcu)

# ---- kernel footprint: the same application on both kernels, minus the bare board --------
rtos_add_firmware(perfcmp_size_baseline SOURCES kernel/size_baseline.cpp LIBRARIES rtos_board_fcu)
rtos_add_firmware(perfcmp_size_rto5s SOURCES kernel/size_rto5s.cpp LIBRARIES rtos_board_fcu)
rtos_add_firmware(perfcmp_size_freertos SOURCES kernel/size_freertos.cpp LIBRARIES perfcmp_freertos rtos_board_fcu)

# ---- Thread-Metric (Eclipse ThreadX utility/benchmarks/thread_metric) on both kernels ---------
# The suite's sources are copied next to our tm_porting_layer.h: tm_api.h includes it with
# quotes, so the copy in the build tree must be the one it finds.
set(TM_SRC ${RTOS_PERFCMP_SRC}/threadx/utility/benchmarks/thread_metric)
set(TM_DIR ${CMAKE_CURRENT_BINARY_DIR}/thread_metric)
set(TM_TESTS basic_processing cooperative_scheduling preemptive_scheduling interrupt_processing
             interrupt_preemption_processing message_processing synchronization_processing memory_allocation)
file(MAKE_DIRECTORY ${TM_DIR})
configure_file(${TM_SRC}/tm_api.h ${TM_DIR}/tm_api.h COPYONLY)
configure_file(${CMAKE_CURRENT_SOURCE_DIR}/thread_metric/tm_porting_layer.h ${TM_DIR}/tm_porting_layer.h COPYONLY)
set(TM_DURATION 30 CACHE STRING "Thread-Metric reporting period in seconds (TM_TEST_DURATION)")
foreach(test ${TM_TESTS})
    configure_file(${TM_SRC}/tm_${test}_test.c ${TM_DIR}/tm_${test}_test.c COPYONLY)
    foreach(os rto5s freertos)
        set(fw perfcmp_tm_${os}_${test})
        set(libs rtos_board_fcu)
        if(os STREQUAL "freertos")
            set(libs perfcmp_freertos rtos_board_fcu)
        endif()
        rtos_add_firmware(${fw} SOURCES ${TM_DIR}/tm_${test}_test.c thread_metric/tm_porting_layer_${os}.cpp
                          ${PERFCMP_EXTRA_SOURCES} LIBRARIES ${libs})
        target_include_directories(${fw} PRIVATE ${TM_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/thread_metric)
        target_compile_definitions(${fw} PRIVATE TM_TEST_DURATION=${TM_DURATION})
        if(RTOS_PERFCMP_LEAN)
            target_compile_definitions(${fw} PRIVATE RTOS_KBENCH_RUN_STATISTICS=0)
        endif()
        set_source_files_properties(${TM_DIR}/tm_${test}_test.c PROPERTIES COMPILE_OPTIONS "-w")
    endforeach()
endforeach()

# ---- OPC UA: open62541 (amalgamation from fetch_sources.py) with the FCU address space ------
foreach(ns MINIMAL REDUCED FULL)
    set(o6 ${RTOS_PERFCMP_SRC}/o6gen_${ns})
    if(NOT EXISTS ${o6}/open62541.c)
        message(FATAL_ERROR "RTOS_PERFCMP: ${o6}/open62541.c missing (performance_comparisons/fetch_sources.py)")
    endif()
    add_library(perfcmp_o6lib_${ns} STATIC ${o6}/open62541.c)
    # lwIP architecture without lwIP: open62541_footprint.cpp is the EventLoop; the POSIX clock
    # reads clock_gettime (newlib declares it with _POSIX_TIMERS)
    target_compile_definitions(perfcmp_o6lib_${ns} PUBLIC UA_ARCHITECTURE_LWIP
                               PRIVATE _POSIX_TIMERS=1 _POSIX_MONOTONIC_CLOCK=1)
    target_include_directories(perfcmp_o6lib_${ns} SYSTEM PUBLIC ${o6} ${CMAKE_CURRENT_SOURCE_DIR}/opcua/stub)
    target_compile_options(perfcmp_o6lib_${ns} PRIVATE -w -std=gnu11)
    rtos_add_firmware(perfcmp_open62541_${ns} SOURCES opcua/open62541_footprint.cpp
                      LIBRARIES perfcmp_o6lib_${ns} rtos_board_fcu)
    target_link_options(perfcmp_open62541_${ns} PRIVATE
        -Wl,--wrap=malloc,--wrap=free,--wrap=calloc,--wrap=realloc,--wrap=_sbrk)
    if(ns STREQUAL FULL)
        # 2.4 MB of code: beyond the chip's 2 MB flash. --noinhibit-exec writes the image anyway
        # (the region overflow stays a reported error); it runs in Renode with flash and a heap
        # arena added behind the chip's (opcua/o6_full_heap.resc), only to count the heap
        target_compile_definitions(perfcmp_open62541_${ns} PRIVATE
            PERFCMP_O6_ARENA_ADDRESS=0x60000000 PERFCMP_O6_ARENA_KB=16384)
        target_link_options(perfcmp_open62541_${ns} PRIVATE -Wl,--noinhibit-exec)
    endif()
endforeach()


# ---- OPC UA: the full namespace 0 in the rto5s address space (rtos/opcua/ns0_full.hpp) --------
rtos_add_firmware(perfcmp_ns0_full SOURCES opcua/ns0_full_footprint.cpp LIBRARIES rtos_opcua rtos_board_fcu)


# ---- IP stack footprint: rto5s against lwIP (NO_SYS, raw API), the same feature set ----------
rtos_add_firmware(perfcmp_net_rto5s SOURCES net/net_footprint_rto5s.cpp LIBRARIES rtos_board_fcu)
set(LWIP_DIR ${RTOS_PERFCMP_SRC}/lwip/src)
file(GLOB perfcmp_lwip_sources ${LWIP_DIR}/core/*.c ${LWIP_DIR}/core/ipv4/*.c ${LWIP_DIR}/apps/mdns/*.c
     ${LWIP_DIR}/apps/sntp/sntp.c ${LWIP_DIR}/netif/ethernet.c)
add_library(perfcmp_lwip STATIC ${perfcmp_lwip_sources})
target_include_directories(perfcmp_lwip PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip ${LWIP_DIR}/include)
target_compile_options(perfcmp_lwip PRIVATE -w)
rtos_add_firmware(perfcmp_net_lwip SOURCES net/net_footprint_lwip.c net/net_footprint_lwip_board.cpp
                  LIBRARIES perfcmp_lwip rtos_board_fcu)
# the same without lwIP's assertions (their messages are ~6 KB of strings; rto5s keeps its
# contract checks as message-less traps)
add_library(perfcmp_lwip_noassert STATIC ${perfcmp_lwip_sources})
target_include_directories(perfcmp_lwip_noassert PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip ${LWIP_DIR}/include)
target_compile_definitions(perfcmp_lwip_noassert PUBLIC LWIP_NOASSERT)
target_compile_options(perfcmp_lwip_noassert PRIVATE -w)
rtos_add_firmware(perfcmp_net_lwip_noassert SOURCES net/net_footprint_lwip.c net/net_footprint_lwip_board.cpp
                  LIBRARIES perfcmp_lwip_noassert rtos_board_fcu)

# ---- USB device stack footprint: rto5s CDC-ACM echo against TinyUSB (same descriptors) --------
rtos_add_firmware(perfcmp_usb_rto5s SOURCES ${PROJECT_SOURCE_DIR}/apps/stm32h743/usb_echo.cpp LIBRARIES rtos_board_fcu)
set(TUSB_DIR ${RTOS_PERFCMP_SRC}/tinyusb)
if(RTOS_CHIP STREQUAL "stm32h743")
    # USB2_OTG_FS: Synopsys DWC2 core, TinyUSB root port 1 (port 0 is USB1_OTG_HS)
    set(TUSB_DCD ${TUSB_DIR}/src/portable/synopsys/dwc2/dcd_dwc2.c ${TUSB_DIR}/src/portable/synopsys/dwc2/dwc2_common.c)
    set(TUSB_CHIP cmsis_device_h7 STM32H743xx OPT_MCU_STM32H7 1 OTG_FS_IRQHandler)
else()
    # USB_DRD_FS: ST's full-speed device core (fsdev)
    set(TUSB_DCD ${TUSB_DIR}/src/portable/st/stm32_fsdev/dcd_stm32_fsdev.c
        ${TUSB_DIR}/src/portable/st/stm32_fsdev/fsdev_common.c)
    set(TUSB_CHIP cmsis_device_h5 STM32H563xx OPT_MCU_STM32H5 0 USB_DRD_FS_IRQHandler)
endif()
list(GET TUSB_CHIP 0 tusb_cmsis)
list(GET TUSB_CHIP 1 tusb_device)
list(GET TUSB_CHIP 2 tusb_mcu)
list(GET TUSB_CHIP 3 tusb_rhport)
list(GET TUSB_CHIP 4 tusb_irq)
add_library(perfcmp_tinyusb STATIC ${TUSB_DIR}/src/tusb.c ${TUSB_DIR}/src/common/tusb_fifo.c
    ${TUSB_DIR}/src/device/usbd.c ${TUSB_DIR}/src/class/cdc/cdc_device.c ${TUSB_DCD})
target_include_directories(perfcmp_tinyusb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/usb ${TUSB_DIR}/src
    ${TUSB_DIR}/hw/mcu/st/${tusb_cmsis}/Include ${TUSB_DIR}/lib/CMSIS_5/CMSIS/Core/Include)
target_compile_definitions(perfcmp_tinyusb PUBLIC ${tusb_device} PERFCMP_TUSB_MCU=${tusb_mcu}
                           PERFCMP_TUSB_RHPORT=${tusb_rhport} PERFCMP_USB_IRQ_HANDLER=${tusb_irq})
target_compile_options(perfcmp_tinyusb PRIVATE -w)
rtos_add_firmware(perfcmp_usb_tinyusb SOURCES usb/usb_footprint_tinyusb.c usb/usb_footprint_board.cpp
                  LIBRARIES perfcmp_tinyusb rtos_board_fcu)


# ---- IP stack on the wire (NUCLEO-H743ZI or the FCU): rto5s and lwIP on the same Ethernet driver ----
rtos_add_firmware(perfcmp_netbench_rto5s SOURCES net/net_bench_rto5s.cpp LIBRARIES rtos_board_fcu)
# the same with a sampling profiler (net/sampling_profiler.hpp, profile.py)
rtos_add_firmware(perfcmp_netbench_rto5s_prof SOURCES net/net_bench_rto5s.cpp LIBRARIES rtos_board_fcu)
target_compile_definitions(perfcmp_netbench_rto5s_prof PRIVATE PERFCMP_PROFILE=1)
add_library(perfcmp_lwip_bench STATIC ${perfcmp_lwip_sources})
target_include_directories(perfcmp_lwip_bench PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip_bench
                           ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip ${LWIP_DIR}/include)
target_compile_options(perfcmp_lwip_bench PRIVATE -w)
rtos_add_firmware(perfcmp_netbench_lwip SOURCES net/net_bench_lwip.cpp LIBRARIES perfcmp_lwip_bench rtos_board_fcu)
target_compile_options(perfcmp_netbench_lwip PRIVATE -Wno-missing-field-initializers)
# the same pair with 16-segment windows: how far the stacks get when the window is not the limit
add_library(perfcmp_lwip_bench16 STATIC ${perfcmp_lwip_sources})
target_include_directories(perfcmp_lwip_bench16 PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip_bench
                           ${CMAKE_CURRENT_SOURCE_DIR}/net/lwip ${LWIP_DIR}/include)
target_compile_definitions(perfcmp_lwip_bench16 PUBLIC PERFCMP_TCP_SEGMENTS=16)
target_compile_options(perfcmp_lwip_bench16 PRIVATE -w)
rtos_add_firmware(perfcmp_netbench_lwip16 SOURCES net/net_bench_lwip.cpp LIBRARIES perfcmp_lwip_bench16 rtos_board_fcu)
target_compile_options(perfcmp_netbench_lwip16 PRIVATE -Wno-missing-field-initializers)
rtos_add_firmware(perfcmp_netbench_rto5s16 SOURCES net/net_bench_rto5s.cpp LIBRARIES rtos_board_fcu)
target_compile_definitions(perfcmp_netbench_rto5s16 PRIVATE PERFCMP_TCP_SEGMENTS=16)
