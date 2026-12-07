#ifndef DMA_H
#define DMA_H

#include <stdint.h>
#include "stm32f4xx.h"

/* Per-stream status flags, normalised to bit 0 (RM0390 9.5.1/9.5.2).
   In the real LISR/HISR they sit at offset 0, 6, 16, 22 for stream 0/4,
   1/5, 2/6, 3/7. */
#define DMA_FLAG_FE   (1UL << 0)    /* FIFO error */
#define DMA_FLAG_DME  (1UL << 2)    /* direct mode error */
#define DMA_FLAG_TE   (1UL << 3)    /* transfer error */
#define DMA_FLAG_HT   (1UL << 4)    /* half transfer */
#define DMA_FLAG_TC   (1UL << 5)    /* transfer complete */
#define DMA_FLAG_ALL  (DMA_FLAG_FE | DMA_FLAG_DME | DMA_FLAG_TE | DMA_FLAG_HT | DMA_FLAG_TC)

void     dma_stream_disable(DMA_Stream_TypeDef *s);
uint32_t dma_get_flags(const DMA_TypeDef *dma, uint32_t stream);
void     dma_clear_flags(DMA_TypeDef *dma, uint32_t stream, uint32_t flags);

#endif /* DMA_H */
