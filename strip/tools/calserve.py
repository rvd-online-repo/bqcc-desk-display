#!/usr/bin/env python3
"""Serve the exported calendars (strip/data/work.ics, shared.ics) to the desk unit over the LAN.

HTTPS with a self-signed key (the unit pins its public key) and a secret path token, so only the unit
can fetch them. Serves exactly those two files, nothing else; logs no paths (they contain the token).
State lives in strip/data/calserve/ (chmod 700): key.pem, cert.pem, token, unit.conf.

  python3 tools/calserve.py               run the server (LaunchAgent local.deskstrip.calserve)
  python3 tools/calserve.py --unit-conf   (re)write data/calserve/unit.conf: the lines the unit's
                                           strip.conf needs (pin, pin_url, calendar URLs). Secret.
"""
import base64
import hashlib
import http.server
import os
import secrets
import socket
import ssl
import subprocess
import sys
import time

PORT = int(os.environ.get("CALSERVE_PORT", "8443"))
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
DATA = os.path.join(ROOT, "data")
STATE = os.path.join(DATA, "calserve")
FILES = {"work.ics": "#0A84FF", "shared.ics": "#30D158"}      # name -> colour on the strip
KEY, CERT, TOKEN = (os.path.join(STATE, n) for n in ("key.pem", "cert.pem", "token"))


def setup():
    os.makedirs(STATE, mode=0o700, exist_ok=True)
    os.chmod(STATE, 0o700)
    old = os.umask(0o077)
    try:
        if not (os.path.exists(KEY) and os.path.exists(CERT)):
            subprocess.run(["openssl", "req", "-x509", "-newkey", "ec", "-pkeyopt", "ec_paramgen_curve:prime256v1",
                            "-nodes", "-days", "3650", "-subj", "/CN=deskstrip-calendar",
                            "-keyout", KEY, "-out", CERT], check=True, capture_output=True)
        if not os.path.exists(TOKEN):
            with open(TOKEN, "w") as f:
                f.write(secrets.token_urlsafe(24))
    finally:
        os.umask(old)
    return open(TOKEN).read().strip()


def pin():
    """curl CURLOPT_PINNEDPUBLICKEY value: sha256 of the DER SubjectPublicKeyInfo, base64."""
    pub = subprocess.run(["openssl", "x509", "-in", CERT, "-pubkey", "-noout"], check=True,
                         capture_output=True).stdout
    der = subprocess.run(["openssl", "pkey", "-pubin", "-outform", "der"], input=pub, check=True,
                         capture_output=True).stdout
    return "sha256//" + base64.b64encode(hashlib.sha256(der).digest()).decode()


def lan_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(("192.0.2.1", 9))        # no packet is sent; picks the LAN interface address
        return s.getsockname()[0]
    finally:
        s.close()


def unit_conf(token):
    base = "https://%s:%d/%s/" % (lan_ip(), PORT, token)
    lines = ["# Calendars from the Mac (tools/calserve.py). Secret: contains the access token.",
             "pin_url = " + base, "pin = " + pin()]
    lines += ["calendar = %s %s%s" % (col, base, name) for name, col in FILES.items()]
    path = os.path.join(STATE, "unit.conf")
    fd = os.open(path, os.O_WRONLY | os.O_CREAT | os.O_TRUNC, 0o600)
    with os.fdopen(fd, "w") as f:
        f.write("\n".join(lines) + "\n")
    return path


class Handler(http.server.BaseHTTPRequestHandler):
    token = ""
    server_version = "calserve"
    sys_version = ""

    def do_GET(self):
        parts = self.path.split("/")
        name = parts[2] if len(parts) == 3 else ""
        if len(parts) != 3 or parts[0] != "" or not secrets.compare_digest(parts[1], self.token) \
                or name not in FILES:
            return self.reply(404, b"not found\n", name="?")
        try:
            body = open(os.path.join(DATA, name), "rb").read()
        except OSError:
            return self.reply(503, b"not exported yet\n", name=name)
        self.reply(200, body, name=name, ctype="text/calendar; charset=utf-8")

    def reply(self, code, body, name, ctype="text/plain"):
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(body)
        print("%s %s %s %d" % (time.strftime("%F %T"), self.client_address[0], name, code), flush=True)

    def log_message(self, *a):
        pass                                # default log line would contain the secret path


def main():
    token = setup()
    if "--unit-conf" in sys.argv:
        print("wrote", unit_conf(token))
        return
    Handler.token = token
    srv = http.server.ThreadingHTTPServer(("0.0.0.0", PORT), Handler)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.minimum_version = ssl.TLSVersion.TLSv1_2
    ctx.load_cert_chain(CERT, KEY)
    srv.socket = ctx.wrap_socket(srv.socket, server_side=True)
    print("%s calserve on :%d (LAN %s)" % (time.strftime("%F %T"), PORT, lan_ip()), flush=True)
    srv.serve_forever()


if __name__ == "__main__":
    main()
