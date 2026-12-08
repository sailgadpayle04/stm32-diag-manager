# Module 5: Diagnostic services

Goal: give the board the services a field device needs when something goes
wrong. That means knowing what chip it is and how long it has been up,
keeping an event history that survives a reset, catching CPU faults with
enough detail to find the bug, and offering GPIO and timer control from
the console.

Files:
- `drivers/tim.c`, `flash.c`, `crc.c`, plus `gpio.c` read-back functions
- `services/sysinfo.c`, `eventlog.c`, `monitor.c`, `fault.c`
- `app/cmd_system.c`, `cmd_gpio.c`, `cmd_timer.c`, `cmd_log.c`, `cmd_fault.c`
- linker script (`STORAGE` region, `.noinit`), `tools/diag_check.py`

## 1. Memory map changes

```
Flash 0x0800_0000  sectors 0-6  384 KB  code + constants   (FLASH)
      0x0806_0000  sector 7     128 KB  saved event log    (STORAGE)
SRAM  .data | .bss | .noinit | heap -> ... <- stack
```

- Sector 7 is taken out of the `FLASH` region, so the linker fails the build
  if code ever grows into it. That also means a full-chip programming
  doesn't need it erased. The application finds it through the
  `_storage_start` symbol.
- `.noinit` is a `NOLOAD` section placed after `.bss`. `Reset_Handler`
  copies `.data` and zeroes `.bss` but does not touch `.noinit`, so its
  contents survive a software, watchdog or fault reset. After a power-on
  they are random.

Three things live in `.noinit`, each with its own magic number:

| Object | Size | Purpose |
|---|---|---|
| boot record | 12 B | boot counter (`magic`, `count`, `~count`) |
| event log | 1048 B | 64 x 16-byte entries + counters |
| fault record | 80 B | registers and fault status of the last fault |

**Cold or warm start.** `sysinfo_init()` treats the boot as cold if
RCC_CSR shows POR/BOR, or if the boot record fails its check. In that case
all three objects are cleared. Otherwise they are kept. A different firmware
build usually moves `.noinit`, so its magic check fails and the first boot
after flashing is cold as well.

## 2. System information

`system info` reads the ID registers directly:

| Item | Source | Board value |
|---|---|---|
| Device / revision | `DBGMCU_IDCODE` (0xE004_2000) | 0x421 STM32F446xx, rev 0x1000 (A) |
| Unique ID | 0x1FFF_7A10, 96 bits | `37393535-33355118-003D005C` |
| Flash size | 0x1FFF_7A22, in KB | 512 |
| Core | `SCB->CPUID` | 0x410FC241 = Cortex-M4 r0p1 |
| Reset cause | RCC_CSR, read and cleared first thing in `main()` | |
| Boot number | `.noinit` boot record | |

Errata ES0298: `DBGMCU_IDCODE` can read 0 if no debugger has been attached
since power-up. The command then prints "unknown" instead of failing.

**Uptime** is a 64-bit millisecond count (SysTick low word plus a wrap
counter). A 32-bit core can't read 64 bits in one go, so
`systick_uptime_ms()` re-reads the high word until it is the same before
and after the low word. newlib-nano's printf has no `%llu`, so
`system uptime` splits the value into d/h/m/s first.

## 3. Timers

| Timer | Use | Configuration |
|---|---|---|
| TIM2 (32-bit) | free-running microsecond counter | PSC = 90-1, ARR = 0xFFFF_FFFF, wraps after 71.6 min |
| TIM6 (16-bit basic) | periodic interrupt, 1 Hz – 10 kHz | PSC/ARR chosen per rate, IRQ priority 8 |

Both timers are clocked at 90 MHz. APB1 runs at 45 MHz with a /4
prescaler, and in that case the timer clock is 2 x PCLK1.

For a requested rate the driver needs `(PSC+1)(ARR+1) = 90 MHz / f`. ARR
is only 16 bits, so the prescaler takes the smallest factor that makes ARR
fit. At 1 kHz that gives PSC = 1 and ARR = 44999.

The TIM6 interrupt timestamps itself with TIM2 and keeps the minimum and
maximum interval, plus a "late" count for intervals above 1.5x nominal.
`timer status` shows the result:

