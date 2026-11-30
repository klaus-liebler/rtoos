/* SPDX-License-Identifier: MIT
 *
 * FreeRTOS configuration of the kernel comparison (performance_comparisons/kernel).
 * Chosen to match apps/kbench (rtoos) and to be the fastest sensible FreeRTOS setup:
 * no asserts, no trace, no run-time statistics, no software timers, port-optimised task
 * selection (CLZ), static allocation. heap_4 is linked only for the "nearest equivalent" of the
 * rtoos ObjectPool. rtoos keeps its contract checks (quick_enforce traps) and its per-thread run
 * counters on: every difference here favours FreeRTOS.
 */
#ifndef FREERTOS_CONFIG_H
#define FREERTOS_CONFIG_H

#define configCPU_CLOCK_HZ                      PERFCMP_CPU_HZ  /* CMake: the core clock of the board */
#define configTICK_RATE_HZ                      1000
#define configUSE_PREEMPTION                    1
#define configUSE_TIME_SLICING                  0   /* Thread-Metric rule; rtoos: time_slice 0 */
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1
#define configUSE_TICKLESS_IDLE                 0
#define configMAX_PRIORITIES                    32  /* Thread-Metric priorities 1..31 */
#define configMINIMAL_STACK_SIZE                128
#define configMAX_TASK_NAME_LEN                 8
#define configTICK_TYPE_WIDTH_IN_BITS           TICK_TYPE_WIDTH_32_BITS
#define configIDLE_SHOULD_YIELD                 1
#define configTASK_NOTIFICATION_ARRAY_ENTRIES   1
#define configQUEUE_REGISTRY_SIZE               0
#define configUSE_NEWLIB_REENTRANT              0
#define configENABLE_BACKWARD_COMPATIBILITY     0
#define configUSE_MINI_LIST_ITEM                1
#define configSTACK_DEPTH_TYPE                  uint32_t
#define configMESSAGE_BUFFER_LENGTH_TYPE        size_t
#define configHEAP_CLEAR_MEMORY_ON_FREE         0

#define configUSE_TIMERS                        0
#define configUSE_EVENT_GROUPS                  0
#define configUSE_STREAM_BUFFERS                0

#define configSUPPORT_STATIC_ALLOCATION         1
#define configSUPPORT_DYNAMIC_ALLOCATION        1   /* heap_4 for the pool comparison only */
#define configTOTAL_HEAP_SIZE                   4096
#define configAPPLICATION_ALLOCATED_HEAP        0
#define configKERNEL_PROVIDED_STATIC_MEMORY     1

/* Cortex-M33, 4 priority bits (STM32H563). Kernel mask 5: priorities 5..15 may call the
 * FromISR API (rtoos kbench uses 6 for the kernel-aware IRQ and 1 for the zero-latency IRQ). */
#define configPRIO_BITS                         4
#define configKERNEL_INTERRUPT_PRIORITY         (15 << (8 - configPRIO_BITS))
#define configMAX_SYSCALL_INTERRUPT_PRIORITY    (5 << (8 - configPRIO_BITS))
#define configMAX_API_CALL_INTERRUPT_PRIORITY   configMAX_SYSCALL_INTERRUPT_PRIORITY

#define configENABLE_FPU                        1
#define configENABLE_MPU                        0
#define configENABLE_TRUSTZONE                  0
#define configRUN_FREERTOS_SECURE_ONLY          1   /* TZEN=0: the core runs in the Secure state, like rtoos */
#define configENABLE_MVE                        0
#define configCHECK_HANDLER_INSTALLATION        0

#define configUSE_IDLE_HOOK                     0
#define configUSE_TICK_HOOK                     0
#define configUSE_MALLOC_FAILED_HOOK            0
#define configUSE_DAEMON_TASK_STARTUP_HOOK      0
#define configCHECK_FOR_STACK_OVERFLOW          0   /* PSPLIM checks in hardware, as in rtoos */
#define configGENERATE_RUN_TIME_STATS           0
#define configUSE_TRACE_FACILITY                0
#define configUSE_STATS_FORMATTING_FUNCTIONS    0
#define configUSE_CO_ROUTINES                   0
#define configUSE_MUTEXES                       0
#define configUSE_RECURSIVE_MUTEXES             0
#define configUSE_COUNTING_SEMAPHORES           1
#define configUSE_TASK_NOTIFICATIONS            1

#define INCLUDE_vTaskPrioritySet                0
#define INCLUDE_uxTaskPriorityGet               0
#define INCLUDE_vTaskDelete                     0
#define INCLUDE_vTaskSuspend                    1   /* portMAX_DELAY blocks forever */
#define INCLUDE_vTaskDelay                      1
#define INCLUDE_xTaskDelayUntil                 0
#define INCLUDE_xTaskGetSchedulerState          0
#define INCLUDE_xTaskGetCurrentTaskHandle       0
#define INCLUDE_uxTaskGetStackHighWaterMark     0
#define INCLUDE_xTaskGetIdleTaskHandle          0
#define INCLUDE_eTaskGetState                   0
#define INCLUDE_xTaskResumeFromISR              1   /* Thread-Metric interrupt preemption */
#define INCLUDE_xTaskAbortDelay                 0
#define INCLUDE_xTaskGetHandle                  0

/* the vector table of rtoos (port/stm32h563/src/vectors.cpp) names the CMSIS handlers */
#define vPortSVCHandler     SVC_Handler
#define xPortPendSVHandler  PendSV_Handler
#define xPortSysTickHandler SysTick_Handler

#endif /* FREERTOS_CONFIG_H */
