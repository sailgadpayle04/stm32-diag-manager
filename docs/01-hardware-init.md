# Module 1: Hardware initialization

Goal: get from reset to `main()` without any vendor startup code, set up the
clock tree, and drive the onboard LED and button with direct register access.

Files: `startup/startup_stm32f446xx.c`, `startup/syscalls.c`,
`STM32F446RETX_FLASH.ld`, `drivers/rcc.c`, `drivers/gpio.c`,
`drivers/systick.c`, `bsp/board.c`

## 1. Board resources used

| Function | Pin / peripheral | Notes |
|---|---|---|
| LD2 green LED | PA5 | active high, output push-pull |
| B1 user button | PC13 | active low, external pull-up R30 + RC filter on the board |
| VCP TX / RX | PA2 / PA3 | USART2, AF7, wired to the ST-LINK MCU |

## 2. Memory map

| Region | Address range | Size | Used for |
|---|---|---|---|
| Flash | 0x0800_0000 – 0x0807_FFFF | 512 KB | vector table, code, const data, `.data` init values |
| SRAM1 | 0x2000_0000 – 0x2001_BFFF | 112 KB | `.data`, `.bss`, heap |
| SRAM2 | 0x2001_C000 – 0x2001_FFFF | 16 KB | top of RAM → main stack |
| Peripherals | 0x4000_0000 – … | | APB1 0x4000_0000, APB2 0x4001_0000, AHB1 0x4002_0000 |
| Core (PPB) | 0xE000_0000 – … | | SysTick 0xE000_E010, NVIC 0xE000_E100, SCB 0xE000_ED00 |

With BOOT0 = 0 (Nucleo default), flash is aliased at 0x0000_0000, so the
core finds the vector table there.

RAM layout produced by the linker script (low → high):

```
0x2000_0000  .data   (copied from flash by Reset_Handler)
             .bss    (zeroed by Reset_Handler)
end ->       heap    (grows up, _sbrk refuses to pass _estack - _Min_Stack_Size)
             ...
_estack ->   stack   (grows down from 0x2002_0000)
```

## 3. Reset sequence

1. Core reads word 0 (`_estack`) → MSP, word 1 → PC (`Reset_Handler`).
2. `Reset_Handler` copies `.data` from its load address (`_sidata`, in flash)
   to its run address (`_sdata`..`_edata`, in RAM).
3. Zeroes `.bss` (`_sbss`..`_ebss`). This is what makes C's guarantee
   "statics start at 0" true.
4. Sets CP10/CP11 full access in `SCB->CPACR`. The code is built with
   `-mfloat-abi=hard`. Without this, the first FPU instruction (even one the
   compiler generates on its own) causes a UsageFault (NOCP).
5. `__libc_init_array()` runs constructors (not used in C, but newlib expects it).
6. `main()`.

The vector table is a `const` array placed in `.isr_vector`. Every handler is
a weak alias of `Default_Handler`, so defining `void USART2_IRQHandler(void)`
in any file overrides it at link time. `Default_Handler` saves IPSR in
`g_unhandled_irq_ipsr`, so you can see in the debugger which interrupt
was not handled (IPSR = 16 + IRQn).

## 4. Clock tree

After reset the core runs at 16 MHz from HSI. `rcc_clock_init_180mhz()`
switches it to 180 MHz:

```
HSI 16 MHz ── /M (8) ──> 2 MHz ── xN (180) ──> VCO 360 MHz ── /P (2) ──> SYSCLK 180 MHz
                                                         └── /Q (8) ──> 45 MHz (unused)
SYSCLK ── AHB /1 ──> HCLK 180 MHz ─┬─ APB1 /4 ──> PCLK1 45 MHz  (USART2, TIM2-7)
                                   └─ APB2 /2 ──> PCLK2 90 MHz  (TIM1/8, USART1/6)
                                   (APB timer clocks are x2 when the prescaler is not 1)
```

Constraints (RM0390 / DS10693):

- VCO input 1–2 MHz (2 MHz recommended for lowest jitter) → M = 8
- VCO output 100–432 MHz → 360 MHz
- SYSCLK > 168 MHz needs **voltage scale 1 + over-drive**
- APB1 ≤ 45 MHz, APB2 ≤ 90 MHz
- Flash at 180 MHz, 2.7–3.6 V → **5 wait states**

Order of operations. Getting this wrong is the classic reason a board
"hangs at the clock switch":

