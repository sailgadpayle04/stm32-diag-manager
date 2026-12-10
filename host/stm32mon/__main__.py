"""Command-line entry point.

    python -m stm32mon dashboard [--port COM3] [--period 500]
    python -m stm32mon cmd [--port COM3] "system info" "mem info"
    python -m stm32mon record [--port COM3] --out tlm.csv [--period 200] [--seconds 60]
    python -m stm32mon ports
"""

from __future__ import annotations

import argparse
import csv
import sys
import time

from .link import Link, LinkError, find_stlink_ports
from .protocol import TLM_FIELDS_V1


def pick_port(arg: str | None) -> str:
    if arg:
        return arg
    ports = find_stlink_ports()
    if not ports:
        sys.exit("no ST-LINK virtual COM port found; pass --port")
    return ports[0]


def cmd_ports(_args) -> int:
    import serial.tools.list_ports
    for p in serial.tools.list_ports.comports():
        tag = "  <- ST-LINK" if p.vid == 0x0483 else ""
        print(f"{p.device:8} {p.description}{tag}")
    return 0


def cmd_cmd(args) -> int:
    rc = 0
    with Link(pick_port(args.port)) as link:
        link.interrupt()
        time.sleep(0.1)
        for line in args.commands:
            try:
                r = link.command(line, timeout=args.timeout)
            except LinkError as exc:
                print(f"! {exc}", file=sys.stderr)
                return 2
            sys.stdout.write(r.text.replace("\r", ""))
            if not r.ok:
                rc = 1
    return rc


def cmd_record(args) -> int:
    rows = 0
    with open(args.out, "w", newline="") as fh:
        w = csv.writer(fh)
        w.writerow(["host_time"] + list(TLM_FIELDS_V1))

        def on_tlm(t):
            nonlocal rows
            w.writerow([f"{time.time():.3f}"] + [getattr(t, f) for f in TLM_FIELDS_V1])
            rows += 1

        with Link(pick_port(args.port), on_telemetry=on_tlm) as link:
            link.interrupt()
            time.sleep(0.1)
            link.command(f"telemetry start {args.period}")
            t0 = time.monotonic()
            try:
                while args.seconds == 0 or time.monotonic() - t0 < args.seconds:
                    time.sleep(0.5)
                    print(f"\r{rows} records, {link.tlm_bad} bad", end="", flush=True)
            except KeyboardInterrupt:
                pass
            link.command("telemetry stop")
    print(f"\nwrote {rows} records to {args.out}")
    return 0


def cmd_dashboard(args) -> int:
    from .dashboard import run
    run(args.port, args.period, autoconnect=True,
        screenshot_after=args.close_after)
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="stm32mon", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="action", required=True)

    p = sub.add_parser("dashboard", help="open the monitoring window")
    p.add_argument("--port")
    p.add_argument("--period", type=int, default=500, help="telemetry period in ms")
    p.add_argument("--close-after", type=float, help=argparse.SUPPRESS)
    p.set_defaults(func=cmd_dashboard)

    p = sub.add_parser("cmd", help="run commands and print the replies")
    p.add_argument("--port")
    p.add_argument("--timeout", type=float, default=5.0)
    p.add_argument("commands", nargs="+")
    p.set_defaults(func=cmd_cmd)

    p = sub.add_parser("record", help="log telemetry to CSV")
    p.add_argument("--port")
    p.add_argument("--out", required=True)
    p.add_argument("--period", type=int, default=200)
    p.add_argument("--seconds", type=float, default=0, help="0 = until Ctrl-C")
    p.set_defaults(func=cmd_record)

    p = sub.add_parser("ports", help="list serial ports")
    p.set_defaults(func=cmd_ports)

    args = ap.parse_args(argv)
    return args.func(args)


if __name__ == "__main__":
    sys.exit(main())
