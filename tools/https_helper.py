#!/usr/bin/env python3
"""Loads https:// pages for NetCE on the computer that runs lwIP-CE's USB bridge.

The calculator needs about 45 seconds for a TLS handshake, and many sites hang up after 15. NetCE sends
the address here instead, without encryption over the USB cable. This program checks the site's certificate,
loads the page and sends back only what NetCE can show. It keeps running when the bridge stops.
"""
import argparse
import http.client
import re
import socket
import ssl
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

MAX_BODY = 4 << 20
CONNECT_TIMEOUT = 10
LOAD_TIME = 20  # Seconds. NetCE gives up after 30 without an answer.

# NetCE ignores these, so they would only take time on the USB cable.
INVISIBLE = re.compile(rb"<(script|style|svg|template)\b.*?</\1\s*>|<!--(?:-?>|.*?-->)", re.I | re.S)


def visible(html):
    return INVISIBLE.sub(b"", html)


def fetch(url, user_agent):
    """Returns the status, the headers to pass on and the body. Redirects are left to NetCE."""
    parts = urlsplit(url)
    if parts.scheme != "https" or not parts.hostname:
        raise ValueError("This helper only loads https:// addresses")
    path = (parts.path or "/") + ("?" + parts.query if parts.query else "")
    connection = http.client.HTTPSConnection(parts.hostname, parts.port, timeout=CONNECT_TIMEOUT,
                                             context=ssl.create_default_context())
    try:
        connection.request("GET", path, headers={
            "User-Agent": user_agent, "Accept": "text/html, text/plain", "Accept-Encoding": "identity"})
        answer = connection.getresponse()
        headers = {name: value for name in ("Content-Type", "Content-Encoding", "Location")
                   if (value := answer.getheader(name))}
        kind = headers.get("Content-Type", "text/html").lower()
        body = b""
        if kind.startswith("text/") or "html" in kind:
            end = time.monotonic() + LOAD_TIME
            while len(body) < MAX_BODY and time.monotonic() < end and (data := answer.read1(65536)):
                body += data
        if "html" in kind:
            body = visible(body)
        return answer.status, headers, body
    finally:
        connection.close()


class Handler(BaseHTTPRequestHandler):
    timeout = 30

    def do_GET(self):
        try:
            status, headers, body = fetch(self.path, self.headers.get("User-Agent", "NetCE"))
        except ssl.SSLCertVerificationError as error:
            status, headers = 502, {"Content-Type": "text/plain"}
            body = f"This site is not safe to open.\n\nIts certificate was refused: {error.verify_message}".encode()
        except (OSError, http.client.HTTPException, ValueError) as error:
            status, headers = 502, {"Content-Type": "text/plain"}
            body = f"Your computer could not load this page.\n\n{error}".encode()
        self.send_response(status)
        for name, value in headers.items():
            self.send_header(name, " ".join(value.split()))
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        try:
            self.wfile.write(body)
        except OSError:
            pass  # NetCE hangs up when its page is full.


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, client):
        self.client = client
        super().__init__(address, Handler)

    def server_bind(self):
        if sys.platform == "linux":
            # Allows starting before the bridge, which creates the address.
            self.socket.setsockopt(socket.IPPROTO_IP, getattr(socket, "IP_FREEBIND", 15), 1)
        super().server_bind()

    def verify_request(self, request, client_address):
        return client_address[0] == self.client  # Nobody else on the network may use this.


def main():
    parser = argparse.ArgumentParser(description="Loads https:// pages for NetCE.")
    parser.add_argument("--host-ip", default="10.84.0.1", help="this computer's address on the bridge")
    parser.add_argument("--client-ip", default="10.84.0.10", help="the calculator's address")
    parser.add_argument("--port", type=int, default=8084)
    args = parser.parse_args()
    try:
        server = Server((args.host_ip, args.port), args.client_ip)
    except OSError as error:
        sys.exit(f"Could not use {args.host_ip}:{args.port}: {error.strerror}. On macOS, start the bridge first.")
    print("Ready to load https:// pages for NetCE. Press Ctrl+C to stop.", flush=True)
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
