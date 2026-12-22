"""Runs an invisible Chrome and loads one page at a time in it.

Chrome gets an empty, temporary profile, so it never sees the user's own logins. It is controlled through a
pipe (Chrome DevTools Protocol), so no other program can connect to it.
"""
import base64
import json
import os
import select
import shutil
import subprocess
import tempfile
import time
from pathlib import Path

import images

NAMES = ("google-chrome-stable", "google-chrome", "chromium", "chromium-browser",
         "/Applications/Google Chrome.app/Contents/MacOS/Google Chrome")
LOAD_TIME = 15   # Seconds until the page is taken as it is. NetCE gives up after 30.
QUIET_TIME = 0.6  # The text must stay the same this long after loading.
COMMAND_TIME = 5
READ_PAGE = (Path(__file__).parent / "page.js").read_text()


class ChromeError(Exception):
    """Chrome itself failed, not the page."""


class PageError(Exception):
    """The page could not be loaded."""


def find():
    return next((path for name in NAMES if (path := shutil.which(name))), None)


class Chrome:
    def __init__(self, program):
        self.profile = tempfile.TemporaryDirectory(prefix="netce-chrome-", ignore_cleanup_errors=True)
        read_end, self.write_fd = os.pipe()
        self.read_fd, write_end = os.pipe()
        # Chrome expects the pipes at 3 and 4. Its sandbox stays on.
        self.process = subprocess.Popen(
            ["sh", "-c", f'exec "$0" "$@" 3<&{read_end} 4>&{write_end}', program, "--headless=new",
             "--remote-debugging-pipe", f"--user-data-dir={self.profile.name}", "--no-first-run",
             "--no-default-browser-check", "--disable-extensions", "--disable-sync", "--mute-audio",
             "--window-size=1024,900", "--force-device-scale-factor=1", "about:blank"],
            pass_fds=(read_end, write_end), stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=subprocess.DEVNULL, start_new_session=True)
        os.close(read_end)
        os.close(write_end)
        self.buffer = b""
        self.last_id = 0
        self.events = []
        try:
            self.call("Browser.setDownloadBehavior", behavior="deny", timeout=20)
        except ChromeError:
            self.close()
            raise

    def close(self):
        for fd in (self.write_fd, self.read_fd):  # Chrome exits when its pipe closes.
            os.close(fd)
        try:
            self.process.wait(2)
        except subprocess.TimeoutExpired:
            self.process.kill()
            self.process.wait()
        self.profile.cleanup()

    def receive(self, end):
        """Returns the next message, or None when the time is over."""
        while b"\0" not in self.buffer:
            if not select.select([self.read_fd], [], [], max(0, end - time.monotonic()))[0]:
                return None
            data = os.read(self.read_fd, 1 << 20)
            if not data:
                raise ChromeError("Chrome stopped")
            self.buffer += data
        message, self.buffer = self.buffer.split(b"\0", 1)
        message = json.loads(message)
        if message.get("method") == "Page.javascriptDialogOpening":  # It would block the page.
            self.send("Page.handleJavaScriptDialog", message["sessionId"], accept=False)
        return message

    def send(self, method, session=None, **params):
        self.last_id += 1
        message = {"id": self.last_id, "method": method, "params": params}
        if session:
            message["sessionId"] = session
        data = json.dumps(message).encode() + b"\0"
        try:
            while data:
                data = data[os.write(self.write_fd, data):]
        except OSError as error:
            raise ChromeError("Chrome stopped") from error
        return self.last_id

    def call(self, method, session=None, timeout=COMMAND_TIME, **params):
        number = self.send(method, session, **params)
        end = time.monotonic() + timeout
        while message := self.receive(end):
            if message.get("id") == number:
                if "error" in message:
                    raise PageError(message["error"]["message"])
                return message["result"]
            if "method" in message:
                self.events.append(message)
        raise ChromeError(f"Chrome did not answer {method}")

    def evaluate(self, session, script):
        result = self.call("Runtime.evaluate", session, expression=script, returnByValue=True, awaitPromise=True)
        if "exceptionDetails" in result:
            raise PageError("The page could not be read")
        return result["result"].get("value")

    def load(self, url, room=0):
        """Returns the final address, the status, the content type, the visible page as HTML, and its images.

        room is how many bytes NetCE has for images. 0 leaves them out.
        """
        self.events.clear()
        target = self.call("Target.createTarget", url="about:blank")["targetId"]
        try:
            session = self.call("Target.attachToTarget", targetId=target, flatten=True)["sessionId"]
            self.call("Page.enable", session)
            self.call("Network.enable", session)
            return self.load_in(session, url, room)
        finally:
            self.call("Target.closeTarget", targetId=target)

    def load_in(self, session, url, room):
        end = time.monotonic() + LOAD_TIME
        answer = self.call("Page.navigate", session, timeout=LOAD_TIME, url=url)
        frame = answer["frameId"]

        def document():
            """The newest answer to a request for the page itself."""
            found = [e["params"]["response"] for e in self.events if e["method"] == "Network.responseReceived"
                     and e["params"]["type"] == "Document" and e["params"].get("frameId") == frame]
            return found[-1] if found else {"status": 200, "mimeType": "text/html", "url": url}

        if error := answer.get("errorText"):
            kind = document()["mimeType"]
            if error == "net::ERR_ABORTED" and not kind.startswith("text/"):  # A download.
                return url, 200, kind, "", b""
            raise PageError(error)

        while not any(e["method"] == "Page.loadEventFired" for e in self.events):
            message = self.receive(end)
            if not message:
                break
            if "method" in message:
                self.events.append(message)
        size, since = -1, time.monotonic()
        while time.monotonic() < end and time.monotonic() - since < QUIET_TIME:
            time.sleep(0.15)
            try:
                now = self.evaluate(session, "document.body ? document.body.innerText.length : 0")
            except PageError:  # The page is moving to another address.
                now = -1
            if now != size:
                size, since = now, time.monotonic()
        page = self.evaluate(session, READ_PAGE.replace("ROOM;", f"{room};"))
        if not page["url"].startswith(("http://", "https://")):  # Chrome's own error page.
            raise PageError("The page moved to an address that does not work")
        pictures = b""
        if page["images"]:
            sheet = self.call("Page.captureScreenshot", session, format="png")
            pictures = images.encode_sheet(base64.b64decode(sheet["data"]), page["images"])
        info = document()
        return page["url"], info["status"], info["mimeType"], page["html"], pictures
