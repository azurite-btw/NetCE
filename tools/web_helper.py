#!/usr/bin/env python3
"""Connects NetCE to the internet through this computer: runs lwIP-CE's USB bridge, and loads web pages.

NetCE sends the address here, without encryption over the USB cable. An invisible Chrome loads the page, runs
its scripts and sends back only the visible text and links, and then small copies of the images. Without Chrome, or when a site refuses it, this
program loads the page itself, without scripts. The bridge stops whenever NetCE closes, so it is started again.
"""
import argparse
import errno
import http.client
import os
import re
import shutil
import signal
import socket
import ssl
import struct
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qsl, unquote, urlsplit

import chrome
import images
import transfer_log

BRIDGE = Path(__file__).resolve().parent.parent / "lwip/tools/lwip-acm-bridge.py"
MAX_BODY = 4 << 20
CONNECT_TIMEOUT = 5  # Seconds. NetCE gives up after 30 without an answer, and Chrome may have used 15.
LOAD_TIME = 8
MAX_URL = 127  # In NetCE.
IMAGES = "netce:images/"  # NetCE asks for these after a page, with the number of an image.
LARGE = "/large"  # Follows the number for the whole screen.
PACKED = "netce"  # The encoding of images.compress(), for pages. NetCE asks for it and keeps this many bytes:
REACH = 4096  # UNPACK_REACH in unpack.h.
MAX_PACKED = 200_000  # More would take long, and NetCE cuts off such a page anyway.
ACT = "netce:act"  # NetCE sends input for the last page here.
MAX_INPUT = 4096
SYS = Path("/sys")
CALCULATOR = "0451:e008"  # While NetCE does not use the network.
NETCE = "16c0:05e1"  # lwIP-CE on the calculator.
INTERFACE = "lwipce0"  # The name the bridge would use too.
# Without this, root has to allow every new connection of NetCE and create the network again. That takes a password each
# time, and NetCE gives up after 10 seconds.
SETUP = """set -e
cat > /etc/udev/rules.d/70-netce.rules <<'END'
SUBSYSTEM=="usb", ATTR{{idVendor}}=="16c0", ATTR{{idProduct}}=="05e1", TAG+="uaccess"
END
cat > /etc/systemd/system/netce-network.service <<'END'
[Unit]
Description=Network between this computer and NetCE

[Service]
Type=oneshot
RemainAfterExit=yes
ExecStartPre=-ip link delete {interface}
ExecStart=ip tuntap add dev {interface} mode tap user {uid}
ExecStart=ip link set dev {interface} address 02:ce:ce:00:00:01
ExecStart=-sysctl -w net.ipv6.conf.{interface}.disable_ipv6=1
ExecStart=ip addr add {host_ip}/24 dev {interface}
ExecStart=ip link set dev {interface} up
ExecStop=ip link delete {interface}

[Install]
WantedBy=multi-user.target
END
systemctl daemon-reload
systemctl enable netce-network.service
systemctl restart netce-network.service
udevadm control --reload
udevadm trigger --subsystem-match=usb --attr-match=idVendor=16c0
"""
REFUSED = (403, 429, 503)  # Typical answers to automated browsers.
OUTDATED = "nobody", 503, {}, b""  # The answer to a request that NetCE has given up.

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
        kind = headers.setdefault("Content-Type", "text/html").lower()
        body = b""
        if chrome.is_text(kind):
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


def parse_input(body):
    """Returns the changed fields as pairs of number and text, and what to press. Raises ValueError."""
    pairs = parse_qsl(body.decode("ascii"), keep_blank_values=True, strict_parsing=True, errors="strict",
                      max_num_fields=50)
    name, go = pairs.pop() if pairs else ("", "")
    if name != "go" or not all(re.fullmatch("[0-9]{1,5}", number) for number in [go, *(n for n, _ in pairs)]):
        raise ValueError("bad input")
    return [(int(number), text) for number, text in pairs], int(go)


