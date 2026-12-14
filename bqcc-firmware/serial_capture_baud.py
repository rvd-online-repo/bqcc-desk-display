#!/usr/bin/env python3
"""Capture the console at any baud (macOS IOSSIOSPEED), e.g. stock Melis at 576000.
Usage: python3 serial_capture_baud.py BAUD SECONDS OUTFILE"""
import fcntl, os, select, struct, sys, termios, time
baud, secs, out = int(sys.argv[1]), float(sys.argv[2]), sys.argv[3]
fd = os.open(os.environ.get("BQCC_PORT", "/dev/cu.usbserial-0001"), os.O_RDONLY | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd); a[0] = a[1] = a[3] = 0; a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
termios.tcsetattr(fd, termios.TCSANOW, a)
fcntl.ioctl(fd, 0x80085402, struct.pack("L", baud))      # IOSSIOSPEED (64-bit speed_t)
f = open(out, "wb"); end = time.time() + secs; n = 0
while time.time() < end:
    r, _, _ = select.select([fd], [], [], 0.5)
    if r:
        try: d = os.read(fd, 65536)
        except BlockingIOError: continue
        f.write(d); f.flush(); n += len(d)
print(f"captured {n} bytes to {out}")
