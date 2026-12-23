"""Checks tools/web_helper.py without the internet. Also checks chrome.py if Chrome is installed."""
import base64
import contextlib
import http.client
import io
import os
import re
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "tools"))
import chrome
import images
import transfer_log
import web_helper as helper

assert helper.visible(b"a<SCRIPT x>if (1) '<!--'</script >b<style></style><!-->c<!-- <p> -->d<svg><title>t</title></svg>e") == b"abcde"
assert helper.visible(b"<scripted>a</scripted><script>open") == b"<scripted>a</scripted><script>open"
assert helper.same_page("https://A.com", "https://a.com/") and helper.same_page("https://a.com/%C3%A9", "https://a.com/\u00e9")
assert not helper.same_page("http://a.com/", "https://a.com/") and not helper.same_page("https://a.com/?a", "https://a.com/?b")


def decode(data, sizes, count=16, reach=65535):
    """Does what images.c does. Returns the colors and pixels of each image."""
    result, at = [], 0
    for size in sizes:
        colors, pixels = data[at:at + count * 2], bytearray()
        at += count * 2
        while len(pixels) < size:
            n = data[at]
            if n < 128:
                pixels += data[at + 1:at + n + 2]
                at += n + 2
            else:
                distance = int.from_bytes(data[at + 1:at + 3], "little")
                assert 0 < distance <= min(len(pixels), reach)
                for _ in range(n - 125):
                    pixels.append(pixels[-distance])
                at += 3
        assert len(pixels) == size
        result.append((colors, bytes(pixels)))
    assert at == len(data)
    return result


def ask(server, url, room="0"):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=30)
    connection.request("GET", url, headers={"X-NetCE-Room": room})
    answer = connection.getresponse()
    result = answer.status, answer.getheader("Location"), answer.read()
    connection.close()
    return result


def post(server, body, path=helper.ACT, room="0", **headers):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=30)
    connection.request("POST", path, body, {"X-NetCE-Room": room, **headers})
    answer = connection.getresponse()
    result = answer.status, answer.getheader("X-NetCE-Address"), answer.read()
    connection.close()
    return result


def start(client, pages):
    server = helper.Server(("127.0.0.1", 0), client, pages)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


class FakeChrome:
    loads = 0

    def load(self, url, room, layout):
        FakeChrome.loads += 1
        if "refused" in url:
            return url, 403, "text/html", "no robots", None
        if "broken" in url:
            raise chrome.PageError("x")
        if "crash" in url:
            raise chrome.ChromeError("test")
        if "pdf" in url:
            return url, 200, "application/pdf", "", None
        return url.replace("old", "new"), 200, "text/html", "page", lambda: (time.sleep(0.2) or f"{url[-3:]} {room} {n}".encode() for n in range(2))

    def act(self, changes, go, room):
        errors = {1: chrome.Gone, 2: ValueError, 3: chrome.PageError, 4: chrome.ChromeError}
        if go in errors:
            raise errors[go]("test")
        return "https://a.com/" + "x" * go + "#y", 200, "text/html", repr(changes), lambda: iter([f"{room}".encode()])

    def take_large(self, what):
        if what == "7":
            raise chrome.PageError("There is no such image")
        return f"large {what}".encode()

    def close(self):
        pass


with ThreadingHTTPServer(("127.0.0.1", 0), type("Bare", (BaseHTTPRequestHandler,), {
        "do_GET": lambda self: (self.send_response(200), self.path == "/feed" and self.send_header("Content-Type", "application/rss+xml"),
                                self.end_headers(), self.wfile.write(b"<b>x</b>")), "log_message": lambda *_: None})) as bare:
    threading.Thread(target=bare.serve_forever, daemon=True).start()
    for path, kind in (("", "text/html"), ("feed", "application/rss+xml")):
        assert helper.fetch(f"http://127.0.0.1:{bare.server_port}/{path}", "x") == (200, {"Content-Type": kind}, b"<b>x</b>")
    bare.shutdown()

