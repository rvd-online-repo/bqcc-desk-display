#!/usr/bin/env python3
"""Copy files to the unit over its serial console and verify them by MD5.

Usage: python3 serial_put.py [--bootstrap] LOCAL REMOTE [mode] [LOCAL REMOTE [mode] ...]
  e.g. python3 serial_put.py build/strip /root/strip/strip 755

The unit's busybox has no base64/uudecode, so:
  --bootstrap  sends gzip data as ash `printf '\\ooo'` lines (4 chars/byte; only for tiny files,
               i.e. strip/tools/b64d itself -> /root/bin/b64d)
  default      gzip + base64 into `cat > X.b64` (cat swallows everything until ^D, so a hiccup can
               never make the shell run data as commands), then `/root/bin/b64d < X.b64 | gunzip`.
Before mcud (MCU keep-alive) the unit lost power every ~150 s; set BQCC_RESET_WINDOW=140 to wait for fresh windows.
"""
import base64
import gzip
import hashlib
import os
import re
import select
import sys
import termios
import time

PORT = os.environ.get("BQCC_PORT", "/dev/cu.usbserial-0001")
RATE = 8500          # bytes/s we push (115200 baud ~ 11.5 KB/s, no flow control)
WINDOW = int(os.environ.get("BQCC_RESET_WINDOW", "0"))  # >0: unit resets at this uptime (pre-mcud); 0: no reset

fd = os.open(PORT, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
a = termios.tcgetattr(fd)
a[0] = a[1] = a[3] = 0
a[2] = termios.CS8 | termios.CREAD | termios.CLOCAL
a[4] = a[5] = termios.B115200
termios.tcsetattr(fd, termios.TCSANOW, a)
termios.tcflush(fd, termios.TCIOFLUSH)


def read_for(wait, until=None):
    out, end = b"", time.time() + wait
    while time.time() < end:
        r, _, _ = select.select([fd], [], [], 0.2)
        if r:
            try:
                out += os.read(fd, 65536)
            except BlockingIOError:
                pass
            if until and until in out:
                break
    return out.decode(errors="replace")


def send(data):
    b = data.encode() if isinstance(data, str) else data
    for i in range(0, len(b), 256):
        os.write(fd, b[i:i + 256])
        time.sleep(256 / RATE)
        read_for(0)


def run(cmd, wait=8.0):
    """Run a shell command, return its output (marker trick: the echoed line differs)."""
    send(cmd + '; echo __E""ND__\n')
    out = read_for(wait, until=b"__END__")
    return out.split("__END__")[0]


def uptime():
    m = re.findall(r"^(\d+)\.\d\d\s*$", run("cut -d' ' -f1 /proc/uptime", 4), re.M)
    return int(m[-1]) if m else None


def wait_window(seconds):
    """Return once the unit has at least `seconds` left before its ~150 s reset."""
    if not WINDOW:
        send("\n")
        read_for(1)
        return
    while True:
        send("\n")                              # also activates a fresh console
        read_for(1)
        up = uptime()
        if up is not None and up + seconds < WINDOW:
            return
        print(f"  uptime {up}, need {seconds:.0f} s: waiting for the next reset ...", flush=True)
        read_for(150, until=b"Please press Enter")
        read_for(3)


def put(local, remote, mode, bootstrap):
    raw = open(local, "rb").read()
    md5 = hashlib.md5(raw).hexdigest()
    gz = gzip.compress(raw, 9)
    if bootstrap:
        lines = ["printf '%s' >> %s.gz" % ("".join("\\%03o" % c for c in gz[i:i + 40]), remote)
                 for i in range(0, len(gz), 40)]
        payload = "rm -f %s.gz\n" % remote + "\n".join(lines) + "\n"
    else:
        payload = base64.encodebytes(gz).decode()
    est = len(payload) / RATE + 15
    wait_window(est)
    t0 = time.time()
    if bootstrap:
        send("stty -echo\n" + payload)
        read_for(2)
        run("stty echo; gunzip -c %s.gz > %s.part; rm -f %s.gz" % (remote, remote, remote), 10)
    else:
        send("stty -echo; cat > %s.b64\n" % remote)
        read_for(0.5)
        send(payload)
        send("\x04")                            # ^D at line start: EOF for cat
        read_for(1)
        run("stty echo; /root/bin/b64d < %s.b64 | gunzip > %s.part; rm -f %s.b64"
            % (remote, remote, remote), 30)
    if md5 in run("md5sum %s.part" % remote, 10):
        run("mv %s.part %s%s; sync" % (remote, remote, " && chmod %s %s" % (mode, remote) if mode else ""))
        print(f"OK {local} -> {remote} ({len(raw)} B, {len(payload)} B sent, {time.time() - t0:.0f} s)")
        return True
    run("rm -f %s.part" % remote)
    print(f"MD5 MISMATCH {remote}")
    return False


args = sys.argv[1:]
boot = bool(args) and args[0] == "--bootstrap"
args = args[1:] if boot else args
jobs, i = [], 0
while i < len(args):
    loc, rem = args[i], args[i + 1]
    i += 2
    m = None
    if i < len(args) and re.fullmatch(r"[0-7]{3,4}", args[i]):
        m, i = args[i], i + 1
    jobs.append((loc, rem, m))
run("mkdir -p " + " ".join(sorted({os.path.dirname(r) for _, r, _ in jobs})))
ok = all([put(l, r, m, boot) for l, r, m in jobs])
sys.exit(0 if ok else 1)
