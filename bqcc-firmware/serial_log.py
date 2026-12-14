#!/usr/bin/env python3
"""Read the unit's UART0 boot log via a USB-serial bridge (NodeMCU held in reset).

Usage: python3 serial_log.py [port] [baud]      default /dev/cu.usbserial-0001 115200
Prints to the terminal and appends to logs/serial-YYYYmmdd-HHMMSS.log. Ctrl-C to stop.
Read-only: nothing is ever sent to the board.
"""
import os
import sys
import termios
import time

port = sys.argv[1] if len(sys.argv) > 1 else "/dev/cu.usbserial-0001"
baud = int(sys.argv[2]) if len(sys.argv) > 2 else 115200
speeds = {9600: termios.B9600, 115200: termios.B115200, 230400: termios.B230400}
if baud not in speeds:
    sys.exit(f"unsupported baud {baud}; use one of {sorted(speeds)}")

fd = os.open(port, os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
attrs = termios.tcgetattr(fd)
attrs[0] = 0                                             # iflag: raw
attrs[1] = 0                                             # oflag
attrs[2] = termios.CS8 | termios.CREAD | termios.CLOCAL  # cflag: 8N1, no flow control
attrs[3] = 0                                             # lflag: no echo/canonical
attrs[4] = attrs[5] = speeds[baud]
termios.tcsetattr(fd, termios.TCSANOW, attrs)
termios.tcflush(fd, termios.TCIFLUSH)

os.makedirs("logs", exist_ok=True)
path = time.strftime("logs/serial-%Y%m%d-%H%M%S.log")
print(f"listening on {port} @ {baud} → {path}  (Ctrl-C to stop)", flush=True)
with open(path, "ab", buffering=0) as log:
    try:
        while True:
            try:
                data = os.read(fd, 4096)
            except BlockingIOError:
                time.sleep(0.02)
                continue
            if data:
                log.write(data)
                sys.stdout.write(data.decode("utf-8", "replace"))
                sys.stdout.flush()
            else:
                time.sleep(0.02)
    except KeyboardInterrupt:
        print(f"\nsaved {path}")
