#!/usr/bin/env python3
"""Serial transport stress test for the STM32 device manager (Module 3).

For each transport mode (poll, irq, dma) the script:
  1. slows the firmware main loop down with 'debug loopdelay',
  2. sends a burst of lines in one write, faster than the loop reads them,
  3. checks how many lines came back intact ('debug echo' prints them back),
  4. reads the firmware's serial statistics (overruns, drops, IRQ counts),
  5. runs 'debug txtest' to measure how long the CPU is blocked by transmission.

    pip install pyserial
    python tools/serial_stress.py COM3
"""

import argparse
import re
import sys
import time

import serial

LINE_LEN = 60


def read_quiet(port: serial.Serial, quiet_s: float = 0.4, max_s: float = 10.0) -> str:
    """Read until the line has been quiet for quiet_s seconds."""
    buf = bytearray()
    start = last = time.monotonic()
    while time.monotonic() - start < max_s:
        chunk = port.read(port.in_waiting or 1)
        if chunk:
            buf += chunk
            last = time.monotonic()
        elif time.monotonic() - last > quiet_s:
            break
    return buf.decode("ascii", errors="replace")


def cmd(port: serial.Serial, line: str, quiet_s: float = 0.4, char_gap_s: float = 0.0) -> str:
    """Send a command. char_gap_s > 0 types it slowly, one character at a
    time, so it survives a firmware that only reads one byte per loop pass
    (POLL mode with a loop delay)."""
    data = line.encode() + b"\r"
    if char_gap_s > 0:
        for b in data:
            port.write(bytes([b]))
            time.sleep(char_gap_s)
    else:
        port.write(data)
    return read_quiet(port, quiet_s)


def make_lines(n: int) -> list[str]:
    lines = []
    for i in range(n):
        head = f"L{i:02d}-"
        body = "".join(chr(ord("a") + (i + k) % 26) for k in range(LINE_LEN - len(head)))
        lines.append(head + body)
    return lines


def stat(text: str, name: str) -> int:
    m = re.search(rf"{name}\s+(\d+)", text)
    return int(m.group(1)) if m else -1


def run_mode(port: serial.Serial, mode: str, n_lines: int, delay_ms: int, tx_bytes: int) -> dict:
    cmd(port, f"serial mode {mode}")
    cmd(port, "serial reset")
    cmd(port, f"debug loopdelay {delay_ms}")

    lines = make_lines(n_lines)
    burst = "".join("debug echo " + l + "\r" for l in lines).encode()
    port.write(burst)                       # one write: arrives back to back
    out = read_quiet(port, quiet_s=1.0, max_s=20.0)
    ok = sum(1 for l in lines if f"1 argument(s): [{l}]" in out)

    # Ctrl-C clears any half-received line, then restore full speed. Typed
    # slowly, because in POLL mode the loop is still delayed at this point.
    gap = (delay_ms / 1000.0) * 2.5
    port.write(b"\x03")
    time.sleep(gap)
    cmd(port, "debug loopdelay 0", char_gap_s=gap)
    stats = cmd(port, "serial status")
    tx = cmd(port, f"debug txtest {tx_bytes}", quiet_s=0.8)
    m = re.search(r"CPU blocked (\d+) ms, on the wire (\d+) ms", tx)

    return {
        "mode": mode,
        "lines_ok": ok,
        "lines": n_lines,
        "burst_bytes": len(burst),
        "overrun": stat(stats, "overrun"),
        "dropped": stat(stats, "dropped"),
        "usart_irqs": stat(stats, "usart"),
        "dma_rx_irqs": stat(stats, "dma-rx"),
        "dma_tx_irqs": stat(stats, "dma-tx"),
        "rx_bytes": stat(stats, "rx bytes"),
        "tx_blocked_ms": int(m.group(1)) if m else -1,
        "tx_total_ms": int(m.group(2)) if m else -1,
    }


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("port")
    ap.add_argument("-b", "--baud", type=int, default=115200)
    ap.add_argument("--lines", type=int, default=6, help="lines per burst (60 chars each)")
    ap.add_argument("--delay", type=int, default=20, help="firmware loop delay in ms")
    ap.add_argument("--tx", type=int, default=2048, help="bytes for txtest")
    args = ap.parse_args()

    with serial.Serial(args.port, args.baud, timeout=0.05) as port:
        port.reset_input_buffer()
        cmd(port, "")
        print(cmd(port, "debug selftest").strip().splitlines()[-2])

        results = [run_mode(port, m, args.lines, args.delay, args.tx)
                   for m in ("poll", "irq", "dma")]
        cmd(port, "serial mode dma")        # leave the board in its default mode

    print(f"\nburst: {args.lines} x 'debug echo <{LINE_LEN} chars>' in one write, "
          f"firmware loop delay {args.delay} ms; txtest {args.tx} bytes\n")
    hdr = f"{'mode':5} {'lines ok':>9} {'overrun':>8} {'dropped':>8} {'usart irq':>10} " \
          f"{'dma rx/tx irq':>14} {'tx blocked':>11} {'tx total':>9}"
    print(hdr)
    print("-" * len(hdr))
    for r in results:
        print(f"{r['mode']:5} {r['lines_ok']:>4}/{r['lines']:<4} {r['overrun']:>8} {r['dropped']:>8} "
              f"{r['usart_irqs']:>10} {r['dma_rx_irqs']:>6}/{r['dma_tx_irqs']:<7} "
              f"{r['tx_blocked_ms']:>8} ms {r['tx_total_ms']:>6} ms")
    return 0


if __name__ == "__main__":
    sys.exit(main())
