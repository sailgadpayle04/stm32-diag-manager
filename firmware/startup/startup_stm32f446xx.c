/*
 * Startup code and vector table for STM32F446xx, written in C.
 *
 * On reset the Cortex-M4 loads:
 *   word 0 of the vector table -> MSP (initial stack pointer)
 *   word 1 of the vector table -> PC  (Reset_Handler)
 *
 * Reset_Handler then has to build the C runtime environment by hand:
 * copy .data from flash to RAM, zero .bss, enable the FPU (we compile with
 * -mfloat-abi=hard), run static constructors and finally call main().
 *
 * Every handler is a weak alias of Default_Handler, so a driver only has to
 * define a function with the matching name to hook an interrupt.
 */

#include <stdint.h>
#include "stm32f4xx.h"

/* Symbols from the linker script */
extern uint32_t _estack;
extern uint32_t _sidata;
extern uint32_t _sdata;
extern uint32_t _edata;
extern uint32_t _sbss;
extern uint32_t _ebss;

extern int main(void);
extern void __libc_init_array(void);

void Reset_Handler(void);
void Default_Handler(void);

/* IPSR value of the last unhandled exception (inspect in debugger). */
volatile uint32_t g_unhandled_irq_ipsr;

/* ---- Cortex-M4 core exceptions ---------------------------------------- */
void NMI_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void HardFault_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void MemManage_Handler(void)  __attribute__((weak, alias("Default_Handler")));
void BusFault_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void)        __attribute__((weak, alias("Default_Handler")));
void DebugMon_Handler(void)   __attribute__((weak, alias("Default_Handler")));
void PendSV_Handler(void)     __attribute__((weak, alias("Default_Handler")));
void SysTick_Handler(void)    __attribute__((weak, alias("Default_Handler")));

/* ---- STM32F446 peripheral interrupts (IRQn 0..96) --------------------- */
#define WEAK_IRQ(name) void name(void) __attribute__((weak, alias("Default_Handler")))

WEAK_IRQ(WWDG_IRQHandler);
WEAK_IRQ(PVD_IRQHandler);
WEAK_IRQ(TAMP_STAMP_IRQHandler);
WEAK_IRQ(RTC_WKUP_IRQHandler);
WEAK_IRQ(FLASH_IRQHandler);
WEAK_IRQ(RCC_IRQHandler);
WEAK_IRQ(EXTI0_IRQHandler);
WEAK_IRQ(EXTI1_IRQHandler);
WEAK_IRQ(EXTI2_IRQHandler);
WEAK_IRQ(EXTI3_IRQHandler);
WEAK_IRQ(EXTI4_IRQHandler);
WEAK_IRQ(DMA1_Stream0_IRQHandler);
WEAK_IRQ(DMA1_Stream1_IRQHandler);
WEAK_IRQ(DMA1_Stream2_IRQHandler);
WEAK_IRQ(DMA1_Stream3_IRQHandler);
WEAK_IRQ(DMA1_Stream4_IRQHandler);
WEAK_IRQ(DMA1_Stream5_IRQHandler);
WEAK_IRQ(DMA1_Stream6_IRQHandler);
WEAK_IRQ(ADC_IRQHandler);
WEAK_IRQ(CAN1_TX_IRQHandler);
WEAK_IRQ(CAN1_RX0_IRQHandler);
WEAK_IRQ(CAN1_RX1_IRQHandler);
WEAK_IRQ(CAN1_SCE_IRQHandler);
WEAK_IRQ(EXTI9_5_IRQHandler);
WEAK_IRQ(TIM1_BRK_TIM9_IRQHandler);
WEAK_IRQ(TIM1_UP_TIM10_IRQHandler);
WEAK_IRQ(TIM1_TRG_COM_TIM11_IRQHandler);
WEAK_IRQ(TIM1_CC_IRQHandler);
WEAK_IRQ(TIM2_IRQHandler);
WEAK_IRQ(TIM3_IRQHandler);
WEAK_IRQ(TIM4_IRQHandler);
WEAK_IRQ(I2C1_EV_IRQHandler);
WEAK_IRQ(I2C1_ER_IRQHandler);
WEAK_IRQ(I2C2_EV_IRQHandler);
WEAK_IRQ(I2C2_ER_IRQHandler);
WEAK_IRQ(SPI1_IRQHandler);
WEAK_IRQ(SPI2_IRQHandler);
WEAK_IRQ(USART1_IRQHandler);
WEAK_IRQ(USART2_IRQHandler);
WEAK_IRQ(USART3_IRQHandler);
WEAK_IRQ(EXTI15_10_IRQHandler);
WEAK_IRQ(RTC_Alarm_IRQHandler);
WEAK_IRQ(OTG_FS_WKUP_IRQHandler);
WEAK_IRQ(TIM8_BRK_TIM12_IRQHandler);
WEAK_IRQ(TIM8_UP_TIM13_IRQHandler);
WEAK_IRQ(TIM8_TRG_COM_TIM14_IRQHandler);
WEAK_IRQ(TIM8_CC_IRQHandler);
WEAK_IRQ(DMA1_Stream7_IRQHandler);
WEAK_IRQ(FMC_IRQHandler);
WEAK_IRQ(SDIO_IRQHandler);
WEAK_IRQ(TIM5_IRQHandler);
WEAK_IRQ(SPI3_IRQHandler);
WEAK_IRQ(UART4_IRQHandler);
WEAK_IRQ(UART5_IRQHandler);
WEAK_IRQ(TIM6_DAC_IRQHandler);
WEAK_IRQ(TIM7_IRQHandler);
WEAK_IRQ(DMA2_Stream0_IRQHandler);
WEAK_IRQ(DMA2_Stream1_IRQHandler);
WEAK_IRQ(DMA2_Stream2_IRQHandler);
WEAK_IRQ(DMA2_Stream3_IRQHandler);
WEAK_IRQ(DMA2_Stream4_IRQHandler);
WEAK_IRQ(CAN2_TX_IRQHandler);
WEAK_IRQ(CAN2_RX0_IRQHandler);
WEAK_IRQ(CAN2_RX1_IRQHandler);
WEAK_IRQ(CAN2_SCE_IRQHandler);
WEAK_IRQ(OTG_FS_IRQHandler);
WEAK_IRQ(DMA2_Stream5_IRQHandler);
WEAK_IRQ(DMA2_Stream6_IRQHandler);
WEAK_IRQ(DMA2_Stream7_IRQHandler);
WEAK_IRQ(USART6_IRQHandler);
WEAK_IRQ(I2C3_EV_IRQHandler);
WEAK_IRQ(I2C3_ER_IRQHandler);
WEAK_IRQ(OTG_HS_EP1_OUT_IRQHandler);
WEAK_IRQ(OTG_HS_EP1_IN_IRQHandler);
WEAK_IRQ(OTG_HS_WKUP_IRQHandler);
WEAK_IRQ(OTG_HS_IRQHandler);
WEAK_IRQ(DCMI_IRQHandler);
WEAK_IRQ(FPU_IRQHandler);
WEAK_IRQ(SPI4_IRQHandler);
WEAK_IRQ(SAI1_IRQHandler);
WEAK_IRQ(SAI2_IRQHandler);
WEAK_IRQ(QUADSPI_IRQHandler);
WEAK_IRQ(CEC_IRQHandler);
WEAK_IRQ(SPDIF_RX_IRQHandler);
WEAK_IRQ(FMPI2C1_EV_IRQHandler);
WEAK_IRQ(FMPI2C1_ER_IRQHandler);

