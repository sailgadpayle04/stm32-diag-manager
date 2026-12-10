"""Serial link to the board: commands and the telemetry stream share one
port.

A reader thread splits incoming bytes into lines. Lines carrying an
unsolicited telemetry record ("\\r$TLM,...", printed over the prompt) go to
the telemetry callback and are removed from the console text; everything
else is console text, where command() looks for the reply.
"""

from __future__ import annotations

import threading
import time
from dataclasses import dataclass
from typing import Callable

import serial
import serial.tools.list_ports

from .protocol import ProtocolError, Telemetry, extract_response, parse_error, parse_telemetry

ST_LINK_VID = 0x0483


@dataclass
class Response:
    command: str
    text: str
    elapsed_s: float

    @property
    def error(self) -> tuple[int, str] | None:
        return parse_error(self.text)

    @property
    def ok(self) -> bool:
        return self.error is None


class LinkError(RuntimeError):
    pass


def find_stlink_ports() -> list[str]:
    """COM ports that belong to an ST-LINK virtual COM port."""
    return [p.device for p in serial.tools.list_ports.comports() if p.vid == ST_LINK_VID]


class Link:
    def __init__(self, port: str, baud: int = 115200,
                 on_telemetry: Callable[[Telemetry], None] | None = None,
                 on_text: Callable[[str], None] | None = None,
                 serial_factory=serial.Serial):
        self.on_telemetry = on_telemetry
        self.on_text = on_text
        self.tlm_ok = 0
        self.tlm_bad = 0
        self.last_tlm: Telemetry | None = None
        self.last_tlm_time = 0.0

        self._ser = serial_factory(port, baud, timeout=0.05)
        self._cmd_lock = threading.Lock()
        self._buf_lock = threading.Lock()
        self._text = ""          # console text since the last command started
        self._partial = ""       # bytes after the last newline
        self._running = True
        self._reader = threading.Thread(target=self._read_loop, name="stm32-rx", daemon=True)
        self._reader.start()

    # ---- life cycle -------------------------------------------------------

    def close(self) -> None:
        self._running = False
        self._reader.join(timeout=1.0)
        self._ser.close()

    def __enter__(self) -> "Link":
        return self

    def __exit__(self, *exc) -> None:
        self.close()

    # ---- receive side -----------------------------------------------------

    def _read_loop(self) -> None:
        while self._running:
            try:
                data = self._ser.read(self._ser.in_waiting or 1)
            except (serial.SerialException, OSError):
                self._running = False
                break
            if data:
                self.feed(data.decode("ascii", errors="replace"))

    def feed(self, chunk: str) -> None:
        """Process received text (public so tests can drive it directly)."""
        with self._buf_lock:
            data = self._partial + chunk
            *lines, self._partial = data.split("\n")
            for raw in lines:
                line = raw + "\n"
                if "\r$TLM," in raw:
                    self._handle_tlm(raw)
                    continue                    # not part of any reply
                if raw.startswith("$TLM,"):
                    self._handle_tlm(raw)       # 'telemetry once': keep as text too
                self._text += line
                if self.on_text:
                    self.on_text(line)
            if len(self._text) > 65536:         # nobody is waiting for it
                self._text = self._text[-32768:]

    def _handle_tlm(self, raw: str) -> None:
        try:
            t = parse_telemetry(raw)
        except ProtocolError:
            self.tlm_bad += 1
            return
        self.tlm_ok += 1
        self.last_tlm = t
        self.last_tlm_time = time.monotonic()
        if self.on_telemetry:
            self.on_telemetry(t)

    def _visible_text(self) -> str:
        """Console text including an unfinished last line (the prompt has
        no newline), minus a telemetry line still being received."""
        partial = self._partial
        cut = partial.find("\r$")
        if cut >= 0:
            partial = partial[:cut]
        return self._text + partial

    # ---- commands ---------------------------------------------------------

    def command(self, line: str, timeout: float = 5.0) -> Response:
        """Send one command line and return the firmware's reply text."""
        if not self._running:
            raise LinkError("serial port closed")
        if "\r" in line or "\n" in line:
            raise ValueError("one line at a time")
        with self._cmd_lock:
            with self._buf_lock:
                self._text = ""
            t0 = time.monotonic()
            self._ser.write(line.encode("ascii") + b"\r")
            while time.monotonic() - t0 < timeout:
                with self._buf_lock:
                    reply = extract_response(self._visible_text(), line)
                if reply is not None:
                    return Response(line, reply, time.monotonic() - t0)
                time.sleep(0.01)
            raise LinkError(f"no reply to {line!r} within {timeout:.1f} s")

    def interrupt(self) -> None:
        """Ctrl-C: discard a half-typed line on the firmware side."""
        self._ser.write(b"\x03")
