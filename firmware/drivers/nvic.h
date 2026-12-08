#ifndef NVIC_H
#define NVIC_H

#include <stdint.h>
#include "stm32f4xx.h"

/*
 * Interrupt priority plan (4 priority bits on STM32F4, all used for
 * pre-emption, no sub-priority). Lower number = more urgent.
 *
 *   0-4   reserved for future "must never be delayed" handlers. With
 *         FreeRTOS (Module 8) these may not call RTOS APIs.
 *   5     configMAX_SYSCALL_INTERRUPT_PRIORITY boundary (later)
 *   6     USART2 + its DMA streams (communication)
 *   8     TIM6 periodic tick
 *   15    SysTick (time base)
 *
 * Faults (HardFault, MemManage, BusFault, UsageFault) have fixed or
 * higher priority and pre-empt all of these.
 */
#define IRQ_PRIO_COMM       6U
#define IRQ_PRIO_TIMER      8U
#define IRQ_PRIO_SYSTICK    15U

void nvic_set_priority_grouping(void);
void nvic_set_priority(IRQn_Type irq, uint32_t prio);
void nvic_enable(IRQn_Type irq);
void nvic_disable(IRQn_Type irq);
void nvic_clear_pending(IRQn_Type irq);
uint32_t nvic_is_enabled(IRQn_Type irq);

/* System reset through SCB_AIRCR.SYSRESETREQ. Safe to call from a fault
   handler. RCC_CSR reports it as a software reset. */
void nvic_system_reset(void) __attribute__((noreturn));

#endif /* NVIC_H */
