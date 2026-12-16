"""Tiny SMTP peer. A fresh test-only certificate, no listening outside loopback, no transcript."""
from ipaddress import IPv4Address
from socket import INADDR_LOOPBACK

LOCAL_IPV4 = str(IPv4Address(INADDR_LOOPBACK))

import base64
import os
import secrets
import shutil
import socketserver
import ssl
import subprocess
import threading
from pathlib import Path


class Handler(socketserver.StreamRequestHandler):
    def respond(self, value):
        self.wfile.write(value + b"\r\n")

    def handle(self):
        self.connection.settimeout(10)
        tls = authenticated = False
        try:
            if self.server.implicit:
                self.upgrade()
                tls = True
            self.respond(b"220 localhost")
            while line := self.rfile.readline(8192):
                command = line.split()[0].upper()
                if command == b"EHLO":
                    self.respond(b"250-localhost")
                    self.respond(b"250 AUTH PLAIN" if tls else b"250 STARTTLS")
                elif command == b"STARTTLS" and not tls:
                    self.respond(b"220 Ready")
                    self.upgrade()
                    tls = True
                elif command == b"AUTH" and tls:
                    authenticated = base64.b64decode(line.split()[2]) == self.server.proof
                    self.respond(b"235 OK" if authenticated else b"535 Denied")
                elif not authenticated:
                    self.respond(b"530 Denied")
                elif command in (b"MAIL", b"RCPT", b"RSET"):
                    self.respond(b"250 OK")
                elif command == b"DATA":
                    self.respond(b"354 Enter message")
                    lines = []
                    while data := self.rfile.readline(8192):
                        if data == b".\r\n":
                            break
                        lines.append(data)
                    if self.server.fail:
                        self.respond(b"451 Try again")
                    else:
                        self.server.messages.append(b"".join(lines))
                        self.respond(b"250 Accepted")
                else:
                    return
        except (OSError, ssl.SSLError):
            pass  # deliberately rejected test certificate

    def upgrade(self):
        self.connection = self.server.context.wrap_socket(self.connection, server_side=True)
        self.rfile.close()
        self.rfile = self.connection.makefile("rb")
        self.wfile = self.connection.makefile("wb", buffering=0)

    def finish(self):
        super().finish()
        self.connection.close()


class Sink(socketserver.TCPServer):
    fail = implicit = False

    def __init__(self, folder):
        openssl = shutil.which("openssl")
        if os.name == "nt" and not openssl:
            openssl = os.path.join(os.environ["ProgramFiles"], "Git", "usr", "bin", "openssl.exe")
        cert, key = Path(folder, "test.crt"), Path(folder, "test.key")
        subprocess.run([openssl, "req", "-newkey", "rsa:2048", "-x509", "-nodes", "-days", "1",
                        "-subj", "/CN=localhost", "-addext", f"subjectAltName=IP:{LOCAL_IPV4}",
                        "-keyout", str(key), "-out", str(cert)], capture_output=True, check=True)
        self.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.context.load_cert_chain(cert, key)
        super().__init__((LOCAL_IPV4, 0), Handler)
        self.messages = []
        password = secrets.token_hex(24)
        self.proof = b"\0tester\0" + password.encode()
        self.cfg = dict(mode="smtp", host=LOCAL_IPV4, port=self.server_address[1], username="tester",
                        password=password, sender="keeper@example.test", tls="starttls", ca_file=str(cert))
        self.worker = threading.Thread(target=self.serve_forever, daemon=True)
        self.worker.start()

    def __exit__(self, *args):
        self.shutdown()
        self.worker.join(15)
        super().__exit__(*args)
