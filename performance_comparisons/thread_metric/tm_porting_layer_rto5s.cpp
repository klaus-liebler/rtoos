// SPDX-License-Identifier: MIT
//
// Thread-Metric porting layer for rto5s (the board's CPU port: STM32H743 or STM32H563).
//
// Same rules as the published Thread-Metric comparisons (Beningo 2026): 1 kHz tick, no time
// slicing, static objects. rto5s keeps what it cannot switch off: contract checks
// (quick_enforce traps), per-thread run statistics and the preemption-threshold logic.
// Priorities: Thread-Metric 1 (most urgent) .. 31 map 1:1 to rto5s (0 = most urgent).
#include <array>
#include <cstddef>
#include <cstdint>

#include "board/chip.hpp"
#include "rtos/rtos.hpp"
#include "tm_api.h"
#include "tm_port_common.hpp"

namespace {
#ifndef RTOS_KBENCH_RUN_STATISTICS
#define RTOS_KBENCH_RUN_STATISTICS 1  // the lean variant switches them off
#endif
struct Config : rtos::DefaultConfig {
    static constexpr std::size_t max_threads = 10;
    static constexpr std::size_t notify_slots = 1;
    static constexpr bool run_statistics = RTOS_KBENCH_RUN_STATISTICS;
};
using Port = board::Port;
using Kernel = rtos::Kernel<Port, Config>;
}  // namespace

Kernel kernel;
RTOS_BOARD_BIND_KERNEL(kernel)

namespace {

constexpr int max_threads = 10;
constexpr std::size_t stack_bytes = 2096 / 8 * 8;  // the ThreadX port's 2096, 8-byte aligned

struct ThreadSlot {
    Kernel::Thread tcb;
    alignas(8) std::array<std::byte, stack_bytes> stack;
    void (*entry)() = nullptr;
};
std::array<ThreadSlot, max_threads> threads;

using Message = std::array<unsigned long, 4>;  // TX_4_ULONG
rtos::MessageQueue<Kernel, Message, 200 / sizeof(Message)> queue{kernel};  // the port's 200 bytes
rtos::Semaphore<Kernel> semaphore{kernel, 1, 0xFFFFFFFFu};                // created with count 1

struct Block {
    std::array<unsigned char, 128> bytes;
};
rtos::ObjectPool<Kernel, Block, 2048 / sizeof(Block)> pool{kernel};  // the port's 2048 bytes

void thread_entry(void* arg) { static_cast<ThreadSlot*>(arg)->entry(); }

}  // namespace

extern "C" {

void tm_initialize(void (*test_initialization_function)(void)) { test_initialization_function(); }

int tm_thread_create(int thread_id, int priority, void (*entry_function)(void)) {
    ThreadSlot& s = threads[static_cast<std::size_t>(thread_id)];
    s.entry = entry_function;
    kernel.create_thread(s.tcb, {.name = "tm", .entry = &thread_entry, .arg = &s, .stack = s.stack,
                                 .priority = static_cast<std::uint8_t>(priority)});
    return kernel.suspend(s.tcb) ? TM_SUCCESS : TM_ERROR;  // created suspended, like TX_DONT_START
}

int tm_thread_resume(int thread_id) {
    Kernel::Thread& t = threads[static_cast<std::size_t>(thread_id)].tcb;
    const bool ok = Kernel::in_isr() ? kernel.resume_from_isr<tm_port::test_irq_level>(t) : kernel.resume(t);
    return ok ? TM_SUCCESS : TM_ERROR;
}

int tm_thread_suspend(int thread_id) {
    return kernel.suspend(threads[static_cast<std::size_t>(thread_id)].tcb) ? TM_SUCCESS : TM_ERROR;
}

void tm_thread_relinquish(void) { kernel.yield(); }

void tm_thread_sleep(int seconds) { kernel.sleep(static_cast<rtos::Tick>(seconds) * 1000); }

int tm_queue_create(int) { return TM_SUCCESS; }

int tm_queue_send(int, unsigned long* message_ptr) {
    Message m;
    for (std::size_t i = 0; i < m.size(); ++i) {
        m[i] = message_ptr[i];
    }
    return queue.try_send(m) ? TM_SUCCESS : TM_ERROR;
}

int tm_queue_receive(int, unsigned long* message_ptr) {
    const auto m = queue.try_receive();
    if (!m) {
        return TM_ERROR;
    }
    for (std::size_t i = 0; i < m->size(); ++i) {
        message_ptr[i] = (*m)[i];
    }
    return TM_SUCCESS;
}

int tm_semaphore_create(int) { return TM_SUCCESS; }

int tm_semaphore_get(int) { return semaphore.try_take() ? TM_SUCCESS : TM_ERROR; }

int tm_semaphore_put(int) {
    // the test interrupt's NVIC level is a compile-time constant: no run-time priority check
    const bool ok = Kernel::in_isr() ? semaphore.give_from_isr<tm_port::test_irq_level>() : semaphore.give();
    return ok ? TM_SUCCESS : TM_ERROR;
}

int tm_memory_pool_create(int) { return TM_SUCCESS; }

int tm_memory_pool_allocate(int, unsigned char** memory_ptr) {
    *memory_ptr = static_cast<unsigned char*>(pool.try_allocate());
    return *memory_ptr != nullptr ? TM_SUCCESS : TM_ERROR;
}

int tm_memory_pool_deallocate(int, unsigned char* memory_ptr) {
    pool.deallocate(memory_ptr);
    return TM_SUCCESS;
}

void tm_cause_interrupt(void) { tm_port::cause_interrupt(); }

void TIM2_IRQHandler() noexcept { tm_port::run_test_interrupt(); }

int _write(int, const char* data, int length) { return tm_port::write(data, length); }

void tm_main(void);
}

extern "C" [[gnu::weak]] void kbench_after_board_init() noexcept {}  // caches_off.cpp: caches off

int main() {
    board::init();
    kbench_after_board_init();
    board::print("\nThread-Metric on rto5s (");
    board::print(board::mcu_name);
    board::print(" / Factory Control Unit)\n");
    Port::configure(board::sysclk_hz, 1000);
    tm_port::enable_test_irq(Port::priority(tm_port::test_irq_level));
    tm_main();
    kernel.start();
}
