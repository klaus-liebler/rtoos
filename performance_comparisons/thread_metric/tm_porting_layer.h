/* SPDX-License-Identifier: MIT
 *
 * Thread-Metric porting layer header for the STM32H563 (Cortex-M33) of the Factory Control Unit,
 * replacing the IAR/SVC one of the suite (its readme: the porting layer is to be adapted).
 *
 * TM_CAUSE_INTERRUPT pends a real NVIC interrupt (TIM2, kernel-aware priority) by software and
 * waits until it was taken, so the handler runs as a processor interrupt with the full context
 * save the suite asks for. The SVC that the original uses is the start-up SVC of both kernels
 * here. Both porting layers (tm_porting_layer_rtoos.cpp, tm_porting_layer_freertos.cpp) use it.
 */
#ifndef TM_PORTING_LAYER_H
#define TM_PORTING_LAYER_H

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif
void tm_cause_interrupt(void);
#ifdef __cplusplus
}
#endif

#define TM_CAUSE_INTERRUPT tm_cause_interrupt();

#endif