pages = helper.Pages(None)
server = start("127.0.0.1", pages)
helper.fetch = lambda url, agent: (301, {"Location": url + "x\r\n y"}, b"plain")
PLAIN = 301, "https://a.com/x y", b"plain"
assert ask(server, "file:///etc/passwd")[0] == 400 and pages.get("http://[abc/", "x")[1] == 400
assert ask(server, "https://a.com/") == PLAIN
pages.browser = FakeChrome()
assert ask(server, "https://a.com/old") == (302, "https://a.com/new", b"")
assert ask(server, "https://a.com/new") == (200, None, b"page") and FakeChrome.loads == 1
assert ask(server, "https://a.com/new") == (200, None, b"page") and FakeChrome.loads == 2
assert ask(server, "https://a.com/old", "99") == (302, "https://a.com/new", b"")
assert ask(server, "https://a.com/new", "99")[2] == b"page"
assert ask(server, helper.IMAGES + "1") == (200, None, b"old 99 1" if images.Image else b"old 0 1")
assert ask(server, "https://a.com/new", "x")[2] == b"page" and ask(server, helper.IMAGES + "0")[2] == b"new 0 0"
assert helper.parse_input(b"3=a+%26%C3%A9%0Ab&4=&go=12") == ([(3, "a &\u00e9\nb"), (4, "")], 12)
assert post(server, "3=new+text&go=5", room="99") == (200, "https://a.com/xxxxx", b"[(3, 'new text')]")
assert ask(server, helper.IMAGES + "0")[2] == (b"99" if images.Image else b"0")
assert ask(server, helper.IMAGES + "3/large")[0::2] == (200, b"large 3")
assert ask(server, helper.IMAGES + "at50/large")[0::2] == (200, b"large at50")
assert ask(server, helper.IMAGES + "zoom4/large")[0::2] == (200, b"large zoom4")
long_page = "".join(f"<p>Line {n * n % 97} of a page</p>" for n in range(900))
FakeChrome.load, real_load = lambda self, url, room, layout: (url, 200, "text/html", long_page, None), FakeChrome.load
for encoding in ("netce", "identity"):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=30)
    connection.request("GET", "https://a.com/long", headers={"Accept-Encoding": encoding})
    answer = connection.getresponse()
    body = answer.read()
    assert answer.getheader("Content-Encoding") == (encoding if encoding == "netce" else None)
    if encoding == "netce":
        assert len(body) < len(long_page) / 2
        body = decode(body, [len(long_page)], 0, helper.REACH)[0][1]
    assert body.decode() == long_page
    connection.close()
FakeChrome.load = real_load
assert post(server, "3=new+text&go=5", room="99")[0] == 200  # The images below belong to this page.
for number in ("1", "", "x", "-1", "0/", "9999", "7/large", "at/large", "x/large", "zoom5/large", "/large"):
    assert ask(server, helper.IMAGES + number)[0::2] == (404, b""), number
with socket.create_connection(("127.0.0.1", server.server_port), timeout=5) as connection:  # Two on one connection.
    for _ in range(2):
        connection.sendall(b"GET netce:images/0 HTTP/1.1\r\nHost: netce\r\n\r\n")
        answer = b""
        while not re.search(rb"\r\n\r\n.", answer):
            answer += connection.recv(1000)
        assert b" 200 " in answer and b"Content-Length: " in answer
    # NetCE leaves the page and resets the connection, which is no error.
    problems = []
    server.handle_error = lambda *_: problems.append(sys.exc_info()[1])
    connection.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
time.sleep(0.3)
assert not problems, problems
assert post(server, "go=200")[:2] == (200, None)  # Too long for NetCE.
for bad in ("", "3=a", "go=5&3=a", "go=x", "go=-1", "x=1&go=5", "3&go=5", "3=%FF&go=5", "3=\u00e9&go=5".encode(),
            "go=5&go=5", "go=123456", "1=a&" * 60 + "go=5", "3=" + "a" * 5000 + "&go=5"):
    assert post(server, bad)[0] == 400, bad
assert post(server, "go=5", path="https://a.com/")[0] == 400
assert post(server, "go=5", **{"Content-Length": "x"})[0] == 400
assert [post(server, f"go={n}")[0] for n in (1, 2, 3)] == [410, 400, 502] and pages.browser
assert post(server, "go=4")[0] == 410 and pages.browser is None and post(server, "go=5")[0] == 410
pages.browser = FakeChrome()
assert ask(server, "https://a.com/pdf") == (200, None, b"")
for name in ("refused", "broken", "crash"):
    assert ask(server, "https://a.com/" + name)[2] == b"plain"
assert ask(server, helper.IMAGES + "0")[2] == b""
assert pages.browser is None  # It is started again for the next page.
# Of requests that wait for a slow page, only the last one still counts.
loaded = []
FakeChrome.load = lambda self, url, room, layout: loaded.append(url[-1]) or time.sleep(0.6) or (url, 200, "text/html", url[-1], None)
pages.browser = FakeChrome()
waiting = []
for name in "123":
    waiting.append(threading.Thread(target=ask, args=(server, "https://a.com/" + name)))
    waiting[-1].start()
    time.sleep(0.15)
for thread in waiting:
    thread.join()
assert loaded == ["1", "3"] and not pages.browser.interrupted, loaded


# A Chrome that has stopped is replaced before the page loads, but only once.
def stopped(self, url, room, layout):
    raise chrome.Stopped("test")