class Pages:
    def __init__(self, program):
        self.program = program  # None to do without Chrome.
        self.browser = None
        self.moved = None  # A loaded page and its new address, which NetCE will ask for next.
        self.images = []  # Of the last page, as far as they are ready. NetCE asks for them after the text.
        self.worker = None  # Makes them while NetCE already gets the text.
        self.lock = threading.Lock()  # For the browser.
        self.newest = 0  # The number of the last request. NetCE no longer waits for the ones before.
        self.counting = threading.Lock()
        if program:
            self.start_browser()

    def start_browser(self):
        try:
            self.browser = chrome.Chrome(self.program)
        except (chrome.ChromeError, OSError) as error:
            print(f"Chrome did not start: {error}", flush=True)

    def close(self):
        self.new_request()
        if not self.lock.acquire(timeout=2):
            if browser := self.browser:
                browser.process.kill()  # A page keeps it busy. Whoever uses it notices.
            self.lock.acquire()
        self.close_browser()

    def close_browser(self):
        self.interrupt()
        self.finish_images()
        if self.browser:
            self.browser.close()
            self.browser = None

    def interrupt(self):
        """Hurries what still runs for the page before, because NetCE no longer waits for it."""
        if self.browser:
            self.browser.interrupted = True

    def new_request(self):
        """Returns its number."""
        with self.counting:
            self.newest += 1
            number = self.newest
        self.interrupt()
        return number

    def finish_images(self):
        if self.worker:
            self.worker.join()

    def forget_page(self, number):
        """Call this before using the browser. Returns False if there is a newer request."""
        self.finish_images()
        self.moved, self.images = None, []
        with self.counting:
            if number != self.newest:
                return False
            if self.browser:
                self.browser.interrupted = False
        return True

    def start_images(self, take):
        def work():
            try:
                for data in take():
                    self.images.append(data)
            except (chrome.PageError, chrome.ChromeError, OSError) as error:  # If Chrome stopped, the next page notices.
                print(f"No images: {error}", flush=True)

        if take:
            self.worker = threading.Thread(target=work, daemon=True)
            self.worker.start()

    def get(self, url, user_agent, room=0, layout=False):
        """Returns who loaded the page, the status, the headers and the body. room is for images, in bytes.

        layout is whether NetCE can show things in their places. Versions up to 1.2 can't.
        """
        if url.startswith(IMAGES):
            return self.get_image(url[len(IMAGES):])
        try:
            parts = urlsplit(url)
        except ValueError:
            parts = None
        if not parts or parts.scheme not in ("http", "https") or not parts.hostname:
            return "helper", 400, {"Content-Type": "text/plain"}, b"This is not a web address."
        moved = self.moved
        if moved and same_page(moved[0], url):
            self.moved = None
            return moved[1]
        number = self.new_request()
        with self.lock:
            page = self.browse(url, room, layout, number) if self.forget_page(number) else None
        if not page and number != self.newest:
            return OUTDATED
        return page or ("helper", *fetch_or_explain(url, user_agent))

    def get_large_image(self, number):
        with self.lock:
            self.finish_images()
            try:
                data = b""
                if self.browser and re.fullmatch("[0-9]{1,3}", number):
                    data = self.browser.take_large_image(int(number))
                elif self.browser and re.fullmatch("up|down|left|right|top|bottom|at[0-9]{1,3}", number):  # Of the page itself.
                    data = self.browser.take_view(number)
            except (chrome.PageError, chrome.ChromeError, OSError) as error:  # If Chrome stopped, the next page notices.
                print(f"No large image: {error}", flush=True)
                data = b""
        return "Chrome", 200 if data else 404, {"Content-Type": "application/octet-stream"}, data

    def get_image(self, number):
        if number.endswith(LARGE):
            return self.get_large_image(number[:-len(LARGE)])
        number = int(number) if re.fullmatch("[0-9]{1,3}", number) else 999
        while self.worker and self.worker.is_alive() and len(self.images) <= number:
            time.sleep(0.02)
        found = self.images[number:number + 1]
        return "helper", 200 if found else 404, {"Content-Type": "application/octet-stream"}, b"".join(found)

    def act(self, changes, go, room=0):
        """The same as get() for input on the last page."""
        text = {"Content-Type": "text/plain"}
        number = self.new_request()
        with self.lock:
            if not self.forget_page(number):
                return OUTDATED
            if not self.browser:
                return "helper", 410, text, b"This page is no longer open."
            try:
                address, status, kind, html, take = self.browser.act(changes, go, room if images.Image else 0)
            except chrome.Gone as error:
                return "Chrome", 410, text, str(error).encode()
            except ValueError as error:
                return "Chrome", 400, text, str(error).encode()
            except chrome.PageError as error:
                return "Chrome", 502, text, f"Your computer could not load this page.\n\n{error}".encode()
            except chrome.ChromeError as error:
                print(f"Chrome will start again: {error}", flush=True)
                self.close_browser()
                return "Chrome", 410, text, b"This page is no longer open."
            self.start_images(take)
        if not chrome.is_text(kind):
            return "Chrome", 200, {"Content-Type": kind}, b""
        headers = {"Content-Type": "text/html; charset=utf-8"}
        address = address.split("#")[0]
        if len(address) <= MAX_URL:
            headers["X-NetCE-Address"] = address
        return "Chrome", 201 if status == 201 else 200, headers, html.encode("utf-8", "replace")

    def browse(self, url, room, layout, number, again=True):
        """Returns None if Chrome can't load the page."""
        if self.program and not self.browser:
            self.start_browser()
        if not self.browser or number != self.newest:
            return None
        start = time.monotonic()
        try:
            address, status, kind, html, take = self.browser.load(url, room if images.Image else 0, layout)
        except chrome.PageError:
            return None
        except chrome.ChromeError as error:
            print(f"Starting Chrome again: {error}", flush=True)
            self.close_browser()
            # If it had stopped before, there is enough time left for this page.
            if again and isinstance(error, chrome.Stopped) and time.monotonic() - start < 3:
                return self.browse(url, room, layout, number, False)
            return None
        if status in REFUSED:
            return None
        if not chrome.is_text(kind):
            return "Chrome", status, {"Content-Type": kind}, b""
        self.start_images(take)
        page = "Chrome", status, {"Content-Type": "text/html; charset=utf-8"}, html.encode("utf-8", "replace")
        address = address.split("#")[0]
        if same_page(address, url) or len(address) > MAX_URL:
            return page
        self.moved = address, page
        return "Chrome", 302, {"Location": address}, b""


