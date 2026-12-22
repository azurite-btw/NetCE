"""Checks tools/web_helper.py without the internet. Also checks chrome.py if Chrome is installed."""
import base64
import http.client
import os
import re
import signal
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "tools"))
import chrome
import images
import web_helper as helper

assert helper.visible(b"a<SCRIPT x>if (1) '<!--'</script >b<style></style><!-->c<!-- <p> -->d<svg><title>t</title></svg>e") == b"abcde"
assert helper.visible(b"<scripted>a</scripted><script>open") == b"<scripted>a</scripted><script>open"
assert helper.same_page("https://A.com", "https://a.com/") and helper.same_page("https://a.com/%C3%A9", "https://a.com/\u00e9")
assert not helper.same_page("http://a.com/", "https://a.com/") and not helper.same_page("https://a.com/?a", "https://a.com/?b")


def ask(server, url, room="0"):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=30)
    connection.request("GET", url, headers={"X-NetCE-Room": room})
    answer = connection.getresponse()
    result = answer.status, answer.getheader("Location"), answer.read()
    connection.close()
    return result


def start(client, pages):
    server = helper.Server(("127.0.0.1", 0), client, pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


class FakeChrome:
    loads = 0

    def load(self, url, room):
        FakeChrome.loads += 1
        if "refused" in url:
            return url, 403, "text/html", "no robots", b""
        if "broken" in url:
            raise chrome.PageError("x")
        if "crash" in url:
            raise chrome.ChromeError("test")
        if "pdf" in url:
            return url, 200, "application/pdf", "", b""
        return url.replace("old", "new"), 200, "text/html", "page", f"{url[-3:]} {room}".encode()

    def close(self):
        pass


pages = helper.Pages(None)
server = start("127.0.0.1", pages)
helper.fetch = lambda url, agent: (301, {"Location": url + "x\r\n y"}, b"plain")
PLAIN = 301, "https://a.com/x y", b"plain"
assert ask(server, "file:///etc/passwd")[0] == 400
assert ask(server, "https://a.com/") == PLAIN
pages.browser = FakeChrome()
assert ask(server, "https://a.com/old") == (302, "https://a.com/new", b"")
assert ask(server, "https://a.com/new") == (200, None, b"page") and FakeChrome.loads == 1
assert ask(server, "https://a.com/new") == (200, None, b"page") and FakeChrome.loads == 2
assert ask(server, "https://a.com/old", "99") == (302, "https://a.com/new", b"")
assert ask(server, "https://a.com/new", "99")[2] == b"page"
assert ask(server, helper.IMAGES) == (200, None, b"old 99" if images.Image else b"old 0")
assert ask(server, "https://a.com/new", "x")[2] == b"page" and ask(server, helper.IMAGES)[2] == b"new 0"
assert ask(server, "https://a.com/pdf") == (200, None, b"")
for name in ("refused", "broken", "crash"):
    assert ask(server, "https://a.com/" + name)[2] == b"plain"
assert ask(server, helper.IMAGES)[2] == b""
assert pages.browser is None  # It is started again for the next page.
try:
    ask(start("127.0.0.2", pages), "https://a.com/")
    sys.exit("a stranger was served")
except (http.client.RemoteDisconnected, ConnectionResetError):
    pass

# The bridge is started again when it stops, and gets the time to undo its changes at the end.
FAKE_BRIDGE = """
import sys, time
log = open(sys.argv[1], "a", buffering=1)
print("start", file=log)
try:
    time.sleep(0.2 if open(sys.argv[1]).read().count("start") == 1 else 60)
except KeyboardInterrupt:
    time.sleep(0.5)
    print("cleaned", file=log)
"""
MAIN = """
import sys; sys.path.insert(0, sys.argv[1])
import web_helper as helper
real, fake = helper.Bridge, [sys.executable, "-c", sys.argv[2], sys.argv[3]]
helper.Bridge = lambda command: real(fake)
helper.BRIDGE = helper.Path(sys.argv[1])
sys.argv = ["x", "--no-chrome", "--host-ip", "127.0.0.1", "--port", sys.argv[4]]
helper.main()
"""


def check_bridge(port, stop):
    with tempfile.NamedTemporaryFile() as log:
        process = subprocess.Popen([sys.executable, "-c", MAIN, str(Path(helper.__file__).parent), FAKE_BRIDGE, log.name,
                                    str(port)], start_new_session=True, stdout=subprocess.DEVNULL)
        end = time.monotonic() + 15
        while Path(log.name).read_text() != "start\nstart\n" and time.monotonic() < end:
            time.sleep(0.05)
        time.sleep(0.3)
        stop(process.pid)
        process.wait(10)
        assert Path(log.name).read_text() == "start\nstart\ncleaned\n", Path(log.name).read_text()


check_bridge(18084, lambda pid: os.killpg(pid, signal.SIGINT))  # As Ctrl+C does.
check_bridge(18085, lambda pid: os.kill(pid, signal.SIGTERM))
failing = helper.Bridge([sys.executable, "-c", "raise SystemExit(2)"])
failing.thread.join(20)
assert not failing.thread.is_alive()



def decode(data, sizes):
    """Does what images.c does. Returns the colors and pixels of each image."""
    result, at = [], 0
    for size in sizes:
        colors, pixels = data[at:at + 32], bytearray()
        at += 32
        while len(pixels) < size:
            n = data[at]
            if n < 128:
                pixels += data[at + 1:at + n + 2]
                at += n + 2
            else:
                distance = int.from_bytes(data[at + 1:at + 3], "little")
                assert 0 < distance <= len(pixels)
                for _ in range(n - 125):
                    pixels.append(pixels[-distance])
                at += 3
        assert len(pixels) == size
        result.append((colors, bytes(pixels)))
    assert at == len(data)
    return result


for data in (b"a", b"ab" * 500, bytes(range(256)) * 2 + b"xyz", b"\0" * 131, bytes(i * i % 251 for i in range(3000))):
    assert decode(b"c" * 32 + images.compress(data), [len(data)])[0][1] == data

SITE = b"""<!DOCTYPE html><title>A &amp; B</title><style>.no{display:none}.row{display:flex}</style>
<h1 class=x>Big</h1><p>One <b>two</b>
three<p class=no>hidden</p><div class=row><span>left</span><div>right</div></div>
<a href="/x?a=1&amp;b=2" onclick=y>link &lt;</a><pre>a
 b</pre><ul><li>item</ul><p style="visibility:hidden">hidden</p>
<script>alert(1); setTimeout(() => document.body.append("late"), 300)</script>"""
EXPECTED = ("<title>A &amp; B</title><div><H1>Big</H1><P>One two three</P><div> left  right </div> "
            "<a href=\"/x?a=1&amp;b=2\">link &lt;</a><PRE>a\n b</PRE><UL><li>item</li></UL> late</div>")


RED = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC")
IMAGE_SITE = b"""<body style="background: blue">a<img src=/red width=560 height=100 alt=x><img src=/red width=10 height=10>
<a href=/><img src=/red width=101 height=30></a><img src=/red width=100 height=100 style="visibility: hidden"><img
src=/missing width=60 height=60>b"""


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/old":
            self.send_response(301)
            self.send_header("Location", "/")
        else:
            self.send_response(404 if self.path == "/missing" else 200)
            self.send_header("Content-Type", "image/png" if self.path == "/red" else "text/html")
        self.end_headers()
        self.wfile.write({"/red": RED, "/images": IMAGE_SITE}.get(self.path, SITE))

    def log_message(self, *args):
        pass


if program := chrome.find():
    site = HTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{site.server_port}/"
    browser = chrome.Chrome(program)
    try:
        address, status, kind, html, pictures = browser.load(base + "old")
        assert (address, status, kind) == (base, 200, "text/html"), (address, status, kind)
        assert html == EXPECTED and pictures == b"", html
        if images.Image:
            html, pictures = browser.load(base + "images", 9000)[3:]
            assert re.findall("<netceimg.*?>", html) == ["<netceimg w=280 h=50>", "<netceimg w=100 h=30>"], html
            for colors, pixels in decode(pictures, [140 * 50, 50 * 30]):
                assert {colors[n * 2:n * 2 + 2] for byte in pixels for n in (byte >> 4, byte & 15)} == {b"\0\x7c"}
            assert "netceimg" not in browser.load(base + "images", 0)[3]
        assert browser.load(base + "missing")[1] == 404
    finally:
        browser.close()
    assert browser.process.returncode is not None and not Path(browser.profile.name).exists()
print("all helper tests passed" + ("" if program else ", without Chrome"))