FakeChrome.load, slow_load = stopped, FakeChrome.load
pages.program, real_start = "x", helper.Pages.start_browser
helper.Pages.start_browser = lambda self: setattr(self, "browser", FakeChrome())
assert ask(server, "https://a.com/4")[2] == b"plain" and pages.browser is None
pages.browser = FakeChrome()
pages.browser.load = lambda url, room, layout: stopped(None, url, room, layout)
FakeChrome.load = slow_load
assert ask(server, "https://a.com/5") == (200, None, b"5")
helper.Pages.start_browser, FakeChrome.load, pages.program, pages.browser = real_start, real_load, None, None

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
helper.Bridge = lambda command, host_ip: real(fake, host_ip)
helper.find_calculator = lambda: (helper.NETCE, None)
helper.BRIDGE = helper.Path(sys.argv[1])
helper.Pages.close = lambda self, log=sys.argv[3]: print("closed", file=open(log, "a"))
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
        assert Path(log.name).read_text() == "start\nstart\ncleaned\nclosed\n", Path(log.name).read_text()


check_bridge(18084, lambda pid: os.killpg(pid, signal.SIGINT))  # As Ctrl+C does.
check_bridge(18085, lambda pid: (os.kill(pid, signal.SIGTERM), time.sleep(0.2), os.kill(pid, signal.SIGHUP)))  # Closing a terminal sends several.

# How the calculator and the network of an earlier bridge are found. The files are like those of Linux.
with tempfile.TemporaryDirectory() as folder:
    real, helper.SYS = (helper.SYS, helper.find_calculator, helper.address_of), Path(folder)

    def add(path, **files):
        (helper.SYS / path).mkdir(parents=True, exist_ok=True)
        for name, text in files.items():
            (helper.SYS / path / name).write_text(text + "\n")

    if sys.platform == "linux":
        add("bus/usb/devices/usb3", idVendor="1d6b", idProduct="0002", busnum="3", devnum="1")
        add("bus/usb/devices/3-1:1.0")
        assert helper.find_calculator() == (None, None)
        add("bus/usb/devices/3-1", idVendor="0451", idProduct="e008", busnum="3", devnum="50")
        assert helper.find_calculator() == (helper.CALCULATOR, "/dev/bus/usb/003/050")
        add("bus/usb/devices/3-2", idVendor="16c0", idProduct="05e1", busnum="3", devnum="51")
        assert helper.find_calculator() == (helper.NETCE, "/dev/bus/usb/003/051")
    helper.address_of = {"wlan0": "10.84.0.1", "lwipce0": "10.84.0.1", "tap1": "10.0.0.1"}.get
    add("class/net/wlan0", carrier="1")
    add("class/net/tap1", carrier="1", tun_flags="0x1802")
    assert helper.find_interface("10.84.0.1") == (None, False)
    add("class/net/lwipce0", carrier="0", tun_flags="0x1802")
    assert helper.find_interface("10.84.0.1") == ("lwipce0", False)

    # Nothing starts without NetCE. A bridge that fails three times waits for the next connection.
    device = [helper.CALCULATOR, None]
    helper.find_calculator = lambda: tuple(device)
    record = Path(folder) / "record"
    failing = helper.Bridge([sys.executable, "-c", "import sys; print(*sys.argv[2:], file=open(sys.argv[1], 'a')); sys.exit(2)",
                             str(record)], "10.84.0.1")

    def runs(seconds):
        time.sleep(seconds)
        return record.read_text().splitlines() if record.exists() else []

    assert runs(1.5) == []
    device[0] = helper.NETCE
    assert runs(6) == ["--tap lwipce0"] * 3
    add("class/net/lwipce0", carrier="1")  # Now another bridge runs.
    device[0] = None
    time.sleep(0.3)
    device[0] = helper.NETCE
    assert len(runs(2)) == 3
    add("class/net/lwipce0", carrier="0")
    assert len(runs(0.8)) == 4
    failing.stop(False)
    helper.SYS, helper.find_calculator, helper.address_of = real

# --log: the reader waits, so the window is full and nothing arrives for a while.
if sys.platform == "linux":
    with socket.create_server(("127.0.0.1", 0)) as listener, socket.socket() as reader:
        reader.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        reader.connect(listener.getsockname())
        sender = listener.accept()[0]
        output = io.StringIO()
        with sender, contextlib.redirect_stdout(output):
            log = transfer_log.TransferLog(sender, "page")
            sender.sendall(bytes(20480))
            log.sent = True
            time.sleep(0.6)
            left = 20480
            while left:
                left -= len(reader.recv(4096))
            log.join(5)
        found = re.search("of page: 20.0 KB arrived in .* pause ([0-9.]+) s,.* full for ([0-9.]+) s", output.getvalue())
        assert found and float(found[1]) > 0.4 and float(found[2]) > 0.4, output.getvalue()

# As root, neither Chrome nor the bridge would start.
root = subprocess.run([sys.executable, "-c", "import os, sys; os.geteuid = lambda: 0; sys.path.insert(0, sys.argv.pop(1)); "
                       "import web_helper; web_helper.main()", str(Path(helper.__file__).parent)],
                      capture_output=True, text=True, timeout=10)
assert root.returncode == 1 and "without sudo" in root.stderr, root
script = helper.SETUP.format(interface=helper.INTERFACE, uid=1000, host_ip="10.84.0.1")
assert 'ATTR{idVendor}=="16c0"' in script and "user 1000\n" in script and subprocess.run(["sh", "-n", "-c", script]).returncode == 0