class Handler(BaseHTTPRequestHandler):
    timeout = 30

    def handle(self):
        try:
            super().handle()
        except ConnectionError:
            pass  # NetCE left the page while the connection waited for the next image.

    def do_GET(self):
        start = time.monotonic()
        loader, status, headers, body = self.server.pages.get(
            self.path, self.headers.get("User-Agent", "NetCE"), self.room(), "X-NetCE-Layout" in self.headers)
        if (self.headers.get("Accept-Encoding") == PACKED and "Content-Encoding" not in headers
                and 0 < len(body) <= MAX_PACKED and not self.path.startswith(IMAGES)):
            headers, body = {**headers, "Content-Encoding": PACKED}, images.compress(body, REACH)
        self.answer(start, loader, status, headers, body)

    def do_POST(self):
        start = time.monotonic()
        length = self.headers.get("Content-Length", "")
        try:
            if self.path != ACT or not re.fullmatch("[0-9]{1,5}", length) or int(length) > MAX_INPUT:
                raise ValueError("bad request")
            body = self.rfile.read(int(length))
            if len(body) < int(length):
                raise ValueError("incomplete request")
            changes, go = parse_input(body)
        except ValueError:
            self.answer(start, "helper", 400, {"Content-Type": "text/plain"}, b"This input is not valid.")
            return
        self.answer(start, *self.server.pages.act(changes, go, self.room()))

    def room(self):
        room = self.headers.get("X-NetCE-Room", "")
        return int(room) if re.fullmatch(r"[0-9]{1,5}", room) else 0

    def answer(self, start, loader, status, headers, body):
        loaded = time.monotonic()
        try:
            log = self.server.log and transfer_log.TransferLog(self.connection, self.path)
            self.send_response(status)
            for name, value in headers.items():
                self.send_header(name, " ".join(value.split()))
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            self.wfile.flush()
            if log:
                log.sent = True
            if self.path.startswith(IMAGES):
                self.close_connection = False  # NetCE asks for the next image on the same connection.
            else:
                while self.connection.recv(1024):  # Until NetCE has everything and hangs up.
                    pass
        except OSError:
            pass  # NetCE always ends connections this way, also when its page is full.
        print(f"{status} {self.path}: {loader} took {loaded - start:.1f} s, "
              f"{len(body) / 1024:.0f} KB page, {time.monotonic() - loaded:.1f} s to send"
              + (f", NetCE has {self.room() / 1024:.0f} KB for images" if "X-NetCE-Room" in self.headers else ""), flush=True)

    def log_message(self, *args):
        pass


