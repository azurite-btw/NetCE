"""Checks tools/https_helper.py without the internet."""
import http.client
import sys
import threading
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent.parent / "tools"))
import https_helper as helper

assert helper.visible(b"a<SCRIPT x>if (1) '<!--'</script >b<style></style><!-->c<!-- <p> -->d<svg><title>t</title></svg>e") == b"abcde"
assert helper.visible(b"<scripted>a</scripted><script>open") == b"<scripted>a</scripted><script>open"


def ask(server, url):
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=5)
    connection.request("GET", url)
    answer = connection.getresponse()
    return answer.status, answer.getheader("Location"), answer.read()


def start(client):
    server = helper.Server(("127.0.0.1", 0), client)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    return server


server = start("127.0.0.1")
status, _, body = ask(server, "http://a.com/")
assert status == 502 and b"only loads https" in body
helper.fetch = lambda url, agent: (301, {"Location": url + "x\r\n y"}, b"moved")
assert ask(server, "https://a.com/?q=1") == (301, "https://a.com/?q=1x y", b"moved")
try:
    ask(start("127.0.0.2"), "https://a.com/")
    sys.exit("a stranger was served")
except (http.client.RemoteDisconnected, ConnectionResetError):
    pass
print("all helper tests passed")