# A second helper would only get in the way.
second = subprocess.run([sys.executable, helper.__file__, "--no-chrome", "--no-bridge", "--host-ip", "127.0.0.1", "--port",
                         str(server.server_port)], capture_output=True, text=True, timeout=10)
assert second.returncode == 1 and "already running" in second.stderr, second


for data in (b"a", b"ab" * 500, bytes(range(256)) * 2 + b"xyz", b"\0" * 131, bytes(i * i % 251 for i in range(3000))):
    assert decode(b"c" * 32 + images.compress(data), [len(data)])[0][1] == data

SITE = b"""<!DOCTYPE html><title>A &amp; B</title><style>.no{display:none}.row{display:flex}</style>
<h1 class=x>Big</h1><p>One <b>two</b>
three<p class=no>hidden</p><div class=row><span>left</span><div>right</div></div>
<a href="/x?a=1&amp;b=2" onclick=y>link &lt;</a><pre>a
 b</pre><ul><li>item</ul><p style="visibility:hidden">hidden</p>
<script>alert(1); setTimeout(() => document.body.append("late"), 300)</script>"""
EXPECTED = ("<title>A &amp; B</title><div><H1>Big</H1><P>One two three</P><div> left  right </div>"
            "<a href=\"/x?a=1&amp;b=2\">link &lt;</a><PRE>a\n b</PRE><UL><li>item</li></UL> late</div>")


RED = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAIAAACQd1PeAAAADElEQVR4nGP4z8AAAAMBAQDJ/pLvAAAAAElFTkSuQmCC")
IMAGE_SITE = b"""<body style="background: blue">a<img src=/red width=560 height=100 alt=x><img src=/red width=10 height=10>
<a href=/><img src=/red width=101 height=30></a><img src=/red width=100 height=100 style="visibility: hidden"><img
src=/missing width=60 height=60>b"""


# The controlled field works like React: it ignores events unless the value differs from the last one it knows.
# An image that takes long must not delay the text, and neither must a clock.
SLOW_SITE = b"<p id=clock></p>" + b"text " * 400 + b"""<img src=/hang width=90 height=90><script>
setInterval(() => { clock.textContent = "1".repeat(Date.now() / 100 % 10) }, 100)</script>"""
# 45 images of different colors.
MANY_SITE = "".join(f"""<img width=100 height=100 src="data:image/svg+xml,<svg xmlns='http://www.w3.org/2000/svg' width='100' height='100'>
<rect width='100' height='100' fill='rgb({n * 6 % 256},0,{(255 - n * 6) % 256})'/></svg>">""" for n in range(45))
LINKS = b"""<a href="#here">here</a> <a href=/b><img alt=Pic></a><a href=/c#d>c</a> <a href=mailto:x>mail</a> <img alt=no>
<a href="http://other.org//x">o</a> <a href="https://www.bing.com/ck/a?!&&p=1&u=a1aHR0cHM6Ly9lLm9yZy_Dvw&ntb=1">r</a>""" + b"<p>word word" * 9000
FORM_SITE = """<!DOCTYPE html><title>Form</title><form action=/result>
<label>Name <input name=name value="a &quot;b&quot;"></label> <input name=empty value=old aria-label=Empty>
<input type=password name=p placeholder=Secret><input type=hidden name=h value=1><input type=file>
<label for=c>Agree</label><input id=c name=c type=checkbox checked style="opacity: 0; position: absolute">
<label><input type=radio name=r value=1 checked>One</label><label><input type=radio name=r value=2>Two</label>
<select name=s aria-label=Color><option>Red<option value=g>Green|ish</select><input type=date name=d title=Day>
<textarea name=t placeholder=Notes></textarea><button>Send <b>it</b></button></form>
<input id=react placeholder=Controlled><p id=state></p><button disabled>Off</button>
<button><svg></svg></button><button aria-label=Menu onclick="state.textContent = 'menu open'"><svg></svg></button>
<button style="position: absolute; left: -999px">Skip</button><a href=# onclick="state.textContent = 'hash'">Hash</a>
<a href=/x role=button>Link</a><div role=button>Same</div><div role=button>Same</div><div role=button>Same</div>
<div role=button>Same</div><button onclick="window.open('/images')">Window</button>
<button onclick="state.textContent = confirm('Sure?')">Ask</button><button onclick="this.remove()">Remove</button>
<button onclick="location = '/file'">File</button><button onclick="location = '/slow'">Slow</button>
<script>const own = Object.getOwnPropertyDescriptor(HTMLInputElement.prototype, "value"); let known = "";
Object.defineProperty(react, "value", { get() { return own.get.call(this); }, set(v) { known = v; own.set.call(this, v); } });
react.addEventListener("input", e => { const v = own.get.call(react); if (v === known) return; known = v;
  state.textContent = "state: " + v + e.isTrusted; });</script>"""