```
TIM6  running, requested 1000 Hz, actual 1000.000 Hz
      timer clock 90000000 Hz, PSC 1, ARR 44999
      ticks 1466, period nominal 1000 us, min 1000 us, max 1000 us, late 0
```

The interrupt flag is cleared at the start of the handler, not at the end.
The write takes a few cycles to reach the peripheral, and clearing it as
the last instruction can make the interrupt fire a second time.

## 4. Event log

Each entry is 16 bytes and holds no pointers, so the same bytes can go to
flash and be decoded by a later build:

```
time_ms u32 | seq u16 | boot u16 | code u16 | level u8 | rsvd u8 | value u32
```

- 64 entries in a ring. A free-running `total` counter gives both the
  write index and the number of entries overwritten.
- `eventlog_add()` can be called from an interrupt. Filling the slot and
  publishing it (`total++`) happen inside one short PRIMASK section.
- Event codes are append-only: renumbering them would make saved logs
  decode wrongly. Name, source and default level come from a const table.

Events logged in this module:

| Event | Logged by |
|---|---|
| boot, reset cause, clock failure | `main()` |
| fault | boot report |
| serial mode, timer rate, gpio write/mode | the matching commands |
| button | B1 press |
| uart overrun/framing/noise/parity, rx drop, dma error, timer late | health monitor |
| log cleared/saved/save failed | the log commands |

**Health monitor.** Every 500 ms, `monitor_poll()` compares the error
counters of the serial and TIM6 drivers with the previous sample. It logs
one event per counter that went up, with the increase as the value. The
drivers stay independent of the log, and an error burst becomes one entry
instead of filling the ring. If a counter goes down, the statistics were
reset, and the whole current value counts as new.

### Saving to flash

`log save` writes the ring to sector 7:

```
[header 32 B: magic "ELOG", version, count, boot, time, CRC, reserved][entry 0 (oldest)]...
```

1. Copy the ring into a buffer, oldest entry first, under PRIMASK.
2. Erase sector 7, then program the entries.
3. Program the header **last**. If power fails part-way, the magic is still
   0xFFFFFFFF and `log saved` reports "nothing saved" instead of garbage.
4. Compute the CRC with the hardware CRC unit over header words 1-3 plus
   all entries, using `crc32_begin/feed/result`. The algorithm is
   CRC-32/MPEG-2 (no reflection, no final XOR), which is not the zip
   CRC-32 most PC tools print.

The flash driver programs 32-bit words (PSIZE = x32 at 3.3 V). It clears
stale error flags first, checks every status flag after each operation, and
locks the controller again when done. It then resets the ART instruction
and data caches so no stale lines are served, and reads back every word.

