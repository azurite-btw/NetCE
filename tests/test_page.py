"""Checks what tools/page.js makes of small pages, without the internet. Needs Chrome."""
import re
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "tools"))
import chrome
import font

LONG = "Long " * 50
# For each page: its HTML, what must be in the result, and what must not.
PAGES = {
    "frameset": ("""<title>Frames</title><frameset cols="30%,70%"><frame src="/menu?a=1&amp;b=2" title="Q&amp;A">
<frameset rows="50%,50%"><frame src=/body name=content><frame src=/plain></frameset><frame>
<noframes><body>Old browser <a href=/body>content</a></body></noframes></frameset>""",
        ['<a href="/menu?a=1&amp;b=2">Q&amp;A</a>', '<a href="/body">content</a>', '<a href="/plain">/plain</a>'], ["Old browser", 'href=""']),
    "iframes": ("""<p>Before</p><iframe src=/video title=Video width=400 height=200></iframe><iframe src=/long width=400 height=200></iframe>
<iframe src=/tiny width=1 height=1></iframe><iframe src=/low width=400 height=60></iframe>
<iframe src=/gone width=400 height=200 style="display: none"></iframe>
<iframe src=/unseen width=400 height=200 style="visibility: hidden"></iframe>
<iframe src=about:blank title=Blank width=400 height=200></iframe><iframe title=Empty width=400 height=200></iframe>
<iframe src="http://ads.localhost:PORT/x" title=Buy width=400 height=200></iframe><p>After</p>""",
        ["<P>Before</P>", '<a href="/video">Video</a>', '<a href="/long">/long</a>', "<P>After</P>"],
        ["tiny", "low", "gone", "unseen", "Blank", "Empty", "Buy"]),
    "items": ("<ul>" + "".join(f"<li onclick='x()'>Item {n}.</li>" for n in range(60)) + "</ul>"
              "<div onclick='x()'><div onclick='x()'><div onclick='x()'><div onclick='x()'>Nested</div></div></div></div>"
              + "<div onclick='x()'>Same</div>" * 5 + "<div onclick='x()' style='opacity: 0'>Unseen</div><button>Real</button>",
        [">Item 0.</netcebutton>", ">Item 39.</netcebutton>", "<li>Item 40.</li>", "<li>Item 59.</li>", "Nested"], ["Real", "Unseen", "Item 40.</netce"]),
    "body": (f"<body onclick='x()'><h1>Head</h1><p>First {LONG}</p><p>Second</p>", ["<H1>Head</H1>", "<P>Second</P>"], ["netcebutton"]),
    "bare": ("<body onclick='x()'><div>First</div><div>Second</div>", ["<div>First</div><div>Second</div>"], ["netcebutton"]),
    "box": (f"""<div onclick="x()"><h2>Head</h2><ul><li>One</li></ul>{LONG}</div><div onclick="x()"><h3>Card</h3><p>Short</p></div><div onclick="x()">Click <b>me</b></div>
<button><p>Press</p></button><div role=button onclick="x()"><p>Role</p></div>""",
        ["<H2>Head</H2>", "<li>One</li>", ">Card Short</netcebutton>", ">Click me</netcebutton>", ">Press</netcebutton>", ">Role</netcebutton>"], []),
    "alt": ("""<meta charset=utf-8><a href=/a><img alt='Q&amp;A "x" &lt;b>'></a> <a href=/b><img alt=One><img alt=Two></a>
<a href=/c><img alt=Hidden> Text</a> <a href=mailto:x><img alt=Mail></a> <img alt=Alone> <a href=/d><img alt="Caf\u00e9"></a>
<a href=/e><img alt="0123456789012345678901234567890123456789012345678901234567890"></a>""",
        ['<a href="/a">Q&amp;A &quot;x&quot; &lt;b></a>', '<a href="/b">One</a>', '<a href="/c">Text</a>', '<a href="/d">Caf\u00e9</a>',
         '<a href="/e">01234567890123456789012345678901234567890123456</a>'],
        ["Two", "Hidden", "Mail", "Alone"]),
}


PAGES["layout"] = ("""<meta charset=utf-8><style>body { margin: 0; font: 30px serif } .row { display: flex } .row > * { width: 200px } p { margin: 40px 0 }
.menu { position: fixed; bottom: 0 } .hide { position: absolute; opacity: 0 }</style><a href="#main">Skip to content</a>
<h1>Two <b>words</b></h1><div class=row><div>Left</div><div>Middle <a href=/x>link</a>, too</div><div>Caf\u00e9 x<sup>2</sup></div></div>
<div class=menu>Cookies?</div><div class=menu style='bottom: 100px'>Search <input name=q></div><div class=hide>Hidden</div><hr><ul><li>First</li></ul><p>Name <input name=n style="width: 200px; height: 30px; border: 0; padding: 0"></p>
<label><input type=checkbox>Agree</label> <button onclick="this.textContent = 'Pressed'">Press</button><p>END</p>""", [], [])
PAGES["long"] = ("<body style='margin: 0'>" + "".join(f"<p><a href=/{n}>Link {n}</a> and words</p>" for n in range(400)) + "<button onclick=\"this.textContent = 'Done'\">Last</button>", [], [])
PAGES["broad"] = ("<body style='margin: 0; min-width: 1000px'><a href=/s style='position: absolute; clip: rect(1px, 1px, 1px, 1px)'>Unseen</a>"
                  f"<main style='margin-left: 40px; width: 900px'>{LONG}<p><a href=/x>Some <b>bold</b> words</a></p><a href=/{'a' * 200}>Long</a></main><p>End</p>", [], [])