STRUCTURE_SITE = f"""<!DOCTYPE html><title>T</title><header>Site <nav><a href=/menu>Menu</a></nav></header><main><nav>Tools</nav>
<h1>Head</h1><p>{"word " * 50}</p><table><caption>Cap</caption><tr><th>Name<th>Year<tr><td rowspan=2>A &amp; B<td><p>2004</p>
<tr><td><a href=/x>2005</a><tr><td colspan=2>Both</table>
<table><tr>{"".join(f"<th>Column {i}" for i in range(7))}<tr>{"".join(f"<td>value {i}" for i in range(7))}</table>
<table><tr><td><h2>Layout</h2><td>right</table><div><div style="position: absolute">Jan</div><div style="position: absolute; left: 50px">Feb</div></div></main><footer>End</footer>"""
STRUCTURE = ("<TABLE><CAPTION>Cap</CAPTION><TR><NETCEHEAD><TD>Name</TD><TD x=40>Year</TD></TR><TR><TD>A &amp; B</TD><TD x=40>2004</TD></TR>"
             '<TR><TD x=40><a href="/x">2005</a></TD></TR><TR>Both</TR></TABLE>', "<TR><NETCEHEAD>value 0</TR><DD>Column 1: value 1</DD>",
             "<TD><H2>Layout</H2></TD><TD>right</TD>", "<div> Jan  Feb </div>")
# Formulas, boxes next to each other, and what only looks like that.
# 40 bands of 100 pixels, green for even numbers, under a red menu that stays. Then a button, 600 pixels from the left.
VIEW_SITE = """<!DOCTYPE html><style>body{margin:0;width:1100px}p{margin:0;height:100px;color:transparent}</style>
<nav style="position:fixed;top:0;left:0;width:100%;height:50px;background:red">Menu</nav>""" + "".join(
    f"<p style='background:{'#0f0' if n % 2 == 0 else '#00f'}'>Band {n:02}</p>" for n in range(40)) + """
<button style="margin-left:600px" onclick="document.body.append(innerWidth)">Go</button>"""
# Ads that load one after the other do not delay the text.
BUSY_SITE = "<!DOCTYPE html><p>" + "Text " * 300 + """<script>
let n = 0; setInterval(() => n++ < 20 && fetch("/view?" + n), 300)</script>"""
MATH_SITE = """<!DOCTYPE html><meta charset=utf-8><title>T</title><style>.r div{float:left;width:33%%}.r{overflow:auto}</style><p>If <math><mi>a</mi><mo>\u2260</mo><mn>0</mn></math> then</p>
<math display=block><mi>x</mi><mo>=</mo><mfrac><mrow><mo>\u2212</mo><mi>b</mi><mo>\u00b1</mo><msqrt><msup><mi>b</mi><mn>2</mn></msup><mo>\u2212</mo><mn>4</mn>
<mi>a</mi><mi>c</mi></msqrt></mrow><mrow><mn>2</mn><mi>a</mi></mrow></mfrac></math><p>x<sup>2</sup> 1<sup>st</sup></p>
<div class=r><div>One</div><div>Two</div><div>Three</div></div><div class=r><div>%s</div><div>Side</div></div>
<div class=r><div><h3>A</h3><p>b</p></div><div><h3>C</h3></div></div><ul><li>Up</li><li>Down</li></ul>""" % ("long " * 40)
MATH = ("If  a != 0  then", "<div>x = (-b +/- sqrt(b^2 - 4ac))/(2a)</div>", "x^2 1", "<TR><TD>One</TD><TD x=100>Two</TD><TD x=200>Three</TD></TR>",
        "long </div><div>Side</div>", "<P>b</P></div><div><H3>C</H3></div>", "<li>Up</li><li>Down</li>")
# The answer starts late and has a pause, both longer than QUIET_TIME.
CHAT_SITE = """<!DOCTYPE html><title>Chat</title><div id=log>Hello</div><form onsubmit="return false">
<div id=box contenteditable data-placeholder="Ask anything" style="min-height: 20px"></div><button id=send disabled>Send</button></form>
<script>box.oninput = () => send.disabled = !box.innerText.trim();
box.onkeydown = e => { if (e.key === "Enter") { e.preventDefault(); send.click(); } };
send.onclick = async () => { log.append(" You: " + box.innerText); box.textContent = ""; send.disabled = true;
  const reader = (await fetch("/stream")).body.getReader(), decoder = new TextDecoder(); log.append(" Bot:");
  for (let part; !(part = await reader.read()).done;) log.append(decoder.decode(part.value)); };</script>"""


