# STM32 Embedded Diagnostic & Management System

Register-level firmware for the **STM32F446RE (Nucleo-F446RE)** that turns the
board into a small embedded controller. A PC can query, control and diagnose
it over the ST-LINK virtual COM port.

- Bare-metal C, CMSIS headers only (no HAL)
- Custom startup code and linker script
- UART console with a command interface
- Diagnostics: system info, uptime, memory, faults, event log, performance
- FreeRTOS version as the final stage
- Python host application for monitoring

The only hardware needed is the Nucleo board and a USB cable. Any "sensor"
data shown later is generated in firmware and labelled as simulated.

## Status

| Module | Content | State |
|---|---|---|
| 1 | Startup, linker script, RCC 180 MHz, GPIO, SysTick, debounced button | verified on hardware |
| 2 | Polling USART2 driver, console line editor | verified on hardware (line-editing/overrun tests open) |
| 3 | NVIC, IRQ + DMA serial transport, lock-free ring buffers | verified on hardware |
| 4 | CLI engine: tokenizer, table dispatcher, argument validation, history | verified on hardware |
| 5 | Diagnostic services (GPIO, timers, uptime, logging, faults) | – |
| 6 | Memory & performance monitoring, HardFault diagnostics | – |
| 7 | Python monitoring application | – |
| 8 | FreeRTOS integration | – |

## Layout

```
firmware/
  app/        main loop, console, command modules (cmd_*.c)
  bsp/        Nucleo-F446RE pin mapping, LED/button/VCP, DMA mapping
  cli/        command engine: tokenizer, dispatcher, argument validation
  comm/       communication layer: ring buffer, serial (poll/irq/dma)
  drivers/    register-level drivers: rcc, gpio, systick, uart, nvic, dma
  startup/    vector table + Reset_Handler (C), newlib _sbrk
  cmsis/      CMSIS core + STM32F4 device headers
  STM32F446RETX_FLASH.ld
  .project / .cproject   STM32CubeIDE project (Debug + Release)
  Makefile               same build from the command line / CI
tools/        Python host scripts (serial terminal, stress test)
docs/         module notes, register tables, build guide, test log
```

## Quick start

**STM32CubeIDE:** *File > Import > Existing Projects into Workspace*, select
`firmware/` (don't copy it into the workspace), build, then *Debug As > STM32
C/C++ Application*.

**Command line:**

```bash
cd firmware
make && make flash
```

Then open the console (115200 8N1):

```bash
python tools/serial_term.py COM5
```

```
STM32 DEVICE MANAGER v0.4.0
Build: Dec  7 2026 10:15:02
Reset cause: reset pin (RCC_CSR flags 0x04000000)
SYSCLK 180000000 Hz (PLL), PCLK1 45000000 Hz, PCLK2 90000000 Hz
Console 115200 baud requested, 115089 actual, transport dma
STM32>
```

See [docs/build-and-flash.md](docs/build-and-flash.md) for toolchain setup
and the STM32CubeIDE import steps.

## Documentation

- [Module 1: hardware initialization](docs/01-hardware-init.md)
- [Module 2: UART polling driver](docs/02-uart-polling.md)
- [Module 3: interrupts, ring buffers and DMA](docs/03-interrupts-dma.md)
- [Module 4: command-line interface](docs/04-cli.md)
- [Test log](docs/test-log.md)
