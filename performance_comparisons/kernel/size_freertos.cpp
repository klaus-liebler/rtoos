// SPDX-License-Identifier: MIT
//
// Kernel footprint, FreeRTOS: the application of size_rto5s.cpp (four tasks, task
// notifications also from an ISR, a semaphore, two queues, delay), static allocation only
// (performance_comparisons/README.md).
#include <array>
#include <cstdint>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"

#include "board/fcu.hpp"
#include "rtos/port/cortex_m/registers.hpp"
#include "board/chip.hpp"

namespace {
namespace cortex_m = rtos::port::cortex_m;
namespace chip = board::chip;  // STM32H563 or STM32H743

struct TaskSlot {
    StaticTask_t tcb;
    std::array<StackType_t, 256> stack;  // 1 KiB like size_rto5s.cpp
};
constinit std::array<TaskSlot, 4> slots;

struct QueueSlot {
    StaticQueue_t queue{};
    std::array<std::uint8_t, 4 * sizeof(std::uint32_t)> storage{};
    QueueHandle_t handle = nullptr;
    void create() { handle = xQueueCreateStatic(4, sizeof(std::uint32_t), storage.data(), &queue); }
};
constinit StaticSemaphore_t semaphore_storage;
SemaphoreHandle_t semaphore = nullptr;
constinit QueueSlot to_echo;
constinit QueueSlot from_echo;
TaskHandle_t notified = nullptr;
volatile std::uint32_t events = 0;

void notify_waiter(void*) {
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        events = events + 1;
    }
}
void semaphore_waiter(void*) {
    for (;;) {
        (void)xSemaphoreTake(semaphore, portMAX_DELAY);
        events = events + 1;
    }
}
void echo(void*) {
    std::uint32_t m = 0;
    for (;;) {
        if (xQueueReceive(to_echo.handle, &m, portMAX_DELAY) == pdPASS) {
            (void)xQueueSend(from_echo.handle, &m, portMAX_DELAY);
        }
    }
}
void main_task(void*) {
    constexpr auto irq = static_cast<unsigned>(chip::Irq::TIM2);
    cortex_m::nvic::ipr(irq) = static_cast<std::uint8_t>(6 << (8 - configPRIO_BITS));
    cortex_m::nvic::enable(irq);
    std::uint32_t value = 0;
    std::uint32_t back = 0;
    for (;;) {
        xTaskNotifyGive(notified);
        (void)xSemaphoreGive(semaphore);
        ++value;
        (void)xQueueSend(to_echo.handle, &value, portMAX_DELAY);
        (void)xQueueReceive(from_echo.handle, &back, portMAX_DELAY);
        cortex_m::nvic::pend(irq);
        if (value == 100) {
            board::print("SIZE RESULT: PASS\n");
            board::flush();
        }
        vTaskDelay(1);
    }
}
TaskHandle_t spawn(std::size_t i, const char* name, TaskFunction_t entry, UBaseType_t priority) {
    return xTaskCreateStatic(entry, name, slots[i].stack.size(), nullptr, priority, slots[i].stack.data(),
                             &slots[i].tcb);
}
}  // namespace

extern "C" void TIM2_IRQHandler() noexcept {
    BaseType_t woken = pdFALSE;
    vTaskNotifyGiveFromISR(notified, &woken);
    portYIELD_FROM_ISR(woken);
}

int main() {
    board::init();
    semaphore = xSemaphoreCreateCountingStatic(1, 0, &semaphore_storage);
    to_echo.create();
    from_echo.create();
    notified = spawn(0, "notify", &notify_waiter, 7);
    spawn(1, "sem", &semaphore_waiter, 6);
    spawn(2, "echo", &echo, 5);
    spawn(3, "main", &main_task, 4);
    vTaskStartScheduler();
    for (;;) {
    }
}