FEED = b"""<?xml version="1.0"?><rss version="2.0"><channel><title>News</title><item><title>First &amp; best</title></item></channel></rss>"""


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.path == "/stream":
            self.send_response(200)
            self.end_headers()
            for wait, word in ((1.5, " one"), (0.1, " two"), (1.5, " three")):
                time.sleep(wait)
                self.wfile.write(word.encode())
                self.wfile.flush()
            return
        if self.path in ("/hang", "/silent"):
            time.sleep(8)
        if self.path == "/slow":
            time.sleep(1.5)
        if self.path == "/old":
            self.send_response(301)
            self.send_header("Location", "/")
        else:
            self.send_response(404 if self.path == "/missing" else 200)
            self.send_header("Content-Type", {"/red": "image/png", "/file": "application/zip", "/feed": "text/xml"}.get(self.path, "text/html"))
        self.end_headers()
        self.wfile.write({"/red": RED, "/feed": FEED, "/short": b"<p>Short<img src=/hang>", "/closing": b"<button onclick=window.open('/closing')>Open</button><button onclick=window.close()>Bye</button>", "/images": IMAGE_SITE, "/slowpage": SLOW_SITE, "/links": LINKS, "/form": FORM_SITE.encode(), "/chat": CHAT_SITE.encode(),
            "/structure": STRUCTURE_SITE.encode(), "/math": MATH_SITE.encode(), "/view": VIEW_SITE.encode(), "/busy": BUSY_SITE.encode(), "/many": MANY_SITE.encode(),
            "/ads": b"Text<script src=http://doubleclick.net/a.js></script><script src=http://x.doubleclick.net/a.js></script>"}.get(
            self.path, self.path.encode() if self.path.startswith("/result") else SITE))

    def log_message(self, *args):
        pass


def controls(html):
    """Returns the numbers of the fields and buttons by label."""
    return {field or button: int(n) for n, field, button in
            re.findall(r'<netce(?:field|button) n=(\d+)(?: type=\w+ value="[^"]*" label="([^"]*)".*?>|>(.*?)</netcebutton>)', html)}


def check_input(browser, base):
    html = browser.load(base + "form")[3]
    assert re.findall("<netcefield.*?>", re.sub(r" n=\d+", "", html)) == [
        '<netcefield type=text value="a &quot;b&quot;" label="Name">', '<netcefield type=text value="old" label="Empty">',
        '<netcefield type=check value="1" label="Agree">', '<netcefield type=radio value="1" label="One" group=0>',
        '<netcefield type=radio value="0" label="Two" group=0>', '<netcefield type=select value="Red" label="Color" opts="Red|Green/ish">',
        '<netcefield type=text value="" label="Day">', '<netcefield type=text value="" label="Notes">',
        '<netcefield type=text value="" label="Controlled">'], html
    assert re.findall("<netcebutton.*?>(.*?)<", html) == [
        "Send it", "Menu", "Hash", "Same", "Same", "Same", "Window", "Ask", "Remove", "File", "Slow"], html
    assert '<a href="/x">Link</a>' in html and "Agree" not in re.sub("<netce.*?>", "", html)
    old = controls(html)

    def act(changes, go, room=0):
        """Presses go on the newest page."""
        nonlocal html
        n = controls(html)
        result = browser.act([(n[label], value) for label, value in changes.items()], n[go] if go else 0, room)
        html = result[3]
        return result

    assert "state: h\u00e9 &amp;true" in act({"Controlled": "h\u00e9 &"}, "Controlled")[3]
    assert "state: true" in act({"Controlled": ""}, None)[3]
    for number in (old["Menu"], 9999):
        try:
            browser.act([], number)
            sys.exit("a number from an older page was accepted")
        except chrome.Gone:
            pass
    for label, value in (("Color", "2"), ("Color", "x"), ("Agree", "yes"), ("Menu", "1")):
        try:
            act({label: value}, None)
            sys.exit("a bad value was accepted")
        except ValueError:
            pass
    assert "menu open" in act({}, "Menu")[3] and "hash" in act({}, "Hash")[3] and "false" in act({}, "Ask")[3]
    assert "Remove" not in act({}, "Remove")[3]
    assert act({}, "File")[2] == "application/zip"
    html = browser.load(base + "form")[3]
    address = act({"Name": "x y", "Empty": "", "Agree": "0", "Two": "1", "Color": "1", "Day": "2026-12-24", "Notes": "n"},
                  "Send it")[0]
    assert address == base + "result?name=x+y&empty=&p=&h=1&r=2&s=g&d=2026-12-24&t=n", address
    html = browser.load(base + "form")[3]
    assert "name=enter" in act({"Name": "enter"}, "Name")[0]
    html = browser.load(base + "form")[3]
    assert act({}, "Slow")[0] == base + "slow" and "late" in html
    html = browser.load(base + "form")[3]
    address, _, _, _, take = act({}, "Window", 9000)
    assert address == base + "images" and len(list(take())) == 2
    assert len(browser.tabs() - browser.blank) == 1

    html = browser.load(base + "chat")[3]
    assert "You: hi you Bot: one two three" in act({"Ask anything": "hi you"}, "Send")[3], html
    assert "You: again Bot: one two three" in act({"Ask anything": "again"}, "Ask anything")[3], html
    # The cover for images must be gone, or this click would not be a real one.
    take = browser.load(base + "images", 9000)[4]
    assert list(take())
    assert browser.evaluate("document.elementFromPoint(100, 50).tagName") == "IMG"


