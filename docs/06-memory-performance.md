# Module 6: Memory and performance monitoring, deeper fault diagnostics

Goal: find out how much memory and CPU time the firmware really uses,
measured on the board, and make the fault handler useful in the cases that
are hardest to debug: stack overflow, a fault inside an interrupt, and
finding out who called the function that crashed.

Files:
- `drivers/mpu.c`, `drivers/dwt.h`, ART control in `drivers/flash.c`,
  latency measurement in `drivers/tim.c`
- `services/memstat.c`, `services/perf.c`, changes to `services/fault.c`
  and `services/monitor.c`
- `app/cmd_mem.c`, `app/cmd_perf.c`, main loop in `app/main.c`
- linker script (`_stack_limit`, `.noinit` symbols), `startup/syscalls.c`

## 1. RAM layout and the stack guard

```
0x2000_0000  .data | .bss | .noinit | heap ->        free        <- stack
                                    end            _stack_limit      _estack
                                                   |guard 256 B|     0x2002_0000
                                                   0x2001_F000
```

- `_stack_limit = _estack - _Min_Stack_Size` (4 KB) is now a linker
  symbol. `_sbrk` refuses to grow the heap past it.
- The lowest **256 bytes** of the stack reservation are an MPU region with
  no access and no execute (region 0, `PRIVDEFENA`, so every other address
  keeps the default map). A store into it raises MemManage right away,
  instead of quietly overwriting the heap and `.bss`.
- That leaves 3840 bytes of usable stack.
- **Why 256 bytes and not 32:** a guard only catches an overflow if some
  store actually lands inside it. A function that drops SP by more than the
  guard size before its first store steps right over it. 256 bytes covers
  the deepest single frame in this firmware: the printf buffers in
  `cli_printf` and the fault report.
- `HFNMIENA = 0`: the MPU is bypassed inside HardFault, so an overflow that
  escalates can still run its handler.

## 2. Stack watermark ("painting")

`memstat_init()` is the first call in `main()`. It fills every word between
the top of the guard and its own SP (less 64 bytes) with `0xA5A5A5A5`. The
deepest word that no longer holds the pattern is the high-water mark:

```
mem info
Flash   46208 / 393216 bytes used (11.7 %), sector 7 reserved for the log
RAM    .data 96  .bss 14916  .noinit 1180 bytes
Heap   0x20003F40..0x20003F40, 0 bytes in use (newlib _sbrk)
Free   110784 bytes between heap and stack guard
Stack  0x2001F100..0x20020000, 3840 usable, peak 876 (22.8 %), SP 0x2001FF10 (240 in use)
Guard  0x2001F000, 256 bytes, MPU no-access: armed
```

- After the whole check script (every command, fault reports, benchmarks)
  the peak was **876 bytes**, under a quarter of what is available.
- The method only sees paths that have actually run. The health monitor
  re-reads the mark every 500 ms and logs `stack_high` once if it passes
  75 %.
- The heap is unused (0 bytes). Nothing calls `malloc`, and the
  `vsnprintf` used for output doesn't either.
- About 7 KB of `.bss` are the benchmark buffers, and 1 KB is the fault
  handler's emergency stack.

`mem read <addr> [words]` dumps memory as hex and ASCII. It only allows
flash, SRAM, system memory/OTP/UID and the option bytes. Peripheral
registers are refused, because reading some of them has side effects
(reading `USART2->DR` would eat a received byte). The stack guard is
refused too, since reading it would fault.

## 3. CPU load

A superloop has no idle task, so the load is measured from sleep time:

```
loop:  ... work ...
       perf_loop_end()
       perf_idle():  PRIMASK = 1
                     if no RX byte waiting:  t0 = TIM2;  WFI;  sleep += TIM2 - t0
                     PRIMASK = 0      <- the pending ISR runs here
```

- **WFI with PRIMASK set** is the standard race-free pattern. A pending
  interrupt still ends WFI, but its handler runs only after PRIMASK is
  cleared, so the "anything to do?" check and the sleep can't be split by
  an arriving byte.
- **TIM2, not DWT:** the DWT cycle counter stops while the core sleeps,
  but TIM2 is a peripheral and keeps counting.
- The load is `1 - sleep/window` over 1 s windows. SysTick wakes the loop
  every 1 ms, which is also when the button and LED are serviced.
- `DBGMCU_CR.DBG_SLEEP` keeps the debug port clocked during WFI, so SWD
  flashing and debugging still work.

| Situation | CPU load | Loop passes/s |
|---|---|---|
| idle, IRQ or DMA mode | 0.4 – 0.8 % | ~1100 (1000 SysTick + 100 TIM6 wake-ups) |
| POLL mode | 100 % | loop must spin to read the USART, no sleep |
| `debug loopdelay` set | 100 % | simulated busy work |

A full-speed burst of six 70-byte lines in IRQ and in DMA mode came back
6/6 with no overruns while the loop was sleeping between bytes.

The longest busy pass and the slowest command are recorded too. Examples:
`perf bench` took 4.0 ms, and `log save` took 0.84 s because of the flash
erase from Module 5. The monitor logs `loop_stall` for any pass over
500 ms.

## 4. Interrupt latency

The TIM6 handler reads `TIM6->CNT` as its first instruction. CNT has been
counting since the update event that raised the interrupt, so its value is
the entry latency: stacking, vector fetch and the start of the handler. The
DWT cycle counter brackets the whole handler for its duration.

| TIM6 rate | Resolution (1 tick) | Measured latency | Handler |
|---|---|---|---|
| 1 kHz (PSC 1) | 22 ns | 177 – 355 ns (32 – 64 cycles) | max 128 cycles |
| 100 Hz (PSC 13) | 155 ns | 0 – 466 ns | max 128 cycles |