class Server(ThreadingHTTPServer):
    daemon_threads = True
    log = False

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


def find_calculator():
    """Returns its USB ID and device file, which changes with every connection, or two times None."""
    if sys.platform != "linux":
        return NETCE, None  # The bridge itself waits for it.
    found = {}
    for device in (SYS / "bus/usb/devices").glob("*"):
        try:
            kind = ":".join((device / name).read_text().strip() for name in ("idVendor", "idProduct"))
            found[kind] = "/dev/bus/usb/{:03}/{:03}".format(
                *(int((device / name).read_text()) for name in ("busnum", "devnum")))
        except OSError:  # Not a device, or just unplugged.
            pass
    return next(((kind, found[kind]) for kind in (NETCE, CALCULATOR) if kind in found), (None, None))


def address_of(interface):
    import fcntl  # Not on Windows.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as s:
        try:
            return socket.inet_ntoa(fcntl.ioctl(s, 0x8915, struct.pack("256s", interface.encode()))[20:24])
        except OSError:
            return None


def find_interface(host_ip):
    """Returns the name of a bridge's network interface, and whether a bridge is using it, or None and False.

    One without a bridge is left behind when the terminal is closed. It would get in the way of a new one.
    """
    for interface in (SYS / "class/net").glob("*"):
        try:
            if (interface / "tun_flags").exists() and address_of(interface.name) == host_ip:
                return interface.name, (interface / "carrier").read_text().strip() == "1"
        except OSError:  # It is switched off, or just gone.
            pass
    return None, False


class Bridge:
    """Keeps the bridge running while NetCE is connected. It may ask for the user's password in this terminal."""

    def __init__(self, command, host_ip):
        self.command = command
        self.host_ip = host_ip
        self.process = None
        self.stopping = False
        self.said = None
        self.lock = threading.Lock()
        self.thread = threading.Thread(target=self.run)
        self.thread.start()

    def say(self, message):
        if message != self.said:
            print(message, flush=True)
        self.said = message

    def execute(self, command):
        """Returns whether it ended well or ran for a while."""
        with self.lock:
            if self.stopping:
                return True
            self.process = subprocess.Popen(command)
        start = time.monotonic()
        return self.process.wait() == 0 or time.monotonic() - start >= 5

    def run(self):
        failures, device, since, asked = 0, None, time.monotonic(), False
        while not self.stopping:
            time.sleep(0.1)
            kind, now = find_calculator()
            if (kind, now) != device:
                failures, device, since, asked = 0, (kind, now), time.monotonic(), False
            if time.monotonic() - since < 1:  # The calculator may connect several times in a row.
                continue
            interface, used = find_interface(self.host_ip)
            if kind is None:
                self.say("Waiting for the calculator. Connect its USB cable and open a website in NetCE.")
            elif kind == CALCULATOR:
                self.say("The calculator is connected. Open a website in NetCE.")
            elif used:
                self.say("Another bridge is already running, so it is used.")
            elif failures == 3:
                self.say("The bridge does not start. Reconnect the calculator to try again.")
            elif now and not asked and os.geteuid() and shutil.which("sudo") and not (interface and os.access(now, os.W_OK)) and (
                    subprocess.run(["sudo", "-n", "-v"], stderr=subprocess.DEVNULL).returncode):
                # Before the bridge starts, because the calculator may connect again while it waits for the password.
                self.say("NetCE is connected. Setting up the network needs your password.\n"
                         "To never be asked again, stop this with Ctrl+C and run it once with --setup.")
                asked = self.execute(["sudo", "-v"])
                failures += not asked
            else:
                self.say("NetCE is connected.")
                failures = 0 if self.execute(self.command + (["--tap", interface] if interface else [])) else failures + 1
                since = time.monotonic() + (0 if failures else 4)  # After NetCE closes, its USB device stays for a moment.
                self.said = None

    def stop(self, interrupted):
        """Waits until the bridge has undone its network changes. Ctrl+C has already reached it."""
        with self.lock:
            self.stopping = True
            if not interrupted and self.process and self.process.poll() is None:
                self.process.send_signal(signal.SIGINT)
        self.thread.join()


