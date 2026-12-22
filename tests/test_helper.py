"""Checks tools/web_helper.py without the internet. Also checks chrome.py if Chrome is installed."""
import http.client
import os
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
import web_helper as helper

assert helper.visible(b"a<SCRIPT x>if (1) '<!--'</script >b<style></style><!-->c<!-- <p> -->d<svg><title>t</title></svg>e") == b"abcde"
assert helper.visible(b"<scripted>a</scripted><script>open") == b"<scripted>a</scripted><script>open"
assert helper.same_page("https://A.com", "https://a.com/") and helper.same_page("https://a.com/%C3%A9", "https://a.com/\u00e9")
assert not helper.same_page("http://a.com/", "https://a.com/") and not helper.same_page("https://a.com/?a", "https://a.com/?b")


def ask(server, url):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=30)
    connection.request("GET", url)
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

    def load(self, url):
        FakeChrome.loads += 1
        if "refused" in url:
            return url, 403, "text/html", "no robots"
        if "broken" in url:
            raise chrome.PageError("x")
        if "crash" in url:
            raise chrome.ChromeError("test")
        if "pdf" in url:
            return url, 200, "application/pdf", ""
        return url.replace("old", "new"), 200, "text/html", "page"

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
assert ask(server, "https://a.com/pdf") == (200, None, b"")
for name in ("refused", "broken", "crash"):
    assert ask(server, "https://a.com/" + name)[2] == b"plain"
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

SITE = b"""<!DOCTYPE html><title>A &amp; B</title><style>.no{display:none}.row{display:flex}</style>
<h1 class=x>Big</h1><p>One <b>two</b>
three<p class=no>hidden</p><div class=row><span>left</span><div>right</div></div>
<a href="/x?a=1&amp;b=2" onclick=y>link &lt;</a><pre>a
 b</pre><ul><li>item</ul><p style="visibility:hidden">hidden</p>
<script>alert(1); setTimeout(() => document.body.append("late"), 300)</script>"""
EXPECTED = ("<title>A &amp; B</title><div><H1>Big</H1><P>One two three</P><div> left  right </div> "
            "<a href=\"/x?a=1&amp;b=2\">link &lt;</a><PRE>a\n b</PRE><UL><li>item</li></UL> late</div>")


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/old":
            self.send_response(301)
            self.send_header("Location", "/")
        else:
            self.send_response(404 if self.path == "/missing" else 200)
            self.send_header("Content-Type", "text/html")
        self.end_headers()
        self.wfile.write(SITE)

    def log_message(self, *args):
        pass


if program := chrome.find():
    site = HTTPServer(("127.0.0.1", 0), Site)
    threading.Thread(target=site.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{site.server_port}/"
    browser = chrome.Chrome(program)
    try:
        address, status, kind, html = browser.load(base + "old")
        assert (address, status, kind) == (base, 200, "text/html"), (address, status, kind)
        assert html == EXPECTED, html
        assert browser.load(base + "missing")[1] == 404
    finally:
        browser.close()
    assert browser.process.returncode is not None and not Path(browser.profile.name).exists()
print("all helper tests passed" + ("" if program else ", without Chrome"))