def check_trouble(browser, base):
    """Slow sites, and pages that close themselves."""
    def interrupted_load():
        threading.Timer(0.4, setattr, (browser, "interrupted", True)).start()
        begin = time.monotonic()
        try:
            browser.load(base + "silent")
            sys.exit("a silent site was loaded")
        except chrome.PageError:
            assert time.monotonic() - begin < 2
        browser.interrupted = False

    interrupted_load()
    try:
        browser.act([], 1)
        sys.exit("there was no page")
    except chrome.Gone:
        pass
    begin = time.monotonic()
    assert "Short" in browser.load(base + "short")[3] and time.monotonic() - begin < 4
    html = browser.load(base + "feed")[3]
    assert "News" in html and "First &amp; best" in html, html
    try:
        opened = browser.act([], controls(browser.load(base + "closing")[3])["Open"])[3]  # Only such a page may close itself.
        browser.act([], controls(opened)["Bye"])
        sys.exit("a closed page was read")
    except chrome.Gone:
        pass
    assert "late" in browser.load(base)[3]


def check_pages(program, base):
    """Chrome stops by itself, and while it loads a page, and while it starts."""
    pages = helper.Pages(program)
    try:
        old = pages.browser
        old.process.kill()
        old.process.wait()
        loader, status, _, body = pages.get(base, "x")
        assert (loader, status) == ("Chrome", 200) and b"late" in body and pages.browser is not old
        assert not Path(old.profile.name).exists()
        last, results = pages.browser, []
        thread = threading.Thread(target=lambda: results.append(pages.get(base + "silent", "x")))
        thread.start()
        time.sleep(0.5)
    finally:
        begin = time.monotonic()
        pages.close()
    thread.join(5)
    assert results == [helper.OUTDATED] and time.monotonic() - begin < 5 and not Path(last.profile.name).exists()

    made, real = [], chrome.Chrome.call

    def interrupt(self, *_, **__):
        made.append(self)
        raise KeyboardInterrupt

    chrome.Chrome.call = interrupt
    try:
        chrome.Chrome(program)
        sys.exit("Ctrl+C was ignored")
    except KeyboardInterrupt:
        pass
    finally:
        chrome.Chrome.call = real
    assert made[0].process.returncode is not None and not Path(made[0].profile.name).exists()


def check_view(browser, base):
    def look(where, *points):
        """Returns the colors at these heights, and which part of the palette they are from."""
        colors, pixels = decode(browser.take_large(where), [320 * 196], 208)[0]
        found = [pixels[y * 320 + 160] - 48 for y in points]
        return [colors[n * 2:n * 2 + 2] for n in found], {n >= 104 for n in found}, colors

    red, green, blue = (images.color(*rgb).to_bytes(2, "little") for rgb in ((255, 0, 0), (0, 255, 0), (0, 0, 255)))
    button = re.search("netcebutton n=([0-9]+)", browser.load(base + "view")[3])[1]
    top, first_half, before = look("at0", 10, 40, 75)
    assert top == [red, green, blue]
    half, second_half, colors = look("at50", 10)
    assert first_half == {False} and second_half == {True} and before[:208] == colors[:208]
    assert 1500 < browser.evaluate("scrollY") < 2100 and half[0] != red  # The menu is gone.
    y = browser.evaluate("scrollY")
    third_half, moved = look("down", 10)[1], browser.evaluate("scrollY") - y
    assert third_half == {False} and abs(moved - 0.8 * 392) < 2, (third_half, moved)  # Chrome rounds it.
    # Zoomed in, the picture moves first, and the page only from the edge on.
    y = browser.evaluate("scrollY")
    browser.take_large("zoom4")
    browser.take_large("down")
    assert browser.evaluate("scrollY") == y
    for _ in range(5):
        browser.take_large("down")
    assert browser.evaluate("scrollY") > y
    browser.take_large("zoom0")
    browser.take_large("right")
    assert browser.evaluate("scrollX") > 300
    browser.take_large("bottom")
    assert "1024" in browser.act([], int(button))[3] and browser.evaluate(
        "document.querySelector('nav').checkVisibility({ visibilityProperty: true, opacityProperty: true })")