def set_up(host_ip):
    """Installs a USB rule and a network interface that stay after a restart. Returns the exit status or a message."""
    if sys.platform != "linux" or not shutil.which("systemctl") or not shutil.which("sudo"):
        return "--setup needs Linux with systemd and sudo."
    if find_interface(host_ip)[1]:
        return "A bridge is running. Stop it first."
    print("This lets you use NetCE's USB connection, and adds the network interface " + INTERFACE + ".\n"
          "It needs your password once.", flush=True)
    script = SETUP.format(interface=INTERFACE, uid=os.getuid(), host_ip=host_ip)
    if subprocess.run(["sudo", "sh", "-c", script]).returncode:
        return "The setup failed."
    print("Done. Now run this without --setup.")
    return 0


def terminate(*_):
    raise SystemExit("Stopping")


def main():
    parser = argparse.ArgumentParser(description="Runs the USB bridge and loads web pages for NetCE.")
    parser.add_argument("--host-ip", default="10.84.0.1", help="this computer's address on the bridge")
    parser.add_argument("--client-ip", default="10.84.0.10", help="the calculator's address")
    parser.add_argument("--port", type=int, default=8084)
    parser.add_argument("--no-chrome", action="store_true", help="load pages without running their scripts")
    parser.add_argument("--no-bridge", action="store_true", help="only load pages; run the bridge yourself")
    parser.add_argument("--setup", action="store_true", help="Linux: stop the password questions, once and for all")
    parser.add_argument("--log", action="store_true", help="Linux: print what slows each transfer to NetCE")
    args = parser.parse_args()
    if not args.no_bridge and hasattr(os, "geteuid") and os.geteuid() == 0:
        sys.exit("Run this without sudo. Chrome and the bridge refuse to run as root. --setup stops the password questions.")
    if args.setup:
        sys.exit(set_up(args.host_ip))
    if not args.no_bridge and not BRIDGE.exists():
        sys.exit(f"{BRIDGE} is missing. Unpack lwip.zip first, or use --no-bridge.")
    signal.signal(signal.SIGTERM, terminate)
    if hasattr(signal, "SIGHUP"):
        signal.signal(signal.SIGHUP, terminate)  # The terminal was closed. Chrome would leave its files behind.
    bridge, interrupted = None, False
    try:  # Before starting Chrome, because this fails if another helper is running.
        server = Server((args.host_ip, args.port), args.client_ip, None)
    except OSError as error:
        if error.errno == errno.EADDRINUSE:
            sys.exit("Another helper is already running. Use that one, or stop it first.")
        sys.exit(f"Could not use {args.host_ip}:{args.port}: {error.strerror}. On macOS, start the bridge first.")
    pages = None
    try:
        server.log = args.log
        server.pages = pages = Pages(None if args.no_chrome else chrome.find())
        print(f"Ready to load pages for NetCE {'with' if pages.browser else 'without'} Chrome. Press Ctrl+C to stop.",
              flush=True)
        if not args.no_bridge:
            bridge = Bridge([sys.executable, str(BRIDGE), "--quiet", "--once", "--host-ip", args.host_ip,
                             "--client-ip", args.client_ip], args.host_ip)
        if pages.browser and not images.Image:
            print("Pages will have no images, because Pillow (python-pillow) is not installed.", flush=True)
        server.serve_forever()
    except KeyboardInterrupt:
        interrupted = True
    finally:
        for name in ("SIGINT", "SIGTERM", "SIGHUP"):  # A second one must not leave network changes or files behind.
            if hasattr(signal, name):
                signal.signal(getattr(signal, name), signal.SIG_IGN)
        if bridge:
            bridge.stop(interrupted)
        if pages:
            pages.close()


if __name__ == "__main__":
    main()
