"""Non-interactive serial monitor for agents (idf.py monitor needs a real terminal).

Resets the board, then prints serial output for a fixed time and exits.

Usage (with the ESP-IDF venv Python, which has pyserial):
  C:/Espressif/tools/python/v6.1.1/venv/Scripts/python.exe -I tools/monitor.py COM5 [seconds] [--no-reset]
"""
import sys
import time

import serial


def main() -> int:
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    port = args[0] if args else "COM5"
    seconds = float(args[1]) if len(args) > 1 else 15.0
    reset = "--no-reset" not in sys.argv

    with serial.Serial(port, 115200, timeout=0.5) as s:
        if reset:
            # Pulse EN via RTS (DTR low keeps GPIO0 high -> normal app boot).
            s.dtr = False
            s.rts = True
            time.sleep(0.1)
            s.rts = False
        end = time.time() + seconds
        while time.time() < end:
            data = s.read(4096)
            if data:
                sys.stdout.write(data.decode(errors="replace"))
                sys.stdout.flush()
    return 0


if __name__ == "__main__":
    sys.exit(main())