def check_zoom(browser):
    """Of an image: red on the left, blue on the right, and green at the bottom."""
    browser.evaluate("""{
        const canvas = new OffscreenCanvas(640, 392), paint = canvas.getContext("2d");
        for (const [color, x, y] of [["#f00", 0, 0], ["#00f", 320, 0], ["#0f0", 0, 380]]) { paint.fillStyle = color; paint.fillRect(x, y, 640, 392); }
        canvas.convertToBlob().then(blob => { for (const image of document.images) image.src = URL.createObjectURL(blob); });
    }""")
    time.sleep(0.5)
    browser.act([], 0, 9000)
    seen = []
    for what in ("1", "zoom1", "zoom4", "left", "left", "bottom", "zoom0"):
        colors, pixels = decode(browser.take_large(what), [320 * 196], 208)[0]
        at = [pixels[y * 320 + x] - 48 for x, y in ((10, 90), (310, 90), (100, 194))]
        seen.append("".join({b"\0\x7c": "r", b"\x1f\0": "b"}.get(colors[n * 2:n * 2 + 2], "g") for n in at[:2])
                    + ("g" if colors[at[2] * 2:at[2] * 2 + 2] not in (b"\0\x7c", b"\x1f\0") else "-"))
    assert seen == ["rbg", "rb-", "rb-", "rr-", "rr-", "rrg", "rbg"], seen


if program := chrome.find():
    site = ThreadingHTTPServer(("127.0.0.1", 0), Site)
    site.handle_error = lambda *_: None  # Chrome leaves slow pages before their end.
    threading.Thread(target=site.serve_forever, daemon=True).start()
    base = f"http://127.0.0.1:{site.server_port}/"
    browser = chrome.Chrome(program)
    try:
        address, status, kind, html, take = browser.load(base + "old")
        assert (address, status, kind) == (base, 200, "text/html"), (address, status, kind)
        assert html == EXPECTED and take is None, html
        if images.Image:
            html, take = browser.load(base + "images", 9000)[3:]
            assert re.findall("<netceimg.*?>", html) == ["<netceimg w=280 h=50>", "<netceimg w=100 h=30>"], html
            for colors, pixels in decode(b"".join(take()), [140 * 50, 50 * 30]):
                assert {colors[n * 2:n * 2 + 2] for byte in pixels for n in (byte >> 4, byte & 15)} == {b"\0\x7c"}
            # The large view of the second one, 100 x 30, which is a red image of 1 x 1 pixels.
            colors, pixels = decode(browser.take_large("1"), [320 * 196], 208)[0]
            red = pixels.index(max(pixels))
            assert pixels[red] >= 48 and colors[(pixels[red] - 48) * 2:][:2] == b"\0\x7c" and pixels[0] == 0
            assert browser.evaluate("document.elementFromPoint(100, 50).tagName") == "IMG"  # Nothing covers the page.
            # The same after a picture of the page has scrolled it.
            browser.evaluate("document.body.style.height = '4000px'")
            browser.take_large("at0")
            browser.take_large("bottom")
            assert decode(browser.take_large("1"), [320 * 196], 208)[0] == (colors, pixels) and browser.evaluate("scrollY") > 900
            try:
                browser.take_large("2")
                sys.exit("an image that does not exist")
            except chrome.PageError:
                pass
            check_zoom(browser)
            assert "netceimg" not in browser.load(base + "images", 0)[3]
            check_view(browser, base)
            began = time.monotonic()
            assert "Text Text" in browser.load(base + "busy")[3] and time.monotonic() - began < 3
            # They don't fit in one window, and are smaller than usual to fit in NetCE's memory.
            html, take = browser.load(base + "many", 3000)[3:]
            assert html.count("<netceimg w=76 h=77>") == 40, html
            for n, (colors, pixels) in enumerate(decode(b"".join(take()), [38 * 77] * 40)):
                first = pixels[len(pixels) // 2] >> 4
                assert colors[first * 2:first * 2 + 2] == images.color(n * 6, 0, 255 - n * 6).to_bytes(2, "little"), n
        assert browser.load(base + "missing")[1] == 404
        check_trouble(browser, base)
        check_input(browser, base)
        assert "Text" in browser.load(base + "ads")[3]
        assert [e["params"].get("blockedReason") for e in browser.events if e["method"] == "Network.loadingFailed"] == ["inspector"] * 2
        html = browser.load(base + "structure")[3]
        assert all(part in html for part in STRUCTURE), html
        order = [html.find(text) for text in ("Head", "value 5", "<HR>", "Site", "End", "Tools", "Menu")]
        assert order == sorted(order) and order[0] > 0, html
        html = browser.load(base + "math")[3]
        assert not [part for part in MATH if part not in html], html
        begin = time.monotonic()
        html, take = browser.load(base + "slowpage", 9000)[3:]
        assert "text" in html and time.monotonic() - begin < 4
        threading.Timer(0.3, setattr, (browser, "interrupted", True)).start()
        begin = time.monotonic()
        assert list(take()) == [] and time.monotonic() - begin < 2  # Nobody waits for them any more.
        browser.interrupted = False
        html = browser.load(base + "links")[3]
        assert re.findall('href="(.*?)"', html) == ["/b", "/c", "http://other.org//x", "https://e.org/%C3%BF"] and "Pic" in html and "no" not in html
        assert 10048 < len(html) < 25000  # TEXT_SIZE in page.c is 10048.
    finally:
        browser.close()
    check_pages(program, base)
    assert browser.process.returncode is not None and not Path(browser.profile.name).exists()
print("all helper tests passed" + ("" if program else ", without Chrome"))
