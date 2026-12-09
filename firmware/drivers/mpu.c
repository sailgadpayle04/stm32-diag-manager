#include "mpu.h"

#include "stm32f4xx.h"

bool mpu_guard_init(uint32_t base, uint32_t size)
{
    if (size < 32U || (size & (size - 1U)) != 0U || (base & (size - 1U)) != 0U) {
        return false;
    }
    if ((MPU->TYPE & MPU_TYPE_DREGION_Msk) == 0U) {
        return false;                           /* no MPU on this part */
    }

    /* RASR.SIZE encodes 2^(SIZE+1) bytes. */
    uint32_t log2 = 31U - (uint32_t)__CLZ(size);

    __DMB();
    MPU->CTRL = 0U;                             /* off while reprogramming */
    MPU->RNR  = MPU_GUARD_REGION;
    MPU->RBAR = base;
    MPU->RASR = MPU_RASR_XN_Msk                 /* never execute */
              | (0U << MPU_RASR_AP_Pos)         /* no access, any privilege */
              | MPU_RASR_S_Msk | MPU_RASR_C_Msk /* normal SRAM attributes */
              | ((log2 - 1U) << MPU_RASR_SIZE_Pos)
              | MPU_RASR_ENABLE_Msk;
    /* PRIVDEFENA: default map for all other addresses. HFNMIENA = 0: the
       MPU is bypassed inside HardFault/NMI, so a HardFault can still use
       the stack after an overflow escalated. */
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    __DSB();
    __ISB();
    return true;
}

void mpu_disable(void)
{
    __DMB();
    MPU->CTRL = 0U;
    __DSB();
    __ISB();
}

bool mpu_guard_enabled(void)
{
    if ((MPU->CTRL & MPU_CTRL_ENABLE_Msk) == 0U) {
        return false;
    }
    MPU->RNR = MPU_GUARD_REGION;
    return (MPU->RASR & MPU_RASR_ENABLE_Msk) != 0U;
}
