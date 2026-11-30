// SPDX-License-Identifier: MIT
//
// FreeRTOS counterpart of apps/kbench (rto5s): the same kernel services, the same measurement
// (DWT_CYCCNT, min/avg/max over 1000 runs, the two-read overhead not subtracted), the same chip
// (STM32H743: ARM_CM4F port, STM32H563: ARM_CM33_NTZ), the same compiler and flags (GCC 16, -Os), the same
// board start-up and console. Priorities are mirrored (FreeRTOS: higher number = more urgent).
//
//   notify -> waiting thread       xTaskNotifyGive() to a more urgent task in ulTaskNotifyTake()
//   notify ping-pong round trip    two tasks of equal priority
//   semaphore give -> waiter       xSemaphoreGive() wakes a more urgent task in xSemaphoreTake()
//   queue round trip               xQueueSend() to a more urgent task that sends it back
//   queue send + receive           same task, no switch
//   ISR -> thread                  software-pended TIM2 IRQ at priority 6 (below the kernel mask
//                                  5): vTaskNotifyGiveFromISR() + portYIELD_FROM_ISR(). FreeRTOS
//                                  does not allow API calls from above the kernel mask, so the
//                                  zero-latency case measures the handler entry only.
//   heap_4 alloc + free            FreeRTOS has no fixed-size block pool; pvPortMalloc/vPortFree
//                                  of 64 bytes is the nearest equivalent of rto5s ObjectPool.
//
// The console ends with "KBENCH RESULT: PASS" (emulation/run.py --result "KBENCH RESULT").
#include <algorithm>
#include <array>
#include <cstdint>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "board/fcu.hpp"
#include "rtos/port/cortex_m/cycle_counter.hpp"
#include "rtos/port/cortex_m/registers.hpp"
#include "board/chip.hpp"

namespace {

namespace cortex_m = rtos::port::cortex_m;
namespace chip = board::chip;  // STM32H563 or STM32H743
using cortex_m::CycleCounter;

constexpr std::uint32_t runs = 1000;

struct Stats {
    std::uint32_t min = UINT32_MAX;
    std::uint32_t max = 0;
    std::uint64_t sum = 0;
    std::uint32_t n = 0;
    void add(std::uint32_t v) noexcept {
        min = std::min(min, v);
        max = std::max(max, v);
        sum += v;
        ++n;
    }
};

void print_row(const char* name, const Stats& s) {
    board::print("KBENCH ");
    board::print(name);
    board::print(": min ");
    board::print_dec(s.min);
    board::print(" avg ");
    const std::uint64_t avg10 = s.n ? (s.sum * 10 + s.n / 2) / s.n : 0;
    board::print_dec(static_cast<std::uint32_t>(avg10 / 10));
    board::print(".");
    board::print_dec(static_cast<std::uint32_t>(avg10 % 10));
    board::print(" max ");
    board::print_dec(s.max);
    board::print(" n ");
    board::print_dec(s.n);
    board::print("\n");
    board::flush();
}

template <class F>
Stats measure(F&& f) {
    Stats s;
    for (std::uint32_t i = 0; i < runs; ++i) {
        const std::uint32_t t0 = CycleCounter::now();
        f();
        s.add(CycleCounter::now() - t0);
    }
    return s;
}

// ---------------------------------------------------------------------------
// Tasks (static, 1 KiB stacks like apps/kbench)
// ---------------------------------------------------------------------------

struct TaskSlot {
    StaticTask_t tcb;
    std::array<StackType_t, 256> stack;
};
constinit std::array<TaskSlot, 8> slots;
std::size_t slots_used = 0;

TaskHandle_t spawn(const char* name, TaskFunction_t entry, UBaseType_t priority) {
    TaskSlot& s = slots[slots_used++];
    return xTaskCreateStatic(entry, name, s.stack.size(), nullptr, priority, s.stack.data(), &s.tcb);
}

constexpr UBaseType_t prio_runner = 2;
constexpr UBaseType_t prio_waiter = 3;  // more urgent than the runner

TaskHandle_t runner = nullptr;
volatile std::uint32_t t_start = 0;
constinit Stats wake;
constinit Stats isr_entry;

void notify_waiter(void*) {
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        wake.add(CycleCounter::now() - t_start);
    }
}

void pong(void*) {
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        xTaskNotifyGive(runner);
    }
}

constinit StaticSemaphore_t semaphore_storage;
constinit StaticSemaphore_t free_semaphore_storage;
SemaphoreHandle_t semaphore = nullptr;
SemaphoreHandle_t free_semaphore = nullptr;  // nobody waits on it
void semaphore_waiter(void*) {
    for (;;) {
        (void)xSemaphoreTake(semaphore, portMAX_DELAY);
        wake.add(CycleCounter::now() - t_start);
    }
}

struct QueueSlot {
    StaticQueue_t queue{};
    std::array<std::uint8_t, 4 * sizeof(std::uint32_t)> storage{};
    QueueHandle_t handle = nullptr;
    void create() { handle = xQueueCreateStatic(4, sizeof(std::uint32_t), storage.data(), &queue); }
};
constinit QueueSlot to_echo;
constinit QueueSlot from_echo;
constinit QueueSlot local_queue;
void echo(void*) {
    std::uint32_t m = 0;
    for (;;) {
        if (xQueueReceive(to_echo.handle, &m, portMAX_DELAY) == pdPASS) {
            (void)xQueueSend(from_echo.handle, &m, portMAX_DELAY);
        }
    }
}

