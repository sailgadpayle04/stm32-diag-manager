# Module 2: UART driver (polling)

Goal: two-way text communication between the PC and the STM32 over the
ST-LINK virtual COM port, using a register-level USART driver with no
interrupts yet.

> **Note:** Module 3 moved receive handling and the error counters into
> `comm/serial.c` (the `uart errors` command is now `serial`). Polling is still
> available as `serial mode poll`. This page describes the Module 2 design.
> See the git history for the original code.

Files: `drivers/uart.c`, `bsp/board.c` (`board_vcp_init`), `app/console.c`,
`app/main.c`, `tools/serial_term.py`

## 1. Signal path

```
PC (COMx, 115200 8N1) <-USB-> ST-LINK MCU <-UART-> PA2/PA3 <-> USART2 (APB1, 45 MHz)
```

On the Nucleo-64, USART2 on PA2/PA3 is connected to the ST-LINK by default
(solder bridges SB13/SB14 closed). It does not go to the Arduino D0/D1 header.

## 2. Configuration sequence

| Step | Register | Value | Notes |
|---|---|---|---|
| 1 | `RCC_AHB1ENR.GPIOAEN` | 1 | GPIOA clock |
| 2 | `GPIOA_AFRL[11:8]`, `[15:12]` | 7, 7 | AF7 = USART1..3 for PA2, PA3 |
| 3 | `GPIOA_MODER[5:4]`, `[7:6]` | 10, 10 | alternate function |
| 4 | `GPIOA_PUPDR[7:6]` | 01 | pull-up on RX so the line idles high |
| 5 | `RCC_APB1ENR.USART2EN` | 1 (bit 17) | USART2 clock |
| 6 | `USART2_CR1` | 0 | UE = 0 while configuring |
| 7 | `USART2_CR2`, `CR3` | 0 | 1 stop bit, no flow control, no DMA |
| 8 | `USART2_BRR` | 0x187 | see below |
| 9 | `USART2_CR1` | TE \| RE, then UE | 8 data bits (M = 0), no parity, OVER8 = 0 |

## 3. Baud rate

With oversampling by 16:

```
baud     = f_PCLK / (16 × USARTDIV)
BRR      = 16 × USARTDIV = f_PCLK / baud       (rounded)
BRR[15:4] = mantissa, BRR[3:0] = fraction (sixteenths)
```

For PCLK1 = 45 MHz:

| Baud | f/baud | BRR | Mantissa.Fraction | Actual baud | Error |
|---|---|---|---|---|---|
| 9600 | 4687.5 | 4688 (0x1250) | 293.0 | 9599.0 | −0.01 % |
| 57600 | 781.25 | 781 (0x30D) | 48.13 | 57618 | +0.03 % |
| 115200 | 390.625 | 391 (0x187) | 24.7 | 115089 | −0.10 % |
| 230400 | 195.31 | 195 (0xC3) | 12.3 | 230769 | +0.16 % |
| 921600 | 48.83 | 49 (0x31) | 3.1 | 918367 | −0.35 % |

A total error of about 2 % between both ends is the practical limit for 8N1.
`uart_init()` returns the achieved rate, and the banner prints it.

> If the PLL init fails and the core stays on HSI, PCLK1 = 16 MHz and BRR is
> recomputed from the live clock (139 → 115108 baud). That's why the driver
> takes `pclk_hz` as a parameter instead of using a constant.

## 4. Transmit and receive (polling)

**TX** `uart_putc()`: wait for `SR.TXE` = 1 (data register empty), then write `DR`.
TXE only means the byte moved into the shift register. `uart_flush()` waits
for `SR.TC` (transmission complete), which you need before a reset or before
disabling the USART. Otherwise the last character gets cut off.

**RX** `uart_try_getc()` is non-blocking:

1. Read `SR`. If neither RXNE nor ORE is set, return "nothing".
2. Read `DR`. The **SR-then-DR read sequence** clears RXNE *and* the error
   flags ORE, NF, FE and PE. There's no separate "clear" register on the F4.
3. Count any error flags in `uart_err_stats` (the command `uart errors`
   shows the counts).

## 5. The polling limitation: overrun

At 115200 baud a byte arrives every ~87 µs. The driver has a single-byte data
register. If the main loop doesn't read `DR` within one character time, the
next byte sets ORE and is lost.

Ways to see it happen:

- Add `systick_delay_ms(5);` inside the main loop, then paste a long line into
  the terminal.
- Run `uart errors`. The overrun count goes up and characters are missing.

This is the reason for Module 3 (RXNE interrupt + ring buffer, then DMA).

## 6. Console line editor

`console_poll_line()` is a small non-blocking line editor that runs from
the superloop, so the LED keeps blinking while you type:

| Input | Action |
|---|---|
| printable 0x20–0x7E | append (up to 80 chars) and echo; BEL when full |
| BS (0x08) / DEL (0x7F) | remove last char, echo `"\b \b"` |
| CR, LF, or CRLF | finish line (the LF in CRLF is ignored) |
| Ctrl-C (0x03) | discard line |
| other | ignored |

Commands handled by `main.c` for now (replaced by the Module 4 parser):
`help`, `led on|off|blink`, `button`, `clocks`, `uart errors`. Anything else
is echoed back.

## 7. Verification

- [ ] Banner appears after pressing the black RESET button (B2)
- [ ] Reset cause shows "reset pin" after B2, "power-on" after replugging USB
- [ ] `clocks` reports SYSCLK 180000000, PCLK1 45000000, PCLK2 90000000
- [ ] `led on` / `led off` / `led blink` work, and B1 still changes the period
- [ ] Backspace edits the line; an 81st character rings the bell
- [ ] Pasting a 200-character line with a 5 ms delay in the loop raises `overrun`
- [ ] Logic analyser on PA2: bit time ≈ 8.68 µs

## 8. Exercises

1. Calculate BRR for 460800 baud at PCLK1 = 45 MHz. Then switch to OVER8 = 1
   and calculate it again (the fraction is now 3 bits). Which has lower error?
2. Set the terminal to 9600 while the board runs at 115200 and type. Which
   error counter goes up, and why?
3. Enable even parity (`CR1.M = 1`, `CR1.PCE = 1`) on both ends. Why must M be
   1 for 8 data bits plus parity?
4. Make `uart_putc` time out instead of blocking forever. When could TXE
   never be set?
5. Measure how long `console_printf` of the banner blocks the CPU, using
   SysTick or the DWT cycle counter (DWT comes properly in Module 6).
