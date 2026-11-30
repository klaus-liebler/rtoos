// SPDX-License-Identifier: MIT
//
// Thread-Metric porting layer for FreeRTOS (ARM_CM4F on the STM32H743, ARM_CM33_NTZ on the STM32H563),
// configuration
// performance_comparisons/kernel/FreeRTOSConfig.h (no asserts, no trace, no time slicing,
// port-optimised task selection, 1 kHz tick).
// Priorities: Thread-Metric 1 (most urgent) .. 31 map to FreeRTOS 31 - p (higher = more urgent).
// FreeRTOS has no fixed-block pool: the memory test uses heap_4, as the published comparisons do
// for kernels without one.
#include <array>
#include <cstddef>
#include <cstdint>

#include "FreeRTOS.h"
#include "queue.h"
#include "semphr.h"
#include "task.h"
#include "tm_api.h"
#include "tm_port_common.hpp"

namespace {

constexpr int max_threads = 10;

struct TaskSlot {
    StaticTask_t tcb;
    std::array<StackType_t, 2096 / sizeof(StackType_t)> stack;  // the ThreadX port's 2096 bytes
    TaskHandle_t handle = nullptr;
    void (*entry)() = nullptr;
    bool resumed = false;  // resumed before the scheduler started
};
constinit std::array<TaskSlot, max_threads> tasks{};

constexpr UBaseType_t message_words = 4;  // TX_4_ULONG
constexpr UBaseType_t queue_length = 200 / (message_words * sizeof(unsigned long));
constinit StaticQueue_t queue_storage{};
constinit std::array<std::uint8_t, queue_length * message_words * sizeof(unsigned long)> queue_area{};
QueueHandle_t queue = nullptr;

constinit StaticSemaphore_t semaphore_storage{};
SemaphoreHandle_t semaphore = nullptr;

// Before the scheduler starts, vTaskSuspend() of the only task leaves pxCurrentTCB NULL, and a
// later vTaskResume() dereferences it. So the tasks of tm_main() start suspended at their entry.
bool scheduler_started = false;

void task_entry(void* arg) {
    auto* slot = static_cast<TaskSlot*>(arg);
    scheduler_started = true;
    if (!slot->resumed) {
        vTaskSuspend(nullptr);
    }
    slot->entry();
    for (;;) {
        vTaskSuspend(nullptr);
    }
}

}  // namespace

extern "C" {

void tm_initialize(void (*test_initialization_function)(void)) { test_initialization_function(); }

int tm_thread_create(int thread_id, int priority, void (*entry_function)(void)) {
    TaskSlot& s = tasks[static_cast<std::size_t>(thread_id)];
    s.entry = entry_function;
    s.handle = xTaskCreateStatic(&task_entry, "tm", s.stack.size(), &s, static_cast<UBaseType_t>(31 - priority),
                                 s.stack.data(), &s.tcb);
    if (s.handle == nullptr) {
        return TM_ERROR;
    }
    if (scheduler_started) {
        vTaskSuspend(s.handle);  // created suspended, like TX_DONT_START
    }
    return TM_SUCCESS;
}

int tm_thread_resume(int thread_id) {
    TaskSlot& s = tasks[static_cast<std::size_t>(thread_id)];
    TaskHandle_t t = s.handle;
    if (!scheduler_started) {
        s.resumed = true;
    } else if (xPortIsInsideInterrupt()) {
        portYIELD_FROM_ISR(xTaskResumeFromISR(t));
    } else {
        vTaskResume(t);
    }
    return TM_SUCCESS;
}

int tm_thread_suspend(int thread_id) {
    vTaskSuspend(tasks[static_cast<std::size_t>(thread_id)].handle);
    return TM_SUCCESS;
}

void tm_thread_relinquish(void) { taskYIELD(); }

void tm_thread_sleep(int seconds) { vTaskDelay(pdMS_TO_TICKS(static_cast<TickType_t>(seconds) * 1000)); }

int tm_queue_create(int) {
    queue = xQueueCreateStatic(queue_length, message_words * sizeof(unsigned long), queue_area.data(), &queue_storage);
    return queue != nullptr ? TM_SUCCESS : TM_ERROR;
}

int tm_queue_send(int, unsigned long* message_ptr) {
    return xQueueSend(queue, message_ptr, 0) == pdPASS ? TM_SUCCESS : TM_ERROR;
}

int tm_queue_receive(int, unsigned long* message_ptr) {
    return xQueueReceive(queue, message_ptr, 0) == pdPASS ? TM_SUCCESS : TM_ERROR;
}

int tm_semaphore_create(int) {
    semaphore = xSemaphoreCreateCountingStatic(0xFFFFFFFFu, 1, &semaphore_storage);
    return semaphore != nullptr ? TM_SUCCESS : TM_ERROR;
}

int tm_semaphore_get(int) { return xSemaphoreTake(semaphore, 0) == pdPASS ? TM_SUCCESS : TM_ERROR; }

int tm_semaphore_put(int) {
    if (xPortIsInsideInterrupt()) {
        BaseType_t woken = pdFALSE;
        const BaseType_t ok = xSemaphoreGiveFromISR(semaphore, &woken);
        portYIELD_FROM_ISR(woken);
        return ok == pdPASS ? TM_SUCCESS : TM_ERROR;
    }
    return xSemaphoreGive(semaphore) == pdPASS ? TM_SUCCESS : TM_ERROR;
}

int tm_memory_pool_create(int) { return TM_SUCCESS; }

int tm_memory_pool_allocate(int, unsigned char** memory_ptr) {
    *memory_ptr = static_cast<unsigned char*>(pvPortMalloc(128));
    return *memory_ptr != nullptr ? TM_SUCCESS : TM_ERROR;
}

int tm_memory_pool_deallocate(int, unsigned char* memory_ptr) {
    vPortFree(memory_ptr);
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
    board::print("\nThread-Metric on FreeRTOS " tskKERNEL_VERSION_NUMBER " (");
    board::print(board::mcu_name);
    board::print(" / Factory Control Unit)\n");
    tm_port::enable_test_irq(static_cast<std::uint8_t>(tm_port::test_irq_level << (8 - configPRIO_BITS)));
    tm_main();
    vTaskStartScheduler();
    for (;;) {
    }
}
