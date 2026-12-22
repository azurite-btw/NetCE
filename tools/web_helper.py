#!/usr/bin/env python3
"""Loads web pages for NetCE on the computer that runs lwIP-CE's USB bridge.

NetCE sends the address here, without encryption over the USB cable. An invisible Chrome loads the page, runs
its scripts and sends back only the visible text and links. Without Chrome, or when a site refuses it, this
program loads the page itself, without scripts. It keeps running when the bridge stops.
"""
import argparse
import http.client
import re
import socket
import ssl
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import unquote, urlsplit

import chrome

MAX_BODY = 4 << 20
CONNECT_TIMEOUT = 5  # Seconds. NetCE gives up after 30 without an answer, and Chrome may have used 15.
LOAD_TIME = 8
MAX_URL = 127  # In NetCE.
REFUSED = (403, 429, 503)  # Typical answers to automated browsers.

# NetCE ignores these, so they would only take time on the USB cable.
INVISIBLE = re.compile(rb"<(script|style|svg|template)\b.*?</\1\s*>|<!--(?:-?>|.*?-->)", re.I | re.S)


def visible(html):
    return INVISIBLE.sub(b"", html)


def fetch(url, user_agent):
    """Returns the status, the headers to pass on and the body. Redirects are left to NetCE."""
    parts = urlsplit(url)
    path = (parts.path or "/") + ("?" + parts.query if parts.query else "")
    if parts.scheme == "https":
        connection = http.client.HTTPSConnection(parts.hostname, parts.port, timeout=CONNECT_TIMEOUT,
                                                 context=ssl.create_default_context())
    else:
        connection = http.client.HTTPConnection(parts.hostname, parts.port, timeout=CONNECT_TIMEOUT)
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


def fetch_or_explain(url, user_agent):
    try:
        return fetch(url, user_agent)
    except ssl.SSLCertVerificationError as error:
        text = f"This site is not safe to open.\n\nIts certificate was refused: {error.verify_message}"
    except (OSError, http.client.HTTPException, ValueError) as error:
        text = f"Your computer could not load this page.\n\n{error}"
    return 502, {"Content-Type": "text/plain"}, text.encode()


def same_page(a, b):
    a, b = (urlsplit(unquote(url)) for url in (a, b))
    return (a.scheme, a.netloc.lower(), a.path or "/", a.query) == (b.scheme, b.netloc.lower(), b.path or "/", b.query)


class Pages:
    def __init__(self, program):
        self.program = program  # None to do without Chrome.
        self.browser = None
        self.moved = None  # A loaded page and its new address, which NetCE will ask for next.
        self.lock = threading.Lock()
        if program:
            self.start_browser()

    def start_browser(self):
        try:
            self.browser = chrome.Chrome(self.program)
        except (chrome.ChromeError, OSError) as error:
            print(f"Chrome did not start: {error}", flush=True)

    def close(self):
        if self.browser:
            self.browser.close()
            self.browser = None

    def get(self, url, user_agent):
        """Returns who loaded the page, the status, the headers and the body."""
        parts = urlsplit(url)
        if parts.scheme not in ("http", "https") or not parts.hostname:
            return "helper", 400, {"Content-Type": "text/plain"}, b"This is not a web address."
        with self.lock:
            moved, self.moved = self.moved, None
            if moved and same_page(moved[0], url):
                return moved[1]
            return self.browse(url) or ("helper", *fetch_or_explain(url, user_agent))

    def browse(self, url):
        """Returns None if Chrome can't load the page."""
        if self.program and not self.browser:
            self.start_browser()
        if not self.browser:
            return None
        try:
            address, status, kind, html = self.browser.load(url)
        except chrome.PageError:
            return None
        except chrome.ChromeError as error:
            print(f"Starting Chrome again: {error}", flush=True)
            self.close()
            return None
        if status in REFUSED:
            return None
        if not kind.startswith("text/") and "html" not in kind:
            return "Chrome", status, {"Content-Type": kind}, b""
        page = "Chrome", status, {"Content-Type": "text/html; charset=utf-8"}, html.encode("utf-8", "replace")
        address = address.split("#")[0]
        if same_page(address, url) or len(address) > MAX_URL:
            return page
        self.moved = address, page
        return "Chrome", 302, {"Location": address}, b""


class Handler(BaseHTTPRequestHandler):
    timeout = 30

    def do_GET(self):
        start = time.monotonic()
        loader, status, headers, body = self.server.pages.get(self.path, self.headers.get("User-Agent", "NetCE"))
        loaded = time.monotonic()
        try:
            self.send_response(status)
            for name, value in headers.items():
                self.send_header(name, " ".join(value.split()))
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            self.wfile.flush()
            while self.connection.recv(1024):  # Until NetCE has everything and hangs up.
                pass
            result = "sent"
        except OSError:
            result = "stopped by NetCE"  # Its page is full, or the user left.
        print(f"{status} {self.path}: {loader} took {loaded - start:.1f} s, {len(body) / 1024:.0f} KB {result} "
              f"in {time.monotonic() - loaded:.1f} s", flush=True)

    def log_message(self, *args):
        pass


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, client, pages):
        self.client = client
        self.pages = pages
        super().__init__(address, Handler)

    def server_bind(self):
        if sys.platform == "linux":
            # Allows starting before the bridge, which creates the address.
            self.socket.setsockopt(socket.IPPROTO_IP, getattr(socket, "IP_FREEBIND", 15), 1)
        super().server_bind()

    def verify_request(self, request, client_address):
        return client_address[0] == self.client  # Nobody else on the network may use this.


def main():
    parser = argparse.ArgumentParser(description="Loads web pages for NetCE.")
    parser.add_argument("--host-ip", default="10.84.0.1", help="this computer's address on the bridge")
    parser.add_argument("--client-ip", default="10.84.0.10", help="the calculator's address")
    parser.add_argument("--port", type=int, default=8084)
    parser.add_argument("--no-chrome", action="store_true", help="load pages without running their scripts")
    args = parser.parse_args()
    pages = Pages(None if args.no_chrome else chrome.find())
    try:
        server = Server((args.host_ip, args.port), args.client_ip, pages)
        print(f"Ready to load pages for NetCE {'with' if pages.browser else 'without'} Chrome. Press Ctrl+C to stop.",
              flush=True)
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    except OSError as error:
        sys.exit(f"Could not use {args.host_ip}:{args.port}: {error.strerror}. On macOS, start the bridge first.")
    finally:
        pages.close()


if __name__ == "__main__":
    main()
