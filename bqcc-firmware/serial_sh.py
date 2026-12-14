#!/usr/bin/env python3
"""Run one shell command on the unit over its UART3 console and print the reply.

Usage: python3 serial_sh.py 'uname -a' [wait_s]     (default wait 3 s of silence, max 60 s)
       python3 serial_sh.py ''                       just press Enter (activates the console)
Needs the board's RX (J6 pin 2) wired to the NodeMCU RX pin. Stop serial_log.py first:
two readers on one port split the incoming bytes between them.
Everything sent and received is appended to logs/shell-YYYYmmdd.log.
"""
import os
import select
import sys
import termios
import time

PORT = os.environ.get("BQCC_PORT", "/dev/cu.usbserial-0001")
cmd = sys.argv[1] if len(sys.argv) > 1 else ""
quiet = float(sys.argv[2]) if len(sys.argv) > 2 else 3.0

fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = 0
a[1] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
a[3] = 0
a[4] = a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
termios.tcflush(fd, termios.TCIOFLUSH)

os.makedirs(os.path.join(os.path.dirname(__file__) or ".", "logs"), exist_ok=True)
log = open(os.path.join(os.path.dirname(__file__) or ".", "logs",
                        time.strftime("shell-%Y%m%d.log")), "ab", buffering=0)
line = (cmd + "\n").encode()
log.write(b"\n>>> " + line)
for i in range(0, len(line), 32):          # small chunks: the board has no flow control
    os.write(fd, line[i:i + 32])
    time.sleep(0.01)

out = b""
start = last = time.time()
while time.time() - last < quiet and time.time() - start < 60:
    r, _, _ = select.select([fd], [], [], 0.2)
    if r:
        try:
            chunk = os.read(fd, 4096)
        except BlockingIOError:
            continue
        if chunk:
            out += chunk
            log.write(chunk)
            last = time.time()
            if out.rstrip().endswith((b"#", b"$")) and time.time() - start > 0.5:
                break                       # back at a shell prompt
sys.stdout.write(out.replace(b"\r", b"").decode(errors="replace"))
sys.stdout.write("\n")