| Step | Register | Value / bits | Why |
|---|---|---|---|
| 1 | `RCC_CR.HSION`, `RCC_CFGR.SW = 00` | | make sure we run from HSI and PLL is off before touching PLLCFGR |
| 2 | `RCC_APB1ENR.PWREN`, `PWR_CR.VOS = 11` | | PWR registers need their bus clock; scale 1 |
| 3 | `RCC_PLLCFGR` | M=8, N=180, P=00 (/2), SRC=HSI, Q=8, R=2 | |
| 4 | `RCC_CR.PLLON` | | starts locking in the background |
| 5 | `PWR_CR.ODEN` → wait `PWR_CSR.ODRDY` | | over-drive ready |
| 6 | `PWR_CR.ODSWEN` → wait `PWR_CSR.ODSWRDY` | | regulator switched to over-drive |
| 7 | `FLASH_ACR` | LATENCY=5, PRFTEN, ICEN, DCEN | **before** raising the clock |
| 8 | `RCC_CFGR` | HPRE=/1, PPRE1=/4 (101), PPRE2=/2 (100) | APB limits |
| 9 | wait `RCC_CR.PLLRDY`, `RCC_CFGR.SW = 10` → wait `SWS = 10` | | switch SYSCLK to PLL |

Every wait has a timeout. If one expires, the function returns an error code,
the core keeps running on HSI, and the banner prints a warning. The board
stays usable, so you can still diagnose the problem.

`rcc_get_sysclk()/hclk()/pclk1()/pclk2()` decode the live register values
instead of returning `#define`s. The UART baud rate calculation depends on
PCLK1, so if the clock setup only half-worked, the baud rate is still right.

## 5. GPIO

| Register | Width per pin | LED (PA5) | Button (PC13) |
|---|---|---|---|
| `RCC_AHB1ENR` | 1 bit per port | GPIOAEN (bit 0) | GPIOCEN (bit 2) |
| `MODER` | 2 | 01 output | 00 input |
| `OTYPER` | 1 | 0 push-pull | – |
| `OSPEEDR` | 2 | 00 low | – |
| `PUPDR` | 2 | 00 none | 00 none (board pull-up) |
| `BSRR` | write-only | set bit 5 / reset bit 21 | – |
| `IDR` | 1 | – | bit 13, 0 = pressed |

Details:

- The LED output level is written **before** MODER switches the pin to output,
  so the pin never glitches high.
- Output writes use `BSRR`. It's a single write with no read-modify-write,
  so an interrupt that touches another pin on the same port can't corrupt it.
- After setting a clock enable bit there's a dummy read of the same RCC
  register. The STM32F446 errata (ES0298) says the peripheral needs a couple
  of clock cycles before its registers can be accessed.

## 6. SysTick

| Register | Value | Meaning |
|---|---|---|
| `SYST_LOAD` | 180 000 − 1 | 1 ms at 180 MHz |
| `SYST_VAL` | 0 | clear current value |
| `SYST_CSR` | CLKSOURCE \| TICKINT \| ENABLE | HCLK, interrupt, run |
| `SHPR3[31:24]` | 0xF0 | lowest priority (via `NVIC_SetPriority`) |

`systick_millis()` returns a 32-bit counter. Elapsed time is always computed
as `now - start` with unsigned arithmetic, which still works when the counter
wraps around after about 49.7 days.

## 7. Button debouncing

Mechanical contacts bounce for a few ms. The button module samples the pin
from the main loop and runs a four-state machine (`RELEASED → PRESS_WAIT →
PRESSED → RELEASE_WAIT`). The input must stay stable for 20 ms before the
state changes. A press is reported once, as an event that the main loop
consumes with `board_button_take_press()`.

## 8. Verification

- [ ] LD2 blinks at 1 Hz (500 ms toggle) after reset
- [ ] Each B1 press changes the blink period 500 → 250 → 100 → 500 ms, one step per press
- [ ] Debugger: `RCC->CFGR` SWS = 0b10, `FLASH->ACR` = 0x0705
- [ ] Debugger: `SystemCoreClock` = 180000000
- [ ] Optional: scope/logic analyser on PA5 confirms the period

## 9. Exercises

1. Change PLL_N to 168, turn off over-drive, set the matching flash latency,
   and check the UART still works. Which registers change, and why?
2. Comment out the `SCB->CPACR` line, add `volatile float f = 1.5f; f *= 2;`
   in `main()`, and find the fault in the debugger (look at `SCB->CFSR`).
3. Set `FLASH_ACR` latency to 1 while running at 180 MHz. What happens, and why
   is "set latency before raising the clock" the rule?
4. Look up `g_vector_table` in `build/stm32-diag.map` and check its address.
5. Replace the debounce state machine with a counter-based integrator and
   compare how they behave when you tap the button very quickly.
