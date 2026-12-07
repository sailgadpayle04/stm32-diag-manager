# Test log

Hardware test results, recorded on the board. Fill in as each module is
verified. Note any bug found and how it was fixed. Those notes are the
most useful part of this file.

Board: Nucleo-F446RE (MB1136 rev __), ST-LINK firmware V2J33M25, target voltage 3.26 V
Toolchain: GNU Tools for STM32 14.3.rel1 (STM32CubeIDE 2.2.0), STM32CubeProgrammer 2.23.0

## Module 1: hardware init

| Date | Test | Expected | Result | Notes |
|---|---|---|---|---|
| | LED blinks after reset | 500 ms toggle | | |
| 2026-12-07 | B1 cycles blink period | 500/250/100 ms | PASS | 9 presses, exactly one step per press, no double events |
| 2026-12-07 | SYSCLK switched to PLL | CFGR.SWS = 10 | PASS | confirmed via `clocks`: source PLL, 180 MHz |
| | FLASH_ACR | 0x0705 | | |

## Module 2: UART polling

| Date | Test | Expected | Result | Notes |
|---|---|---|---|---|
| 2026-12-07 | Banner on reset | visible at 115200 | PASS | COM3, 115089 baud actual |
| 2026-12-07 | Reset cause after programmer reset | software | PASS | flags 0x14000000 (SFT + PIN) |
| | Reset cause (B2 / USB replug) | reset pin / power-on | | |
| 2026-12-07 | `clocks` | 180M / 45M / 90M | PASS | |
| | Line editing (BS, Ctrl-C, overflow) | as documented | | |
| | Overrun with 5 ms loop delay | counter increments | | |

## Module 3: interrupts, ring buffers, DMA

| Date | Test | Expected | Result | Notes |
|---|---|---|---|---|
| 2026-12-07 | `selftest` (ring buffer) | all checks pass | PASS | 58/58 on target |
| 2026-12-07 | Burst 6x60 chars, loopdelay 20, poll | data loss | PASS (lost) | 0/6 lines, 3 ORE events |
| 2026-12-07 | Same burst, irq | 6/6 lines | PASS | 1489 USART IRQs |
| 2026-12-07 | Same burst, dma | 6/6 lines | PASS | 16 USART + 6 DMA-RX + 59 DMA-TX IRQs, RX ring peak 305/512 |
| 2026-12-07 | `txtest 256` irq / dma | ~0 ms blocking | PASS | 0 ms / 0 ms (poll: 22 ms) |
| 2026-12-07 | `txtest 2048` | blocks once ring full | PASS | poll 178, irq 89, dma 95 ms; wire 178 ms |
| 2026-12-07 | Mode switch poll/irq/dma | console keeps working | PASS | |

## Issues found

| # | Symptom | Root cause | Fix | Commit |
|---|---|---|---|---|
| 1 | Stress script got no stats back in poll mode | Not a firmware bug: with loopdelay 20 in poll mode the firmware reads 1 byte per pass, so the script's follow-up commands were themselves overrun | Script now sends Ctrl-C and types recovery commands slowly | Module 3 |
