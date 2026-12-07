#!/usr/bin/env python3
"""Minimal line-based serial terminal for the STM32 device manager.

Module 2 test tool. The full monitoring application comes in Module 7.

    pip install pyserial
    python tools/serial_term.py --list
    python tools/serial_term.py COM5
"""

import argparse
import sys
import threading

import serial
from serial.tools import list_ports


def reader(port: serial.Serial, stop: threading.Event) -> None:
    while not stop.is_set():
        try:
            data = port.read(port.in_waiting or 1)
        except serial.SerialException as exc:
            print(f"\n[serial error: {exc}]")
            stop.set()
            break
        if data:
            sys.stdout.write(data.decode("ascii", errors="replace"))
            sys.stdout.flush()


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("port", nargs="?", help="serial port, e.g. COM5")
    ap.add_argument("-b", "--baud", type=int, default=115200)
    ap.add_argument("--list", action="store_true", help="list serial ports and exit")
    args = ap.parse_args()

    if args.list or not args.port:
        for p in list_ports.comports():
            print(f"{p.device:8} {p.description}")
        return 0

    with serial.Serial(args.port, args.baud, timeout=0.1) as port:
        print(f"Connected to {args.port} @ {args.baud}. Ctrl-C or 'exit' to quit.")
        stop = threading.Event()
        t = threading.Thread(target=reader, args=(port, stop), daemon=True)
        t.start()
        port.write(b"\r")           # get a fresh prompt
        try:
            while not stop.is_set():
                line = input()
                if line.strip() == "exit":
                    break
                port.write(line.encode("ascii", errors="ignore") + b"\r")
        except (KeyboardInterrupt, EOFError):
            pass
        finally:
            stop.set()
            t.join(timeout=0.5)
    return 0


if __name__ == "__main__":
    sys.exit(main())
