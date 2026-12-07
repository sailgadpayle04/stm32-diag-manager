/*
 * DMA stream helpers (STM32F4 DMA1/DMA2, 8 streams each).
 *
 * Stream configuration itself (SxCR, SxPAR, SxM0AR, SxNDTR) is done by the
 * user of the stream, because the right settings depend on the transfer.
 * This file only hides the awkward flag register layout.
 */

#include "dma.h"

static const uint8_t k_flag_shift[4] = { 0U, 6U, 16U, 22U };

void dma_stream_disable(DMA_Stream_TypeDef *s)
{
    /* EN does not clear immediately if a transfer is in progress: the
       stream finishes the current data item first. The configuration
       registers are only writable once EN reads back 0. */
    s->CR &= ~DMA_SxCR_EN;
    while (s->CR & DMA_SxCR_EN) {
    }
}

uint32_t dma_get_flags(const DMA_TypeDef *dma, uint32_t stream)
{
    uint32_t isr = (stream < 4U) ? dma->LISR : dma->HISR;
    return (isr >> k_flag_shift[stream & 3U]) & DMA_FLAG_ALL;
}

void dma_clear_flags(DMA_TypeDef *dma, uint32_t stream, uint32_t flags)
{
    uint32_t value = (flags & DMA_FLAG_ALL) << k_flag_shift[stream & 3U];
    if (stream < 4U) {
        dma->LIFCR = value;
    } else {
        dma->HIFCR = value;
    }
}
