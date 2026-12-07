# Module 3: Interrupts, ring buffers and DMA

Goal: stop losing bytes when the main loop is busy, and stop the CPU waiting
for the UART to transmit. Module 2's polling driver had both problems.

> **Note:** since Module 4 the commands on this page are grouped: `serial` →
> `serial status`, `loopdelay` / `txtest` / `selftest` → `debug loopdelay` /
> `debug txtest` / `debug selftest`.

Files: `drivers/nvic.c`, `drivers/dma.c`, `drivers/critical.h`,
`comm/ringbuf.c`, `comm/serial.c`, `app/selftest.c`, `tools/serial_stress.py`

## 1. Architecture

```
                 main loop (console, commands)
                    |  serial_write()        ^  serial_read()/getc()
                    v                        |
             +-------------+          +-------------+
             |  TX ring    |          |  RX ring    |      comm/ringbuf.c
             |  1024 B     |          |  512 B      |      (lock-free SPSC)
             +-------------+          +-------------+
                    |                        ^
       IRQ mode: TXE ISR           IRQ mode: RXNE ISR
       DMA mode: DMA1 Stream6      DMA mode: DMA1 Stream5 circular 128 B
                 (block per TC)              + HT/TC/IDLE ISRs copy out
                    v                        |
                 USART2 TX  ------------  USART2 RX      drivers/uart.c
                    |                        ^
                    +--- PA2/PA3 -> ST-LINK VCP -> PC ---+
```

`comm/serial.c` offers three transports behind one API. You can switch
between them at run time (`serial mode poll|irq|dma`) to compare them on the
board. DMA is the default.

## 2. Ring buffer (`comm/ringbuf.c`)

Single-producer / single-consumer, lock-free:

- Size is a power of two, so the index is `counter & mask`. No modulo and
  no branch.
- `head` and `tail` are **free-running 32-bit counters**. `count = head - tail`
  is correct even after the counters wrap past 2^32, because unsigned
  subtraction wraps too. That also means all N slots can be used. The usual
  "keep one slot empty to tell full from empty" trick isn't needed.
- Only the producer writes `head` and only the consumer writes `tail`.
  When one side runs in an ISR and the other in the main loop, each index
  has exactly one writer, so no locking is needed.
- A barrier (`dmb` + compiler memory clobber) sits between writing the data
  and publishing the new index. Without it the compiler may reorder the
  stores, and the ISR could see the new `head` before the byte is written.
- `rb_peek_contig()` / `rb_advance()` hand a contiguous block to DMA without
  copying, and free it only after the DMA has finished reading it.

The `selftest` command runs 58 checks on the target, including the
counter wrap-around at 0xFFFF_FFFC and the contiguous-block logic at
the buffer end.

## 3. NVIC (`drivers/nvic.c`)

| Register | Use |
|---|---|
| `SCB->AIRCR` | PRIGROUP = 3: all 4 priority bits are pre-emption priority. The write needs VECTKEY 0x05FA. |
| `NVIC->IP[n]` | priority in bits [7:4] (STM32F4 implements 4 bits) |
| `NVIC->ISER[n] / ICER[n]` | enable / disable, bit `irq % 32` of word `irq / 32` |
| `NVIC->ICPR[n]` | clear a stale pending interrupt before enabling |

Priority plan: USART2, DMA1 Stream5 and DMA1 Stream6 all use **6**, and
SysTick uses 15. Because the three comm handlers share a level, they never
pre-empt each other. So `rx_dma_process()` and the TX DMA state can be shared
between them without locks. Level 6 is chosen with FreeRTOS in mind
(Module 8), where interrupts that call RTOS APIs must be numerically ≥
`configMAX_SYSCALL_INTERRUPT_PRIORITY` (5).

## 4. IRQ mode

- **RX:** `CR1.RXNEIE` gives an interrupt per received byte (and on ORE). The
  ISR reads SR then DR and pushes the byte into the RX ring.
- **TX:** `serial_write()` copies into the TX ring, then sets `CR1.TXEIE`. The
  ISR moves one byte into DR per TXE. When the ring is empty it clears TXEIE
  itself, otherwise TXE would keep firing.
- The main loop sets TXEIE inside a short critical section. Setting it is a
  read-modify-write of CR1, and the ISR can clear TXEIE in the middle of it,
  which would lose an update.

Cost: one interrupt per byte in each direction (about 1,500 for the stress
test below).

## 5. DMA mode

DMA1 request mapping (RM0390 table 28): USART2_RX = **Stream 5, channel 4**,
USART2_TX = **Stream 6, channel 4**.

### RX: circular DMA + IDLE line