The textbook Cortex-M4 figure is 12 cycles (67 ns) at zero wait states. The
extra here comes from flash wait states on the vector and handler fetch,
another interrupt or a short PRIMASK section being active at that moment,
and the read itself sitting a few instructions into the handler. Running
`perf bench` with the ART cache off raised the maximum to 1.9 µs.

## 5. Benchmarks and the ART accelerator

`perf bench` times each workload with DWT, with interrupts masked and after
one warm-up run. It runs each one with the flash ART accelerator (prefetch
plus instruction/data cache) on and then off. The flash has 5 wait states
at 180 MHz.

| Benchmark | ART on (cycles) | ART off | Slow-down | Cycles/byte |
|---|---|---|---|---|
| CRC-32 software, 1 KB | 73 187 | 162 651 | 2.2x | 71.5 |
| CRC-32 hardware unit, 1 KB | 2 899 | 4 519 | 1.6x | 2.8 |
| memcpy 2 KB | 12 334 | 34 882 | 2.8x | 6.0 |
| dot product, 256 x float (FPU) | 4 881 | 7 726 | 1.6x | – |
| dot product, 256 x int32 | 3 344 | 6 439 | 1.9x | – |

What the numbers show:
- The hardware CRC unit is **25x** faster than the bitwise software
  version.
- Without the ART cache, every instruction fetch pays the 5 wait states,
  which costs up to 2.8x. This is why `flash_art_enable()` resets the
  caches before turning them back on, as the reference manual requires.
- The float loop is slower than the integer one here because the build
  uses `-Og`: each iteration loads and stores the accumulator. These are
  debug-build numbers, not peak figures.

## 6. Deeper fault diagnostics

Changes to the Module 5 fault handler:

1. **Emergency stack.** The naked handlers now load
   `MSP = g_fault_stack + 1 KB` before branching to C. After a stack
   overflow the normal stack has no room left, so running C there would
   only fault again. `fault_capture()` first turns the MPU off, because the
   frame it is about to read may be inside the guard.
2. **Frame validation.**
   - If SP is not inside SRAM, the frame is not read at all
     (`SP_INVALID`). Reading it would cause a second fault and lock up the
     core.
   - If `MSTKERR`/`STKERR` is set, the core never managed to push the
     frame (`FRAME_LOST`). The report then says the registers are
     unavailable instead of printing stale RAM. The first version printed
     that stale RAM as `PC 0x5FA97515` and "IRQ 492" (issue #4).
3. **Context.** The IPSR field of the stacked xPSR tells where the fault
   happened. 0 means thread mode (the main loop), 16 + n means IRQ n, and
   2–15 means a system exception. EXC_RETURN bit 4 shows whether FPU state
   was stacked.
4. **Heuristic call stack.**
   - The handler scans up to 128 words above the exception frame for
     values that look like return addresses. A value counts if it is odd
     (Thumb), inside `.text`, and the halfword(s) before it decode as `BL`
     or `BLX Rm`.
   - Consecutive repeats are collapsed into a count, so recursion reads
     `0x08002D3E(x7)`.
   - It is a heuristic: a stale value left on the stack can also match.
5. **Stack overflow flag**, set when SP has reached within 32 bytes of the
   top of the guard.

Example: `fault test div0`, with each address resolved by
`arm-none-eabi-addr2line -f`:

```
*** Fault in previous run: UsageFault (fault #2, boot 2, uptime 2154 ms)
  PC   0x08003334  LR   0x08004D09  xPSR 0x41000000
  ...
  Context: thread mode (main loop)
  -> UFSR.DIVBYZERO: integer divide by zero
  Call stack (heuristic, innermost first): 0x08004D08 0x080022CA 0x08001C44 0x08006896 0x08000654
```

| Address | Resolves to |
|---|---|
| PC 0x08003334 | `fault_trigger` (the division) |
| 0x08004D08 | `fault_test`, cmd_fault.c:43 |
| 0x080022CA | `cli_execute`, cli.c:256 |
| 0x08001C44 | `serial_write`, a **stale** value from an earlier call: the heuristic at work |
| 0x08006896 | `main`, main.c:122 |
| 0x08000654 | `Reset_Handler` |

`fault test stack` runs unbounded recursion with a 64-byte local array per
call:

```
*** Fault in previous run: MemManage (fault #1, boot 1, uptime 1655 ms)
  PC/LR/R0-R3/R12/xPSR not available: the exception frame was not stacked
  SP   0x2001F0E0 (MSP)  EXC_RETURN 0xFFFFFFF9
  CFSR 0x00000092  HFSR 0x00000000
  Context: unknown (frame lost)
  -> STACK OVERFLOW: SP 0x2001F0E0 reached the guard at 0x2001F000
  -> MMFSR.DACCVIOL: data access violation (MPU)
  -> MMFSR.MSTKERR: MPU fault while stacking (stack overflow?)
  MMFAR 0x2001F0F8 (faulting address)
  Call stack (heuristic, innermost first): 0x08002D3E(x7)
```

The MPU stopped the store at 0x2001F0F8, inside the guard. The heap and
`.bss` below were untouched: after the reset, `.noinit` (the event log and
fault record) still had its contents, and the log continued where it had
stopped.

## 7. Commands added

```
mem   info | read <addr> [words]
perf  status | reset | bench
fault test stack
timer status      (now also shows IRQ latency and handler time)
```

## 8. Testing

- `tools/diag_check.py COM3` passed **39/39**. It now also covers the stack
  watermark, the guard, the `mem read` limits, CPU load in DMA and POLL
  mode, IRQ latency, the ART benchmark and the stack overflow fault.
- `debug selftest` passed **129/129**.
- The Module 3 stress test gave the same numbers as before.

See [test-log.md](test-log.md).