PAGES["tight"] = ("<body style='margin: 0'><div style='position: absolute; top: -40px'>Above</div>"
                  "<input style='display: block; width: 400px; height: 22px'><p style='margin: 0'>Below</p>"
                  "<button aria-label='Search using an image'><svg width=20 height=20></svg></button>"
                  "<button aria-label='Settings and quick links'><svg width=20 height=20></svg></button><div>"
                  + "<span style='display: inline-block; width: 306px; margin-right: 8px'><img width=306 height=200 src='data:image/svg+xml,<svg xmlns=%22http://www.w3.org/2000/svg%22 width=%22306%22 height=%22200%22><rect width=%22306%22 height=%22200%22/></svg>'></span>" * 2
                  + f"</div>{LONG}", [], [])
PAGES["dialog"] = ("<p>Page</p><dialog open>Question</dialog>", [], [])
PAGES["wide"] = ("<div style='width: 3000px; display: flex'>" + "<p style='flex: 0 0 500px'>Column</p>" * 6 + "</div>", [], [])


def check_layout(browser, base):
    source = (Path(__file__).parent.parent / "src/font.c").read_text()
    widths = re.findall(r"\d+", re.search(r"font_spacing\[128\] = \{(.*?)\}", source, re.S)[1])
    assert "".join(widths[32:127]) == font.WIDTHS and widths[1:5] == ["8"] * 4

    def number(label):
        return int(re.search(rf"<netcebutton n=(\d+)>{label}<", html)[1])

    html = browser.load(base + "layout", 0, True)[3]
    lines = re.sub(r" n=\d+", "", html.split("</title>")[1]).split("<netcerow>")
    assert lines[0] == "<netceh>Two words", lines
    for line in ('Left<TD x=100>Middle <a href="/x">link</a>, too<TD x=200>Cafe x^2', "<HR><TD x=12>- First", '<netcefield type=check value="0"> Agree',
                 "END"):
        assert any(line in found for found in lines), (line, lines)
    assert re.search(r'Name <netcefield type=text value="" label="n" wide=100>', "".join(lines)), lines
    assert "<HR>" in html and 'label="q"' in html and not re.search("Skip|Cookies|Hidden", html), html
    result = browser.act([], number("Press"))
    html = result[3]
    assert result[1] == 200 and number("Pressed"), html

    html, seen, status = browser.load(base + "long", 0, True)[3], [], 200
    while True:
        seen += re.findall(r'"/(\d+)">', html)
        assert len(re.findall("<a ", html)) <= 150 and html.startswith("<title></title>") and "Previous part" in html or status == 200
        if "Next part" not in html:
            break
        _, status, _, html, _ = browser.act([], number("Next part"))
        assert status == 201
    assert seen == [str(n) for n in range(400)]
    result = browser.act([], number("Last"))  # Stays at the same part.
    html = result[3]
    assert result[1] == 200 and number("Done") and '"/399"' in html
    html = browser.act([], number("Previous part"))[3]
    assert '"/399"' not in html and "Next part" in html
    assert browser.take_view("at50") and browser.act([], 0)[1] == 200 and browser.evaluate("innerWidth") == 608

    # Too wide, with styles of its own, and a link that is too long for NetCE.
    html = browser.load(base + "broad", 0, True)[3]
    lines = html.split("</title>")[1].split("<netcerow>")
    assert "Unseen" not in html and all(len(re.sub("<.*?>", "", line)) < 70 for line in lines), lines
    assert re.search(r'<a href="/x">Some bold words</a>', html) and "End" in lines, lines
    assert browser.evaluate("document.querySelector('main').getAttribute('style')") == "margin-left: 40px; width: 900px"
    assert browser.act([], number("Long"))[0].endswith("a" * 200)

    # A search box with a row right below it, useless icons, and two pictures that nearly fit side by side.
    html = browser.load(base + "tight", 24000, True)[3]
    lines = html.split("</title>")[1].split("<netcerow>")
    box = next(i for i, line in enumerate(lines) if "<netcefield" in line)
    assert lines[box + 1] == "" and "Below" in lines[box + 2], lines
    assert "Above" not in html and "using an image" not in html and "Settings</netcebutton>" in html, lines
    assert any(line.count("<netceimg") == 2 for line in lines), lines

    for name in ("dialog", "wide"):  # Not clear enough, so these stay as they were.
        assert "netcerow" not in browser.load(base + name, 0, True)[3], name


class Site(BaseHTTPRequestHandler):
    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "text/html")
        self.end_headers()
        html = PAGES.get(self.path[1:], ["Frame"])[0]
        self.wfile.write(html.replace("PORT", str(self.server.server_port)).encode())

    def log_message(self, *args):
        pass


if not (program := chrome.find()):
    print("no page tests without Chrome")
    sys.exit()
site = ThreadingHTTPServer(("127.0.0.1", 0), Site)
threading.Thread(target=site.serve_forever, daemon=True).start()
browser = chrome.Chrome(program)
problems = []
try:
    for name, (_, wanted, unwanted) in PAGES.items():
        html = browser.load(f"http://127.0.0.1:{site.server_port}/{name}")[3]
        wrong = [f"missing: {text}" for text in wanted if text not in html] + [f"unwanted: {text}" for text in unwanted if text in html]
        if name == "items" and html.count("Same") != 3:
            wrong.append("repeated labels are clutter")
        if wrong:
            problems.append("\n  ".join([name, *wrong, html]))
    check_layout(browser, f"http://127.0.0.1:{site.server_port}/")
finally:
    browser.close()
assert not problems, "\n".join(problems)
print("all page tests passed")