| Register | Value |
|---|---|
| `S5PAR` | `&USART2->DR` |
| `S5M0AR` | `rx_dma_buf` (128 B) |
| `S5NDTR` | 128 |
| `S5CR` | CHSEL=4, PL=high, MINC, CIRC, HTIE, TCIE, TEIE, DIR=P→M, 8-bit |
| `USART2_CR3` | DMAR, EIE (error interrupt while DMA owns RX) |
| `USART2_CR1` | IDLEIE |

The DMA fills the buffer forever (`CIRC`). Its write position is
`128 - NDTR`. Three events trigger `rx_dma_process()`, which copies everything
between the last position and the current one into the RX ring:

- **HT** (64 bytes in) and **TC** (128 bytes in, wrapped) cover long streams.
- **IDLE** (line quiet for one character time) covers short bursts, such as
  a typed command. Without it, a 7-byte command would sit in the DMA buffer
  until 57 more bytes arrived.

Typing `serial` (7 bytes) costs **one** USART interrupt (the IDLE). In IRQ
mode it costs 7.

### TX: block transfers from the ring

`serial_write()` copies into the TX ring and calls `tx_dma_start_if_idle()`.
That takes the largest contiguous block at the ring tail and programs
`S6M0AR`/`S6NDTR`, then sets EN. On TC the ISR frees the block
(`rb_advance`) and immediately chains the next one. The block is freed only
at TC because until then the DMA is still reading from it.

### Flags and errata-style details

- DMA status flags for streams 4–7 are in `HISR`/`HIFCR` at bit offsets
  0/6/16/22. `drivers/dma.c` normalises them so callers just use
  `DMA_FLAG_TC` etc.
- `dma_stream_disable()` waits for EN to read back 0. The stream finishes
  the current item first, and its registers are read-only until it stops.
- On a transfer error the hardware clears EN, so the RX ISR restarts the
  circular stream.

## 6. Switching modes at run time

`serial_set_mode()` drains TX (`serial_flush`, which waits for both the ring
and TC), masks interrupts briefly to switch off the USART interrupt/DMA
enables, saves bytes the DMA has already received, disables the NVIC lines
and both streams, then starts the new mode. Bytes that arrive during the few
microseconds of the switch can be lost. That's fine for a diagnostic
command.

## 7. Results on the board

`python tools/serial_stress.py COM3`, which sends 6 × 60-character lines in a
single write while the firmware's main loop is slowed to 20 ms per pass
(`loopdelay 20`):

| Mode | Lines intact | ORE events | USART IRQs | DMA RX / TX IRQs |
|---|---|---|---|---|
| poll | **0 / 6** | 3 | 0 | 0 / 0 |
| irq | 6 / 6 | 0 | 1489 | 0 / 0 |
| dma | 6 / 6 | 0 | 16 | 6 / 59 |

The RX ring peaked at 305/512 bytes during the burst. That's the buffering
that lets a busy main loop catch up later.

- **ORE counts events, not bytes.** ORE stays set while further bytes are
  lost, until SR+DR is read. Three overrun events in poll mode destroyed all
  six lines.
- **DMA TX IRQs are higher than you might expect** because the console
  echoes typed characters one at a time, and each 1-byte echo is its own DMA
  transfer. Batching the echo would reduce this. It's a trade-off between
  latency and interrupt count.

`txtest` (how long `serial_write` blocks the caller):

| Bytes | poll | irq | dma | Wire time |
|---|---|---|---|---|
| 256 | 22 ms | **0 ms** | **0 ms** | 22 ms |
| 2048 | 178 ms | 89 ms | 95 ms | 178 ms |

With 2048 bytes the data is twice the TX ring size, so the writer has to
wait until about half has been sent. The ring size sets how much output
the firmware can queue without blocking.

## 8. Verification

- [x] `selftest`: 58/58 ring buffer checks pass on target
- [x] Burst test: poll loses data, irq/dma deliver 6/6 lines
- [x] Mode switching poll ↔ irq ↔ dma without losing the console
- [x] `txtest 256` returns in 0 ms with irq/dma
- [ ] Logic analyser: confirm back-to-back TX frames in DMA mode (no gaps
      between bytes within a block)
- [ ] Paste a >512-byte block with `loopdelay 100` and watch `dropped`
      go up when the RX ring overflows

## 9. Exercises

1. Disable IDLEIE in DMA mode and type a command. What happens, and after
   how many characters does it finally get through?
2. Make the RX DMA buffer 16 bytes. What is the longest the main loop can
   be blocked before data is lost? (Hint: at most half a buffer between HT
   and TC interrupts, plus the ring.)
3. Put USART2 at priority 6 and DMA RX at priority 7. Which shared state in
   `serial.c` would now need protection, and why?
4. Remove the `dmb` in `rb_put()`, build with `-O2`, and look at the
   disassembly of the USART ISR. Does the compiler reorder the stores?
5. Batch the console echo (send the echoes once per `console_poll_line`
   call instead of per character) and measure the DMA TX interrupt count
   again.
