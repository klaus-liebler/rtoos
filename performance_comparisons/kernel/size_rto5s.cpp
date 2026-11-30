// SPDX-License-Identifier: MIT
//
// Kernel footprint, rto5s: four threads that use task notifications (also from an ISR), a
// semaphore, two message queues and sleep. size_freertos.cpp is the same application on
// FreeRTOS, size_baseline.cpp the board alone (performance_comparisons/README.md).
#include <array>
#include <cstddef>
#include <cstdint>

#include "board/fcu.hpp"
#include "board/chip.hpp"
#include "rtos/port/cortex_m/registers.hpp"
#include "rtos/rtos.hpp"

namespace {
struct Config : rtos::DefaultConfig {
    static constexpr std::size_t max_threads = 4;
    static constexpr std::size_t priority_levels = 8;
    static constexpr std::size_t notify_slots = 1;
};
using Port = board::Port;
using Kernel = rtos::Kernel<Port, Config>;
}  // namespace

Kernel kernel;
RTOS_BOARD_BIND_KERNEL(kernel)

namespace {
namespace cortex_m = rtos::port::cortex_m;
namespace chip = board::chip;  // STM32H563 or STM32H743
using rtos::NotifyAction;
using rtos::wait_forever;

struct ThreadSlot {
    Kernel::Thread tcb;
    alignas(8) std::array<std::byte, 1024> stack;
};
std::array<ThreadSlot, 4> slots;

rtos::Semaphore<Kernel> semaphore{kernel, 0, 1};
rtos::MessageQueue<Kernel, std::uint32_t, 4> to_echo{kernel};
rtos::MessageQueue<Kernel, std::uint32_t, 4> from_echo{kernel};
Kernel::Thread* notified = nullptr;
volatile std::uint32_t events = 0;

void notify_waiter(void*) {
    for (;;) {
        (void)kernel.notify_wait(0, wait_forever);
        events = events + 1;
    }
}
void semaphore_waiter(void*) {
    for (;;) {
        (void)semaphore.take(wait_forever);
        events = events + 1;
    }
}
void echo(void*) {
    for (;;) {
        if (auto m = to_echo.receive(wait_forever)) {
            (void)from_echo.send(*m, wait_forever);
        }
    }
}
void main_thread(void*) {
    constexpr auto irq = static_cast<unsigned>(chip::Irq::TIM2);
    cortex_m::nvic::ipr(irq) = Port::priority(6);
    cortex_m::nvic::enable(irq);
    std::uint32_t value = 0;
    for (;;) {
        kernel.notify(*notified, 0, 1, NotifyAction::Increment);
        (void)semaphore.give();
        (void)to_echo.send(++value, wait_forever);
        (void)from_echo.receive(wait_forever);
        cortex_m::nvic::pend(irq);
        if (value == 100) {
            board::print("SIZE RESULT: PASS\n");
            board::flush();
        }
        kernel.sleep(1);
    }
}
void spawn(std::size_t i, const char* name, Kernel::Entry entry, std::uint8_t priority) {
    kernel.create_thread(slots[i].tcb, {.name = name, .entry = entry, .arg = nullptr, .stack = slots[i].stack,
                                        .priority = priority});
}
}  // namespace

extern "C" void TIM2_IRQHandler() noexcept { kernel.notify_from_isr(*notified, 0, 1, NotifyAction::Increment); }

int main() {
    board::init();
    Port::configure(board::sysclk_hz, 1000);
    spawn(0, "notify", &notify_waiter, 1);
    notified = &slots[0].tcb;
    spawn(1, "sem", &semaphore_waiter, 2);
    spawn(2, "echo", &echo, 3);
    spawn(3, "main", &main_thread, 4);
    kernel.start();
}