typedef void (*vector_t)(void);

#define NUM_CORE_VECTORS 16U
#define NUM_IRQ_VECTORS  97U   /* IRQn 0..96 on STM32F446 */

__attribute__((section(".isr_vector"), used))
const vector_t g_vector_table[NUM_CORE_VECTORS + NUM_IRQ_VECTORS] = {
    (vector_t)(uintptr_t)&_estack,  /* Initial MSP */
    Reset_Handler,
    NMI_Handler,
    HardFault_Handler,
    MemManage_Handler,
    BusFault_Handler,
    UsageFault_Handler,
    0, 0, 0, 0,                     /* Reserved */
    SVC_Handler,
    DebugMon_Handler,
    0,                              /* Reserved */
    PendSV_Handler,
    SysTick_Handler,

    /* IRQn */
    WWDG_IRQHandler,                /*  0 */
    PVD_IRQHandler,                 /*  1 */
    TAMP_STAMP_IRQHandler,          /*  2 */
    RTC_WKUP_IRQHandler,            /*  3 */
    FLASH_IRQHandler,               /*  4 */
    RCC_IRQHandler,                 /*  5 */
    EXTI0_IRQHandler,               /*  6 */
    EXTI1_IRQHandler,               /*  7 */
    EXTI2_IRQHandler,               /*  8 */
    EXTI3_IRQHandler,               /*  9 */
    EXTI4_IRQHandler,               /* 10 */
    DMA1_Stream0_IRQHandler,        /* 11 */
    DMA1_Stream1_IRQHandler,        /* 12 */
    DMA1_Stream2_IRQHandler,        /* 13 */
    DMA1_Stream3_IRQHandler,        /* 14 */
    DMA1_Stream4_IRQHandler,        /* 15 */
    DMA1_Stream5_IRQHandler,        /* 16 */
    DMA1_Stream6_IRQHandler,        /* 17 */
    ADC_IRQHandler,                 /* 18 */
    CAN1_TX_IRQHandler,             /* 19 */
    CAN1_RX0_IRQHandler,            /* 20 */
    CAN1_RX1_IRQHandler,            /* 21 */
    CAN1_SCE_IRQHandler,            /* 22 */
    EXTI9_5_IRQHandler,             /* 23 */
    TIM1_BRK_TIM9_IRQHandler,       /* 24 */
    TIM1_UP_TIM10_IRQHandler,       /* 25 */
    TIM1_TRG_COM_TIM11_IRQHandler,  /* 26 */
    TIM1_CC_IRQHandler,             /* 27 */
    TIM2_IRQHandler,                /* 28 */
    TIM3_IRQHandler,                /* 29 */
    TIM4_IRQHandler,                /* 30 */
    I2C1_EV_IRQHandler,             /* 31 */
    I2C1_ER_IRQHandler,             /* 32 */
    I2C2_EV_IRQHandler,             /* 33 */
    I2C2_ER_IRQHandler,             /* 34 */
    SPI1_IRQHandler,                /* 35 */
    SPI2_IRQHandler,                /* 36 */
    USART1_IRQHandler,              /* 37 */
    USART2_IRQHandler,              /* 38 */
    USART3_IRQHandler,              /* 39 */
    EXTI15_10_IRQHandler,           /* 40 */
    RTC_Alarm_IRQHandler,           /* 41 */
    OTG_FS_WKUP_IRQHandler,         /* 42 */
    TIM8_BRK_TIM12_IRQHandler,      /* 43 */
    TIM8_UP_TIM13_IRQHandler,       /* 44 */
    TIM8_TRG_COM_TIM14_IRQHandler,  /* 45 */
    TIM8_CC_IRQHandler,             /* 46 */
    DMA1_Stream7_IRQHandler,        /* 47 */
    FMC_IRQHandler,                 /* 48 */
    SDIO_IRQHandler,                /* 49 */
    TIM5_IRQHandler,                /* 50 */
    SPI3_IRQHandler,                /* 51 */
    UART4_IRQHandler,               /* 52 */
    UART5_IRQHandler,               /* 53 */
    TIM6_DAC_IRQHandler,            /* 54 */
    TIM7_IRQHandler,                /* 55 */
    DMA2_Stream0_IRQHandler,        /* 56 */
    DMA2_Stream1_IRQHandler,        /* 57 */
    DMA2_Stream2_IRQHandler,        /* 58 */
    DMA2_Stream3_IRQHandler,        /* 59 */
    DMA2_Stream4_IRQHandler,        /* 60 */
    0,                              /* 61 reserved */
    0,                              /* 62 reserved */
    CAN2_TX_IRQHandler,             /* 63 */
    CAN2_RX0_IRQHandler,            /* 64 */
    CAN2_RX1_IRQHandler,            /* 65 */
    CAN2_SCE_IRQHandler,            /* 66 */
    OTG_FS_IRQHandler,              /* 67 */
    DMA2_Stream5_IRQHandler,        /* 68 */
    DMA2_Stream6_IRQHandler,        /* 69 */
    DMA2_Stream7_IRQHandler,        /* 70 */
    USART6_IRQHandler,              /* 71 */
    I2C3_EV_IRQHandler,             /* 72 */
    I2C3_ER_IRQHandler,             /* 73 */
    OTG_HS_EP1_OUT_IRQHandler,      /* 74 */
    OTG_HS_EP1_IN_IRQHandler,       /* 75 */
    OTG_HS_WKUP_IRQHandler,         /* 76 */
    OTG_HS_IRQHandler,              /* 77 */
    DCMI_IRQHandler,                /* 78 */
    0,                              /* 79 reserved */
    0,                              /* 80 reserved */
    FPU_IRQHandler,                 /* 81 */
    0,                              /* 82 reserved */
    0,                              /* 83 reserved */
    SPI4_IRQHandler,                /* 84 */
    0,                              /* 85 reserved */
    0,                              /* 86 reserved */
    SAI1_IRQHandler,                /* 87 */
    0,                              /* 88 reserved */
    0,                              /* 89 reserved */
    0,                              /* 90 reserved */
    SAI2_IRQHandler,                /* 91 */
    QUADSPI_IRQHandler,             /* 92 */
    CEC_IRQHandler,                 /* 93 */
    SPDIF_RX_IRQHandler,            /* 94 */
    FMPI2C1_EV_IRQHandler,          /* 95 */
    FMPI2C1_ER_IRQHandler,          /* 96 */
};

/* Catch a vector table that got out of step with the device header. */
_Static_assert(USART2_IRQn == 38, "vector table / IRQn mismatch");
_Static_assert(FMPI2C1_ER_IRQn == 96, "vector table / IRQn mismatch");

void Reset_Handler(void)
{
    /* Copy initialised data from flash to RAM */
    uint32_t *src = &_sidata;
    for (uint32_t *dst = &_sdata; dst < &_edata; ) {
        *dst++ = *src++;
    }

    /* Zero .bss */
    for (uint32_t *dst = &_sbss; dst < &_ebss; ) {
        *dst++ = 0U;
    }

    /* Enable the FPU: full access to coprocessors CP10 and CP11.
       Must happen before any floating point instruction executes,
       otherwise the core takes a UsageFault (NOCP). */
    SCB->CPACR |= (0xFUL << 20);
    __DSB();
    __ISB();

    /* Static constructors / newlib init */
    __libc_init_array();

    (void)main();

    /* main() should never return */
    for (;;) {
    }
}

void Default_Handler(void)
{
    /* IPSR holds the active exception number (16 + IRQn for interrupts). */
    g_unhandled_irq_ipsr = __get_IPSR();
    for (;;) {
    }
}
