#!/usr/bin/env python3
"""Wait for the unit to boot, activate its console and run one command early in boot.

Usage: python3 serial_boot_cmd.py 'command'    then power-cycle the unit (timeout 120 s)
Useful when a later service grabs the console UART. Logs to logs/shell-YYYYmmdd.log.
"""
import os
import select
import sys
import termios
import time

PORT = os.environ.get("BQCC_PORT", "/dev/cu.usbserial-0001")
cmd = sys.argv[1]
fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
a[4] = a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
termios.tcflush(fd, termios.TCIOFLUSH)
here = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(here, "logs"), exist_ok=True)
log = open(os.path.join(here, "logs", time.strftime("shell-%Y%m%d.log")), "ab", buffering=0)


def send(s):
    b = s.encode()
    log.write(b"\n>>> " + b)
    for i in range(0, len(b), 32):
        os.write(fd, b[i:i + 32])
        time.sleep(0.01)


buf, state, start, sent_at = b"", "boot", time.time(), 0.0
print("waiting for boot: power-cycle the unit now", flush=True)
while time.time() - start < 120:
    r, _, _ = select.select([fd], [], [], 0.2)
    if r:
        try:
            chunk = os.read(fd, 4096)
        except (BlockingIOError, OSError):
            chunk = b""
        if chunk:
            buf += chunk
            log.write(chunk)
    if state == "boot" and b"Please press Enter" in buf:
        time.sleep(0.3)
        send("\n")
        state, buf = "prompt", b""
    elif state == "prompt" and buf.rstrip().endswith(b"#"):
        send(cmd + "; echo __DONE__\n")
        state, buf, sent_at = "cmd", b"", time.time()
    elif state == "cmd" and buf.count(b"__DONE__") >= 2:   # echo of the command + its output
        break
    elif state == "cmd" and time.time() - sent_at > 20:
        break
print(buf.replace(b"\r", b"").decode(errors="replace"))
print({"boot": "TIMEOUT: no boot prompt seen", "prompt": "TIMEOUT: no shell prompt",
       "cmd": "done" if b"__DONE__" in buf else "TIMEOUT"}[state])
