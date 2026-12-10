# stm32mon: PC monitor for the STM32 diagnostic firmware

```
pip install -r requirements.txt        # just pyserial
python -m stm32mon dashboard           # GUI, finds the ST-LINK port
python -m stm32mon cmd "system info"   # one-shot commands
python -m stm32mon record --out tlm.csv --seconds 60
python -m unittest discover -s tests -t .
```

Run these from this `host/` folder. Python 3.10 or newer; Tkinter ships
with the standard Windows/macOS installers.

See [../docs/07-pc-monitor.md](../docs/07-pc-monitor.md) for the design and
[../docs/protocol.md](../docs/protocol.md) for the wire format.