TaskHandle_t isr_target = nullptr;
void isr_waiter(void*) {
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        wake.add(CycleCounter::now() - t_start);
    }
}
constexpr unsigned irq_kernel_aware = static_cast<unsigned>(chip::Irq::TIM2);
constexpr unsigned irq_zero_latency = static_cast<unsigned>(chip::Irq::TIM3);
constexpr std::uint8_t nvic_priority(unsigned level) { return static_cast<std::uint8_t>(level << (8 - configPRIO_BITS)); }

void run_isr_case(const char* name_entry, const char* name_thread, unsigned irq, unsigned level) {
    cortex_m::nvic::ipr(irq) = nvic_priority(level);
    cortex_m::nvic::enable(irq);
    wake = {};
    isr_entry = {};
    for (std::uint32_t i = 0; i < runs; ++i) {
        t_start = CycleCounter::now();
        cortex_m::nvic::pend(irq);
        __asm volatile("dsb \n isb" ::: "memory");  // taken here (apps/kbench: the Cortex-M7 store buffer)
    }
    print_row(name_entry, isr_entry);
    if (name_thread != nullptr) {
        print_row(name_thread, wake);
    }
}

void runner_main(void*) {
    board::print("KBENCH unit: DWT_CYCCNT (cycles on hardware, instructions in emulators)\n");
    board::print("KBENCH kernel: FreeRTOS " tskKERNEL_VERSION_NUMBER " (" PERFCMP_FREERTOS_PORT ")\n");

    print_row("overhead (two CYCCNT reads)", measure([] {}));

    TaskHandle_t waiter = spawn("waiter", &notify_waiter, prio_waiter);  // runs, blocks
    wake = {};
    for (std::uint32_t i = 0; i < runs; ++i) {
        t_start = CycleCounter::now();
        xTaskNotifyGive(waiter);
    }
    print_row("notify -> waiting thread running", wake);

    TaskHandle_t partner = spawn("pong", &pong, prio_runner);
    print_row("notify ping-pong round trip (2 switches)", measure([&] {
                  xTaskNotifyGive(partner);
                  (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
              }));

    semaphore = xSemaphoreCreateCountingStatic(1, 0, &semaphore_storage);
    free_semaphore = xSemaphoreCreateCountingStatic(1, 0, &free_semaphore_storage);
    spawn("semwait", &semaphore_waiter, prio_waiter);
    wake = {};
    for (std::uint32_t i = 0; i < runs; ++i) {
        t_start = CycleCounter::now();
        (void)xSemaphoreGive(semaphore);
    }
    print_row("semaphore give -> waiting thread running", wake);
    print_row("semaphore give + take (no waiter)", measure([] {
                  (void)xSemaphoreGive(free_semaphore);
                  (void)xSemaphoreTake(free_semaphore, 0);
              }));

    to_echo.create();
    from_echo.create();
    local_queue.create();
    spawn("echo", &echo, prio_waiter);
    std::uint32_t value = 0;
    std::uint32_t back = 0;
    print_row("queue round trip via thread (2 switches)", measure([&] {
                  ++value;
                  (void)xQueueSend(to_echo.handle, &value, portMAX_DELAY);
                  (void)xQueueReceive(from_echo.handle, &back, portMAX_DELAY);
              }));
    print_row("queue send + receive (same thread)", measure([&] {
                  ++value;
                  (void)xQueueSend(local_queue.handle, &value, 0);
                  (void)xQueueReceive(local_queue.handle, &back, 0);
              }));

    isr_target = spawn("isrwait", &isr_waiter, prio_waiter);
    run_isr_case("ISR pend -> handler entry (kernel-aware prio)",
                 "ISR pend -> notified thread running (kernel-aware prio)", irq_kernel_aware, 6);
    run_isr_case("ISR pend -> handler entry (zero-latency prio)", nullptr, irq_zero_latency, 1);

    void* held = nullptr;
    print_row("heap_4 allocate (64 B)", [&] {
        Stats s;
        for (std::uint32_t i = 0; i < runs; ++i) {
            const std::uint32_t t0 = CycleCounter::now();
            held = pvPortMalloc(64);
            s.add(CycleCounter::now() - t0);
            vPortFree(held);
        }
        return s;
    }());
    print_row("heap_4 free (64 B)", [&] {
        Stats s;
        for (std::uint32_t i = 0; i < runs; ++i) {
            held = pvPortMalloc(64);
            const std::uint32_t t0 = CycleCounter::now();
            vPortFree(held);
            s.add(CycleCounter::now() - t0);
        }
        return s;
    }());
    print_row("heap_4 allocate + free", measure([&] {
                  held = pvPortMalloc(64);
                  vPortFree(held);
              }));

    board::print(held != nullptr && back == value ? "KBENCH RESULT: PASS\n" : "KBENCH RESULT: FAIL\n");
    board::flush();
    for (;;) {
        vTaskDelay(1000);
    }
}

}  // namespace

extern "C" {
void TIM2_IRQHandler() noexcept {
    isr_entry.add(CycleCounter::now() - t_start);
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(isr_target, &woken);
    portYIELD_FROM_ISR(woken);
}
void TIM3_IRQHandler() noexcept {  // above the kernel mask: no FreeRTOS call allowed
    isr_entry.add(CycleCounter::now() - t_start);
}
}

extern "C" [[gnu::weak]] void kbench_after_board_init() noexcept {}  // caches_off.cpp: caches off

int main() {
    board::init();
    kbench_after_board_init();
    CycleCounter::enable();
    board::print("\nFreeRTOS kbench - kernel service latencies (");
    board::print(board::mcu_name);
    board::print(" / Factory Control Unit)\n");
    runner = spawn("runner", &runner_main, prio_runner);
    vTaskStartScheduler();
    for (;;) {
    }
}