**Stall during erase (issue #3).** Erasing a 128 KB sector took
**~845 ms** on this board. During that time every flash read waits, and
that includes fetching the SysTick handler. The first version printed
"saved in 2 ms", and uptime fell about 0.85 s behind on every save. TIM2
counts in hardware throughout, so `eventlog_save()` now measures the real
duration with it and adds the missed milliseconds back with
`systick_add_ms()`. Checked against the PC clock: 6.64 s of board uptime
over 6.59 s of host time, with two saves in between. TIM6 shows the same
stall as one late tick with a maximum interval of ~845 ms, and the monitor
logs it as `timer_late`.

Part of the same issue: the console echo was cut in two ("log" ... 0.8 s
... " save"). The last echoed characters were still in the TX ring when the
erase started, and no interrupt could move them out. `log save` now calls
`serial_flush()` before erasing.

## 5. Fault capture

```
fault ── core stacks r0-r3,r12,lr,pc,xPSR, LR = EXC_RETURN
  │
  ├─ XxxFault_Handler (naked): pick MSP/PSP from EXC_RETURN bit 2,
  │                            r0 = frame, r1 = EXC_RETURN, r2 = type
  └─ fault_capture()  (C, never returns)
        save frame + CFSR/HFSR/MMFAR/BFAR + uptime + boot no. to .noinit
        stop USART DMA/IRQ sources, print one line by polling DR
        SYSRESETREQ
            │
next boot: fault_boot_report() prints the full decode once,
           logs EV_FAULT (value = PC), clears the sticky CFSR/HFSR bits
```

- The handlers are `naked`, so no compiler prologue moves SP before the
  frame is located.
- MemManage, BusFault and UsageFault are enabled in SHCSR, so each fault
  is reported as itself instead of escalating to HardFault. Integer
  divide-by-zero is set to trap (`CCR.DIV_0_TRP`). Without that, `UDIV`
  silently returns 0.
- The fault-time message avoids printf (heap, deep stack) and interrupts
  (a fault outranks them all). It formats hex by hand and writes `USART2->DR`
  directly.
- After a fault reset, RCC_CSR reports "software", because the reset is
  done with SYSRESETREQ. The fault record is what tells the two apart.

`fault test <type>` triggers each fault on purpose. Results on the board,
with every PC checked using `arm-none-eabi-addr2line`:

| Test | Code | Fault | CFSR / HFSR bit | PC resolves to |
|---|---|---|---|---|
| div0 | `a / b`, b = 0 | UsageFault | DIVBYZERO | the division |
| undef | `udf #0` | UsageFault | UNDEFINSTR | the `udf` |
| unaligned | `ldm` from an odd address | UsageFault | UNALIGNED | the `ldm` |
| bus | load from 0x2003_0000 (no SRAM there) | BusFault | PRECISERR, BFAR = 0x20030000 | the load |
| null | call through a NULL function pointer | UsageFault | INVSTATE | 0x00000000 (LR = caller) |
| hard | same load with BusFault disabled | HardFault | FORCED | the load |

Notes:
- LDM is used for the unaligned test because plain LDR/STR may be
  unaligned on the M4; only LDM/STM/LDRD always trap.
- The null call faults with INVSTATE, not a bus error. Address 0 aliases
  flash, but the target address has bit 0 clear, which means ARM state,
  and the M4 doesn't have ARM state.

Example (bus test):

```
*** BusFault pc=0x08002E94 cfsr=0x00008200 - resetting
...
*** Fault in previous run: BusFault (fault #7, boot 8, uptime 29947 ms)
  PC   0x08002E94  LR   0x0800411D  xPSR 0x81000000
  R0   0x00000003  R1   0x0000003F  R2   0x0000308C  R3 0x20030000
  R12  0x0000000A  SP   0x2001FF38 (MSP)  EXC_RETURN 0xFFFFFFF9
  CFSR 0x00008200  HFSR 0x00000000
  -> BFSR.PRECISERR: precise data bus error
  BFAR  0x20030000 (faulting address)
```

Known limitation: a fault caused by stack overflow can leave no room for
the handler's own stack, which ends in lockup. Stack guarding is part of
Module 6.

## 6. GPIO commands

- Pins are named the datasheet way (`PA5`, `pc13`). `gpio status <port>`
  reads back MODER, OTYPER, OSPEEDR, PUPDR, AFR, IDR and ODR for all 16
  pins.
- Writes and mode changes are refused on the pins that carry the board
  itself:

  | Pins | Why reserved |
  |---|---|
  | PA2/PA3 | console |
  | PA13/PA14 | SWD |
  | PC14/PC15 | LSE |
  | PH0/PH1 | HSE / ST-LINK MCO |
  | PC13 | B1 button, which shorts the pin to GND when pressed |

- `gpio write` only works on a pin already in output mode. PA5 goes through
  the LED controller, so a running blink doesn't overwrite it.
- `gpio mode` can set input, output or analog with an optional pull. Output
  mode always starts low, push-pull, low speed. Alternate-function setup
  stays with the drivers that own the peripheral.

## 7. Commands added

```
system info | uptime
gpio   read <pin> | write <pin> <0|1> | mode <pin> <input|output|analog> [pull] | status <port>
timer  status | start [hz] | stop | reset
log    read [count] | stats | clear | save | saved
fault  last | clear | test <div0|undef|unaligned|bus|null|hard>
```

## 8. Testing

`tools/diag_check.py COM3` runs the whole sequence on the board. That
includes all six fault types, each with a reset in the middle, and it
finished 29/29. `debug selftest` is up to 121 checks: CRC reference values
computed on the PC, an incremental CRC that must equal the one-shot result,
and the argument errors of every new command. The Module 3 stress test was
re-run as a regression check and gave the same numbers. See
[test-log.md](test-log.md).
