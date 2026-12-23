"""Checks what tools/page.js makes of small pages, without the internet. Needs Chrome."""
import sys
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "tools"))
import chrome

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
finally:
    browser.close()
assert not problems, "\n".join(problems)
print("all page tests passed")
